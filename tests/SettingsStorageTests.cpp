#include "../src/shared/PromptCatalogStorage.h"
#include "../src/shared/SettingsStorage.h"

#include <Windows.h>
#include <ShlObj.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
constexpr wchar_t kConfigDirectoryEnvironmentVariable[] = L"NPPAI_CONFIG_DIR";

void expect(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

std::filesystem::path defaultConfigFilePath() {
  wchar_t appDataPath[MAX_PATH] = {};
  expect(SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0,
                                    appDataPath)),
         "resolve the existing roaming AppData location");
  return std::filesystem::path(appDataPath) / L"Notepad++" / L"plugins" /
         L"config" / L"NppAIAssistant.ini";
}

struct FileSnapshot {
  bool exists = false;
  std::uintmax_t size = 0;
  std::filesystem::file_time_type modified{};
};

FileSnapshot snapshotFile(const std::filesystem::path &path) {
  FileSnapshot snapshot;
  std::error_code error;
  snapshot.exists = std::filesystem::exists(path, error);
  expect(!error, "inspect the default settings file without reading its contents");
  if (!snapshot.exists) return snapshot;

  snapshot.size = std::filesystem::file_size(path, error);
  expect(!error, "read default settings file metadata");
  snapshot.modified = std::filesystem::last_write_time(path, error);
  expect(!error, "read default settings timestamp");
  return snapshot;
}

bool sameSnapshot(const FileSnapshot &left, const FileSnapshot &right) {
  return left.exists == right.exists &&
         (!left.exists ||
          (left.size == right.size && left.modified == right.modified));
}

void setOverride(const std::wstring &value) {
  expect(SetEnvironmentVariableW(kConfigDirectoryEnvironmentVariable,
                                 value.c_str()) != FALSE,
         "set process-local NPPAI_CONFIG_DIR");
}

void clearOverride() {
  expect(SetEnvironmentVariableW(kConfigDirectoryEnvironmentVariable,
                                 nullptr) != FALSE,
         "clear process-local NPPAI_CONFIG_DIR");
}
} // namespace

