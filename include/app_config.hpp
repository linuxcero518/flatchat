#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace flatchat {

// Selects which provider-specific request/response format LlmClient uses.
enum class ApiProvider {
    OpenAI,
    Google
};

// Holds runtime settings for the local LLM client and token/rate budgets.
struct AppConfig {
    ApiProvider provider = ApiProvider::OpenAI;

    std::string endpoint_url = "https://api.openai.com/v1/chat/completions";
    std::string model = "gpt-4o-mini";
    std::string api_key;
    std::string google_api_key;
    std::string system_prompt = "You are a concise and helpful assistant.";

    std::size_t max_context_tokens = 8192;
    std::size_t reserved_output_tokens = 1024;
    std::size_t per_message_overhead_tokens = 4;
    std::size_t max_requests_per_minute = 15;

    std::filesystem::path history_path;

    // Resolves the default configuration file path under XDG or HOME.
    static std::filesystem::path default_config_path();

    // Resolves the default local history file path under XDG or HOME.
    static std::filesystem::path default_history_path();

    // Loads configuration from disk, populating defaults for missing keys.
    bool load_from_file(const std::filesystem::path& config_path);

    // Persists current configuration to disk in JSON format.
    bool save_to_file(const std::filesystem::path& config_path) const;
};

} // namespace flatchat
