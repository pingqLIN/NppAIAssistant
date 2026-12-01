#pragma once

#include "PromptCatalog.h"

#include <string>
#include <vector>

namespace PromptCatalogStorage {

struct GroupFile {
  std::wstring path;
  std::wstring id;
  std::wstring name;
};

struct LoadResult {
  bool success = false;
  std::wstring error;
  PromptCatalog::Group group;
};

std::wstring getPromptGroupsDirectory(const std::wstring &settingsFilePath);
bool ensureDefaultGroupFile(const std::wstring &directory,
                            const std::wstring &defaultDocument,
                            std::wstring &defaultPath,
                            std::wstring &error);
std::vector<GroupFile> listPromptGroups(const std::wstring &directory);
LoadResult loadPromptGroup(const std::wstring &path);
bool savePromptGroup(const std::wstring &path,
                     const PromptCatalog::Group &group,
                     std::wstring &error);
std::vector<PromptCatalog::Item>
scanExternalDocuments(const std::wstring &directory, std::wstring &error);

} // namespace PromptCatalogStorage
