#include "LLMApiClient.h"
#include "HttpClient.h"
#include <cstdlib>
#include <iostream>

namespace {
HttpResponse nextResponse;
DWORD lastTimeoutMs = 0;
bool lastDirectConnection = false;
std::wstring lastUrl;
std::wstring lastRequestBody;
std::map<std::wstring, std::wstring> lastHeaders;
void expect(bool passed, const char *message) {
  if (!passed) { std::cerr << message << '\n'; std::exit(1); }
}
}

// Exercise the real provider error path without a network or a real key.
HttpResponse HttpClient::post(const std::wstring &url, const std::wstring &body,
    const std::map<std::wstring, std::wstring> &headers, DWORD timeoutMs, bool direct) {
  lastUrl = url;
  lastRequestBody = body;
  lastHeaders = headers;
  lastTimeoutMs = timeoutMs;
  lastDirectConnection = direct;
  return nextResponse;
}
HttpResponse HttpClient::get(const std::wstring &) { return nextResponse; }
HttpResponse HttpClient::get(const std::wstring &url,
    const std::map<std::wstring, std::wstring> &headers, DWORD timeoutMs, bool direct) {
  lastUrl = url;
  lastHeaders = headers;
  lastTimeoutMs = timeoutMs;
  lastDirectConnection = direct;
  return nextResponse;
}

