#include "PromptCatalogStorage.h"

#include <Windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <string_view>

namespace PromptCatalogStorage {
namespace {

constexpr size_t kMaxExternalDocuments = 64;
constexpr size_t kMaxExternalTotalChars = 1024 * 1024;

std::wstring trim(std::wstring_view value) {
  size_t first = 0;
  while (first < value.size() && iswspace(value[first])) ++first;
  size_t last = value.size();
  while (last > first && iswspace(value[last - 1])) --last;
  return std::wstring(value.substr(first, last - first));
}

std::wstring lower(std::wstring value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](wchar_t ch) { return static_cast<wchar_t>(towlower(ch)); });
  return value;
}

bool readUtf8File(const std::wstring &path, std::wstring &content,
                  std::wstring &error, size_t maxChars) {
  HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    error = L"Unable to open file: " + path;
    return false;
  }
  LARGE_INTEGER size{};
  if (!::GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
      size.QuadPart > static_cast<LONGLONG>(maxChars * 4 + 4)) {
    ::CloseHandle(file);
    error = L"File exceeds the permitted size: " + path;
    return false;
  }
  std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
  DWORD read = 0;
  const BOOL ok = bytes.empty() ||
      ::ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr);
  ::CloseHandle(file);
  if (!ok || read != bytes.size()) {
    error = L"Unable to read complete file: " + path;
    return false;
  }
  if (bytes.size() >= 3 &&
      static_cast<unsigned char>(bytes[0]) == 0xEF &&
      static_cast<unsigned char>(bytes[1]) == 0xBB &&
      static_cast<unsigned char>(bytes[2]) == 0xBF) {
    bytes.erase(0, 3);
  }
  if (bytes.empty()) {
    content.clear();
    error.clear();
    return true;
  }
  const int required = ::MultiByteToWideChar(
      CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(),
      static_cast<int>(bytes.size()), nullptr, 0);
  if (required <= 0 || static_cast<size_t>(required) > maxChars) {
    error = L"File is not valid UTF-8 or exceeds the character limit: " + path;
    return false;
  }
  content.resize(static_cast<size_t>(required));
  if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(),
                            static_cast<int>(bytes.size()), content.data(),
                            required) != required) {
    content.clear();
    error = L"Unable to decode UTF-8 file: " + path;
    return false;
  }
  error.clear();
  return true;
}

bool writeUtf8FileAtomic(const std::wstring &path, const std::wstring &content,
                         std::wstring &error) {
  if (content.size() > PromptCatalog::kMaxDocumentChars) {
    error = L"Prompt group exceeds the 1 MiB character limit.";
    return false;
  }
  const int required = ::WideCharToMultiByte(
      CP_UTF8, WC_ERR_INVALID_CHARS, content.data(),
      static_cast<int>(content.size()), nullptr, 0, nullptr, nullptr);
  if (required < 0 || (required == 0 && !content.empty())) {
    error = L"Unable to encode prompt group as UTF-8.";
    return false;
  }
  std::string bytes(static_cast<size_t>(required), '\0');
  if (required > 0 &&
      ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, content.data(),
                            static_cast<int>(content.size()), bytes.data(),
                            required, nullptr, nullptr) != required) {
    error = L"Unable to encode prompt group as UTF-8.";
    return false;
  }
  const std::wstring temporary = path + L".tmp";
  HANDLE file = ::CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    error = L"Unable to create temporary prompt group file.";
    return false;
  }
  size_t offset = 0;
  bool succeeded = true;
  while (offset < bytes.size()) {
    const DWORD chunk = static_cast<DWORD>(std::min<size_t>(
        bytes.size() - offset, static_cast<size_t>(MAXDWORD)));
    DWORD written = 0;
    if (!::WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) ||
        written != chunk) {
      succeeded = false;
      break;
    }
    offset += written;
  }
  if (succeeded) succeeded = ::FlushFileBuffers(file) != FALSE;
  ::CloseHandle(file);
  if (!succeeded ||
      !::MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    ::DeleteFileW(temporary.c_str());
    error = L"Unable to atomically save prompt group file.";
    return false;
  }
  error.clear();
  return true;
}

bool isSupportedExternalExtension(const std::filesystem::path &path) {
  const std::wstring extension = lower(path.extension().wstring());
  return extension == L".md" || extension == L".markdown" ||
         extension == L".txt" || extension == L".prompt";
}

bool parseFrontMatter(std::wstring &content, std::wstring &title,
                      PromptCatalog::Kind &kind, bool &hasKind) {
  hasKind = false;
  if (content.rfind(L"---", 0) != 0) return true;
  const size_t firstLineEnd = content.find(L'\n');
  if (firstLineEnd == std::wstring::npos) return true;
  const size_t closing = content.find(L"\n---", firstLineEnd + 1);
  if (closing == std::wstring::npos) return true;
  std::wstring metadata = content.substr(firstLineEnd + 1,
                                          closing - firstLineEnd - 1);
  size_t start = 0;
  while (start < metadata.size()) {
    size_t end = metadata.find(L'\n', start);
    if (end == std::wstring::npos) end = metadata.size();
    const std::wstring line = trim(metadata.substr(start, end - start));
    const size_t colon = line.find(L':');
    if (colon != std::wstring::npos) {
      const std::wstring key = lower(trim(line.substr(0, colon)));
      const std::wstring value = trim(line.substr(colon + 1));
      if (key == L"title" || key == L"name") {
        if (!value.empty()) title = value;
      } else if (key == L"npprompt-kind" || key == L"kind") {
        hasKind = PromptCatalog::parseKind(value, kind);
      }
    }
    start = end == metadata.size() ? end : end + 1;
  }
  content.erase(0, closing + 4);
  while (!content.empty() && (content.front() == L'\r' || content.front() == L'\n'))
    content.erase(content.begin());
  return true;
}

} // namespace

