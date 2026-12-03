#pragma once

#include "app_config.hpp"
#include "chat_history.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace flatchat {

// Represents the outcome of a single chat completion HTTP request.
struct LlmResponse {
    bool ok = false;
    long http_status = 0;
    std::string assistant_text;
    std::string error_message;
    std::size_t prompt_tokens = 0;
    std::size_t completion_tokens = 0;
};

// Sends chat completion requests using libcurl, supporting OpenAI and Google formats.
class LlmClient {
public:
    LlmClient() = default;

    // Executes a synchronous completion request for the given context window messages.
    LlmResponse send_chat_completion(const AppConfig& config,
                                     const std::vector<ChatMessage>& context_messages) const;
};

} // namespace flatchat
