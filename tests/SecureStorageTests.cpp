#include "SecureStorage.h"

#include <Windows.h>
#include <ShlObj.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr wchar_t kStorageRootEnvironmentVariable[] =
    L"NPPAI_SECURE_STORAGE_ROOT";
constexpr wchar_t kSyntheticKeyName[] = L"p4_synthetic_api_key";
constexpr wchar_t kLegacyProviderKeyName[] = L"openai_apikey";
constexpr wchar_t kSyntheticKeyValue[] =
    L"NPPAI-P4-SYNTHETIC-NOT-A-REAL-API-KEY";

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void setStorageRoot(const std::wstring &value) {
  expect(SetEnvironmentVariableW(kStorageRootEnvironmentVariable,
                                 value.c_str()) != FALSE,
         "set process-local DPAPI storage root");
}

void clearStorageRoot() {
  expect(SetEnvironmentVariableW(kStorageRootEnvironmentVariable, nullptr) !=
             FALSE,
         "clear process-local DPAPI storage root");
}

std::filesystem::path defaultStoragePath(int csidl) {
  wchar_t basePath[MAX_PATH] = {};
  expect(SUCCEEDED(SHGetFolderPathW(nullptr, csidl, nullptr,
                                   SHGFP_TYPE_CURRENT, basePath)),
         "resolve the existing per-user DPAPI storage path");
  return std::filesystem::path(basePath) / L"Notepad++" / L"AIAssistant";
}

struct EntrySnapshot {
  std::wstring relativePath;
  DWORD attributes = 0;
  std::uintmax_t size = 0;
  std::filesystem::file_time_type modified{};

  bool operator==(const EntrySnapshot &other) const {
    return relativePath == other.relativePath &&
           attributes == other.attributes && size == other.size &&
           modified == other.modified;
  }
};

struct TreeSnapshot {
  bool exists = false;
  DWORD attributes = 0;
  std::filesystem::file_time_type modified{};
  std::vector<EntrySnapshot> entries;
};

TreeSnapshot snapshotTree(const std::filesystem::path &root) {
  TreeSnapshot snapshot;
  std::error_code error;
  snapshot.exists = std::filesystem::exists(root, error);
  expect(!error, "inspect existing DPAPI directory metadata");
  if (!snapshot.exists) {
    return snapshot;
  }

  snapshot.attributes = GetFileAttributesW(root.c_str());
  expect(snapshot.attributes != INVALID_FILE_ATTRIBUTES,
         "read existing DPAPI directory attributes");
  snapshot.modified = std::filesystem::last_write_time(root, error);
  expect(!error, "read existing DPAPI directory timestamp");

  std::filesystem::recursive_directory_iterator iterator(root, error);
  expect(!error, "enumerate existing DPAPI directory metadata");
  const std::filesystem::recursive_directory_iterator end;
  while (iterator != end) {
    const auto entryPath = iterator->path();
    EntrySnapshot entry;
    entry.relativePath = entryPath.lexically_relative(root).wstring();
    entry.attributes = GetFileAttributesW(entryPath.c_str());
    expect(entry.attributes != INVALID_FILE_ATTRIBUTES,
           "read existing DPAPI entry attributes");

    const auto status = iterator->symlink_status(error);
    expect(!error, "read existing DPAPI entry type");
    if (std::filesystem::is_regular_file(status)) {
      entry.size = std::filesystem::file_size(entryPath, error);
      expect(!error, "read existing DPAPI entry size");
    }
    entry.modified = std::filesystem::last_write_time(entryPath, error);
    expect(!error, "read existing DPAPI entry timestamp");
    snapshot.entries.push_back(std::move(entry));

    iterator.increment(error);
    expect(!error, "complete existing DPAPI metadata enumeration");
  }

  std::sort(snapshot.entries.begin(), snapshot.entries.end(),
            [](const EntrySnapshot &left, const EntrySnapshot &right) {
              return left.relativePath < right.relativePath;
            });
  return snapshot;
}

bool sameSnapshot(const TreeSnapshot &left, const TreeSnapshot &right) {
  return left.exists == right.exists &&
         (!left.exists ||
          (left.attributes == right.attributes &&
           left.modified == right.modified &&
           left.entries == right.entries));
}

struct ScopedTempDirectory {
  std::filesystem::path path;