int main() {
  for (const auto *base : {L"http://localhost:1234/v1", L"http://[::1]:1234/v1",
       L"http://192.168.1.10:8000/custom/v1", L"https://example.com/v1"}) {
    const bool local = std::wstring(base).find(L"localhost") != std::wstring::npos ||
                       std::wstring(base).find(L"[::1]") != std::wstring::npos;
    nextResponse = {};
    nextResponse.success = true;
    nextResponse.body = L"{\"data\":[{\"id\":\"test-model\"}]}";
    const auto models = LLMApiClient::listOpenAICompatibleModels(base, L"", local);
    expect(models.success && models.models == std::vector<std::wstring>{L"test-model"},
           "Compatible discovery response must parse");
    expect(lastUrl == std::wstring(base) + L"/models" && lastHeaders.empty(),
           "Discovery must preserve the base URL and omit empty credentials");
    expect(lastTimeoutMs == (local ? 1500UL : 0UL) && lastDirectConnection == local,
           "Discovery must preserve local and remote transport settings");
    for (const auto mode : {CompatibleApiMode::ChatCompletions, CompatibleApiMode::Responses}) {
      nextResponse.body = mode == CompatibleApiMode::ChatCompletions
          ? L"{\"choices\":[{\"message\":{\"content\":\"OK\"},\"finish_reason\":\"stop\"}]}"
          : L"{\"status\":\"completed\",\"output\":[{\"type\":\"message\",\"role\":\"assistant\",\"content\":[{\"type\":\"output_text\",\"text\":\"OK\"}]}]}";
      const auto response = LLMApiClient::callOpenAICompatible(
          base, L"", L"test", L"test-model", mode, local);
      expect(response.success, "Compatible generation response must parse");
      expect(lastUrl == std::wstring(base) + (mode == CompatibleApiMode::ChatCompletions
                 ? L"/chat/completions" : L"/responses"), "Generation endpoint changed");
      expect(lastHeaders.count(L"Authorization") == 0,
             "Keyless local service must not receive an empty bearer header");
      expect(lastTimeoutMs == (local ? 900000UL : 300000UL) && lastDirectConnection == local,
             "Generation must use an extended remote response timeout and preserve local transport settings");
    }
    LLMApiClient::listOpenAICompatibleModels(base, L"synthetic-token", local);
    expect(lastHeaders[L"Authorization"] == L"Bearer synthetic-token",
           "Optional authentication must remain supported");
  }
  for (DWORD status : {400UL, 401UL, 404UL, 422UL, 429UL, 500UL, 503UL}) {
    nextResponse = {};
    nextResponse.statusCode = status;
    nextResponse.body = L"{\"error\":{\"message\":\"synthetic-secret and private-prompt\"}}";
    const auto response = LLMApiClient::callOpenAICompatible(
        L"http://127.0.0.1:1/v1", L"synthetic-secret", L"private-prompt",
        L"test-model", CompatibleApiMode::ChatCompletions, true);
    expect(!response.success && response.failure == ResponseFailure::HttpError, "HTTP failure must remain typed");
    expect(response.errorMessage.find(std::to_wstring(status)) != std::wstring::npos, "HTTP status must be visible");
    expect(response.errorMessage.find(L"synthetic-secret") == std::wstring::npos &&
           response.errorMessage.find(L"private-prompt") == std::wstring::npos,
           "Provider body must not leak into error diagnostics");
  }
  nextResponse = {};
  nextResponse.errorMessage = L"Failed to receive response. Error code: 12002";
  const auto timeout = LLMApiClient::callOpenAICompatible(
      L"http://127.0.0.1:1/v1", L"", L"test", L"test-model",
      CompatibleApiMode::ChatCompletions, true);
  expect(timeout.errorMessage.find(L"12002") != std::wstring::npos, "Transport error must remain distinguishable");
  for (const auto mode : {CompatibleApiMode::ChatCompletions, CompatibleApiMode::Responses}) {
    LLMApiClient::callOpenAICompatible(
        L"http://127.0.0.1:1/v1", L"", L"test", L"test-model", mode, true);
    expect(lastTimeoutMs == 900000 && lastDirectConnection,
           "Local generation must use a 900-second direct request");
    LLMApiClient::callOpenAICompatible(
        L"https://example.com/v1", L"", L"test", L"test-model", mode, false);
    expect(lastTimeoutMs == 300000 && !lastDirectConnection,
           "Remote generation must use a 300-second response timeout without bypassing proxy");
  }
  // Opt-in generation tuning must reach the supported request wire formats.
  nextResponse = {};
  nextResponse.success = true;
  nextResponse.body = L"{\"choices\":[{\"message\":{\"content\":\"OK\"},\"finish_reason\":\"stop\"}]}";
  LLMApiClient::callOpenAICompatible(L"http://localhost:1234/v1", L"",
      L"test", L"gemma", CompatibleApiMode::ChatCompletions, true, {},
      GenerationOptions{L"", 6, 90});
  expect(lastRequestBody.find(L"\"temperature\":0.600000") != std::wstring::npos &&
         lastRequestBody.find(L"\"top_p\":0.900000") != std::wstring::npos,
         "Explicit sampling settings must be serialized for compatible chat");
  LLMApiClient::callOpenAICompatible(L"http://localhost:1234/v1", L"",
      L"test", L"gemma", CompatibleApiMode::Responses, true, {},
      GenerationOptions{L"", 6, 90});
  expect(lastRequestBody.find(L"\"temperature\"") == std::wstring::npos &&
         lastRequestBody.find(L"\"top_p\"") == std::wstring::npos,
         "Responses APIs must not receive unsupported chat tuning fields");
  LLMApiClient::callOpenAI(L"synthetic-token", L"test", L"gpt-5", {},
                           GenerationOptions{L"medium"});
  expect(lastRequestBody.find(L"\"reasoning_effort\":\"medium\"") != std::wstring::npos &&
         lastRequestBody.find(L"\"temperature\"") == std::wstring::npos,
         "Reasoning must be a separate field from sampling");
  LLMApiClient::callOpenAI(L"synthetic-token", L"test", L"gpt-4o-mini");
  expect(lastRequestBody.find(L"\"reasoning_effort\"") == std::wstring::npos &&
         lastRequestBody.find(L"\"temperature\"") == std::wstring::npos,
         "Auto option must not alter the default OpenAI request");
  nextResponse.body = L"{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"OK\"}]}}]}";
  LLMApiClient::callGemini(L"synthetic-token", L"gemini task", L"gemini-3.6-flash",
                           GenerationOptions{L"", 10, 80});
  expect(lastRequestBody.find(L"\"generationConfig\":") != std::wstring::npos &&
         lastRequestBody.find(L"\"temperature\":1.000000") != std::wstring::npos &&
         lastRequestBody.find(L"\"topP\":0.800000") != std::wstring::npos,
         "Gemini generationConfig must use its native field names");
  std::cout << "PASS: HTTP statuses and transport errors are visible without response payloads\n";
}
