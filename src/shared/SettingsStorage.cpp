// This file is part of Notepad++ project
// Copyright (C)2025 Don HO <don.h@free.fr>

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// at your option any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include "SettingsStorage.h"

#include <ShlObj.h>
#include <climits>
#include <filesystem>
#include <vector>

namespace {

constexpr wchar_t kSettingsSection[] = L"Settings";
constexpr wchar_t kSchemaVersionKey[] = L"schema_version";
constexpr wchar_t kSettingsFileName[] = L"NppAIAssistant.ini";
constexpr wchar_t kMissingSentinel[] = L"__NPPAI_MISSING__";
constexpr DWORD kSettingsBufferSize = 65535;
thread_local bool g_writeBatchActive = false;
thread_local bool g_writeBatchSucceeded = true;
thread_local bool g_writeBatchOriginalExisted = false;
thread_local bool g_writeBatchTouchedFile = false;
thread_local DWORD g_writeBatchLastError = ERROR_SUCCESS;
thread_local std::wstring g_writeBatchFilePath;
thread_local std::wstring g_writeBatchBackupPath;
thread_local HANDLE g_writeBatchMutex = nullptr;
thread_local bool g_writeBatchMutexOwned = false;

bool flushFileToDisk(const std::wstring &path, DWORD *failureError = nullptr) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    if (failureError) *failureError = GetLastError();
    return false;
  }
  const BOOL flushed = FlushFileBuffers(file);
  const DWORD error = flushed ? ERROR_SUCCESS : GetLastError();
  CloseHandle(file);
  if (!flushed && failureError) *failureError = error;
  return flushed != FALSE;
}

void recordWriteResult(bool succeeded) {
  if (g_writeBatchActive && !succeeded) {
    g_writeBatchSucceeded = false;
    const DWORD error = GetLastError();
    g_writeBatchLastError = error == ERROR_SUCCESS ? ERROR_WRITE_FAULT : error;
  }
}

constexpr wchar_t kConfigDirectoryEnvironmentVariable[] =
    L"NPPAI_CONFIG_DIR";

bool readConfigDirectoryOverride(std::wstring &directory) {
  SetLastError(ERROR_SUCCESS);
  const DWORD required = GetEnvironmentVariableW(
      kConfigDirectoryEnvironmentVariable, nullptr, 0);
  if (required == 0) {
    const DWORD error = GetLastError();
    // An absent or empty variable preserves the legacy AppData location.
    // Other retrieval errors are treated as a configured-but-invalid override.
    return error != ERROR_ENVVAR_NOT_FOUND && error != ERROR_SUCCESS;
  }

  std::vector<wchar_t> buffer(required, L'\0');
  SetLastError(ERROR_SUCCESS);
  const DWORD copied = GetEnvironmentVariableW(
      kConfigDirectoryEnvironmentVariable, buffer.data(), required);
  if (copied == 0) {
    const DWORD error = GetLastError();
    if (error == ERROR_SUCCESS || error == ERROR_ENVVAR_NOT_FOUND) {
      return false;
    }
    directory.clear();
    return true;
  }
  if (copied >= required) {
    directory.clear();
    return true;
  }

  directory.assign(buffer.data(), copied);
  return true;
}

std::wstring ensureLocalConfigDirectory(const std::wstring &value) {
  if (value.empty()) return L"";

  std::filesystem::path directory(value);
  if (!directory.is_absolute() || directory.root_name().empty() ||
      directory.root_directory().empty()) {
    return L"";
  }

  const std::wstring nativePath = directory.native();
  if (nativePath.size() >= 2 &&
      (nativePath[0] == L'\\' || nativePath[0] == L'/') &&
      (nativePath[1] == L'\\' || nativePath[1] == L'/')) {
    return L"";
  }

  directory = directory.lexically_normal();
  if (directory == directory.root_path() || directory.filename().empty()) {
    return L"";
  }

  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) return L"";

  if (!std::filesystem::is_directory(directory, error) || error) {
    return L"";
  }

  return directory.wstring();
}

