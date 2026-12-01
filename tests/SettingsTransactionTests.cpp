#include "../src/shared/SettingsTransaction.h"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}
struct Draft {
  std::wstring provider = L"OpenAI";
  std::wstring prompt = L"default";
  std::wstring apiKey;
};
}

int main() {
  SettingsTransaction<Draft> transaction;
  Draft draft;
  draft.apiKey = L"first-secret";
  transaction.begin(draft);
  expect(transaction.initialized() && !transaction.dirty(),
         "opening settings establishes a clean applied snapshot");

  draft.prompt = L"first edit";
  transaction.markDirty();
  expect(transaction.dirty(), "editing marks the draft dirty");

  transaction.markApplied(draft);
  expect(!transaction.dirty() &&
             transaction.appliedSnapshot().prompt == L"first edit",
         "successful Apply advances the applied snapshot");

  draft.prompt = L"unapplied edit";
  draft.provider = L"Gemini";
  transaction.markDirty();
  transaction.discard(draft);
  expect(!transaction.dirty() && draft.prompt == L"first edit" &&
             draft.provider == L"OpenAI" &&
             draft.apiKey == L"first-secret",
         "Cancel discards only edits made after the last successful Apply");

  draft.prompt = L"final edit";
  transaction.markDirty();
  transaction.markApplied(draft);
  draft.prompt = L"later edit";
  transaction.markDirty();
  transaction.discard(draft);
  expect(draft.prompt == L"final edit",
         "OK can commit the same draft semantics as Apply");

  std::cout << "PASS: Draft / Applied Snapshot / Apply / Cancel lifecycle\n";
  return 0;
}