  ~ScopedTempDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

std::filesystem::path currentLocalDirectory() {
  const std::wstring value = SecureStorage::getStoragePath();
  expect(!value.empty(), "valid test root resolves an isolated local path");
  return std::filesystem::path(value);
}

int seedLegacyFixture() {
  const auto localDirectory = currentLocalDirectory();
  const auto root = localDirectory.parent_path();
  const auto legacyDirectory = root / L"Roaming";
  const auto localFile =
      localDirectory / (std::wstring(kLegacyProviderKeyName) + L".key");
  const auto legacyFile =
      legacyDirectory / (std::wstring(kLegacyProviderKeyName) + L".key");

  std::error_code error;
  std::filesystem::create_directories(legacyDirectory, error);
  expect(!error, "create isolated legacy DPAPI fixture directory");
  expect(!std::filesystem::exists(localFile) &&
             !std::filesystem::exists(legacyFile),
         "legacy DPAPI fixture starts empty");

  expect(SecureStorage::saveApiKey(kLegacyProviderKeyName,
                                   kSyntheticKeyValue),
         "write a synthetic DPAPI credential to isolated local storage");
  expect(std::filesystem::exists(localFile),
         "synthetic local DPAPI credential exists");
  std::filesystem::copy_file(
      localFile, legacyFile,
      std::filesystem::copy_options::overwrite_existing, error);
  expect(!error, "copy only the synthetic credential to the legacy fixture");
  std::filesystem::remove(localFile, error);
  expect(!error && !std::filesystem::exists(localFile) &&
             std::filesystem::exists(legacyFile),
         "legacy fixture contains only the synthetic roaming credential");

  std::cout << "PASS: synthetic legacy DPAPI fixture seeded\n";
  return 0;
}

int verifyLegacyFixture() {
  const auto localDirectory = currentLocalDirectory();
  const auto root = localDirectory.parent_path();
  const auto legacyDirectory = root / L"Roaming";
  const auto localFile =
      localDirectory / (std::wstring(kLegacyProviderKeyName) + L".key");
  const auto legacyFile =
      legacyDirectory / (std::wstring(kLegacyProviderKeyName) + L".key");

  expect(SecureStorage::hasApiKey(kLegacyProviderKeyName),
         "synthetic legacy provider credential is discoverable");
  expect(SecureStorage::loadApiKey(kLegacyProviderKeyName) ==
             kSyntheticKeyValue,
         "synthetic legacy provider credential decrypts under the same user");
  expect(std::filesystem::exists(localFile) &&
             !std::filesystem::exists(legacyFile),
         "legacy credential is migrated to isolated local storage");

  std::cout << "PASS: synthetic legacy DPAPI credential verified and migrated\n";
  return 0;
}

void expectRejectedOverride(const std::wstring &value,
                            const char *description) {
  setStorageRoot(value);
  expect(SecureStorage::getStoragePath().empty(), description);
  expect(!SecureStorage::saveApiKey(kSyntheticKeyName, kSyntheticKeyValue),
         "invalid test root cannot save a credential");
  expect(!SecureStorage::hasApiKey(kSyntheticKeyName),
         "invalid test root cannot discover a credential in the real profile");
  expect(SecureStorage::loadApiKey(kSyntheticKeyName).empty(),
         "invalid test root cannot read a credential from the real profile");
}

void runTests() {
  const auto defaultLocal =
      defaultStoragePath(CSIDL_LOCAL_APPDATA);
  const auto defaultRoaming =
      defaultStoragePath(CSIDL_APPDATA);
  const TreeSnapshot localBefore = snapshotTree(defaultLocal);
  const TreeSnapshot roamingBefore = snapshotTree(defaultRoaming);

  clearStorageRoot();
  expect(SecureStorage::getStoragePath().empty(),
         "test build fails closed when the secure storage root is unset");
  expect(!SecureStorage::saveApiKey(kSyntheticKeyName, kSyntheticKeyValue),
         "unset test root cannot write to the user's real DPAPI directory");
  expect(SecureStorage::loadApiKey(kSyntheticKeyName).empty(),
         "unset test root cannot read from the user's real DPAPI directory");

  setStorageRoot(L"");
  expect(SecureStorage::getStoragePath().empty(),
         "an empty test root is rejected instead of using the real DPAPI path");
  expect(!SecureStorage::saveApiKey(kSyntheticKeyName, kSyntheticKeyValue),
         "an empty test root cannot write to the real DPAPI path");
  clearStorageRoot();

  const auto root = std::filesystem::temp_directory_path() /
      (L"NppAI-SecureStorageTests-" +
       std::to_wstring(GetCurrentProcessId()) + L"-" +
       std::to_wstring(GetTickCount64()));
  ScopedTempDirectory cleanup{root};
  std::error_code error;
  expect(!std::filesystem::exists(root), "isolated DPAPI test root is unique");
  std::filesystem::create_directories(root, error);
  expect(!error, "create isolated DPAPI test root");
  setStorageRoot(root.wstring());

  const auto localDirectory = currentLocalDirectory();
  const auto legacyDirectory = root / L"Roaming";
  expect(localDirectory == root / L"Local",
         "current DPAPI path resolves inside the isolated root");
  std::filesystem::create_directories(legacyDirectory, error);
  expect(!error, "create isolated legacy DPAPI directory");

  expect(SecureStorage::saveApiKey(kSyntheticKeyName, kSyntheticKeyValue),
         "DPAPI encrypts and saves a synthetic credential");
  const auto localFile =
      localDirectory / (std::wstring(kSyntheticKeyName) + L".key");
  expect(std::filesystem::exists(localFile),
         "encrypted synthetic credential is written to isolated local storage");
  expect(std::filesystem::file_size(localFile) >
             (std::wstring(kSyntheticKeyValue).size() + 1) * sizeof(wchar_t),
         "DPAPI file is not stored as the synthetic plaintext value");
  expect(SecureStorage::hasApiKey(kSyntheticKeyName),
         "isolated synthetic credential is discoverable");
  expect(SecureStorage::loadApiKey(kSyntheticKeyName) == kSyntheticKeyValue,
         "DPAPI decrypts the synthetic credential");
  expect(SecureStorage::saveApiKey(kSyntheticKeyName, L""),
         "empty credential save performs an idempotent deletion");
  expect(!SecureStorage::hasApiKey(kSyntheticKeyName),
         "deleted synthetic credential is no longer present");

  expect(SecureStorage::saveApiKey(kSyntheticKeyName, kSyntheticKeyValue),
         "recreate a synthetic credential for legacy migration");
  const auto legacyFile =
      legacyDirectory / (std::wstring(kSyntheticKeyName) + L".key");
  std::filesystem::copy_file(
      localFile, legacyFile,
      std::filesystem::copy_options::overwrite_existing, error);
  expect(!error, "create synthetic roaming legacy credential");
  std::filesystem::remove(localFile, error);
  expect(!error, "remove only the synthetic local fixture before migration");
  expect(SecureStorage::loadLegacyValue(kSyntheticKeyName) ==
             kSyntheticKeyValue,
         "legacy DPAPI value can be read without exposing real credentials");
  expect(!std::filesystem::exists(localFile) &&
             std::filesystem::exists(legacyFile),
         "legacy read does not mutate the source fixture");
  expect(SecureStorage::loadApiKey(kSyntheticKeyName) == kSyntheticKeyValue,
         "legacy DPAPI credential migrates and decrypts");
  expect(std::filesystem::exists(localFile) &&
             !std::filesystem::exists(legacyFile),
         "successful migration writes local storage and removes legacy copy");
  expect(SecureStorage::deleteApiKey(kSyntheticKeyName),
         "credential deletion removes local and legacy copies");
  expect(SecureStorage::deleteApiKey(kSyntheticKeyName),
         "credential deletion is idempotent");

  const auto secondRoot = root / L"second-instance";
  std::filesystem::create_directories(secondRoot, error);
  expect(!error, "create a second isolated instance root");
  setStorageRoot(secondRoot.wstring());
  expect(currentLocalDirectory() == secondRoot / L"Local",
         "second instance resolves a distinct DPAPI path");
  expect(!SecureStorage::hasApiKey(kSyntheticKeyName),
         "second instance cannot discover the first instance's credential");

  expectRejectedOverride(L"relative\\secure-storage",
                         "relative secure storage override is rejected");
  expectRejectedOverride(L"\\\\invalid-server\\share\\secure-storage",
                         "UNC secure storage override is rejected");
  expectRejectedOverride(defaultLocal.root_path().wstring(),
                         "root-only secure storage override is rejected");
  expectRejectedOverride(defaultLocal.wstring(),
                         "the real local DPAPI directory cannot be selected");
  expectRejectedOverride(defaultLocal.parent_path().wstring(),
                         "a parent of the real local DPAPI directory is rejected");
  expectRejectedOverride(defaultRoaming.wstring(),
                         "the real roaming DPAPI directory cannot be selected");
  expectRejectedOverride(defaultRoaming.parent_path().wstring(),
                         "a parent of the real roaming DPAPI directory is rejected");
  expectRejectedOverride((root / L"missing-root").wstring(),
                         "a missing secure storage root is rejected");

  const auto blocker = root / L"not-a-directory";
  {
    std::ofstream file(blocker, std::ios::binary);
    file << "synthetic fixture";
    expect(file.good(), "create a file used as an invalid root fixture");
  }
  expectRejectedOverride(blocker.wstring(),
                         "a file cannot be used as a secure storage root");

  clearStorageRoot();
  expect(SecureStorage::getStoragePath().empty(),
         "clearing the test root restores fail-closed behavior");
  expect(!SecureStorage::saveApiKey(kSyntheticKeyName, kSyntheticKeyValue),
         "cleared test root cannot fall back to the real DPAPI directory");

  const TreeSnapshot localAfter = snapshotTree(defaultLocal);
  const TreeSnapshot roamingAfter = snapshotTree(defaultRoaming);
  expect(sameSnapshot(localBefore, localAfter),
         "all DPAPI tests leave the user's real LocalAppData tree unchanged");
  expect(sameSnapshot(roamingBefore, roamingAfter),
         "all DPAPI tests leave the user's real Roaming AppData tree unchanged");

  std::cout << "PASS: fail-closed DPAPI isolation, synthetic encryption, "
               "legacy migration, invalid-path rejection and unchanged "
               "user DPAPI metadata\n";
}

} // namespace

int main(int argc, char **argv) {
  try {
    if (argc > 1 && std::string(argv[1]) == "--seed-legacy-fixture") {
      return seedLegacyFixture();
    }
    if (argc > 1 && std::string(argv[1]) == "--verify-legacy-fixture") {
      return verifyLegacyFixture();
    }

    runTests();
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    clearStorageRoot();
    return 1;
  }
}
