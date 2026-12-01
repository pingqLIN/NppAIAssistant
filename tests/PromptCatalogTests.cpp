#include "PromptCatalog.h"

#include <cstdlib>
#include <iostream>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}
}

int main() {
  const std::wstring document =
      L"NPP-PROMPT-GROUP/1\n"
      L"id=default\n"
      L"name=Default Prompt Group\n\n"
      L"[item]\nkind=task\nname=Task\norder=0\nenabled=true\n---\n"
      L"Do the task.\n"
      L"[/item]\n\n"
      L"[item]\nkind=system\nname=System extension\norder=20\nenabled=true\n---\n"
      L"Additional system guidance.\n"
      L"[/item]\n\n"
      L"[item]\nkind=language\nname=Language\norder=0\nenabled=true\n---\n"
      L"Reply in Traditional Chinese.\n"
      L"[/item]\n\n"
      L"[item]\nkind=detail\nname=Detail\norder=0\nenabled=true\n---\n"
      L"Use a standard level of detail.\n"
      L"[/item]\n\n"
      L"[item]\nkind=custom\nname=Literal terminator\norder=0\nenabled=false\n---\n"
      L"Keep this literal:\n"
      L"\\[/item]\n"
      L"[/item]\n";

  auto parsed = PromptCatalog::parseDocument(document);
  expect(parsed.success, "valid prompt group parses");
  expect(parsed.group.id == L"default", "group id is retained");
  expect(parsed.group.items.size() == 5, "all items are parsed");
  expect(parsed.group.items[0].kind == PromptCatalog::Kind::System,
         "system items sort first");
  expect(parsed.group.items[1].kind == PromptCatalog::Kind::Language,
         "language follows rules and identity");
  expect(parsed.group.items[2].kind == PromptCatalog::Kind::Detail,
         "detail follows language");
  expect(parsed.group.items[4].kind == PromptCatalog::Kind::Custom,
         "custom items sort after source/task items");
  expect(!parsed.group.items[4].enabled, "disabled state is retained");
  expect(parsed.group.items[4].content == L"Keep this literal:\n[/item]",
         "escaped item terminator remains literal");

  std::wstring serialized, error;
  expect(PromptCatalog::serializeDocument(parsed.group, serialized, error),
         "valid group serializes");
  const auto roundTrip = PromptCatalog::parseDocument(serialized);
  expect(roundTrip.success, "serialized group parses again");
  expect(parsed.group.mode == PromptCatalog::GroupMode::Legacy &&
             roundTrip.group.mode == PromptCatalog::GroupMode::Legacy &&
             serialized.find(L"mode=") == std::wstring::npos,
         "v1 files retain implicit legacy semantics");
  expect(roundTrip.group.items.size() == parsed.group.items.size(),
         "round trip retains item count");
  expect(roundTrip.group.items[4].content == parsed.group.items[4].content,
         "round trip retains content");

  const std::wstring taskDocument =
      L"NPP-PROMPT-GROUP/2\n"
      L"id=task-sample\nname=Task Sample\nmode=task_template\n\n"
      L"[item]\nkind=task\nname=Review\norder=0\nenabled=true\n---\n"
      L"Review the selected source.\n[/item]\n";
  const auto taskParsed = PromptCatalog::parseDocument(taskDocument);
  expect(taskParsed.success &&
             taskParsed.group.mode == PromptCatalog::GroupMode::TaskTemplate &&
             taskParsed.group.items.size() == 1,
         "explicit v2 task template is recognized independently of legacy");
  std::wstring taskSerialized;
  expect(PromptCatalog::serializeDocument(taskParsed.group, taskSerialized, error) &&
             taskSerialized.find(L"NPP-PROMPT-GROUP/2\n") == 0 &&
             taskSerialized.find(L"mode=task_template\n") != std::wstring::npos,
         "v2 task group serializes explicit mode");
  const auto taskRoundTrip = PromptCatalog::parseDocument(taskSerialized);
  expect(taskRoundTrip.success &&
             taskRoundTrip.group.mode == PromptCatalog::GroupMode::TaskTemplate,
         "v2 task mode survives round trip");
  expect(!PromptCatalog::parseDocument(
             L"NPP-PROMPT-GROUP/2\nid=x\nname=y\n[item]\nkind=task\n"
             L"name=z\n---\ntask\n[/item]\n").success,
         "v2 without explicit mode is rejected");
  auto invalidTaskGroup = taskParsed.group;
  invalidTaskGroup.items[0].kind = PromptCatalog::Kind::System;
  expect(!PromptCatalog::serializeDocument(invalidTaskGroup, taskSerialized, error),
         "v2 Task Template cannot contain System instructions");
  auto requestTemplate = taskParsed.group.items[0];
  const std::wstring combined = PromptCatalog::composeTaskInstructions(
      requestTemplate, L"Keep the original user request.");
  expect(combined.find(L"Review the selected source.") != std::wstring::npos &&
             combined.find(L"Keep the original user request.") != std::wstring::npos,
         "task-only template preserves the existing task");
  expect(requestTemplate.content == L"Review the selected source.",
         "task composing never mutates stored Catalog items");
  requestTemplate.content = L"Inspect: {{TASK_INSTRUCTION}}";
  expect(PromptCatalog::composeTaskInstructions(
             requestTemplate, L"fix this") == L"Inspect: fix this",
         "Task marker is substituted into one composed request");
  requestTemplate.content = L"Do not inject {{SOURCE_CONTEXT}}";
  expect(PromptCatalog::composeTaskInstructions(
             requestTemplate, L"check").find(L"{{SOURCE_CONTEXT}}") !=
             std::wstring::npos,
         "task templates do not directly inject untrusted SourceContext");
  expect(!PromptCatalog::parseDocument(L"not a prompt group").success,
         "invalid document header is rejected");
  expect(!PromptCatalog::parseDocument(
             L"NPP-PROMPT-GROUP/1\nid=x\nname=y\n[item]\nkind=unknown\nname=z\n---\na\n[/item]\n").success,
         "unknown item kind is rejected");
  expect(!PromptCatalog::parseDocument(
             L"NPP-PROMPT-GROUP/1\nid=x\nname=y\n[item]\nkind=task\nname=z\n---\na\n").success,
         "unterminated item is rejected");

  PromptCatalog::Group tooLarge;
  tooLarge.id = L"x";
  tooLarge.name = L"y";
  PromptCatalog::Item oversized;
  oversized.name = L"too large";
  oversized.content.assign(PromptCatalog::kMaxItemChars + 1, L'x');
  tooLarge.items.push_back(std::move(oversized));
  expect(!PromptCatalog::serializeDocument(tooLarge, serialized, error),
         "oversized item is rejected");

  std::cout << "PASS: prompt group parsing, ordering, escaping and validation\n";
}
