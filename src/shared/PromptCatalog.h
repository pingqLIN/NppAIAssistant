#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace PromptCatalog {

constexpr size_t kMaxDocumentChars = 1024 * 1024;
constexpr size_t kMaxItems = 256;
constexpr size_t kMaxItemChars = 60000;

enum class Kind {
  System,
  Identity,
  Rules,
  Language,
  Detail,
  Encoding,
  Context,
  Scenario,
  Output,
  Task,
  Source,
  Custom,
};

struct Item {
  Kind kind = Kind::Custom;
  std::wstring name;
  std::wstring content;
  int order = 0;
  bool enabled = true;
  bool external = false;
};

enum class GroupMode {
  Legacy,
  TaskTemplate,
};

struct Group {
  GroupMode mode = GroupMode::Legacy;
  std::wstring id;
  std::wstring name;
  std::vector<Item> items;
};

struct ParseResult {
  bool success = false;
  std::wstring error;
  Group group;
};

bool parseKind(std::wstring_view value, Kind &kind);
const wchar_t *kindName(Kind kind);
int kindOrder(Kind kind);
void sortItems(std::vector<Item> &items);
ParseResult parseDocument(std::wstring_view document);
bool serializeDocument(const Group &group, std::wstring &document,
                       std::wstring &error);
bool validateGroup(const Group &group, std::wstring &error);
// Compose a task template into one request, without mutating Catalog or Settings.
std::wstring composeTaskInstructions(const Item &item,
                                     std::wstring_view originalTask);

} // namespace PromptCatalog
