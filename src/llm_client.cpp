#include "llm_client.hpp"

#include <curl/curl.h>
#include <memory>
#include <nlohmann/json.hpp>

namespace flatchat {

namespace {

struct CurlHandleDeleter {
    void operator()(CURL* handle) const noexcept {
        if (handle != nullptr) {
            curl_easy_cleanup(handle);
        }
    }
};

struct CurlSlistDeleter {
    void operator()(curl_slist* list) const noexcept {
        if (list != nullptr) {
            curl_slist_free_all(list);
        }
    }
};

using UniqueCurlHandle = std::unique_ptr<CURL, CurlHandleDeleter>;
using UniqueCurlSlist = std::unique_ptr<curl_slist, CurlSlistDeleter>;

std::size_t write_callback(char* ptr, std::size_t size, std::size_t nmemb, void* userdata) {
    const std::size_t total_bytes = size * nmemb;
    auto* buffer = static_cast<std::string*>(userdata);
    buffer->append(ptr, total_bytes);
    return total_bytes;
}

std::string extract_api_error(const std::string& raw_body, long http_status) {
    try {
        const auto j = nlohmann::json::parse(raw_body);
        if (j.contains("error")) {
            if (j["error"].is_object() && j["error"].contains("message") &&
                j["error"]["message"].is_string()) {
                return j["error"]["message"].get<std::string>();
            }
            if (j["error"].is_string()) {
                return j["error"].get<std::string>();
            }
        }
    } catch (const nlohmann::json::exception&) {
        // Fall through to generic HTTP error description.
    }

    if (!raw_body.empty()) {
        return "HTTP " + std::to_string(http_status) + ": " + raw_body;
    }
    return "HTTP request failed with status " + std::to_string(http_status);
}

} // namespace

LlmResponse LlmClient::send_chat_completion(
    const AppConfig& config,
    const std::vector<ChatMessage>& context_messages) const {
    LlmResponse result;

    if (config.endpoint_url.empty()) {
        result.error_message = "Endpoint URL is empty.";
        return result;
    }

    if (config.model.empty()) {
        result.error_message = "Model name is empty.";
        return result;
    }

    nlohmann::json messages_json = nlohmann::json::array();
    for (const auto& msg : context_messages) {
        messages_json.push_back({
            {"role", msg.role},
            {"content", msg.content}
        });
    }

    nlohmann::json payload{
        {"model", config.model},
        {"messages", std::move(messages_json)},
        {"stream", false}
    };

    if (config.reserved_output_tokens > 0) {
        payload["max_tokens"] = config.reserved_output_tokens;
    }

    const std::string request_body = payload.dump();

    UniqueCurlHandle curl(curl_easy_init());
    if (!curl) {
        result.error_message = "Failed to initialize libcurl handle.";
        return result;
    }

    curl_slist* raw_headers = nullptr;
    raw_headers = curl_slist_append(raw_headers, "Content-Type: application/json");
    raw_headers = curl_slist_append(raw_headers, "Accept: application/json");
    if (!config.api_key.empty()) {
        const std::string auth_header = "Authorization: Bearer " + config.api_key;
        raw_headers = curl_slist_append(raw_headers, auth_header.c_str());
    }
    UniqueCurlSlist headers(raw_headers);

    std::string response_body;
    char error_buffer[CURL_ERROR_SIZE] = {0};

    curl_easy_setopt(curl.get(), CURLOPT_URL, config.endpoint_url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, request_body.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(request_body.size()));
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, &write_callback);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response_body);
    curl_easy_setopt(curl.get(), CURLOPT_ERRORBUFFER, error_buffer);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 90L);
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "flatchat/0.1.0");

    const CURLcode perform_code = curl_easy_perform(curl.get());
    if (perform_code != CURLE_OK) {
        if (error_buffer[0] != '\0') {
            result.error_message = error_buffer;
        } else {
            result.error_message = curl_easy_strerror(perform_code);
        }
        return result;
    }

    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &result.http_status);

    if (result.http_status < 200 || result.http_status >= 300) {
        result.error_message = extract_api_error(response_body, result.http_status);
        return result;
    }

    try {
        const auto response_json = nlohmann::json::parse(response_body);

        if (response_json.contains("usage") && response_json["usage"].is_object()) {
            const auto& usage = response_json["usage"];
            result.prompt_tokens = usage.value("prompt_tokens", std::size_t{0});
            result.completion_tokens = usage.value("completion_tokens", std::size_t{0});
        }

        if (!response_json.contains("choices") || !response_json["choices"].is_array() ||
            response_json["choices"].empty()) {
            result.error_message = "API response did not contain any choices.";
            return result;
        }

        const auto& first_choice = response_json["choices"][0];
        if (!first_choice.contains("message") || !first_choice["message"].is_object() ||
            !first_choice["message"].contains("content") ||
            !first_choice["message"]["content"].is_string()) {
            result.error_message = "API response choice did not contain message content.";
            return result;
        }

        result.assistant_text = first_choice["message"]["content"].get<std::string>();
        result.ok = true;
        return result;
    } catch (const nlohmann::json::exception& ex) {
        result.error_message = std::string("Failed to parse JSON response: ") + ex.what();
        return result;
    }
}

} // namespace flatchat
