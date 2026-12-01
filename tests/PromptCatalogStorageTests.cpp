#include "PromptCatalogStorage.h"

#include <Windows.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
void expect(bool value, const char *message) {
  if (!value) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

void writeUtf8(const std::filesystem::path &path, const std::string &value) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream file(path, std::ios::binary);
  file.write(value.data(), static_cast<std::streamsize>(value.size()));
  expect(file.good(), "external fixture file writes");
}
}

int main() {
  const auto root = std::filesystem::temp_directory_path() /
      (L"NppAIPromptCatalogStorageTests-" + std::to_wstring(::GetCurrentProcessId()));
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  const auto groups = root / L"PromptGroups";
  const std::wstring defaultDocument =
      L"NPP-PROMPT-GROUP/1\nid=default\nname=Default\n\n"
      L"[item]\nkind=language\nname=Language\norder=0\nenabled=true\n---\n"
      L"Reply in {{LANGUAGE}}.\n[/item]\n";

  std::wstring defaultPath, error;
  expect(PromptCatalogStorage::ensureDefaultGroupFile(
             groups.wstring(), defaultDocument, defaultPath, error),
         "default group file is created");
  expect(std::filesystem::exists(defaultPath), "default group file exists");
  auto defaultGroup = PromptCatalogStorage::loadPromptGroup(defaultPath);
  expect(defaultGroup.success && defaultGroup.group.id == L"default",
         "default group loads through UTF-8 storage");

  PromptCatalog::Group custom;
  custom.id = L"custom-review";
  custom.name = L"Custom Review";
  PromptCatalog::Item item;
  item.kind = PromptCatalog::Kind::Scenario;
  item.name = L"Review";
  item.content = L"Review only the selected code.";
  custom.items.push_back(item);
  const auto customPath = groups / L"custom-review.npprompt";
  expect(PromptCatalogStorage::savePromptGroup(
             customPath.wstring(), custom, error),
         "custom group saves atomically");
  auto loaded = PromptCatalogStorage::loadPromptGroup(customPath.wstring());
  expect(loaded.success && loaded.group.items.size() == 1,
         "custom group reloads");
  auto listed = PromptCatalogStorage::listPromptGroups(groups.wstring());
  expect(listed.size() == 2 && listed.front().id == L"default",
         "group catalog lists built-in first and custom groups");

  const auto imports = root / L"Imported";
  writeUtf8(imports / L"AGENTS.md",
      "---\ntitle: Repository Rules\nnpprompt-kind: rules\n---\n"
      "Preserve repository conventions.\n");
  writeUtf8(imports / L"skills" / L"review" / L"SKILL.md",
      "---\nname: Review Skill\nnpprompt-kind: scenario\n---\n"
      "Review changes for correctness and maintainability.\n");
  writeUtf8(imports / L"notes.txt", "General reference notes.\n");

  auto imported = PromptCatalogStorage::scanExternalDocuments(imports.wstring(), error);
  expect(imported.size() == 3, "external markdown and text documents are discovered");
  expect(imported[0].kind == PromptCatalog::Kind::Rules,
         "AGENTS.md defaults to rules kind");
  expect(imported[1].kind == PromptCatalog::Kind::Scenario,
         "SKILL.md defaults to scenario kind");
  expect(imported[2].kind == PromptCatalog::Kind::Custom,
         "unclassified files default to custom kind");
  expect(imported[0].external && imported[1].external,
         "imported documents retain external trust marker");
  expect(imported[1].name == L"Review Skill",
         "frontmatter title is retained");

  std::filesystem::remove_all(root, ec);
  std::cout << "PASS: prompt group storage, atomic save, catalog listing and external imports\n";
}