int main() {
  const auto defaultFile = defaultConfigFilePath();
  const auto defaultBefore = snapshotFile(defaultFile);

  // Keep the fixture path short enough for the legacy Win32 profile APIs.
  const auto root = std::filesystem::temp_directory_path() /
      (L"NPA-" + std::to_wstring(::GetCurrentProcessId()) + L"-" +
       std::to_wstring(::GetTickCount64()));
  std::error_code error;
  expect(!std::filesystem::exists(root), "test root is unique");
  std::filesystem::create_directories(root, error);
  expect(!error, "create isolated test root");

  // Unset or empty overrides retain the existing roaming AppData behavior.
  clearOverride();
  expect(std::filesystem::path(SettingsStorage::getConfigFilePath()) ==
             defaultFile,
         "unset override preserves the existing AppData path");

  setOverride(L"");
  expect(std::filesystem::path(SettingsStorage::getConfigFilePath()) ==
             defaultFile,
         "empty override is treated as unset");

  // Each process-local override gets its own INI and PromptGroups directory.
  const auto firstDirectory = root / L"instance-one";
  setOverride(firstDirectory.wstring());
  const auto firstFile = std::filesystem::path(SettingsStorage::getConfigFilePath());
  expect(firstFile == firstDirectory / L"NppAIAssistant.ini",
         "override selects the requested INI path");
  expect(std::filesystem::is_directory(firstDirectory),
         "override directory is created");
  expect(PromptCatalogStorage::getPromptGroupsDirectory(firstFile.wstring()) ==
             (firstDirectory / L"PromptGroups").wstring(),
         "PromptGroups stays beside the overridden INI");

  // The first transactional Apply in a fresh isolated directory must not
  // require an INI file to exist before the batch starts.
  expect(!std::filesystem::exists(firstFile),
         "fresh isolated settings file does not exist before first Apply");
  SettingsStorage::beginWriteBatch();
  expect(SettingsStorage::saveString(L"first_transaction",
                                     L"created by first Apply"),
         "first transactional preference write succeeds without a prior INI");
  expect(SettingsStorage::endWriteBatch(),
         "first transaction commits when the isolated INI is first created");
  expect(SettingsStorage::loadString(L"first_transaction") ==
             L"created by first Apply",
         "first transaction value survives read-back");

  const std::wstring firstValue = L"isolated value\nsecond line";
  // A failure before any write must leave an existing configuration intact.
  const auto beforeBlockedApply = snapshotFile(firstFile);
  const HANDLE reader = CreateFileW(
      firstFile.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  expect(reader != INVALID_HANDLE_VALUE, "open isolated test settings for reading");
  SettingsStorage::beginWriteBatch();
  expect(!SettingsStorage::saveString(L"first_transaction", L"must not persist"),
         "a blocked transaction setup must reject the write");
  const bool blockedApplySucceeded = SettingsStorage::endWriteBatch();
  CloseHandle(reader);
  expect(!blockedApplySucceeded, "blocked Apply must not report success");
  expect(sameSnapshot(beforeBlockedApply, snapshotFile(firstFile)) &&
             SettingsStorage::loadString(L"first_transaction") ==
                 L"created by first Apply",
         "blocked Apply must preserve the existing INI and its contents");

  // A failed Apply after a successful write must restore the original INI.
  const std::wstring originalTransactionValue =
      SettingsStorage::loadString(L"first_transaction");
  SettingsStorage::beginWriteBatch();
  expect(SettingsStorage::saveString(L"first_transaction",
                                     L"partially applied value"),
         "first write in existing-file rollback test succeeds");
  setOverride(L"relative\\force-write-failure");
  expect(!SettingsStorage::saveString(L"second_transaction",
                                      L"must not persist"),
         "invalid path causes a later write in the batch to fail");
  expect(!SettingsStorage::endWriteBatch(),
         "failed existing-file batch must not report success");
  setOverride(firstDirectory.wstring());
  expect(SettingsStorage::loadString(L"first_transaction") ==
                 originalTransactionValue &&
             SettingsStorage::loadString(L"second_transaction").empty(),
         "failed batch restores the original INI and removes partial keys");

  // A failed first Apply must remove a partially created INI file.
  const auto rollbackDirectory = root / L"rollback-new";
  setOverride(rollbackDirectory.wstring());
  const auto rollbackFile = rollbackDirectory / L"NppAIAssistant.ini";
  expect(!std::filesystem::exists(rollbackFile),
         "fresh rollback fixture starts without an INI");
  SettingsStorage::beginWriteBatch();
  expect(SettingsStorage::saveString(L"first_transaction",
                                     L"partial new file"),
         "first write creates the new INI before failure");
  setOverride(L"relative\\force-new-file-failure");
  expect(!SettingsStorage::saveString(L"second_transaction",
                                      L"must not persist"),
         "later write fails in the new-file batch");
  expect(!SettingsStorage::endWriteBatch(),
         "new-file failed batch must not report success");
  setOverride(rollbackDirectory.wstring());
  expect(!std::filesystem::exists(rollbackFile),
         "failed first Apply removes the partially created INI");
  setOverride(firstDirectory.wstring());
  // If a separate writer created the target after setup, it is not ours.
  const auto externalDirectory = root / L"external-create";
  setOverride(externalDirectory.wstring());
  const auto externalFile = std::filesystem::path(SettingsStorage::getConfigFilePath());
  SettingsStorage::beginWriteBatch();
  { std::ofstream output(externalFile, std::ios::binary); output << "external file"; }
  expect(!SettingsStorage::saveString(L"first_transaction", L"must not persist"),
         "a concurrent creator must not be overwritten");
  expect(!SettingsStorage::endWriteBatch(),
         "a batch that does not own the new file must fail");
  { std::string value; std::ifstream input(externalFile, std::ios::binary);
    std::getline(input, value);
    expect(value == "external file", "failed Apply preserves independently created INI");
  }
  setOverride(firstDirectory.wstring());
  std::wstring overrideBackupPath;
  expect(SettingsStorage::backupLegacyPromptOverride(
             L"Legacy override test\noriginal content", overrideBackupPath),
         "backup legacy override text to isolated config folder");
  expect(!overrideBackupPath.empty() &&
             std::filesystem::path(overrideBackupPath).parent_path() ==
                 firstDirectory,
         "legacy override backup stays within process-local config");
  std::ifstream backupRead(std::filesystem::path(overrideBackupPath),
                           std::ios::binary);
  const std::string backupContent(
      (std::istreambuf_iterator<char>(backupRead)),
      std::istreambuf_iterator<char>());
  backupRead.close(); // Windows cannot remove the isolated fixture while open.
  expect(backupContent == "Legacy override test\noriginal content",
         "recoverable backup preserves original prompt bytes");
  expect(std::filesystem::exists(std::filesystem::path(overrideBackupPath)),
         "backup remains available after successful creation");

  const std::wstring unicodeOverride = L"\u7E41\u9AD4\u4E2D\u6587\nPrompt";
  std::wstring unicodeBackupPath;
  expect(SettingsStorage::backupLegacyPromptOverride(
             unicodeOverride, unicodeBackupPath),
         "backup accepts Traditional Chinese prompt content");
  std::ifstream unicodeBackupRead(std::filesystem::path(unicodeBackupPath),
                                   std::ios::binary);
  const std::string utf8Backup(
      (std::istreambuf_iterator<char>(unicodeBackupRead)),
      std::istreambuf_iterator<char>());
  unicodeBackupRead.close();
  const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                        utf8Backup.data(),
                                        static_cast<int>(utf8Backup.size()),
                                        nullptr, 0);
  expect(chars > 0, "UTF-8 legacy backup must decode without errors");
  std::wstring decoded(static_cast<size_t>(chars), L'\0');
  expect(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                             utf8Backup.data(),
                             static_cast<int>(utf8Backup.size()),
                             decoded.data(), chars) == chars &&
             decoded == unicodeOverride,
         "Unicode prompt backup must round-trip losslessly");

  expect(SettingsStorage::saveString(L"acceptance_marker", firstValue),
         "write a preference into the isolated directory");
  expect(SettingsStorage::loadString(L"acceptance_marker") == firstValue,
         "read the isolated preference back");

  const std::wstring defaultDocument =
      L"NPP-PROMPT-GROUP/1\nid=default\nname=Default\n\n"
      L"[item]\nkind=language\nname=Language\norder=0\nenabled=true\n---\n"
      L"Reply in {{LANGUAGE}}.\n[/item]\n";
  std::wstring defaultGroupPath;
  std::wstring groupError;
  const auto firstGroups = firstDirectory / L"PromptGroups";
  expect(PromptCatalogStorage::ensureDefaultGroupFile(
             firstGroups.wstring(), defaultDocument, defaultGroupPath,
             groupError),
         "create the default prompt group under the overridden directory");
  expect(std::filesystem::exists(defaultGroupPath),
         "default prompt group exists in the isolated directory");

  const auto secondDirectory = root / L"instance-two";
  setOverride(secondDirectory.wstring());
  const auto secondFile = std::filesystem::path(SettingsStorage::getConfigFilePath());
  expect(secondFile == secondDirectory / L"NppAIAssistant.ini",
         "a second override selects a separate INI path");
  expect(SettingsStorage::loadString(L"acceptance_marker").empty(),
         "a second instance cannot read the first instance's preference");
  expect(!std::filesystem::exists(
             PromptCatalogStorage::getPromptGroupsDirectory(secondFile.wstring())),
         "a second instance cannot see the first instance's PromptGroups");

  // A non-empty invalid override fails closed instead of falling back to AppData.
  setOverride(L"relative\\plugin-config");
  std::wstring invalidBackupPath;
  expect(!SettingsStorage::backupLegacyPromptOverride(
             L"do not write", invalidBackupPath) &&
             invalidBackupPath.empty(),
         "invalid config path must fail closed for legacy backup");
  expect(SettingsStorage::getConfigFilePath().empty(),
         "relative override is rejected");
  expect(!SettingsStorage::saveString(L"must_not_fallback", L"value"),
         "invalid override cannot write to the default settings file");

  setOverride(L"\\\\invalid-server\\share\\plugin-config");
  expect(SettingsStorage::getConfigFilePath().empty(),
         "UNC override is rejected");

  setOverride(defaultFile.root_path().wstring());
  expect(SettingsStorage::getConfigFilePath().empty(),
         "root-only override is rejected");
  expect(!SettingsStorage::saveString(L"must_not_fallback", L"value"),
         "root-only override cannot write to the default settings file");

  const auto blocker = root / L"not-a-directory";
  {
    std::ofstream file(blocker, std::ios::binary);
    file << "test";
    expect(file.good(), "create invalid-path fixture");
  }
  setOverride(blocker.wstring());
  expect(SettingsStorage::getConfigFilePath().empty(),
         "a file used as a directory is rejected");
  expect(!SettingsStorage::saveString(L"must_not_fallback", L"value"),
         "uncreatable override cannot write to the default settings file");

  const auto defaultAfter = snapshotFile(defaultFile);
  expect(sameSnapshot(defaultBefore, defaultAfter),
         "all override and invalid-path tests leave the user's AppData INI unchanged");

  clearOverride();
  expect(std::filesystem::path(SettingsStorage::getConfigFilePath()) ==
             defaultFile,
         "clearing the override restores the original AppData path");

  std::filesystem::remove_all(root, error);
  expect(!error, "remove only the uniquely named temporary test directory");

  std::cout << "PASS: process-local config override, fail-closed validation, "
               "PromptGroups isolation and unchanged AppData settings\n";
  return 0;
}