std::wstring getPromptGroupsDirectory(const std::wstring &settingsFilePath) {
  const size_t slash = settingsFilePath.find_last_of(L"\\/");
  if (slash == std::wstring::npos) return L"";
  return settingsFilePath.substr(0, slash) + L"\\PromptGroups";
}

bool ensureDefaultGroupFile(const std::wstring &directory,
                            const std::wstring &defaultDocument,
                            std::wstring &defaultPath,
                            std::wstring &error) {
  if (directory.empty()) {
    error = L"Prompt group storage directory is unavailable.";
    return false;
  }
  std::error_code ec;
  std::filesystem::create_directories(directory, ec);
  if (ec) {
    error = L"Unable to create prompt group storage directory.";
    return false;
  }
  defaultPath = (std::filesystem::path(directory) / L"default.npprompt").wstring();
  if (std::filesystem::exists(defaultPath, ec)) {
    error.clear();
    return true;
  }
  const auto parsed = PromptCatalog::parseDocument(defaultDocument);
  if (!parsed.success) {
    error = L"Built-in prompt group document is invalid: " + parsed.error;
    return false;
  }
  return writeUtf8FileAtomic(defaultPath, defaultDocument, error);
}

LoadResult loadPromptGroup(const std::wstring &path) {
  LoadResult result;
  std::wstring document;
  if (!readUtf8File(path, document, result.error,
                    PromptCatalog::kMaxDocumentChars)) return result;
  auto parsed = PromptCatalog::parseDocument(document);
  result.success = parsed.success;
  result.error = std::move(parsed.error);
  result.group = std::move(parsed.group);
  return result;
}

std::vector<GroupFile> listPromptGroups(const std::wstring &directory) {
  std::vector<GroupFile> groups;
  std::error_code ec;
  if (directory.empty() || !std::filesystem::exists(directory, ec)) return groups;
  for (std::filesystem::directory_iterator it(directory, ec), end;
       !ec && it != end; it.increment(ec)) {
    if (!it->is_regular_file(ec) ||
        lower(it->path().extension().wstring()) != L".npprompt") continue;
    const LoadResult loaded = loadPromptGroup(it->path().wstring());
    if (!loaded.success) continue;
    groups.push_back({it->path().wstring(), loaded.group.id, loaded.group.name});
  }
  std::sort(groups.begin(), groups.end(),
            [](const GroupFile &left, const GroupFile &right) {
              if (left.id == L"default") return right.id != L"default";
              if (right.id == L"default") return false;
              return lower(left.name) < lower(right.name);
            });
  return groups;
}

bool savePromptGroup(const std::wstring &path,
                     const PromptCatalog::Group &group,
                     std::wstring &error) {
  std::wstring document;
  if (!PromptCatalog::serializeDocument(group, document, error)) return false;
  const std::filesystem::path target(path);
  std::error_code ec;
  if (!target.parent_path().empty())
    std::filesystem::create_directories(target.parent_path(), ec);
  if (ec) {
    error = L"Unable to create prompt group parent directory.";
    return false;
  }
  return writeUtf8FileAtomic(path, document, error);
}

std::vector<PromptCatalog::Item>
scanExternalDocuments(const std::wstring &directory, std::wstring &error) {
  std::vector<PromptCatalog::Item> items;
  error.clear();
  if (directory.empty()) return items;
  std::error_code ec;
  if (!std::filesystem::exists(directory, ec)) {
    error = L"External document directory does not exist.";
    return items;
  }
  size_t totalChars = 0;
  for (std::filesystem::recursive_directory_iterator it(
           directory, std::filesystem::directory_options::skip_permission_denied, ec),
       end;
       !ec && it != end; it.increment(ec)) {
    if (items.size() >= kMaxExternalDocuments) break;
    if (it.depth() > 6) {
      if (it->is_directory(ec)) it.disable_recursion_pending();
      continue;
    }
    if (!it->is_regular_file(ec) || !isSupportedExternalExtension(it->path()))
      continue;
    const std::wstring path = it->path().wstring();
    std::wstring content, readError;
    if (!readUtf8File(path, content, readError, PromptCatalog::kMaxItemChars))
      continue;
    if (content.empty()) continue;

    PromptCatalog::Item item;
    item.external = true;
    item.order = static_cast<int>(items.size());
    item.name = it->path().stem().wstring();
    const std::wstring fileName = lower(it->path().filename().wstring());
    if (fileName == L"agents.md") item.kind = PromptCatalog::Kind::Rules;
    else if (fileName == L"skill.md") item.kind = PromptCatalog::Kind::Scenario;
    else item.kind = PromptCatalog::Kind::Custom;

    bool hasKind = false;
    parseFrontMatter(content, item.name, item.kind, hasKind);
    if (!hasKind) {
      if (fileName == L"agents.md") item.kind = PromptCatalog::Kind::Rules;
      else if (fileName == L"skill.md") item.kind = PromptCatalog::Kind::Scenario;
    }
    if (fileName == L"skill.md" && item.name == L"SKILL")
      item.name = it->path().parent_path().filename().wstring();
    item.content = std::move(content);
    if (item.name.empty() || item.content.empty()) continue;
    if (totalChars + item.content.size() > kMaxExternalTotalChars) break;
    totalChars += item.content.size();
    items.push_back(std::move(item));
  }
  if (ec) error = L"Some external documents could not be enumerated.";
  PromptCatalog::sortItems(items);
  return items;
}

} // namespace PromptCatalogStorage