std::wstring getConfigDirectory() {
  std::wstring overrideDirectory;
  if (readConfigDirectoryOverride(overrideDirectory)) {
    // A configured but invalid override fails closed; never fall back to the
    // user's roaming settings directory and defeat test isolation.
    return ensureLocalConfigDirectory(overrideDirectory);
  }

  // Preserve the original path and behavior when NPPAI_CONFIG_DIR is unset.
  wchar_t appDataPath[MAX_PATH] = {};
  if (FAILED(
          SHGetFolderPath(nullptr, CSIDL_APPDATA, nullptr, 0, appDataPath))) {
    return L"";
  }

  std::wstring notepadPath = std::wstring(appDataPath) + L"\\Notepad++";
  std::wstring pluginsPath = notepadPath + L"\\plugins";
  std::wstring configPath = pluginsPath + L"\\config";

  CreateDirectory(notepadPath.c_str(), nullptr);
  CreateDirectory(pluginsPath.c_str(), nullptr);
  CreateDirectory(configPath.c_str(), nullptr);
  return configPath;
}

std::wstring readRawValue(const std::wstring &keyName) {
  const std::wstring filePath = SettingsStorage::getConfigFilePath();
  if (filePath.empty()) {
    return L"";
  }

  std::vector<wchar_t> buffer(kSettingsBufferSize, L'\0');
  const DWORD copied = GetPrivateProfileStringW(
      kSettingsSection, keyName.c_str(), kMissingSentinel, buffer.data(),
      static_cast<DWORD>(buffer.size()), filePath.c_str());
  const std::wstring value(buffer.data(), copied);
  return value == kMissingSentinel ? L"" : value;
}

} // namespace

std::wstring SettingsStorage::getConfigFilePath() {
  const std::wstring configDirectory = getConfigDirectory();
  if (configDirectory.empty()) {
    return L"";
  }

  return configDirectory + L"\\" + kSettingsFileName;
}

bool SettingsStorage::backupLegacyPromptOverride(
    const std::wstring &content, std::wstring &backupPath) {
  backupPath.clear();
  const std::wstring configFile = getConfigFilePath();
  if (configFile.empty() || content.empty() ||
      content.size() > static_cast<size_t>(INT_MAX))
    return false;

  const int utf8Length =
      WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                          content.data(), static_cast<int>(content.size()),
                          nullptr, 0, nullptr, nullptr);
  if (utf8Length <= 0) return false;
  std::string utf8(static_cast<size_t>(utf8Length), '\0');
  if (WideCharToMultiByte(
          CP_UTF8, WC_ERR_INVALID_CHARS,
          content.data(), static_cast<int>(content.size()),
          utf8.data(), utf8Length, nullptr, nullptr) != utf8Length)
    return false;

  const std::filesystem::path parent =
      std::filesystem::path(configFile).parent_path();
  if (parent.empty()) return false;
  FILETIME now{};
  GetSystemTimeAsFileTime(&now);
  ULARGE_INTEGER ticks{};
  ticks.LowPart = now.dwLowDateTime;
  ticks.HighPart = now.dwHighDateTime;
  const std::wstring stem = L"NppAIAssistant-LegacyOverride-" +
      std::to_wstring(ticks.QuadPart) + L"-" +
      std::to_wstring(GetCurrentProcessId()) + L"-";

  for (int attempt = 0; attempt < 8; ++attempt) {
    const std::wstring candidate =
        (parent / (stem + std::to_wstring(attempt) + L".txt")).wstring();
    HANDLE file = CreateFileW(candidate.c_str(), GENERIC_WRITE,
                              0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
      if (GetLastError() == ERROR_FILE_EXISTS) continue;
      return false;
    }
    DWORD written = 0;
    const BOOL completed =
        WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()),
                  &written, nullptr);
    const bool flushed = completed && written == utf8.size() &&
                         FlushFileBuffers(file) != FALSE;
    CloseHandle(file);
    if (!flushed) {
      DeleteFileW(candidate.c_str());
      return false;
    }
    backupPath = candidate;
    return true;
  }
  return false;
}

int SettingsStorage::loadSchemaVersion() {
  const std::wstring rawValue = readRawValue(kSchemaVersionKey);
  if (rawValue.empty()) {
    return 0;
  }

  try {
    return std::stoi(rawValue);
  } catch (...) {
    return 0;
  }
}

bool SettingsStorage::saveSchemaVersion(int version) {
  return saveString(kSchemaVersionKey, std::to_wstring(version));
}

