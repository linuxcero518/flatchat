#include "app_config.hpp"

#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>

namespace flatchat {

namespace {

std::filesystem::path home_directory() {
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home);
    }
    return std::filesystem::path(".");
}

std::string provider_to_string(ApiProvider provider) {
    switch (provider) {
        case ApiProvider::Google: return "google";
        case ApiProvider::OpenAI: return "openai";
    }
    return "openai";
}

ApiProvider provider_from_string(const std::string& raw) {
    if (raw == "google") {
        return ApiProvider::Google;
    }
    return ApiProvider::OpenAI;
}

} // namespace

std::filesystem::path AppConfig::default_config_path() {
    if (const char* xdg_config = std::getenv("XDG_CONFIG_HOME");
        xdg_config != nullptr && *xdg_config != '\0') {
        return std::filesystem::path(xdg_config) / "flatchat" / "config.json";
    }
    return home_directory() / ".config" / "flatchat" / "config.json";
}

std::filesystem::path AppConfig::default_history_path() {
    if (const char* xdg_data = std::getenv("XDG_DATA_HOME");
        xdg_data != nullptr && *xdg_data != '\0') {
        return std::filesystem::path(xdg_data) / "flatchat" / "history.jsonl";
    }
    return home_directory() / ".local" / "share" / "flatchat" / "history.jsonl";
}

bool AppConfig::load_from_file(const std::filesystem::path& config_path) {
    if (history_path.empty()) {
        history_path = default_history_path();
    }

    std::error_code ec;
    if (!std::filesystem::exists(config_path, ec)) {
        // Missing config file is valid; defaults remain active.
        return true;
    }

    std::ifstream input(config_path);
    if (!input.is_open()) {
        return false;
    }

    try {
        nlohmann::json j;
        input >> j;

        provider = provider_from_string(j.value("provider", std::string("openai")));

        endpoint_url = j.value("endpoint_url", endpoint_url);
        model = j.value("model", model);
        api_key = j.value("api_key", api_key);
        google_api_key = j.value("google_api_key", google_api_key);
        system_prompt = j.value("system_prompt", system_prompt);

        max_context_tokens = j.value("max_context_tokens", max_context_tokens);
        reserved_output_tokens = j.value("reserved_output_tokens", reserved_output_tokens);
        per_message_overhead_tokens =
            j.value("per_message_overhead_tokens", per_message_overhead_tokens);
        max_requests_per_minute = j.value("max_requests_per_minute", max_requests_per_minute);

        if (j.contains("history_path") && j["history_path"].is_string()) {
            const std::string custom_path = j["history_path"].get<std::string>();
            if (!custom_path.empty()) {
                history_path = custom_path;
            }
        }
    } catch (const nlohmann::json::exception&) {
        return false;
    }

    return true;
}

bool AppConfig::save_to_file(const std::filesystem::path& config_path) const {
    std::error_code ec;
    const auto parent = config_path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }

    const nlohmann::json j{
        {"provider", provider_to_string(provider)},
        {"endpoint_url", endpoint_url},
        {"model", model},
        {"api_key", api_key},
        {"google_api_key", google_api_key},
        {"system_prompt", system_prompt},
        {"max_context_tokens", max_context_tokens},
        {"reserved_output_tokens", reserved_output_tokens},
        {"per_message_overhead_tokens", per_message_overhead_tokens},
        {"max_requests_per_minute", max_requests_per_minute},
        {"history_path", history_path.string()}
    };

    std::ofstream output(config_path, std::ios::trunc);
    if (!output.is_open()) {
        return false;
    }

    output << j.dump(2) << '\n';
    return output.good();
}

} // namespace flatchat
