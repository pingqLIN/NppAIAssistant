#include "PromptCatalog.h"

#include <algorithm>
#include <cwctype>
#include <limits>

namespace PromptCatalog {
namespace {

std::wstring trim(std::wstring_view value) {
  size_t first = 0;
  while (first < value.size() && std::iswspace(value[first])) ++first;
  size_t last = value.size();
  while (last > first && std::iswspace(value[last - 1])) --last;
  return std::wstring(value.substr(first, last - first));
}

bool equalsInsensitive(std::wstring_view left, std::wstring_view right) {
  if (left.size() != right.size()) return false;
  for (size_t i = 0; i < left.size(); ++i) {
    if (std::towlower(left[i]) != std::towlower(right[i])) return false;
  }
  return true;
}

bool parseInteger(std::wstring_view value, int &result) {
  const std::wstring text = trim(value);
  if (text.empty()) return false;
  try {
    size_t consumed = 0;
    const long parsed = std::stol(text, &consumed);
    if (consumed != text.size() ||
        parsed < std::numeric_limits<int>::min() ||
        parsed > std::numeric_limits<int>::max()) return false;
    result = static_cast<int>(parsed);
    return true;
  } catch (...) {
    return false;
  }
}

bool parseBoolean(std::wstring_view value, bool &result) {
  const std::wstring text = trim(value);
  if (equalsInsensitive(text, L"true") || text == L"1" ||
      equalsInsensitive(text, L"yes")) {
    result = true;
    return true;
  }
  if (equalsInsensitive(text, L"false") || text == L"0" ||
      equalsInsensitive(text, L"no")) {
    result = false;
    return true;
  }
  return false;
}

std::vector<std::wstring> splitLines(std::wstring_view document) {
  std::vector<std::wstring> lines;
  size_t start = 0;
  while (start < document.size()) {
    size_t end = document.find(L'\n', start);
    if (end == std::wstring_view::npos) end = document.size();
    std::wstring line(document.substr(start, end - start));
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    lines.push_back(std::move(line));
    start = end == document.size() ? end : end + 1;
  }
  if (document.empty() || document.back() == L'\n') lines.emplace_back();
  return lines;
}

bool parseHeaderField(std::wstring_view line, std::wstring_view key,
                      std::wstring &value) {
  if (line.size() <= key.size() || line.substr(0, key.size()) != key ||
      line[key.size()] != L'=') return false;
  value = trim(line.substr(key.size() + 1));
  return true;
}

} // namespace

bool parseKind(std::wstring_view value, Kind &kind) {
  const std::wstring text = trim(value);
  if (equalsInsensitive(text, L"system")) kind = Kind::System;
  else if (equalsInsensitive(text, L"identity")) kind = Kind::Identity;
  else if (equalsInsensitive(text, L"rules")) kind = Kind::Rules;
  else if (equalsInsensitive(text, L"language")) kind = Kind::Language;
  else if (equalsInsensitive(text, L"detail")) kind = Kind::Detail;
  else if (equalsInsensitive(text, L"encoding")) kind = Kind::Encoding;
  else if (equalsInsensitive(text, L"context")) kind = Kind::Context;
  else if (equalsInsensitive(text, L"scenario")) kind = Kind::Scenario;
  else if (equalsInsensitive(text, L"output")) kind = Kind::Output;
  else if (equalsInsensitive(text, L"task")) kind = Kind::Task;
  else if (equalsInsensitive(text, L"source")) kind = Kind::Source;
  else if (equalsInsensitive(text, L"custom")) kind = Kind::Custom;
  else return false;
  return true;
}

const wchar_t *kindName(Kind kind) {
  switch (kind) {
  case Kind::System: return L"system";
  case Kind::Identity: return L"identity";
  case Kind::Rules: return L"rules";
  case Kind::Language: return L"language";
  case Kind::Detail: return L"detail";
  case Kind::Encoding: return L"encoding";
  case Kind::Context: return L"context";
  case Kind::Scenario: return L"scenario";
  case Kind::Output: return L"output";
  case Kind::Task: return L"task";
  case Kind::Source: return L"source";
  case Kind::Custom: return L"custom";
  }
  return L"custom";
}

int kindOrder(Kind kind) {
  switch (kind) {
  case Kind::System: return 10;
  case Kind::Identity: return 20;
  case Kind::Rules: return 30;
  case Kind::Language: return 40;
  case Kind::Detail: return 45;
  case Kind::Encoding: return 50;
  case Kind::Context: return 60;
  case Kind::Scenario: return 70;
  case Kind::Output: return 80;
  case Kind::Task: return 90;
  case Kind::Source: return 100;
  case Kind::Custom: return 110;
  }
  return 110;
}

void sortItems(std::vector<Item> &items) {
  std::stable_sort(items.begin(), items.end(),
                   [](const Item &left, const Item &right) {
    if (kindOrder(left.kind) != kindOrder(right.kind))
      return kindOrder(left.kind) < kindOrder(right.kind);
    return left.order < right.order;
  });
}

bool validateGroup(const Group &group, std::wstring &error) {
  if (group.id.empty() || group.id.size() > 128) {
    error = L"Group id must contain 1 to 128 characters.";
    return false;
  }
  if (group.name.empty() || group.name.size() > 256) {
    error = L"Group name must contain 1 to 256 characters.";
    return false;
  }
  if (group.items.size() > kMaxItems) {
    error = L"A prompt group cannot contain more than 256 items.";
    return false;
  }
  if (group.mode == GroupMode::TaskTemplate && group.items.empty()) {
    error = L"A task template group requires at least one task item.";
    return false;
  }
  for (const Item &item : group.items) {
    if (group.mode == GroupMode::TaskTemplate && item.kind != Kind::Task) {
      error = L"Task template groups may contain only task items.";
      return false;
    }
    if (item.name.empty() || item.name.size() > 256) {
      error = L"Every item must have a name of 1 to 256 characters.";
      return false;
    }
    if (item.content.size() > kMaxItemChars) {
      error = L"An item exceeds the 60,000 character limit.";
      return false;
    }
  }
  error.clear();
  return true;
}

ParseResult parseDocument(std::wstring_view document) {
  ParseResult result;
  if (document.size() > kMaxDocumentChars) {
    result.error = L"Prompt group document exceeds the 1 MiB limit.";
    return result;
  }

  const auto lines = splitLines(document);
  const bool legacyDocument =
      !lines.empty() && lines.front() == L"NPP-PROMPT-GROUP/1";
  const bool taskDocument =
      !lines.empty() && lines.front() == L"NPP-PROMPT-GROUP/2";
  if (!legacyDocument && !taskDocument) {
    result.error = L"Invalid prompt group header. Expected NPP-PROMPT-GROUP/1 or /2.";
    return result;
  }
  result.group.mode =
      taskDocument ? GroupMode::TaskTemplate : GroupMode::Legacy;

  size_t index = 1;
  bool hasId = false;
  bool hasName = false;
  bool hasMode = false;
  while (index < lines.size() && lines[index] != L"[item]") {
    const std::wstring line = trim(lines[index++]);
    if (line.empty() || line == L"---") continue;
    std::wstring value;
    if (parseHeaderField(line, L"id", value)) {
      result.group.id = std::move(value);
      hasId = true;
    } else if (parseHeaderField(line, L"name", value)) {
      result.group.name = std::move(value);
      hasName = true;
    } else if (parseHeaderField(line, L"mode", value) &&
               taskDocument && value == L"task_template" && !hasMode) {
      hasMode = true;
    } else {
      result.error = L"Unknown prompt group header field: " + line;
      return result;
    }
  }
  if (!hasId || !hasName || (taskDocument && !hasMode)) {
    result.error = taskDocument
        ? L"Task template header requires id, name, and mode=task_template."
        : L"Prompt group header requires id and name.";
    return result;
  }

  while (index < lines.size()) {
    if (trim(lines[index]).empty()) {
      ++index;
      continue;
    }
    if (lines[index] != L"[item]") {
      result.error = L"Expected [item] at line " + std::to_wstring(index + 1) + L".";
      return result;
    }
    ++index;
    Item item;
    bool hasKind = false;
    bool hasItemName = false;
    bool hasContentStart = false;
    while (index < lines.size() && lines[index] != L"---") {
      const std::wstring line = trim(lines[index++]);
      if (line.empty()) continue;
      std::wstring value;
      if (parseHeaderField(line, L"kind", value)) {
        if (!parseKind(value, item.kind)) {
          result.error = L"Unknown item kind: " + value;
          return result;
        }
        hasKind = true;
      } else if (parseHeaderField(line, L"name", value)) {
        item.name = std::move(value);
        hasItemName = true;
      } else if (parseHeaderField(line, L"order", value)) {
        if (!parseInteger(value, item.order)) {
          result.error = L"Invalid item order.";
          return result;
        }
      } else if (parseHeaderField(line, L"enabled", value)) {
        if (!parseBoolean(value, item.enabled)) {
          result.error = L"Invalid item enabled value.";
          return result;
        }
      } else {
        result.error = L"Unknown item field: " + line;
        return result;
      }
    }
    if (index >= lines.size()) {
      result.error = L"Item is missing the --- content separator.";
      return result;
    }
    ++index;
    hasContentStart = true;
    if (!hasKind || !hasItemName || !hasContentStart) {
      result.error = L"Every item requires kind, name, and content.";
      return result;
    }
    bool ended = false;
    while (index < lines.size()) {
      const std::wstring &line = lines[index++];
      if (line == L"[/item]") {
        ended = true;
        break;
      }
      if (line == L"\\[/item]") item.content += L"[/item]";
      else item.content += line;
      if (index < lines.size() && lines[index] != L"[/item]")
        item.content += L"\n";
      if (item.content.size() > kMaxItemChars) {
        result.error = L"An item exceeds the 60,000 character limit.";
        return result;
      }
    }
    if (!ended) {
      result.error = L"Item is missing the [/item] terminator.";
      return result;
    }
    result.group.items.push_back(std::move(item));
    if (result.group.items.size() > kMaxItems) {
      result.error = L"A prompt group cannot contain more than 256 items.";
      return result;
    }
  }

  if (!validateGroup(result.group, result.error)) return result;
  sortItems(result.group.items);
  result.success = true;
  return result;
}

bool serializeDocument(const Group &group, std::wstring &document,
                       std::wstring &error) {
  if (!validateGroup(group, error)) return false;
  Group ordered = group;
  sortItems(ordered.items);
  std::wstring output = ordered.mode == GroupMode::TaskTemplate
      ? L"NPP-PROMPT-GROUP/2\n" : L"NPP-PROMPT-GROUP/1\n";
  output += L"id=" + ordered.id + L"\n";
  output += L"name=" + ordered.name + L"\n";
  if (ordered.mode == GroupMode::TaskTemplate)
    output += L"mode=task_template\n";
  output += L"\n";
  for (const Item &item : ordered.items) {
    output += L"[item]\n";
    output += L"kind=" + std::wstring(kindName(item.kind)) + L"\n";
    output += L"name=" + item.name + L"\n";
    output += L"order=" + std::to_wstring(item.order) + L"\n";
    output += L"enabled=" + std::wstring(item.enabled ? L"true" : L"false") + L"\n";
    output += L"---\n";
    size_t start = 0;
    while (start < item.content.size()) {
      size_t end = item.content.find(L'\n', start);
      if (end == std::wstring::npos) end = item.content.size();
      std::wstring line = item.content.substr(start, end - start);
      if (!line.empty() && line.back() == L'\r') line.pop_back();
      if (line == L"[/item]") output += L"\\";
      output += line;
      output += L"\n";
      start = end == item.content.size() ? end : end + 1;
    }
    output += L"[/item]\n\n";
  }
  if (output.size() > kMaxDocumentChars) {
    error = L"Serialized prompt group exceeds the 1 MiB limit.";
    return false;
  }
  document = std::move(output);
  error.clear();
  return true;
}

std::wstring composeTaskInstructions(const Item &item,
                                     std::wstring_view originalTask) {
  if (item.kind != Kind::Task || !item.enabled)
    return std::wstring(originalTask);
  std::wstring result = trim(item.content);
  const std::wstring task = trim(originalTask);
  const std::wstring marker = L"{{TASK_INSTRUCTION}}";
  size_t pos = 0;
  bool substituted = false;
  while ((pos = result.find(marker, pos)) != std::wstring::npos) {
    result.replace(pos, marker.size(), task);
    pos += task.size();
    substituted = true;
  }
  if (!substituted && !task.empty()) {
    if (!result.empty()) result += L"\n\n";
    result += L"[Current Task]\n";
    result += task;
  }
  return result;
}

} // namespace PromptCatalog