void SettingsStorage::beginWriteBatch() {
  g_writeBatchActive = true;
  g_writeBatchSucceeded = true;
  g_writeBatchOriginalExisted = false;
  g_writeBatchTouchedFile = false;
  g_writeBatchLastError = ERROR_SUCCESS;
  g_writeBatchMutex = CreateMutexW(
      nullptr, FALSE, L"Local\\NppAIAssistant.SettingsStorage.WriteBatch");
  g_writeBatchMutexOwned = false;
  if (!g_writeBatchMutex) {
    g_writeBatchSucceeded = false;
    g_writeBatchLastError = GetLastError();
    return;
  }
  const DWORD mutexWait = WaitForSingleObject(g_writeBatchMutex, INFINITE);
  if (mutexWait != WAIT_OBJECT_0 && mutexWait != WAIT_ABANDONED) {
    g_writeBatchSucceeded = false;
    g_writeBatchLastError = mutexWait == WAIT_FAILED ? GetLastError() : ERROR_GEN_FAILURE;
    CloseHandle(g_writeBatchMutex);
    g_writeBatchMutex = nullptr;
    return;
  }
  g_writeBatchMutexOwned = true;
  g_writeBatchFilePath = getConfigFilePath();
  g_writeBatchBackupPath.clear();

  if (g_writeBatchFilePath.empty()) {
    g_writeBatchSucceeded = false;
    g_writeBatchLastError = ERROR_PATH_NOT_FOUND;
    return;
  }
  const DWORD attributes = GetFileAttributesW(g_writeBatchFilePath.c_str());
  if (attributes != INVALID_FILE_ATTRIBUTES &&
      (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
    g_writeBatchOriginalExisted = true;
    // Ensure any prior file-system writes are durable before taking the
    // rollback snapshot. A fresh INI does not exist until its first key write.
    DWORD flushError = ERROR_SUCCESS;
    if (!flushFileToDisk(g_writeBatchFilePath, &flushError)) {
      g_writeBatchSucceeded = false;
      g_writeBatchLastError = flushError == ERROR_SUCCESS
          ? ERROR_WRITE_FAULT : flushError;
      return;
    }
    const std::filesystem::path parent =
        std::filesystem::path(g_writeBatchFilePath).parent_path();
    wchar_t backupPath[MAX_PATH]{};
    if (parent.empty() ||
        !GetTempFileNameW(parent.c_str(), L"NPA", 0, backupPath) ||
        !CopyFileW(g_writeBatchFilePath.c_str(), backupPath, FALSE)) {
      if (backupPath[0]) DeleteFileW(backupPath);
      g_writeBatchSucceeded = false;
      const DWORD error = GetLastError();
      g_writeBatchLastError = error == ERROR_SUCCESS ? ERROR_WRITE_FAULT : error;
      return;
    }
    g_writeBatchBackupPath = backupPath;
  } else if (attributes == INVALID_FILE_ATTRIBUTES) {
    const DWORD error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
      g_writeBatchSucceeded = false;
      g_writeBatchLastError = error;
    }
  } else {
    g_writeBatchSucceeded = false;
    g_writeBatchLastError = ERROR_DIRECTORY;
  }
}

