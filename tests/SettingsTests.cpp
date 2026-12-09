// Production URL validation and Win32 resource layout; isolated adapters ensure
// these tests never use the network, saved credentials, or installed Notepad++.
#include <windows.h>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

std::vector<std::wstring> g_settingsTestMessageBoxes;
int WINAPI settingsTestMessageBoxW(HWND, LPCWSTR text, LPCWSTR title, UINT type) {
  std::wstring message = title ? title : L"";
  if (text && *text) {
    if (!message.empty()) message += L": ";
    message += text;
  }
  g_settingsTestMessageBoxes.push_back(message);
  std::wcerr << L"UNEXPECTED_SETTINGS_MESSAGEBOX: " << message << L'\n';
  return (type & MB_YESNO) == MB_YESNO ? IDNO : IDOK;
}

#define MessageBoxW settingsTestMessageBoxW
#include "../src/NppAIAssistant.cpp"
#undef MessageBoxW

namespace {
void shutdownSettingsTestPlugin() {
  SCNotification shutdown{};
  shutdown.nmhdr.code = NPPN_SHUTDOWN;
  beNotified(&shutdown);
}

void expect(bool condition, const char *message) {
  if (!condition) {
    std::cerr << message << '\n';
    shutdownSettingsTestPlugin();
    std::exit(1);
  }
}

struct TestStorageScope {
  std::filesystem::path root;

  TestStorageScope() {
    root = std::filesystem::temp_directory_path() /
        (L"NppAI-SettingsDialogTests-" +
         std::to_wstring(::GetCurrentProcessId()) + L"-" +
         std::to_wstring(::GetTickCount64()));
    expect(!std::filesystem::exists(root),
           "Settings test storage root must be unique");

    std::error_code error;
    std::filesystem::create_directories(root / L"config", error);
    expect(!error, "Create isolated Settings INI directory");
    std::filesystem::create_directories(root / L"secure", error);
    expect(!error, "Create isolated Settings DPAPI directory");

    const std::wstring configPath = (root / L"config").wstring();
    const std::wstring securePath = (root / L"secure").wstring();
    expect(::SetEnvironmentVariableW(L"NPPAI_CONFIG_DIR",
                                     configPath.c_str()) != FALSE,
           "Set isolated Settings INI directory");
    expect(::SetEnvironmentVariableW(L"NPPAI_SECURE_STORAGE_ROOT",
                                     securePath.c_str()) != FALSE,
           "Set isolated Settings DPAPI directory");
  }

