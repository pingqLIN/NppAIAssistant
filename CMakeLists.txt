cmake_minimum_required(VERSION 3.21)

project(NppAIAssistant LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Ensure localized source literals are independent of the Windows code page.
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

# Portable Notepad++ installs must not depend on a separately installed VC CRT.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Enable only for isolated P4 acceptance builds. The default/release build
# keeps SecureStorage bound to the Windows per-user AppData locations.
option(NPPAI_ENABLE_TEST_STORAGE_OVERRIDE
    "Enable fail-closed process-local DPAPI storage redirection for isolated acceptance builds"
    OFF)

add_library(NppAIAssistant SHARED
    src/NppAIAssistant.cpp
    src/NppAIAssistantResources.rc
    src/shared/HttpClient.cpp
    src/shared/LLMApiClient.cpp
    src/shared/PromptGovernance.cpp
    src/shared/PromptCatalog.cpp
    src/shared/PromptCatalogStorage.cpp
    src/shared/StructuredOutput.cpp
    src/shared/SettingsStorage.cpp
    src/shared/SecureStorage.cpp
)

enable_testing()
add_executable(NppAIAssistantSettingsTests
    tests/SettingsTests.cpp tools/ui-preview/PreviewAdapters.cpp
    src/NppAIAssistantResources.rc src/shared/LLMApiClient.cpp
    src/shared/PromptGovernance.cpp src/shared/StructuredOutput.cpp
    src/shared/PromptCatalog.cpp src/shared/PromptCatalogStorage.cpp
    src/shared/SettingsStorage.cpp src/shared/SecureStorage.cpp)
target_include_directories(NppAIAssistantSettingsTests PRIVATE
    src src/shared vendor/notepadpp/PluginsManager vendor/notepadpp/DockingWnd
    vendor/scintilla/include)
target_compile_definitions(NppAIAssistantSettingsTests PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    NPPAI_ENABLE_TEST_STORAGE_OVERRIDE NPPAI_SETTINGS_TEST_USE_REAL_STORAGE)
target_link_libraries(NppAIAssistantSettingsTests PRIVATE
    advapi32 comctl32 crypt32 shell32 shlwapi winhttp)
add_test(NAME NppAIAssistantSettingsTests COMMAND NppAIAssistantSettingsTests)
set_tests_properties(NppAIAssistantSettingsTests PROPERTIES TIMEOUT 60)
add_executable(NppAIAssistantCompatibleErrorTests
    tests/CompatibleErrorTests.cpp src/shared/LLMApiClient.cpp src/shared/StructuredOutput.cpp)
target_include_directories(NppAIAssistantCompatibleErrorTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/shared)
target_compile_definitions(NppAIAssistantCompatibleErrorTests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
add_test(NAME NppAIAssistantCompatibleErrorTests COMMAND NppAIAssistantCompatibleErrorTests)
add_executable(NppAIAssistantPanelInteractionTests tests/PanelInteractionTests.cpp)
target_include_directories(NppAIAssistantPanelInteractionTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shared)
add_test(NAME NppAIAssistantPanelInteractionTests COMMAND NppAIAssistantPanelInteractionTests)
add_executable(NppAIAssistantStructuredOutputTests
    tests/StructuredOutputTests.cpp
    src/shared/StructuredOutput.cpp
)
target_include_directories(NppAIAssistantStructuredOutputTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shared
)
add_test(NAME NppAIAssistantStructuredOutputTests
         COMMAND NppAIAssistantStructuredOutputTests)

add_executable(NppAIAssistantPromptGovernanceTests
    tests/PromptGovernanceTests.cpp
    src/shared/PromptGovernance.cpp
)
target_include_directories(NppAIAssistantPromptGovernanceTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shared
)
add_test(NAME NppAIAssistantPromptGovernanceTests
         COMMAND NppAIAssistantPromptGovernanceTests)

target_include_directories(NppAIAssistant PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shared
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/notepadpp/PluginsManager
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/notepadpp/DockingWnd
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/scintilla/include
)

target_compile_definitions(NppAIAssistant PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(NPPAI_ENABLE_TEST_STORAGE_OVERRIDE)
    target_compile_definitions(NppAIAssistant PRIVATE
        NPPAI_ENABLE_TEST_STORAGE_OVERRIDE)
endif()

target_link_libraries(NppAIAssistant PRIVATE
    comctl32
    advapi32
    crypt32
    shell32
    shlwapi
    winhttp
)

set_target_properties(NppAIAssistant PROPERTIES
    OUTPUT_NAME "NppAIAssistant"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/NppAIAssistant"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/NppAIAssistant"
)

add_executable(NppAIAssistantEditorOutputTests tests/EditorOutputTests.cpp)
target_include_directories(NppAIAssistantEditorOutputTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/shared)
add_test(NAME NppAIAssistantEditorOutputTests COMMAND NppAIAssistantEditorOutputTests)

add_executable(NppAIAssistantWorkbenchFormatTests tests/WorkbenchFormatTests.cpp src/shared/StructuredOutput.cpp)
target_include_directories(NppAIAssistantWorkbenchFormatTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/shared)
add_test(NAME NppAIAssistantWorkbenchFormatTests COMMAND NppAIAssistantWorkbenchFormatTests)

add_executable(NppAIAssistantPromptCatalogTests tests/PromptCatalogTests.cpp src/shared/PromptCatalog.cpp)
target_include_directories(NppAIAssistantPromptCatalogTests PRIVATE src/shared)
add_test(NAME NppAIAssistantPromptCatalogTests COMMAND NppAIAssistantPromptCatalogTests)

add_executable(NppAIAssistantPromptCatalogStorageTests tests/PromptCatalogStorageTests.cpp src/shared/PromptCatalog.cpp src/shared/PromptCatalogStorage.cpp)
target_include_directories(NppAIAssistantPromptCatalogStorageTests PRIVATE src/shared)
add_test(NAME NppAIAssistantPromptCatalogStorageTests COMMAND NppAIAssistantPromptCatalogStorageTests)

add_executable(NppAIAssistantSettingsStorageTests
    tests/SettingsStorageTests.cpp
    src/shared/SettingsStorage.cpp
    src/shared/PromptCatalog.cpp
    src/shared/PromptCatalogStorage.cpp
)
target_include_directories(NppAIAssistantSettingsStorageTests PRIVATE src/shared)
target_compile_definitions(NppAIAssistantSettingsStorageTests PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(NppAIAssistantSettingsStorageTests PRIVATE shell32)
add_test(NAME NppAIAssistantSettingsStorageTests
         COMMAND NppAIAssistantSettingsStorageTests)

add_executable(NppAIAssistantSecureStorageTests
    tests/SecureStorageTests.cpp
    src/shared/SecureStorage.cpp
)
target_include_directories(NppAIAssistantSecureStorageTests PRIVATE src/shared)
target_compile_definitions(NppAIAssistantSecureStorageTests PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    NPPAI_ENABLE_TEST_STORAGE_OVERRIDE)
target_link_libraries(NppAIAssistantSecureStorageTests PRIVATE
    advapi32 crypt32 shell32)
add_test(NAME NppAIAssistantSecureStorageTests
         COMMAND NppAIAssistantSecureStorageTests)

add_executable(NppAIAssistantSettingsTransactionTests
    tests/SettingsTransactionTests.cpp)
target_include_directories(NppAIAssistantSettingsTransactionTests PRIVATE src/shared)
add_test(NAME NppAIAssistantSettingsTransactionTests
         COMMAND NppAIAssistantSettingsTransactionTests)
