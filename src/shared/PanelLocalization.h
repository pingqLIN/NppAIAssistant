#pragma once

#include <array>
#include <string>
#include <string_view>

namespace PanelLocalization {

inline constexpr std::array<std::wstring_view, 4> kDefaultWelcomeMessages = {
    L"Welcome to NppAIAssistant Workspace.\nUse the plugin menu, right-click selected text, or type directly here.",
    L"\u6B61\u8FCE\u4F7F\u7528 NppAIAssistant \u5DE5\u4F5C\u53F0\u3002\n\u53EF\u4F7F\u7528 Plugins \u9078\u55AE\u3001\u53F3\u9375\u9078\u53D6\u6587\u5B57\u6216\u76F4\u63A5\u5728\u9019\u88E1\u8F38\u5165\u3002",
    L"NppAIAssistant \u3078\u3088\u3046\u3053\u305D\u3002\u5165\u529B\u6B04\u306B\u8CEA\u554F\u3092\u5165\u529B\u3057\u3066\u304F\u3060\u3055\u3044\u3002",
    L"Bienvenido a NppAIAssistant. Escribe tu solicitud en el panel.",
};

inline bool isDefaultWelcomeMessage(std::wstring_view text) noexcept {
  for (const auto candidate : kDefaultWelcomeMessages) {
    if (text == candidate) return true;
  }
  return false;
}

inline bool updateDefaultWelcomeMessage(std::wstring &message,
                                        std::wstring_view localizedMessage) {
  if (!isDefaultWelcomeMessage(message)) return false;
  message.assign(localizedMessage);
  return true;
}

} // namespace PanelLocalization