  ~TestStorageScope() {
    ::SetEnvironmentVariableW(L"NPPAI_CONFIG_DIR", nullptr);
    ::SetEnvironmentVariableW(L"NPPAI_SECURE_STORAGE_ROOT", nullptr);
    std::error_code error;
    std::filesystem::remove_all(root, error);
  }
};

INT_PTR CALLBACK scrollTestProc(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
  auto *scroll = reinterpret_cast<SettingsScroll *>(
      ::GetWindowLongPtrW(dialog, DWLP_USER));
  if (message == WM_INITDIALOG) {
    scroll = reinterpret_cast<SettingsScroll *>(lp);
    ::SetWindowLongPtrW(dialog, DWLP_USER, lp);
    scroll->initialize(dialog);
    return TRUE;
  }
  return scroll && scroll->handleMessage(dialog, message, wp, lp);
}

std::vector<DWORD> renderSettingsPage(HWND dialog, const RECT &area) {
  RECT client{};
  ::GetClientRect(dialog, &client);
  expect(client.right > 0 && client.bottom > 0, "Settings client area");
  const HDC dc = ::CreateCompatibleDC(nullptr);
  expect(dc != nullptr, "Offscreen settings paint DC");
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = client.right;
  info.bmiHeader.biHeight = -client.bottom;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void *bits = nullptr;
  const HBITMAP surface = ::CreateDIBSection(dc, &info, DIB_RGB_COLORS,
                                             &bits, nullptr, 0);
  expect(surface && bits, "Offscreen settings paint surface");
  const auto previous = ::SelectObject(dc, surface);
  ::PatBlt(dc, 0, 0, client.right, client.bottom, BLACKNESS);
  ::SendMessageW(dialog, WM_PRINT, reinterpret_cast<WPARAM>(dc),
                 PRF_CLIENT | PRF_ERASEBKGND | PRF_CHILDREN);
  ::GdiFlush();
  RECT roi{};
  expect(::IntersectRect(&roi, &client, &area) != 0, "Settings paint sample area");
  const auto *pixels = static_cast<const DWORD *>(bits);
  std::vector<DWORD> sample;
  for (int y = roi.top; y < roi.bottom; ++y)
    for (int x = roi.left; x < roi.right; ++x)
      sample.push_back(pixels[y * client.right + x] & 0xffffff);
  ::SelectObject(dc, previous);
  ::DeleteObject(surface);
  ::DeleteDC(dc);
  return sample;
}

struct AttachmentEditorFixture {
  std::string bytes;
  UINT codePage = CP_UTF8;
  bool failRead = false;
};

LRESULT CALLBACK attachmentEditorProc(HWND window, UINT message, WPARAM wp,
                                      LPARAM lp) {
  if (message == WM_NCCREATE) {
    const auto *create = reinterpret_cast<const CREATESTRUCTW *>(lp);
    ::SetWindowLongPtrW(window, GWLP_USERDATA,
                       reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  const auto *fixture = reinterpret_cast<const AttachmentEditorFixture *>(
      ::GetWindowLongPtrW(window, GWLP_USERDATA));
  if (fixture) {
    if (message == SCI_GETLENGTH) return fixture->bytes.size();
    if (message == SCI_GETCODEPAGE) return fixture->codePage;
    if (message == SCI_GETTEXTRANGEFULL) {
      const auto *range = reinterpret_cast<const Sci_TextRangeFull *>(lp);
      if (fixture->failRead || range->chrg.cpMin != 0 ||
          static_cast<size_t>(range->chrg.cpMax) != fixture->bytes.size()) return 0;
      fixture->bytes.copy(range->lpstrText, fixture->bytes.size());
      return fixture->bytes.size();
    }
  }
  return ::DefWindowProcW(window, message, wp, lp);
}

bool inside(HWND dialog, HWND control) {
  RECT rect{}, client{};
  ::GetWindowRect(control, &rect);
  ::MapWindowPoints(HWND_DESKTOP, dialog, reinterpret_cast<POINT *>(&rect), 2);
  ::GetClientRect(dialog, &client);
  if (::GetDlgCtrlID(control) == IDC_SETTINGS_TAB) {
    RECT header{0, 0, 0, 24};
    ::MapDialogRect(dialog, &header);
    rect.bottom = rect.top + header.bottom;
  }
  // Oversized controls expose their leading edge; the remaining extent is
  // reachable with the scrollbar. Smaller controls must be entirely visible.
  rect.right = std::min(rect.right, rect.left + client.right);
  rect.bottom = std::min(rect.bottom, rect.top + client.bottom);
  return rect.left >= 0 && rect.top >= 0 && rect.right <= client.right &&
         rect.bottom <= client.bottom;
}
}

int main() {
  // Keep CRT abort reporting non-interactive so test failures cannot strand a
  // modal dialog in the build agent's desktop session.
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  TestStorageScope isolatedStorage;
  expect(std::filesystem::path(SettingsStorage::getConfigFilePath()) ==
             isolatedStorage.root / L"config" / L"NppAIAssistant.ini",
         "Settings tests must use only the isolated INI path");
  expect(std::filesystem::path(SecureStorage::getStoragePath()) ==
             isolatedStorage.root / L"secure" / L"Local",
         "Settings tests must use only the isolated DPAPI path");
  const auto originalUiLanguage = g_uiLanguage;
  g_uiLanguage = UiLanguage::Chinese;
  expect(std::wstring_view(tr(TextId::SettingsTitle)) ==
             L"AI \u52A9\u7406\u8A2D\u5B9A" &&
             std::wstring_view(tr(TextId::SettingsLanguageLabel)) ==
                 L"\u8A9E\u8A00\uFF1A" &&
             std::wstring_view(tr(TextId::SettingsDefaultProviderLabel)) ==
                 L"\u9078\u64C7\u9810\u8A2D AI \u4F9B\u61C9\u5546:",
         "Traditional Chinese settings text must arrive as exact UTF-16");
  expect(std::wstring_view(assistantUiFontFace(UiLanguage::English)) ==
             L"Segoe UI",
         "Non-Chinese settings retain the existing display font");
  for (const UINT dpi : {96U, 120U, 144U}) {
    HFONT font = makeAssistantUiFont(nullptr, dpi);
    expect(font != nullptr, "Traditional Chinese settings font creation");
    LOGFONTW spec{};
    expect(::GetObjectW(font, sizeof(spec), &spec) == sizeof(spec) &&
               spec.lfHeight == -::MulDiv(kAssistantUiFontPointSize, dpi, 72),
           "Traditional Chinese font keeps the requested DPI and point size");
    if (std::wstring_view(assistantUiFontFace(g_uiLanguage)) != L"Segoe UI")
      expect(fontHasTraditionalChineseUiGlyphs(font),
             "Selected Traditional Chinese UI font must supply direct glyphs");
    ::DeleteObject(font);
  }
  for (const auto &[index, tag] : std::array{
           std::pair{1, L"en"}, std::pair{2, L"zh-TW"},
           std::pair{3, L"ja"}, std::pair{4, L"es"}}) {
    expect(getUiLanguageOptionText(comboIndexToUiLanguagePreference(index)) == tag,
           "UI language must show a BCP 47 tag without changing preference indices");
  }
  expect(getPromptResponseLanguageOptionText(PromptResponseLanguage::TraditionalChinese) == L"zh-TW" &&
             getPromptResponseLanguageOptionText(PromptResponseLanguage::English) == L"en" &&
             getPromptResponseLanguageOptionText(PromptResponseLanguage::Japanese) == L"ja" &&
             getPromptResponseLanguageOptionText(PromptResponseLanguage::Spanish) == L"es",
         "Response language selector must use the same BCP 47 labels");
  g_uiLanguage = UiLanguage::Japanese;
  for (const UINT dpi : {96U, 120U, 144U}) {
    const HFONT font = makeAssistantUiFont(nullptr, dpi);
    expect(font != nullptr, "Japanese UI font creation");
    if (std::wstring_view(assistantUiFontFace(g_uiLanguage)) != L"Segoe UI")
      expect(fontHasUiGlyphs(font, kJapaneseUiSample),
             "Japanese UI font must support kana and kanji directly");
    ::DeleteObject(font);
  }
  g_uiLanguage = originalUiLanguage;

  expect(kEnabledProviders.size() == 7 &&
             isProviderEnabled(LLMProvider::OpenAICompatible2) &&
             isOpenAICompatibleProvider(LLMProvider::OpenAICompatible2),
         "Second OpenAI-compatible profile must be an enabled provider");
  for (size_t i = 0; i < kEnabledProviders.size(); ++i) {
    const LLMProvider provider = kEnabledProviders[i];
    expect(comboIndexToProvider(static_cast<int>(i)) == provider &&
               providerToComboIndex(provider) == static_cast<int>(i),
           "Provider selector order must round-trip every provider");
  }

  AIAssistantConfig compatibleProfiles;
  compatibleProfiles.compatibleDisplayName = L"Primary compatible";
  compatibleProfiles.compatibleBaseUrl = L"https://primary.example/v1";
  compatibleProfiles.compatibleApiKey = L"primary-key";
  compatibleProfiles.compatibleDefaultModel = L"primary-model";
  compatibleProfiles.compatibleApiMode = CompatibleApiMode::Responses;
  compatibleProfiles.compatible2DisplayName = L"Secondary compatible";
  compatibleProfiles.compatible2BaseUrl = L"https://secondary.example/v1";
  compatibleProfiles.compatible2ApiKey = L"secondary-key";
  compatibleProfiles.compatible2DefaultModel = L"secondary-model";
  compatibleProfiles.compatible2ApiMode = CompatibleApiMode::ChatCompletions;
  const auto primaryProfile = compatibleProfile(
      static_cast<const AIAssistantConfig &>(compatibleProfiles),
      LLMProvider::OpenAICompatible);
  const auto secondaryProfile = compatibleProfile(
      static_cast<const AIAssistantConfig &>(compatibleProfiles),
      LLMProvider::OpenAICompatible2);
  expect(primaryProfile.displayName == L"Primary compatible" &&
             primaryProfile.baseUrl == L"https://primary.example/v1" &&
             primaryProfile.apiKey == L"primary-key" &&
             primaryProfile.defaultModel == L"primary-model" &&
             primaryProfile.apiMode == CompatibleApiMode::Responses,
         "Primary compatible profile fields must remain independent");
  expect(secondaryProfile.displayName == L"Secondary compatible" &&
             secondaryProfile.baseUrl == L"https://secondary.example/v1" &&
             secondaryProfile.apiKey == L"secondary-key" &&
             secondaryProfile.defaultModel == L"secondary-model" &&
             secondaryProfile.apiMode == CompatibleApiMode::ChatCompletions,
         "Second compatible profile fields must remain independent");
  expect(compatibleApiModeFor(compatibleProfiles,
                              LLMProvider::OpenAICompatible) ==
                 CompatibleApiMode::Responses &&
             compatibleApiModeFor(compatibleProfiles,
                                  LLMProvider::OpenAICompatible2) ==
                 CompatibleApiMode::ChatCompletions,
         "Each compatible provider must use its own API mode");
  expect(getProviderNameForConfig(LLMProvider::OpenAICompatible2,
                                  compatibleProfiles) ==
             L"Secondary compatible" &&
             sanitizeCompatibleDisplayName(L"", L"OpenAI Compatible 2") ==
                 L"OpenAI Compatible 2",
         "Second provider display name and fallback must be distinct");

  std::wstring normalized;
  for (const auto *url : {L"http://localhost:1234/v1", L"http://[::1]:1234/v1",
       L"http://127.0.0.1:1234/v1", L"http://localhost/v1",
       L"http://192.168.1.10:8080/v1", L"http://local-server:8000/api/v1",
       L"http://localhost:1234", L"http://localhost:1234/v1/",
       L"HTTP://LOCALHOST:1234/v1", L"https://example.com/v1",
       L"https://example.com/custom/prefix/"}) {
    expect(normalizeCompatibleBaseUrl(url, false, normalized), "Valid base URL rejected");
    expect(normalized.back() != L'/', "Trailing slash must be normalized");
  }
  for (const auto *url : {L"ftp://localhost/v1", L"localhost:1234/v1", L"http:///v1",
       L"http://user:password@localhost/v1", L"http://localhost/v1?key=test",
       L"http://localhost/v1#fragment", L"http://localhost\\other/v1",
       L"http://local host/v1", L"http://localhost:0/v1",
       L"http://localhost:65536/v1", L"http://localhost:abc/v1",
       L"http://localhost/v1/models/", L"http://localhost/v1/chat/completions",
       L"https://example.com/v1/responses/", L"http://localhost/\n/v1"}) {
    expect(!normalizeCompatibleBaseUrl(url, false, normalized), "Unsafe or endpoint URL accepted");
    expect(normalized.empty(), "Rejected URL must clear the normalized output");
  }
  expect(normalizeCompatibleBaseUrl(L"http://127.0.0.1:1234/v1", true, normalized),
         "LM Studio canonical URL rejected");
  for (const auto *url : {L"http://localhost:1234/v1", L"http://192.168.1.10:1234/v1",
       L"http://127.0.0.1:1234/custom", L"https://example.com/v1"})
    expect(!normalizeCompatibleBaseUrl(url, true, normalized), "LM Studio scope broadened");
  for (const auto *url : {L"http://localhost:1234/v1", L"HTTP://LOCALHOST/v1",
       L"http://[::1]:1234/v1", L"http://127.0.0.1/v1"})
    expect(isHttpLoopback(url), "Literal loopback not recognized");
  for (const auto *url : {L"http://localhost.example/v1", L"http://127.0.0.1.example/v1",
       L"http://192.168.1.10/v1", L"https://localhost/v1", L"https://example.com/v1"})
    expect(!isHttpLoopback(url), "External host or HTTPS misclassified as HTTP loopback");

  const auto reason = getGenerationCapability(
      LLMProvider::OpenAI, L"gpt-5.6", CompatibleApiMode::ChatCompletions);
  expect(reason.reasoning && !reason.sampling, "Reasoning family gating");
  const auto sampling = getGenerationCapability(
      LLMProvider::OpenAI, L"gpt-4o-mini", CompatibleApiMode::ChatCompletions);
  expect(sampling.sampling && !sampling.reasoning, "Sampling family gating");
  expect(getGenerationCapability(LLMProvider::LMStudio, L"gemma",
      CompatibleApiMode::ChatCompletions).sampling,
      "LM Studio Chat Completions must support sampling");
  expect(!getGenerationCapability(LLMProvider::LMStudio, L"gemma",
      CompatibleApiMode::Responses).sampling, "Responses sampling must be disabled");
  expect(!getGenerationCapability(LLMProvider::OpenAI, L"unknown-model",
      CompatibleApiMode::ChatCompletions).reasoning,
      "Unknown models must not advertise reasoning");
  AIAssistantConfig generationConfig;
  const auto autoTuning = generationOptionsForConfig(generationConfig,
      LLMProvider::OpenAI, L"gpt-4o-mini", CompatibleApiMode::ChatCompletions);
  expect(autoTuning.temperatureTenths < 0 && autoTuning.topPPercent < 0 &&
         autoTuning.reasoningEffort.empty(), "Auto preserves provider defaults");
  generationConfig.temperatureIndex = 6;
  generationConfig.topPIndex = 8;
  const auto selected = generationOptionsForConfig(generationConfig,
      LLMProvider::OpenAI, L"gpt-4o-mini", CompatibleApiMode::ChatCompletions);
  expect(selected.temperatureTenths == 10 && selected.topPPercent == 80,
         "Settings-to-transport sampling values mismatch");
  generationConfig.reasoningEffortIndex = 3;
  const auto deep = generationOptionsForConfig(generationConfig,
      LLMProvider::OpenAI, L"gpt-5.6", CompatibleApiMode::ChatCompletions);
  expect(deep.reasoningEffort == L"high" && deep.temperatureTenths < 0,
         "Reasoning must not inherit sampling overrides");

  // A legacy shared override is preserved on first load; subsequent edits
  // belong to the selected preset and survive switching and a settings reload.
  SettingsStorage::saveString(kScenarioModulesTemplateName, L"legacy custom scenario");
  AIAssistantConfig presets;
  loadPreferencesFromSettings(presets);
  applyPromptPresetToConfig(presets, PromptPreset::Explain);
  expect(presets.scenarioModulesTemplate == L"legacy custom scenario", "Legacy prompt migration");
  presets.scenarioModulesTemplate = L"EXPLAIN_CUSTOM";
  expect(savePreferencesToSettings(presets), "Save selected preset prompt");
  applyPromptPresetToConfig(presets, PromptPreset::CodeFix);
  expect(presets.scenarioModulesTemplate == L"legacy custom scenario", "Preset edit leaked to code fix");
  presets.scenarioModulesTemplate.clear(); // Restore only CodeFix to its built-in prompt.
  expect(savePreferencesToSettings(presets), "Save restored preset");
  AIAssistantConfig reloaded;
  loadPreferencesFromSettings(reloaded);
  expect(reloaded.scenarioModulesTemplate.empty(), "Empty override must survive restart");
  applyPromptPresetToConfig(reloaded, PromptPreset::Explain);
  expect(reloaded.scenarioModulesTemplate == L"EXPLAIN_CUSTOM", "Other preset lost across reload");
  const auto assembled = buildPromptAssemblyResult(reloaded, PromptAssemblyContext{}, L"my request", false, L"");
  expect(assembled.fullPrompt.find(L"EXPLAIN_CUSTOM") != std::wstring::npos,
         "Selected custom preset is missing from the actual request");
  reloaded.presetScenarioTemplates[static_cast<size_t>(PromptPreset::Explain)] =
      std::wstring(kMaxPromptSectionTemplateChars + 1, L'x');
  expect(promptSectionTemplatesFitSettingsStorage(reloaded), "Stale active snapshot must not block a shorter edit");
  reloaded.presetScenarioTemplates[static_cast<size_t>(PromptPreset::CodeFix)] =
      std::wstring(kMaxPromptSectionTemplateChars + 1, L'x');
  expect(!promptSectionTemplatesFitSettingsStorage(reloaded), "Inactive template storage limit must remain enforced");

  // Preview, send and storage all use the same selected data order.
  for (int value = 0; value <= static_cast<int>(PromptCompositionOrder::SourceTaskMemory); ++value) {
    AIAssistantConfig c;
    c.promptCompositionOrder = static_cast<PromptCompositionOrder>(value);
    c.memoryEnabled = true; c.memoryContent = L"REFERENCE_MARKER";
    const auto request = buildPromptAssemblyResult(c, PromptAssemblyContext{},
        L"TASK_MARKER", false, L"SOURCE_MARKER");
    const auto layers = promptCompositionLayers(c.promptCompositionOrder);
    size_t last = 0;
    for (size_t index = 4; index < layers.size(); ++index) {
      const auto marker = layers[index] == PromptCompositionLayer::MemoryData ? L"REFERENCE_MARKER" :
          layers[index] == PromptCompositionLayer::TaskData ? L"TASK_MARKER" : L"SOURCE_MARKER";
      const auto position = request.fullPrompt.find(marker);
      expect(position != std::wstring::npos && position > last, "Actual request data order");
      last = position;
    }
    expect(request.stablePrefix + request.dynamicSuffix == request.fullPrompt,
           "Reorder keeps exact cache prefix concatenation");
    expect(savePreferencesToSettings(c), "Save reordered blocks");
    AIAssistantConfig roundtrip; loadPreferencesFromSettings(roundtrip);
    expect(roundtrip.promptCompositionOrder == c.promptCompositionOrder, "Reordered blocks survive reload");
  }
  AIAssistantConfig legacyToggle;
  legacyToggle.promptPreviewOverride = L"LEGACY_OVERRIDE_SENTINEL";
  PromptAssemblyContext legacyContext{};
  const auto active = buildPromptAssemblyResult(
      legacyToggle, legacyContext, L"my task");
  expect(active.fullPrompt.find(L"LEGACY_OVERRIDE_SENTINEL") !=
             std::wstring::npos,
         "existing full Prompt Override must remain enabled by default");
  legacyToggle.legacyPromptOverrideEnabled = false;
  const auto inactive = buildPromptAssemblyResult(
      legacyToggle, legacyContext, L"my task");
  expect(inactive.fullPrompt.find(L"LEGACY_OVERRIDE_SENTINEL") ==
             std::wstring::npos &&
             inactive.fullPrompt.find(L"my task") != std::wstring::npos &&
             legacyToggle.promptPreviewOverride == L"LEGACY_OVERRIDE_SENTINEL",
         "explicit override opt-out must leave original data recoverable");

  // Existing catalogs are not allowed to erase a legacy prompt override.
  AIAssistantConfig catalogCompat;
  catalogCompat.promptPreviewOverride = L"C3_LEGACY_SENTINEL";
  selectPromptCatalogGroupPreservingOverride(catalogCompat, L"selected.npprompt");
  expect(catalogCompat.promptGroupPath == L"selected.npprompt" &&
             catalogCompat.promptPreviewOverride == L"C3_LEGACY_SENTINEL",
         "Switching catalogs must preserve the legacy full prompt");
  selectPromptCatalogGroupPreservingOverride(catalogCompat, L"");
  expect(catalogCompat.promptGroupPath == L"selected.npprompt" &&
             catalogCompat.promptPreviewOverride == L"C3_LEGACY_SENTINEL",
         "Reloading an empty selection must preserve legacy data");

  // Versioned Catalog runtime compatibility and request dispatch golden check.
  const auto goldenRoot = std::filesystem::temp_directory_path() /
      (L"NppAIC3Golden-" + std::to_wstring(::GetCurrentProcessId()) +
       L"-" + std::to_wstring(::GetTickCount64()));
  std::error_code goldenError;
  std::filesystem::create_directories(goldenRoot, goldenError);
  expect(!goldenError, "Create isolated golden prompt fixture");

  PromptCatalog::Group legacyGolden;
  legacyGolden.id = L"legacy-golden";
  legacyGolden.name = L"Legacy Golden";
  legacyGolden.items.push_back(
      {PromptCatalog::Kind::System, L"Legacy Instructions",
       L"C3_LEGACY_GOLDEN_SYSTEM_MARKER", 0, true, false});
  const auto legacyPath = goldenRoot / L"legacy.npprompt";
  std::wstring goldenWriteError;
  expect(PromptCatalogStorage::savePromptGroup(
             legacyPath.wstring(), legacyGolden, goldenWriteError),
         "Write isolated legacy Catalog golden fixture");
  AIAssistantConfig legacyGoldenConfig;
  legacyGoldenConfig.promptGroupPath = legacyPath.wstring();
  const auto legacyPrompt = buildPromptAssemblyResult(
      legacyGoldenConfig, PromptAssemblyContext{}, L"legacy task");
  bool legacyIdentityIncluded = false;
  for (const auto &section : legacyPrompt.sections)
    if (section.id == PromptSectionId::Identity)
      legacyIdentityIncluded = section.included;
  expect(legacyPrompt.fullPrompt.find(L"C3_LEGACY_GOLDEN_SYSTEM_MARKER") !=
             std::wstring::npos && !legacyIdentityIncluded,
         "v1 compatibility retains original Catalog system replacement");

  PromptCatalog::Group taskGolden;
  taskGolden.mode = PromptCatalog::GroupMode::TaskTemplate;
  taskGolden.id = L"task-golden";
  taskGolden.name = L"Task Golden";
  taskGolden.items.push_back(
      {PromptCatalog::Kind::Task, L"Review",
       L"C3_TASK_GOLDEN_TEMPLATE: {{TASK_INSTRUCTION}}", 0, true, false});
  const auto taskPath = goldenRoot / L"task.npprompt";
  expect(PromptCatalogStorage::savePromptGroup(
             taskPath.wstring(), taskGolden, goldenWriteError),
         "Write isolated v2 Task Catalog golden fixture");
  AIAssistantConfig taskGoldenConfig;
  taskGoldenConfig.promptGroupPath = taskPath.wstring();
  const auto unselectedTaskPrompt = buildPromptAssemblyResult(
      taskGoldenConfig, PromptAssemblyContext{}, L"original task");
  bool taskIdentityIncluded = false;
  bool taskRuntimeIncluded = false;
  for (const auto &section : unselectedTaskPrompt.sections) {
    if (section.id == PromptSectionId::Identity)
      taskIdentityIncluded = section.included;
    if (section.id == PromptSectionId::RuntimeContext)
      taskRuntimeIncluded = section.included;
  }
  expect(taskIdentityIncluded && taskRuntimeIncluded &&
             unselectedTaskPrompt.fullPrompt.find(
                 L"C3_TASK_GOLDEN_TEMPLATE") == std::wstring::npos,
         "v2 task Catalog must not override System Sections or auto-inject tasks");

  PromptDraftState taskDraft;
  taskDraft.config = taskGoldenConfig;
  taskDraft.userPrompt = L"USER_GOLDEN_REQUEST";
  taskDraft.taskTemplates = taskGolden.items;
  taskDraft.selectedTaskTemplateIndex = 0;
  taskDraft.finalPrompt = composeSelectedPromptComposerTask(taskDraft);
  const auto taskEffective = buildPromptAssemblyResult(
      taskDraft.config, taskDraft.assemblyContext, taskDraft.finalPrompt,
      false, L"UNTRUSTED_GOLDEN_SOURCE");
  taskDraft.assembledPrompt = taskEffective.fullPrompt;
  taskDraft.assembledStablePrefix = taskEffective.stablePrefix;
  const AiRequest outgoingTask = buildAiRequestFromDraft(taskDraft);
  bool sourceStillUntrusted = false;
  for (const auto &section : taskEffective.sections)
    if (section.id == PromptSectionId::SourceContext)
      sourceStillUntrusted = section.trust == PromptSourceTrust::UntrustedData;
  expect(outgoingTask.effectivePrompt == taskEffective.fullPrompt &&
             outgoingTask.userPrompt == taskDraft.finalPrompt &&
             outgoingTask.effectivePrompt.find(
                 L"C3_TASK_GOLDEN_TEMPLATE") != std::wstring::npos &&
             outgoingTask.effectivePrompt.find(
                 L"USER_GOLDEN_REQUEST") != std::wstring::npos &&
             outgoingTask.effectivePrompt.find(
                 L"UNTRUSTED_GOLDEN_SOURCE") != std::wstring::npos &&
             sourceStillUntrusted,
         "Composer task, dispatch prompt and untrusted source boundary align");
  std::filesystem::remove_all(goldenRoot, goldenError);
  expect(!goldenError, "Remove only isolated golden prompt test fixture");

  INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_TAB_CLASSES};
  expect(::InitCommonControlsEx(&controls) != FALSE, "Common controls unavailable");
  SettingsScroll scroll;
  const HWND dialog = ::CreateDialogParamW(::GetModuleHandleW(nullptr),
      MAKEINTRESOURCEW(IDD_AIASSISTANT_SETTINGS), nullptr, scrollTestProc,
      reinterpret_cast<LPARAM>(&scroll));
  expect(dialog != nullptr, "Settings resource failed to create");
  for (int id : {IDC_COMPATIBLE2_GROUP,
                 IDC_COMPATIBLE2_DISPLAY_NAME_LABEL,
                 IDC_COMPATIBLE2_DISPLAY_NAME_EDIT,
                 IDC_COMPATIBLE2_BASE_URL_LABEL,
                 IDC_COMPATIBLE2_BASE_URL_EDIT,
                 IDC_COMPATIBLE2_API_KEY_LABEL,
                 IDC_COMPATIBLE2_API_KEY_EDIT,
                 IDC_COMPATIBLE2_MODE_LABEL,
                 IDC_COMPATIBLE2_MODE_COMBO,
                 IDC_COMPATIBLE2_DEFAULT_MODEL_LABEL,
                 IDC_COMPATIBLE2_DEFAULT_MODEL_COMBO,
                 IDC_COMPATIBLE2_DISCOVER_BUTTON,
                 IDC_COMPATIBLE2_DISCOVERY_STATUS}) {
    expect(::GetDlgItem(dialog, id) != nullptr,
           "Second OpenAI-compatible settings controls must exist");
  }
  for (int id : kSettingsContextTemplateControls) {
    expect(::GetDlgItem(dialog, id) != nullptr,
           "Right-click Edit controls must be embedded in Settings");
  }
  expect(::GetDlgItem(dialog, IDC_ACTIVE_SERVICE_COMBO) == nullptr &&
             ::GetDlgItem(dialog, IDC_CONTEXT_TEMPLATES_BUTTON) == nullptr,
         "Legacy service selector and modal-template button must be removed");
  for (const auto size : {SIZE{640, 360}, SIZE{800, 600}, SIZE{1024, 768}}) {
    ::SetWindowPos(dialog, nullptr, 0, 0, size.cx, size.cy,
                    SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    for (auto page : {SettingsPage::Providers, SettingsPage::Prompt,
                      SettingsPage::Options, SettingsPage::Providers}) {
      showSettingsPage(dialog, page);
      scroll.scrollTo(dialog, 0, 0);
      for (HWND child = ::GetWindow(dialog, GW_CHILD); child;
           child = ::GetWindow(child, GW_HWNDNEXT)) {
        const auto style = ::GetWindowLongPtrW(child, GWL_STYLE);
        if ((style & (WS_VISIBLE | WS_TABSTOP)) != (WS_VISIBLE | WS_TABSTOP)) continue;
        // Exercise the same native focus message delivered by Tab navigation.
        ::SendMessageW(child, WM_SETFOCUS, 0, 0);
        if (!inside(dialog, child)) {
          RECT rect{}, client{};
          ::GetWindowRect(child, &rect);
          ::MapWindowPoints(HWND_DESKTOP, dialog, reinterpret_cast<POINT *>(&rect), 2);
          ::GetClientRect(dialog, &client);
          std::cerr << "Control " << ::GetDlgCtrlID(child) << " at " << rect.left
                    << ',' << rect.top << ',' << rect.right << ',' << rect.bottom
                    << " in " << client.right << 'x' << client.bottom << '\n';
        }
        expect(inside(dialog, child), "Focused settings control is clipped");
      }
      scroll.scrollTo(dialog, 0, 0);
      ::SendMessageW(dialog, WM_VSCROLL, SB_BOTTOM, 0);
      ::SendMessageW(dialog, WM_HSCROLL, SB_RIGHT, 0);
      expect(inside(dialog, ::GetDlgItem(dialog, IDCANCEL)), "Bottom action is unreachable");
      ::SendMessageW(dialog, WM_VSCROLL, SB_TOP, 0);
      expect(::GetScrollPos(dialog, SB_VERT) == 0, "Scroll to top failed");
      ::SendMessageW(dialog, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA / 2), 0);
      expect(::GetScrollPos(dialog, SB_VERT) == 0, "Partial wheel delta must accumulate");
      ::SendMessageW(dialog, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA / 2), 0);
      UINT lines = 0;
      ::SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
      expect(lines == 0 || ::GetScrollPos(dialog, SB_VERT) > 0, "Wheel did not scroll settings");
    }
  }
  ::SetWindowPos(dialog, nullptr, 0, 0, 1024, 768,
                  SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  showSettingsPage(dialog, SettingsPage::Context);
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(dialog, IDC_CONTEXT_TEMPLATES_GROUP), GWL_STYLE)
              & WS_VISIBLE) != 0,
         "Right-click Edit tab must reveal its embedded template workspace");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(dialog, IDC_DEFAULT_PROVIDER_GROUP), GWL_STYLE)
              & WS_VISIBLE) == 0 &&
             ( ::GetWindowLongPtrW(
                   ::GetDlgItem(dialog, IDC_SETTINGS_PROMPT_VIEW_COMBO), GWL_STYLE)
                   & WS_VISIBLE) == 0,
         "Right-click Edit tab must not overlap provider or prompt settings");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(dialog, IDC_CONTEXT_TEMPLATE_PROMPT_EDIT),
              GWL_STYLE) & (WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN)) ==
             (WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN),
         "Right-click Edit must show a shared multiline editor");
  RECT templateEditRect{};
  ::GetWindowRect(::GetDlgItem(dialog, IDC_CONTEXT_TEMPLATE_PROMPT_EDIT),
                  &templateEditRect);
  RECT minimumEditor{0, 0, 340, 300};
  ::MapDialogRect(dialog, &minimumEditor);
  expect(templateEditRect.right - templateEditRect.left >= minimumEditor.right &&
             templateEditRect.bottom - templateEditRect.top >= minimumEditor.bottom,
         "The shared editor must use most of the template workspace");
  showSettingsPage(dialog, SettingsPage::Providers);
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(dialog, IDC_CONTEXT_TEMPLATES_GROUP), GWL_STYLE)
              & WS_VISIBLE) == 0,
         "Leaving Right-click Edit must hide its controls");
  ::SetWindowPos(dialog, nullptr, 0, 0, 1400, 1400,
                  SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  SCROLLINFO horizontal{sizeof(horizontal), SIF_RANGE | SIF_PAGE | SIF_POS};
  SCROLLINFO vertical{sizeof(vertical), SIF_RANGE | SIF_PAGE | SIF_POS};
  expect(::GetScrollInfo(dialog, SB_HORZ, &horizontal) != FALSE &&
             ::GetScrollInfo(dialog, SB_VERT, &vertical) != FALSE,
         "Resized settings scroll ranges must remain queryable");
  const auto maxScrollPosition = [](const SCROLLINFO &info) {
    return std::max(info.nMin,
                    info.nMax - static_cast<int>(info.nPage) + 1);
  };
  const int maxHorizontal = maxScrollPosition(horizontal);
  const int maxVertical = maxScrollPosition(vertical);
  if (horizontal.nPos < horizontal.nMin ||
      horizontal.nPos > maxHorizontal ||
      vertical.nPos < vertical.nMin ||
      vertical.nPos > maxVertical) {
    RECT window{}, client{};
    ::GetWindowRect(dialog, &window);
    ::GetClientRect(dialog, &client);
    std::cerr << "Resized settings window "
              << window.right - window.left << 'x' << window.bottom - window.top
              << ", client " << client.right << 'x' << client.bottom
              << ", horizontal position " << horizontal.nPos << '/' << maxHorizontal
              << ", vertical position " << vertical.nPos << '/' << maxVertical << '\n';
  }
  expect(horizontal.nPos >= horizontal.nMin &&
             horizontal.nPos <= maxHorizontal &&
             vertical.nPos >= vertical.nMin &&
             vertical.nPos <= maxVertical,
         "Growing the viewport must clamp stale scroll offsets to the available range");
  ::DestroyWindow(dialog);

  const HWND templateComposer = ::CreateDialogParamW(
      ::GetModuleHandleW(nullptr),
      MAKEINTRESOURCEW(IDD_AIASSISTANT_PROMPT_COMPOSER),
      nullptr, nullptr, 0);
  expect(templateComposer != nullptr,
         "Composer task template dialog resource must load");
  expect(::GetDlgItem(templateComposer,
                      IDC_COMPOSER_TASK_TEMPLATE_LABEL) != nullptr &&
             ::GetDlgItem(templateComposer,
                          IDC_COMPOSER_TASK_TEMPLATE_COMBO) != nullptr,
         "Composer task template controls must exist");
  ::DestroyWindow(templateComposer);

  // Exercise the real Composer status with the same text used for dispatch.
  AttachmentEditorFixture attachmentFixture;
  const HINSTANCE module = ::GetModuleHandleW(nullptr);
  WNDCLASSW editorClass{};
  editorClass.hInstance = module;
  editorClass.lpfnWndProc = attachmentEditorProc;
  editorClass.lpszClassName = L"NppAiTestAttachmentEditor";
  expect(::RegisterClassW(&editorClass) != 0, "Register attachment editor fixture");
  const HWND attachmentEditor = ::CreateWindowExW(
      0, editorClass.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1,
      nullptr, nullptr, module, &attachmentFixture);
  expect(attachmentEditor != nullptr, "Create attachment editor fixture");
  std::wstring capturedDocument;
  expect(captureDocumentAttachment(attachmentEditor, capturedDocument) ==
             DocumentAttachmentStatus::Empty,
         "Empty document must not create an attachment");
  attachmentFixture.bytes.assign(kMaxAttachedDocumentBytes + 1, 'x');
  expect(captureDocumentAttachment(attachmentEditor, capturedDocument) ==
             DocumentAttachmentStatus::TooLarge,
         "Oversize document must be rejected before reading the buffer");
  attachmentFixture.bytes = "\xc3\x28";
  expect(captureDocumentAttachment(attachmentEditor, capturedDocument) ==
             DocumentAttachmentStatus::Unreadable,
         "Invalid UTF-8 must not be silently altered");
  attachmentFixture.bytes = std::string("abc\0def", 7);
  expect(captureDocumentAttachment(attachmentEditor, capturedDocument) ==
             DocumentAttachmentStatus::Unreadable,
         "Embedded NUL must not create an attachment");
  attachmentFixture.bytes = "source_marker = \xe6\xb8\xac\xe8\xa9\xa6;\r\n";
  expect(captureDocumentAttachment(attachmentEditor, capturedDocument) ==
                 DocumentAttachmentStatus::Ready &&
             capturedDocument == L"source_marker = \u6e2c\u8a66;\r\n",
         "Read the entire current buffer, including Unicode and line endings");
  ::DestroyWindow(attachmentEditor);

  PromptDraftState estimateDraft;
  estimateDraft.attachesActiveDocument = true;
  estimateDraft.userPrompt = L"Explain this code:";
  estimateDraft.finalPrompt = estimateDraft.userPrompt;
  estimateDraft.sourceContext = normalizePromptLineEndings(capturedDocument);
  const HWND estimateComposer = ::CreateDialogParamW(
      ::GetModuleHandleW(nullptr),
      MAKEINTRESOURCEW(IDD_AIASSISTANT_PROMPT_COMPOSER),
      nullptr, PromptComposerDlgProc, reinterpret_cast<LPARAM>(&estimateDraft));
  expect(estimateComposer != nullptr, "Composer estimate dialog initialization");
  const HWND status = ::GetDlgItem(estimateComposer, IDC_COMPOSER_STATUS_STATIC);
  const auto expectOutgoingTokenEstimate = [&](TextId label) {
    const auto request = buildAiRequestFromDraft(estimateDraft);
    const size_t tokens = estimateTokensForText(request.effectivePrompt);
    expect(getControlText(status) ==
               std::wstring(tr(label)) + std::to_wstring(tokens) + L"." &&
               tokens > estimateTokensForText(request.userPrompt),
           "Composer must estimate the entire outgoing prompt, not just task text");
    return tokens;
  };
  const auto originalTokens = expectOutgoingTokenEstimate(TextId::ComposerAutoStatus);
  expect(buildAiRequestFromDraft(estimateDraft).effectivePrompt.find(L"[Prompt Policy]") !=
             std::wstring::npos,
         "The outgoing structured prompt included in the estimate contains system policy");
  expect(estimateDraft.assembledPrompt.find(L"source_marker") != std::wstring::npos,
         "Selected source must be included in the outgoing estimate fixture");
  expect(estimateDraft.assembledPrompt.find(L"source_marker") != std::wstring::npos &&
             !getControlText(::GetDlgItem(estimateComposer,
                               IDC_COMPOSER_ATTACHED_DOCUMENT_STATIC)).empty(),
         "Preview must disclose the active document included in the outgoing input");
  const auto withDocument = buildPromptAssemblyResult(
      estimateDraft.config, estimateDraft.assemblyContext, estimateDraft.finalPrompt,
      false, estimateDraft.sourceContext);
  const auto withoutDocument = buildPromptAssemblyResult(
      estimateDraft.config, estimateDraft.assemblyContext, estimateDraft.finalPrompt);
  const bool attachedAsData = std::any_of(
      withDocument.sections.begin(), withDocument.sections.end(),
      [](const PromptSection &section) {
        return section.id == PromptSectionId::SourceContext &&
               section.trust == PromptSourceTrust::UntrustedData &&
               section.content.find(L"source_marker") != std::wstring::npos;
      });
  expect(attachedAsData &&
             withoutDocument.fullPrompt.find(L"source_marker") == std::wstring::npos &&
             originalTokens > estimateTokensForText(withoutDocument.fullPrompt),
         "Attachment must remain source data, count toward tokens, and be absent when off");
  const HWND taskEditor = ::GetDlgItem(estimateComposer, IDC_COMPOSER_FINAL_PROMPT_EDIT);
  const std::wstring editedTask = L"Explain this code: " + std::wstring(280, L'x');
  ::SetWindowTextW(taskEditor, editedTask.c_str());
  ::SendMessageW(estimateComposer, WM_COMMAND,
                 MAKEWPARAM(IDC_COMPOSER_FINAL_PROMPT_EDIT, EN_CHANGE),
                 reinterpret_cast<LPARAM>(taskEditor));
  expect(estimateDraft.finalPrompt == editedTask &&
             expectOutgoingTokenEstimate(TextId::ComposerModifiedStatus) > originalTokens,
         "Editing a task must update the estimate for the outgoing prompt");
  estimateDraft.config.legacyPromptOverrideEnabled = true;
  estimateDraft.config.promptPreviewOverride =
      L"Only this legacy policy applies.\n{{TASK_INSTRUCTION}}\n{{SOURCE_CONTEXT}}";
  recomputePromptComposer(estimateComposer, estimateDraft, false);
  expect(estimateDraft.assembledPrompt.find(L"Only this legacy policy applies.") == 0 &&
             expectOutgoingTokenEstimate(TextId::ComposerModifiedStatus) < originalTokens,
         "Legacy override must estimate the actual substituted prompt, not the default sections");
  // The full-prompt view must be the exact assembled request, not a second
  // independently composed approximation. Source categories remain separate.
  std::vector<PromptSection> previewSections = {
      {PromptSectionId::Rules, PromptSectionType::Rules, L"Rules", L"Built-in policy", true, false, PromptSourceTrust::RuntimePolicy},
      {PromptSectionId::PromptGroupItems, PromptSectionType::System, L"Prompt Group", L"Custom prompt", true, false, PromptSourceTrust::UserInstruction},
      {PromptSectionId::TaskInstruction, PromptSectionType::UserRequest, L"Task Instruction", L"User input 測試", true, false, PromptSourceTrust::UserInstruction},
      {PromptSectionId::SourceContext, PromptSectionType::UserRequest, L"Source Context", L"Selected source", true, false, PromptSourceTrust::UntrustedData},
      {PromptSectionId::Memory, PromptSectionType::Memory, L"Manual Reference", L"Reference notes", true, false, PromptSourceTrust::UntrustedData},
      {PromptSectionId::RuntimeContext, PromptSectionType::System, L"Runtime Context", L"Runtime details", true, false, PromptSourceTrust::RuntimePolicy},
  };
  std::vector<PromptPreviewSpan> previewSpans;
  const std::wstring categorizedPrompt =
      renderPromptSections(previewSections, &previewSpans);
  expect(previewSpans.size() == previewSections.size() &&
             previewSpans[0].category == PromptPreviewCategory::BuiltInPolicy &&
             previewSpans[1].category == PromptPreviewCategory::CustomPrompt &&
             previewSpans[2].category == PromptPreviewCategory::UserInput &&
             previewSpans[3].category == PromptPreviewCategory::SourceText &&
             previewSpans[4].category == PromptPreviewCategory::ReferenceNotes &&
             previewSpans[5].category == PromptPreviewCategory::RuntimeContext,
         "Prompt preview spans must classify built-in, custom, input, source, reference and runtime blocks");
  expect(previewSpans.front().start == 0 &&
             previewSpans.back().start + previewSpans.back().length ==
                 categorizedPrompt.size() &&
             categorizedPrompt == renderPromptSections(previewSections),
         "Preview spans must map the exact canonical rendered prompt without changing its text");
  expect(isPromptPreviewCjkChar(L'測') && isPromptPreviewCjkChar(L'語') &&
             !isPromptPreviewCjkChar(L'A'),
         "CJK text detection must distinguish Chinese ideographs from Latin text");

  auto legacyPreviewConfig = estimateDraft.config;
  legacyPreviewConfig.legacyPromptOverrideEnabled = true;
  legacyPreviewConfig.promptPreviewOverride =
      L"Custom legacy prompt\\n{{TASK_INSTRUCTION}}";
  const auto legacyPreview = buildPromptAssemblyResult(
      legacyPreviewConfig, estimateDraft.assemblyContext,
      estimateDraft.finalPrompt, false, estimateDraft.sourceContext);
  expect(legacyPreview.previewSpans.size() == 1 &&
             legacyPreview.previewSpans.front().category ==
                 PromptPreviewCategory::LegacyOverride &&
             legacyPreview.previewSpans.front().start == 0 &&
             legacyPreview.previewSpans.front().length ==
                 legacyPreview.fullPrompt.size(),
         "Legacy full-prompt overrides must be highlighted as one custom block");

  const HWND showFullPrompt = ::GetDlgItem(
      estimateComposer, IDC_COMPOSER_SHOW_FULL_PROMPT_CHECK);
  const HWND fullPromptPreview = ::GetDlgItem(
      estimateComposer, IDC_COMPOSER_FULL_PROMPT_PREVIEW);
  const HWND previewLegend = ::GetDlgItem(
      estimateComposer, IDC_COMPOSER_PREVIEW_LEGEND);
  expect(showFullPrompt && fullPromptPreview && previewLegend,
         "Composer must provide the full-prompt toggle, highlighted preview and legend");
  ::SendMessageW(showFullPrompt, BM_SETCHECK, BST_CHECKED, 0);
  ::SendMessageW(estimateComposer, WM_COMMAND,
                 MAKEWPARAM(IDC_COMPOSER_SHOW_FULL_PROMPT_CHECK, BN_CLICKED),
                 reinterpret_cast<LPARAM>(showFullPrompt));
  expect(estimateDraft.showFullPrompt &&
             (::GetWindowLongPtrW(fullPromptPreview, GWL_STYLE) & WS_VISIBLE) != 0 &&
             (::GetWindowLongPtrW(taskEditor, GWL_STYLE) & WS_VISIBLE) == 0 &&
             normalizePromptLineEndings(getControlText(fullPromptPreview)) ==
                 estimateDraft.assembledPrompt,
         "Full-prompt mode must display the exact outgoing prompt and hide only the editor");
  const std::wstring preservedTask = estimateDraft.finalPrompt;
  ::SendMessageW(showFullPrompt, BM_SETCHECK, BST_UNCHECKED, 0);
  ::SendMessageW(estimateComposer, WM_COMMAND,
                 MAKEWPARAM(IDC_COMPOSER_SHOW_FULL_PROMPT_CHECK, BN_CLICKED),
                 reinterpret_cast<LPARAM>(showFullPrompt));
  expect(!estimateDraft.showFullPrompt &&
             (::GetWindowLongPtrW(taskEditor, GWL_STYLE) & WS_VISIBLE) != 0 &&
             (::GetWindowLongPtrW(fullPromptPreview, GWL_STYLE) & WS_VISIBLE) == 0 &&
             getControlText(taskEditor) == preservedTask,
         "Returning to edit mode must preserve the original editable task text");

  ::DestroyWindow(estimateComposer);

  clearConnectionLog();
  const ConnectionLogSpan log{ConnectionLogOperation::Request,
                              LLMProvider::OpenAICompatible2};
  log.transport(HttpTransportPhase::AwaitingResponse, 0, 0);
  log.transport(HttpTransportPhase::Failed, 200, 12002);
  unsigned long long logRevision = 0;
  const auto connectionText = readConnectionLog(logRevision);
  expect(connectionText.find(L"Request / Compatible 2") != std::wstring::npos &&
             connectionText.find(L"Awaiting response") != std::wstring::npos &&
             connectionText.find(L"HTTP 200  WinHTTP 12002") != std::wstring::npos,
         "Connection log must preserve numeric HTTP and WinHTTP outcomes together");
  const HWND connectionDialog = ::CreateDialogParamW(
      ::GetModuleHandleW(nullptr),
      MAKEINTRESOURCEW(IDD_AIASSISTANT_CONNECTION_LOG),
      nullptr, ConnectionLogDlgProc, 0);
  expect(connectionDialog != nullptr, "Connection monitor dialog must initialize");
  const HWND logEdit = ::GetDlgItem(connectionDialog, IDC_CONNECTION_LOG_EDIT);
  expect(getControlText(logEdit) == connectionText &&
             (::GetWindowLongPtrW(logEdit, GWL_STYLE) & ES_READONLY) != 0,
         "Connection monitor must display existing events in a read-only edit");
  log.transport(HttpTransportPhase::Receiving, 200, 0);
  ::SendMessageW(connectionDialog, WM_TIMER, kConnectionLogTimer, 0);
  expect(getControlText(logEdit).find(L"Receiving  HTTP 200") != std::wstring::npos,
         "Connection monitor must update when a new event arrives");
  for (size_t i = 0; i < kConnectionLogLimit + 5; ++i) log.record(L"Bound test");
  const auto boundedLog = readConnectionLog(logRevision);
  expect(static_cast<size_t>(std::count(boundedLog.begin(), boundedLog.end(), L'\n')) ==
             kConnectionLogLimit &&
             boundedLog.find(L"Awaiting response") == std::wstring::npos,
         "Connection log must evict the oldest events at its session limit");
  ::SendMessageW(connectionDialog, WM_COMMAND,
                 MAKEWPARAM(IDC_CONNECTION_LOG_CLEAR, BN_CLICKED), 0);
  expect(readConnectionLog(logRevision).empty() && getControlText(logEdit).empty(),
         "Clear must remove buffered and displayed events");
  ::SendMessageW(connectionDialog, WM_CLOSE, 0, 0);
  expect(!::IsWindow(connectionDialog), "Connection monitor must close independently");

  // Exercise the real inline Prompt Section controls with a local Draft.
  // No installed plugin, saved API key or model connection is involved.
  const HWND sectionDialog = ::CreateDialogParamW(
      ::GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_AIASSISTANT_SETTINGS),
      nullptr, nullptr, 0);
  expect(sectionDialog != nullptr, "Inline section resource creation");
  for (int id : {IDC_SETTINGS_PROMPT_VIEW_COMBO, IDC_PROMPT_SECTION_GROUP,
                 IDC_PROMPT_SECTION_SELECTOR_COMBO,
                 IDC_PROMPT_SECTION_CONTENT_EDIT,
                 IDC_PROMPT_SECTION_ENABLED_CHECK,
                 IDC_PROMPT_SECTION_LOCK_CHECK,
                 IDC_PROMPT_SECTION_RESET_BUTTON,
                 IDC_PROMPT_SECTION_TOKEN_COMBO,
                 IDC_PROMPT_SECTION_INSERT_BUTTON,
                 IDC_EFFECTIVE_PROMPT_GROUP,
                 IDC_EFFECTIVE_PROMPT_EDIT,
                 IDC_EFFECTIVE_PROMPT_HINT,
                 IDC_PROMPT_LEGACY_HINT}) {
    expect(::GetDlgItem(sectionDialog, id) != nullptr,
           "Missing inline Settings Prompt control");
  }
  populatePromptWorkspaceSelector(sectionDialog, PromptWorkspacePage::Sections);

  AIAssistantConfig sectionConfig;
  PromptSectionEditorState editorState;
  editorState.context = PromptAssemblyContext{};
  rebuildPromptSectionEditorPreview(editorState, sectionConfig);
  populatePromptSectionSelector(sectionDialog, editorState);
  const LRESULT sectionCount = ::SendMessageW(
      ::GetDlgItem(sectionDialog, IDC_PROMPT_SECTION_SELECTOR_COMBO),
      CB_GETCOUNT, 0, 0);
  expect(sectionCount == static_cast<LRESULT>(editorState.sections.size()) &&
             sectionCount >= 8,
         "Inline section selector must expose existing governance sections");

  int rulesIndex = -1, runtimeIndex = -1;
  for (size_t i = 0; i < editorState.sections.size(); ++i) {
    if (editorState.sections[i].id == PromptSectionId::Rules)
      rulesIndex = static_cast<int>(i);
    if (editorState.sections[i].id == PromptSectionId::RuntimeContext)
      runtimeIndex = static_cast<int>(i);
  }
  expect(rulesIndex >= 0 && runtimeIndex >= 0,
         "Missing editable or runtime sections");

  HWND promptView = ::GetDlgItem(sectionDialog, IDC_SETTINGS_PROMPT_VIEW_COMBO);
  showSettingsPage(sectionDialog, SettingsPage::Prompt);
  expect(selectedPromptWorkspacePage(sectionDialog) == PromptWorkspacePage::Sections &&
             ::SendMessageW(promptView, CB_GETCOUNT, 0, 0) == 3,
         "Prompt & Behavior must default to Sections and keep all three prompt views");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(sectionDialog, IDC_PROMPT_SECTION_GROUP), GWL_STYLE)
              & WS_VISIBLE) != 0,
         "Selecting sections must reveal inline editor");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(sectionDialog, IDC_CUSTOM_PROMPT_GROUP), GWL_STYLE)
              & WS_VISIBLE) == 0,
         "Legacy editor must not overlap inline Sections");

  editorState.selectedIndex = rulesIndex;
  // Governance locks built-in sections by default; unlock for this edit test.
  setPromptSectionLocked(sectionConfig, PromptSectionId::Rules, false);
  syncSelectedPromptSection(sectionDialog, editorState, sectionConfig);
  SettingsTransaction<AIAssistantConfig> settingsDraft;
  settingsDraft.begin(sectionConfig);
  HWND sectionEdit = ::GetDlgItem(sectionDialog, IDC_PROMPT_SECTION_CONTENT_EDIT);
  ::SetWindowTextW(sectionEdit, L"C2B_INLINE_RULES_MARKER");
  editorState.editorContentDirty = true;
  captureSelectedPromptSection(sectionDialog, editorState, sectionConfig);
  expect(sectionConfig.rulesTemplate == L"C2B_INLINE_RULES_MARKER",
         "Inline section edits must update the single Settings Draft");
  settingsDraft.markDirty();

  setPromptSectionLocked(sectionConfig, PromptSectionId::Rules, true);
  syncSelectedPromptSection(sectionDialog, editorState, sectionConfig);
  expect(!isEditablePromptSection(sectionConfig, PromptSectionId::Rules) &&
             (::GetWindowLongPtrW(sectionEdit, GWL_STYLE) & ES_READONLY) != 0,
         "Prompt Governance lock must enforce read-only editor");
  setPromptSectionLocked(sectionConfig, PromptSectionId::Rules, false);
  resetSelectedPromptSection(editorState, sectionConfig);
  expect(sectionConfig.rulesTemplate == getDefaultRulesTemplate(),
         "Reset must restore existing default template");
  ::SendMessageW(::GetDlgItem(sectionDialog, IDC_PROMPT_SECTION_ENABLED_CHECK),
                 BM_SETCHECK, BST_UNCHECKED, 0);
  captureSelectedPromptSection(sectionDialog, editorState, sectionConfig);
  expect(!sectionConfig.rulesEnabled,
         "Optional prompt section Enable/Disable must update Draft");
  settingsDraft.discard(sectionConfig);
  expect(sectionConfig.rulesEnabled &&
             sectionConfig.rulesTemplate != L"C2B_INLINE_RULES_MARKER",
         "Cancel must restore the last Applied Settings snapshot");

  rebuildPromptSectionEditorPreview(editorState, sectionConfig);
  editorState.selectedIndex = runtimeIndex;
  syncSelectedPromptSection(sectionDialog, editorState, sectionConfig);
  expect(!isEditablePromptSection(sectionConfig, PromptSectionId::RuntimeContext) &&
             (::GetWindowLongPtrW(sectionEdit, GWL_STYLE) & ES_READONLY) != 0,
         "Runtime Context must remain read-only");
  ::SendMessageW(promptView, CB_SETCURSEL,
                 static_cast<WPARAM>(PromptWorkspacePage::Effective), 0);
  showSettingsPage(sectionDialog, SettingsPage::Prompt);
  HWND effectiveEdit = ::GetDlgItem(sectionDialog, IDC_EFFECTIVE_PROMPT_EDIT);
  expect((::GetWindowLongPtrW(effectiveEdit, GWL_STYLE) & ES_READONLY) != 0,
         "Effective Prompt must remain read-only");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(sectionDialog, IDC_EFFECTIVE_PROMPT_GROUP), GWL_STYLE)
              & WS_VISIBLE) != 0,
         "Effective Prompt tab must expose its viewer");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(sectionDialog, IDC_CUSTOM_PROMPT_GROUP), GWL_STYLE)
              & WS_VISIBLE) == 0,
         "Legacy editor must not overlap the readonly Effective Prompt");
  updatePromptPreviewInSettings(sectionDialog, sectionConfig);
  expect(!getControlText(effectiveEdit).empty() &&
             getControlText(effectiveEdit) ==
                 getControlText(::GetDlgItem(sectionDialog, IDC_CUSTOM_PROMPT_EDIT)),
         "Read-only Effective Prompt and legacy view must share assembly");

  ::SendMessageW(promptView, CB_SETCURSEL,
                 static_cast<WPARAM>(PromptWorkspacePage::Legacy), 0);
  showSettingsPage(sectionDialog, SettingsPage::Prompt);
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(sectionDialog, IDC_PROMPT_SECTION_GROUP), GWL_STYLE)
              & WS_VISIBLE) == 0,
         "Switching away must hide inline section editor");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(sectionDialog, IDC_CUSTOM_PROMPT_GROUP), GWL_STYLE)
              & WS_VISIBLE) != 0,
         "Legacy override must stay available for migration");
  expect((::GetWindowLongPtrW(
              ::GetDlgItem(sectionDialog, IDC_EFFECTIVE_PROMPT_GROUP), GWL_STYLE)
              & WS_VISIBLE) == 0,
         "Effective and legacy surfaces must not overlap");
  ::DestroyWindow(sectionDialog);

  // Open via the actual Settings dialog procedure, with no endpoint to probe.
  AIAssistantConfig uiDraft;
  // Settings validates the configured loopback URL; validation makes no request.
  uiDraft.lmStudioBaseUrl = L"http://127.0.0.1:1234/v1";
  uiDraft.contextTemplates[0] = {true, false, L"First fixture", L"First prompt"};
  uiDraft.contextTemplates[9] = {false, true, L"Tenth fixture", L"Tenth prompt"};
  g_settingsLaunchTarget = SettingsLaunchTarget::Default;
  HWND settings = ::CreateDialogParamW(
      ::GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_AIASSISTANT_SETTINGS),
      nullptr, SettingsDlgProc, reinterpret_cast<LPARAM>(&uiDraft));
  expect(settings != nullptr, "Real Settings dialog initialization");
  auto *dialogState = reinterpret_cast<SettingsDialogState *>(
      ::GetWindowLongPtrW(settings, DWLP_USER));
  const auto visible = [settings](int id) {
    return (::GetWindowLongPtrW(::GetDlgItem(settings, id), GWL_STYLE) &
            WS_VISIBLE) != 0;
  };
  const auto selectTab = [settings](SettingsPage page) {
    const auto index = static_cast<WPARAM>(page);
    HWND outer = ::GetDlgItem(settings, IDC_SETTINGS_TAB);
    ::SendMessageW(outer, TCM_SETCURSEL, index, 0);
    NMHDR notice{outer, IDC_SETTINGS_TAB, TCN_SELCHANGE};
    ::SendMessageW(settings, WM_NOTIFY, IDC_SETTINGS_TAB,
                   reinterpret_cast<LPARAM>(&notice));
  };
  const auto selectCombo = [settings](int id, int index) {
    HWND combo = ::GetDlgItem(settings, id);
    ::SendMessageW(combo, CB_SETCURSEL, index, 0);
    ::SendMessageW(settings, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE),
                   reinterpret_cast<LPARAM>(combo));
  };
  expect(visible(IDC_DEFAULT_PROVIDER_GROUP) &&
             ::SendDlgItemMessageW(settings, IDC_SETTINGS_TAB, TCM_GETITEMCOUNT, 0, 0) == 4,
         "Settings must open on AI Services and expose four top-level tabs");
  selectTab(SettingsPage::Prompt);
  expect(visible(IDC_PROMPT_SECTION_CONTENT_EDIT) &&
             !visible(IDC_PROMPT_OPTIONS_GROUP),
         "Settings -> Prompt & Behavior must immediately show Prompt Sections");
  expect(::SendDlgItemMessageW(settings, IDC_SETTINGS_PROMPT_VIEW_COMBO,
                               CB_GETCOUNT, 0, 0) == 3,
         "Options & Workspace must no longer be an inner prompt view");
  selectCombo(IDC_SETTINGS_PROMPT_VIEW_COMBO,
              static_cast<int>(PromptWorkspacePage::Effective));
  selectTab(SettingsPage::Options);
  expect(visible(IDC_PROMPT_GROUPS_GROUP) && visible(IDC_PROMPT_IMPORT_GROUP) &&
             visible(IDC_WORKSPACE_GROUP) && visible(IDC_PROMPT_OPTIONS_GROUP) &&
             visible(IDC_MEMORY_STORAGE_BUTTON) && !visible(IDC_SETTINGS_PROMPT_VIEW_COMBO) &&
             !visible(IDC_EFFECTIVE_PROMPT_EDIT) && !visible(IDC_DEFAULT_PROVIDER_GROUP) &&
             !visible(IDC_CONTEXT_TEMPLATES_GROUP),
         "Options & Workspace must own its five groups without overlapping other pages");
  selectTab(SettingsPage::Prompt);
  expect(visible(IDC_EFFECTIVE_PROMPT_EDIT) &&
             !visible(IDC_PROMPT_OPTIONS_GROUP) && !dialogState->transaction.dirty(),
         "Top-level navigation must preserve the prompt view without dirtying Settings");
  selectCombo(IDC_SETTINGS_PROMPT_VIEW_COMBO,
              static_cast<int>(PromptWorkspacePage::Sections));

  selectTab(SettingsPage::Context);
  expect(visible(IDC_CONTEXT_TEMPLATE_PROMPT_EDIT) &&
             ::SendDlgItemMessageW(settings, IDC_CONTEXT_TEMPLATE_SELECTOR_COMBO,
                                   CB_GETCOUNT, 0, 0) == 10,
         "All ten templates must share one editor");
  selectCombo(IDC_CONTEXT_TEMPLATE_SELECTOR_COMBO, 9);
  expect(getControlText(::GetDlgItem(settings, IDC_CONTEXT_TEMPLATE_NAME_EDIT)) ==
                 L"Tenth fixture" &&
             ::IsDlgButtonChecked(settings, IDC_CONTEXT_TEMPLATE_REPLACE_CHECK) ==
                 BST_CHECKED && !dialogState->transaction.dirty(),
         "Switching slots must load their independent options without dirtying Settings");
  ::SetDlgItemTextW(settings, IDC_CONTEXT_TEMPLATE_NAME_EDIT, L"Tenth edited");
  ::SetDlgItemTextW(settings, IDC_CONTEXT_TEMPLATE_PROMPT_EDIT,
                    L"Line one\r\nLine two");
  ::SendDlgItemMessageW(settings, IDC_CONTEXT_TEMPLATE_ENABLED_CHECK, BM_CLICK, 0, 0);
  selectCombo(IDC_CONTEXT_TEMPLATE_SELECTOR_COMBO, 0);
  expect(getControlText(::GetDlgItem(settings, IDC_CONTEXT_TEMPLATE_PROMPT_EDIT)) ==
                 L"First prompt" &&
             uiDraft.contextTemplates[9].name == L"Tenth edited" &&
             uiDraft.contextTemplates[9].promptTemplate == L"Line one\r\nLine two" &&
             uiDraft.contextTemplates[9].enabled && dialogState->transaction.dirty(),
         "Switching slots must retain a multiline draft without modifying other slots");
  ::SetDlgItemTextW(settings, IDC_CONTEXT_TEMPLATE_NAME_EDIT, L"First edited");
  selectTab(SettingsPage::Providers);
  selectTab(SettingsPage::Context);
  expect(getControlText(::GetDlgItem(settings, IDC_CONTEXT_TEMPLATE_NAME_EDIT)) ==
             L"First edited", "Template draft must survive a settings tab switch");
  selectCombo(IDC_CONTEXT_TEMPLATE_SELECTOR_COMBO, 9);
  expect(getControlText(::GetDlgItem(settings, IDC_CONTEXT_TEMPLATE_PROMPT_EDIT)) ==
             L"Line one\r\nLine two", "Returning to a slot must restore its unsaved draft");
  selectTab(SettingsPage::Options);
  selectCombo(IDC_WORKSPACE_MODE_COMBO, 1);
  ::SetDlgItemTextW(settings, IDC_WORKSPACE_PATH_EDIT, L"C:\\workspace-draft-fixture");
  selectTab(SettingsPage::Prompt);
  expect(uiDraft.workspaceMode == 1 &&
             uiDraft.workspacePath == L"C:\\workspace-draft-fixture",
         "Leaving Options must capture its draft even before focus-loss notification");
  selectTab(SettingsPage::Options);
  expect(getControlText(::GetDlgItem(settings, IDC_WORKSPACE_PATH_EDIT)) ==
             L"C:\\workspace-draft-fixture" && dialogState->transaction.dirty(),
         "Returning to Options must preserve the unsaved workspace path");
  g_settingsTestMessageBoxes.clear();
  ::SendMessageW(settings, WM_COMMAND,
                 MAKEWPARAM(IDC_SETTINGS_APPLY_BUTTON, BN_CLICKED), 0);
  expect(g_settingsTestMessageBoxes.empty(),
         "Apply must not display a modal validation or storage error");
  expect(::IsWindow(settings) != FALSE,
         "Apply must persist Settings without closing the dialog");
  expect(!dialogState->transaction.dirty(),
         "Successful Apply must advance the rollback snapshot");
  AIAssistantConfig reloadedTemplates;
  loadPreferencesFromSettings(reloadedTemplates);
  expect(reloadedTemplates.contextTemplates[0].name == L"First edited" &&
             reloadedTemplates.contextTemplates[9].name == L"Tenth edited" &&
             reloadedTemplates.workspaceMode == 1 &&
             reloadedTemplates.workspacePath == L"C:\\workspace-draft-fixture" &&
             reloadedTemplates.contextTemplates[9].promptTemplate ==
                 L"Line one\r\nLine two",
         "Apply must persist independent multiline templates and workspace settings");
  expect(std::filesystem::exists(isolatedStorage.root / L"config" /
                                  L"NppAIAssistant.ini"),
         "Apply must write only to the isolated test INI");
  // Exercise production layout at deterministic native window sizes. A hidden
  // test dialog is not a user-resized window: bypass the OS maximum tracking
  // size for these geometry fixtures, then exercise real monitor fitting below.
  auto resizeSettings = [settings](int width, int height) {
    RECT rect{0, 0, width, height};
    expect(::MapDialogRect(settings, &rect) != FALSE,
           "Map settings fixture dialog units");
    const auto style = static_cast<DWORD>(::GetWindowLongPtrW(settings, GWL_STYLE))
        & ~(WS_HSCROLL | WS_VSCROLL);
    expect(::AdjustWindowRectExForDpi(&rect, style, FALSE,
        static_cast<DWORD>(::GetWindowLongPtrW(settings, GWL_EXSTYLE)),
        std::max<UINT>(96, ::GetDpiForWindow(settings))) != FALSE,
           "Compute settings fixture outer size");
    const int requestedWidth = rect.right - rect.left;
    const int requestedHeight = rect.bottom - rect.top;
    // DefWindowProc handles WM_WINDOWPOSCHANGING by applying tracking limits.
    // Suppress that notification only for this programmatic test fixture;
    // WM_WINDOWPOSCHANGED / WM_SIZE still exercise the production dialog.
    expect(::SetWindowPos(settings, nullptr, 0, 0, requestedWidth,
                   requestedHeight, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE |
                   SWP_NOSENDCHANGING) != FALSE, "Resize settings fixture");
    RECT window{}, client{};
    expect(::GetWindowRect(settings, &window) && ::GetClientRect(settings, &client),
           "Measure actual settings geometry");
    std::cout << "Settings geometry request " << width << 'x' << height
              << " DLU; outer " << window.right - window.left << 'x'
              << window.bottom - window.top << "; client " << client.right << 'x'
              << client.bottom << '\n';
    expect(window.right - window.left == requestedWidth &&
               window.bottom - window.top == requestedHeight,
           "Settings fixture must achieve its requested outer size");
  };
  auto clientBox = [settings](int id) {
    RECT r{};
    ::GetWindowRect(::GetDlgItem(settings, id), &r);
    ::MapWindowPoints(HWND_DESKTOP, settings, reinterpret_cast<POINT *>(&r), 2);
    return r;
  };
  selectTab(SettingsPage::Context);
  resizeSettings(520, 590);
  const auto fullEditor = clientBox(IDC_CONTEXT_TEMPLATE_PROMPT_EDIT);
  resizeSettings(490, 480);
  const auto compactEditor = clientBox(IDC_CONTEXT_TEMPLATE_PROMPT_EDIT);
  expect(compactEditor.bottom - compactEditor.top < fullEditor.bottom - fullEditor.top,
         "Compact settings geometry must shrink the editor, not just clip the page");
  expect((::GetWindowLongPtrW(settings, GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL)) == 0,
         "Near-default settings geometry must fit without outer scrollbars");
  expect(inside(settings, ::GetDlgItem(settings, IDCANCEL)),
         "Footer actions must remain accessible at compact settings size");
  // Now let the real application fit the same dialog to the actual work area.
  // On a small desktop scrollbars are valid, but both the top controls and
  // the bottom actions must be reachable, and reflow must be stable.
  const auto checkMonitorReachability = [&]() {
    selectTab(SettingsPage::Context);
    ::SendMessageW(settings, WM_VSCROLL, SB_TOP, 0);
    ::SendMessageW(settings, WM_HSCROLL, SB_LEFT, 0);
    expect(inside(settings, ::GetDlgItem(settings, IDC_SETTINGS_TAB)),
           "Monitor-fitted settings tab must be reachable at the top");
    ::SendMessageW(settings, WM_VSCROLL, SB_BOTTOM, 0);
    ::SendMessageW(settings, WM_HSCROLL, SB_RIGHT, 0);
    expect(inside(settings, ::GetDlgItem(settings, IDC_SETTINGS_APPLY_BUTTON)) &&
               inside(settings, ::GetDlgItem(settings, IDOK)) &&
               inside(settings, ::GetDlgItem(settings, IDCANCEL)),
           "Monitor-fitted settings footer actions must remain reachable");
    ::SendMessageW(settings, WM_VSCROLL, SB_TOP, 0);
    ::SendMessageW(settings, WM_HSCROLL, SB_LEFT, 0);
  };
  ::SendMessageW(settings, WM_AI_SETTINGS_REFLOW, 0, 0);
  checkMonitorReachability();
  const RECT fittedEditor = clientBox(IDC_CONTEXT_TEMPLATE_PROMPT_EDIT);
  const HWND settingsTab = ::GetDlgItem(settings, IDC_SETTINGS_TAB);
  const RECT tabBox = clientBox(IDC_SETTINGS_TAB);
  for (const auto &[page, id] : std::array{
           std::pair{SettingsPage::Providers, IDC_DEFAULT_PROVIDER_GROUP},
           std::pair{SettingsPage::Prompt, IDC_SETTINGS_PROMPT_VIEW_COMBO},
           std::pair{SettingsPage::Options, IDC_PROMPT_GROUPS_GROUP},
           std::pair{SettingsPage::Context, IDC_CONTEXT_TEMPLATES_GROUP}}) {
    selectTab(page);
    expect(tabBox.bottom <= clientBox(id).top,
           "The tab background must never overlap a settings page");
  }
  selectTab(SettingsPage::Context);
  RECT tabItem{};
  expect(::SendMessageW(settingsTab, TCM_GETITEMRECT, 0,
                        reinterpret_cast<LPARAM>(&tabItem)) != 0,
         "Native settings tab item must have a layout rectangle");
  HDC tabDc = ::GetDC(settingsTab);
  const auto tabFont = reinterpret_cast<HFONT>(::SendMessageW(settingsTab, WM_GETFONT, 0, 0));
  const auto originalFont = ::SelectObject(tabDc, tabFont);
  SIZE textSize{};
  const auto label = std::wstring_view(tr(TextId::SettingsTabProviders));
  const bool measured = ::GetTextExtentPoint32W(tabDc, label.data(),
      static_cast<int>(label.size()), &textSize) != 0;
  ::SelectObject(tabDc, originalFont);
  ::ReleaseDC(settingsTab, tabDc);
  expect(measured && tabItem.right - tabItem.left >= textSize.cx + 20,
         "Settings tabs need usable horizontal padding around their text");
  RECT tabClient{};
  ::GetClientRect(settingsTab, &tabClient);
  expect(tabItem.top >= 0 && tabItem.bottom <= tabClient.bottom,
         "Tab label must be fully visible in the header-only native control");
  const RECT paintArea{tabBox.left, tabBox.bottom,
                       tabBox.right, fittedEditor.top};
  const auto contextPaint = renderSettingsPage(settings, paintArea);
  expect(std::any_of(contextPaint.begin(), contextPaint.end(),
                     [&](DWORD p) { return p != contextPaint.front(); }),
         "The settings paint sample must contain rendered controls");
  for (int i = 0; i < 3; ++i) {
    for (auto other : {SettingsPage::Providers, SettingsPage::Prompt,
                       SettingsPage::Options}) {
      selectTab(other);
      expect(renderSettingsPage(settings, paintArea) != contextPaint,
             "The native renderer must show only the other selected page");
    }
    selectTab(SettingsPage::Context);
    for (int id : {IDC_DEFAULT_PROVIDER_COMBO, IDC_UI_LANGUAGE_COMBO,
                   IDC_PROMPT_GROUP_COMBO, IDC_PROMPT_IMPORT_PATH_EDIT,
                   IDC_SETTINGS_PROMPT_VIEW_COMBO}) {
      expect((::GetWindowLongPtrW(::GetDlgItem(settings, id), GWL_STYLE)
                  & WS_VISIBLE) == 0,
             "Other settings pages must be hidden when returning to Right-click Edit");
    }
    ::SendMessageW(settings, WM_ACTIVATE, WA_INACTIVE, 0);
    ::SendMessageW(settings, WM_AI_SETTINGS_REFLOW, 0, 0);
    ::SendMessageW(settings, WM_ACTIVATE, WA_ACTIVE, 0);
    const RECT after = clientBox(IDC_CONTEXT_TEMPLATE_PROMPT_EDIT);
    expect(::EqualRect(&after, &fittedEditor) &&
               (::GetWindowLongPtrW(::GetDlgItem(settings,
                    IDC_CONTEXT_TEMPLATE_PROMPT_EDIT), GWL_STYLE) & WS_VISIBLE),
           "Repeated activation and reflow must not drift or hide the selected page");
    expect(renderSettingsPage(settings, paintArea) == contextPaint,
           "Right-click Edit render must be identical after page changes and activation");
  }
  std::cout << "PASS: Settings page WM_PRINT comparison through three switch/activate cycles\n";
  resizeSettings(320, 280);
  expect((::GetWindowLongPtrW(settings, GWL_STYLE) & WS_VSCROLL) != 0,
         "Very short windows must keep a scroll fallback");
  ::SendMessageW(settings, WM_VSCROLL, SB_BOTTOM, 0);
  ::SendMessageW(settings, WM_HSCROLL, SB_RIGHT, 0);
  expect(inside(settings, ::GetDlgItem(settings, IDCANCEL)),
         "Footer actions must stay reachable at the smallest tested size");
  resizeSettings(520, 590);
  expect((::GetWindowLongPtrW(settings, GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL)) == 0,
         "Restoring settings size must clear both scrollbars");
  RECT suggestedDpiRect{0, 0, 520, 590};
  for (const UINT dpi : {120U, 144U}) {
    ::SendMessageW(settings, WM_DPICHANGED, MAKELONG(dpi, dpi),
                   reinterpret_cast<LPARAM>(&suggestedDpiRect));
    ::SendMessageW(settings, WM_AI_SETTINGS_REFLOW, 0, 0);
    checkMonitorReachability();
  }
  std::cout << "PASS: Settings dialog DPI message reflow at 125% and 150%\\n";
  ::SetDlgItemTextW(settings, IDC_CONTEXT_TEMPLATE_NAME_EDIT,
                    L"Discarded after Apply");
  selectTab(SettingsPage::Options);
  ::SetDlgItemTextW(settings, IDC_WORKSPACE_PATH_EDIT,
                    L"C:\\workspace-discarded-after-apply");
  selectTab(SettingsPage::Context);
  expect(dialogState->transaction.dirty(),
         "Edits made after Apply must create a new dirty transaction");
  ::SendMessageW(settings, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
  expect(uiDraft.contextTemplates[0].name == L"First edited" &&
             uiDraft.contextTemplates[9].name == L"Tenth edited" &&
             uiDraft.workspaceMode == 1 &&
             uiDraft.workspacePath == L"C:\\workspace-draft-fixture" &&
             !dialogState->transaction.dirty(),
         "Cancel must discard only post-Apply edits and retain the applied snapshot");
  g_uiLanguage = UiLanguage::Chinese;
  applyLocalizedSettingsText(settings);
  refreshSettingsUiFont(settings, *dialogState);
  wchar_t languageLabel[64]{};
  ::GetDlgItemTextW(settings, IDC_UI_LANGUAGE_LABEL, languageLabel,
                    static_cast<int>(std::size(languageLabel)));
  expect(std::wstring_view(languageLabel) == L"\u8A9E\u8A00\uFF1A",
         "Native settings control stores the correct Traditional Chinese text");
  for (int id : {IDC_UI_LANGUAGE_LABEL, IDC_SETTINGS_TAB, IDC_TEST_CONNECTION_BTN}) {
    const auto font = reinterpret_cast<HFONT>(::SendDlgItemMessageW(
        settings, id, WM_GETFONT, 0, 0));
    expect(font == dialogState->uiFont,
           "Traditional Chinese settings controls must use the refreshed UI font");
    if (std::wstring_view(assistantUiFontFace(g_uiLanguage)) != L"Segoe UI")
      expect(fontHasTraditionalChineseUiGlyphs(font),
             "The settings control's actual font must cover Traditional Chinese");
  }
  g_uiLanguage = originalUiLanguage;
  const auto checkModelEndpoint = [&](LLMProvider provider, int urlId,
                                      int comboId, const wchar_t *endpoint) {
    HWND url = ::GetDlgItem(settings, urlId);
    HWND combo = ::GetDlgItem(settings, comboId);
    ::SetWindowTextW(url, endpoint);
    dialogState->pendingDiscoveryProvider = provider;
    ModelDiscoveryResult result;
    result.provider = provider;
    result.endpointSnapshot = endpoint;
    result.response.success = true;
    result.response.models = {L"first-model", L"chosen-model"};
    completeSettingsModelDiscovery(settings, *dialogState, result);
    selectCombo(comboId, 1);

    result.response.models = {L"another-model", L"chosen-model"};
    completeSettingsModelDiscovery(settings, *dialogState, result);
    std::wstring selected;
    expect(::IsWindowEnabled(combo) &&
               getSelectedComboText(combo, selected) && selected == L"chosen-model",
           "Rediscovery must retain an explicit selection still present");

    AIAssistantConfig applied = uiDraft;
    if (provider == LLMProvider::LMStudio) {
      applied.lmStudioBaseUrl = endpoint;
      applied.lmStudioDefaultModel = selected;
    } else {
      auto profile = compatibleProfile(applied, provider);
      profile.baseUrl = endpoint;
      profile.defaultModel = selected;
    }
    dialogState->snapshotProviderDefaults(applied);
    ::SetWindowTextW(url, L"http://127.0.0.1:9876/v1");
    expect(!::IsWindowEnabled(combo) &&
               ::SendMessageW(combo, CB_GETCOUNT, 0, 0) == 1,
           "Editing the endpoint must immediately invalidate old model choices");
    completeSettingsModelDiscovery(settings, *dialogState, result);
    expect(!::IsWindowEnabled(combo),
           "A late result for the old endpoint must not repopulate the combo");
    ::SetWindowTextW(url, endpoint);
    expect(!::IsWindowEnabled(combo) &&
               getSelectedComboText(combo, selected) && selected == L"chosen-model",
           "Returning to the applied endpoint must restore its saved model");
    ::SetWindowTextW(url, L"");
  };
  checkModelEndpoint(LLMProvider::OpenAICompatible, IDC_COMPATIBLE_BASE_URL_EDIT,
                     IDC_COMPATIBLE_DEFAULT_MODEL_COMBO, L"https://first.example/v1");
  checkModelEndpoint(LLMProvider::OpenAICompatible2, IDC_COMPATIBLE2_BASE_URL_EDIT,
                     IDC_COMPATIBLE2_DEFAULT_MODEL_COMBO, L"https://second.example/v1");
  checkModelEndpoint(LLMProvider::LMStudio, IDC_LMSTUDIO_BASE_URL_EDIT,
                     IDC_LMSTUDIO_DEFAULT_MODEL_COMBO, L"http://127.0.0.1:1234/v1");
  ::DestroyWindow(settings);

  // Persist the second compatible profile only after the legacy migration
  // fixtures have completed, so this new marker cannot mask their first-load path.
  AIAssistantConfig persistedCompatible2;
  persistedCompatible2.defaultProvider = LLMProvider::OpenAICompatible2;
  persistedCompatible2.compatible2DisplayName = L"Persisted secondary";
  persistedCompatible2.compatible2BaseUrl = L"https://persisted.example/v1";
  persistedCompatible2.compatible2DefaultModel = L"persisted-model";
  persistedCompatible2.compatible2ApiMode = CompatibleApiMode::Responses;
  expect(savePreferencesToSettings(persistedCompatible2),
         "Save second compatible provider preferences");
  AIAssistantConfig reloadedCompatible2;
  loadPreferencesFromSettings(reloadedCompatible2);
  expect(reloadedCompatible2.defaultProvider ==
                 LLMProvider::OpenAICompatible2 &&
             reloadedCompatible2.compatible2DisplayName ==
                 L"Persisted secondary" &&
             reloadedCompatible2.compatible2BaseUrl ==
                 L"https://persisted.example/v1" &&
             reloadedCompatible2.compatible2DefaultModel ==
                 L"persisted-model" &&
             reloadedCompatible2.compatible2ApiMode ==
                 CompatibleApiMode::Responses,
         "Second compatible provider settings must survive reload");

  // Keep this rollback fixture in-memory; the UI Apply path above uses only
  // the isolated DPAPI root configured by TestStorageScope.
  static bool unreadableSaved = true;
  static std::wstring readableSaved = L"fixture-key";
  static int credentialWrites = 0;
  const SettingsCredentialStore fixture{
      +[](const std::wstring &name) -> std::wstring {
        return name == kGeminiKeyName ? readableSaved : L"";
      },
      +[](const std::wstring &name) -> bool {
        return (name == kOpenAIKeyName && unreadableSaved) ||
               (name == kGeminiKeyName && !readableSaved.empty());
      },
      +[](const std::wstring &name, const std::wstring &value) -> bool {
        ++credentialWrites;
        if (name == kOpenAIKeyName) unreadableSaved = !value.empty();
        if (name == kGeminiKeyName) readableSaved = value;
        return name != kClaudeKeyName || value.empty();
      }};
  const auto originalConfig = g_config;
  auto draft = originalConfig;
  draft.openAIKey.clear();
  draft.geminiKey = readableSaved;
  draft.claudeKey.clear();
  std::wstring credentialError;
  expect(saveConfig(draft, &credentialError, fixture) && unreadableSaved &&
             credentialWrites == 0,
         "Settings Apply must not rewrite unchanged or unreadable credentials");
  draft.openAIKey = L"replacement-for-unreadable-key";
  expect(!saveConfig(draft, &credentialError, fixture) && unreadableSaved &&
             credentialWrites == 0,
         "A replacement must not overwrite an unreadable original credential");
  draft.openAIKey.clear();
  draft.geminiKey = L"updated-fixture-key";
  draft.claudeKey = L"force-persistence-failure";
  expect(!saveConfig(draft, &credentialError, fixture) && unreadableSaved &&
             readableSaved == L"fixture-key",
         "Credential rollback restores changed keys and leaves unreadable keys untouched");
  draft.claudeKey.clear();
  draft.geminiKey.clear();
  expect(saveConfig(draft, &credentialError, fixture) && unreadableSaved &&
             readableSaved.empty(),
         "Explicitly clearing a readable credential still removes it");
  g_config = originalConfig;

  // Mirror the host's NPPN_SHUTDOWN notification so all plugin workers are
  // joined before the test translation unit's global state is destroyed.
  shutdownSettingsTestPlugin();

  std::cout << "PASS: inline section controls, shared Draft, lock, reset, disable, cancellation and preview tab isolation\n";
  std::cout << "PASS: HTTP/HTTPS validation, loopback trust and native settings scrolling\n";
}