bool SettingsStorage::endWriteBatch() {
  if (!g_writeBatchActive) return true;
  if (g_writeBatchSucceeded) {
    DWORD flushError = ERROR_SUCCESS;
    if (!flushFileToDisk(g_writeBatchFilePath, &flushError)) {
      g_writeBatchSucceeded = false;
      g_writeBatchLastError = flushError == ERROR_SUCCESS
          ? ERROR_WRITE_FAULT : flushError;
    }
  }

  const bool succeeded = g_writeBatchSucceeded;
  const DWORD failureError = g_writeBatchLastError == ERROR_SUCCESS
      ? ERROR_WRITE_FAULT : g_writeBatchLastError;
  // Failure during setup never grants ownership of the destination file.
  if (!succeeded && g_writeBatchTouchedFile) {
    if (g_writeBatchOriginalExisted && !g_writeBatchBackupPath.empty()) {
      if (MoveFileExW(g_writeBatchBackupPath.c_str(),
                      g_writeBatchFilePath.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        g_writeBatchBackupPath.clear();
      } else {
        // Leave the backup beside the settings file for manual recovery.
        g_writeBatchBackupPath.clear();
      }
    } else if (!g_writeBatchOriginalExisted && !g_writeBatchFilePath.empty()) {
      DeleteFileW(g_writeBatchFilePath.c_str());
    }
    if (!g_writeBatchFilePath.empty()) {
      WritePrivateProfileStringW(nullptr, nullptr, nullptr,
                                  g_writeBatchFilePath.c_str());
    }
  }

  if (!g_writeBatchBackupPath.empty()) {
    DeleteFileW(g_writeBatchBackupPath.c_str());
  }
  g_writeBatchActive = false;
  g_writeBatchSucceeded = true;
  g_writeBatchOriginalExisted = false;
  g_writeBatchTouchedFile = false;
  g_writeBatchFilePath.clear();
  g_writeBatchBackupPath.clear();
  if (g_writeBatchMutexOwned && g_writeBatchMutex) {
    ReleaseMutex(g_writeBatchMutex);
    g_writeBatchMutexOwned = false;
  }
  if (g_writeBatchMutex) {
    CloseHandle(g_writeBatchMutex);
    g_writeBatchMutex = nullptr;
  }
  if (!succeeded) SetLastError(failureError);
  return succeeded;
}

std::wstring SettingsStorage::loadString(const std::wstring &keyName) {
  return unescapeValue(readRawValue(keyName));
}

bool SettingsStorage::saveString(const std::wstring &keyName,
                                 const std::wstring &value) {
  if (g_writeBatchActive && !g_writeBatchSucceeded) return false;
  const std::wstring filePath = getConfigFilePath();
  if (filePath.empty() ||
      (g_writeBatchActive && filePath != g_writeBatchFilePath)) {
    SetLastError(filePath.empty() ? ERROR_PATH_NOT_FOUND : ERROR_INVALID_PARAMETER);
    recordWriteResult(false);
    return false;
  }

  const std::wstring escaped = escapeValue(value);
  if (g_writeBatchActive && !g_writeBatchTouchedFile) {
    if (!g_writeBatchOriginalExisted) {
      // Only roll back a new file if this batch actually created it. Do not
      // replace or remove a file another writer created after batch setup.
      const HANDLE file = CreateFileW(
          filePath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
          CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (file == INVALID_HANDLE_VALUE) {
        recordWriteResult(false);
        return false;
      }
      CloseHandle(file);
    }
    g_writeBatchTouchedFile = true;
  }
  const bool succeeded =
      WritePrivateProfileStringW(kSettingsSection, keyName.c_str(),
                                 escaped.c_str(), filePath.c_str()) != 0;
  if (!succeeded && g_writeBatchActive) {
    const DWORD error = GetLastError();
    g_writeBatchLastError = error == ERROR_SUCCESS ? ERROR_WRITE_FAULT : error;
  }
  recordWriteResult(succeeded);
  return succeeded;
}

std::wstring SettingsStorage::escapeValue(const std::wstring &value) {
  std::wstring escaped;
  escaped.reserve(value.size() * 2);

  for (wchar_t ch : value) {
    switch (ch) {
    case L'\\':
      escaped += L"\\\\";
      break;
    case L'\n':
      escaped += L"\\n";
      break;
    case L'\r':
      escaped += L"\\r";
      break;
    case L'\t':
      escaped += L"\\t";
      break;
    default:
      escaped += ch;
      break;
    }
  }

  return escaped;
}

std::wstring SettingsStorage::unescapeValue(const std::wstring &value) {
  std::wstring unescaped;
  unescaped.reserve(value.size());

  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] != L'\\' || i + 1 >= value.size()) {
      unescaped += value[i];
      continue;
    }

    const wchar_t escapedChar = value[++i];
    switch (escapedChar) {
    case L'\\':
      unescaped += L'\\';
      break;
    case L'n':
      unescaped += L'\n';
      break;
    case L'r':
      unescaped += L'\r';
      break;
    case L't':
      unescaped += L'\t';
      break;
    default:
      unescaped += L'\\';
      unescaped += escapedChar;
      break;
    }
  }

  return unescaped;
}
