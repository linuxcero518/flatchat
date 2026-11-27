#include "chat_history.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fstream>
#include <nlohmann/json.hpp>

namespace flatchat {

namespace {

std::int64_t current_unix_timestamp() {
    const auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

std::string generate_conversation_id() {
    const auto now_us = std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now().time_since_epoch())
                            .count();
    return "chat_" + std::to_string(current_unix_timestamp()) + "_" +
           std::to_string(now_us % 1000000);
}

bool is_jsonl_filename(const std::filesystem::path& path) {
    return path.extension() == ".jsonl";
}

} // namespace

std::filesystem::path ChatHistory::normalize_base_dir(std::filesystem::path path) {
    while (!path.empty() && path.filename() == ".") {
        path = path.parent_path();
    }
    if (!path.empty() &&
        (path.filename() == "history.jsonl" || path.extension() == ".jsonl") &&
        path.has_parent_path()) {
        return path.parent_path();
    }
    return path;
}

ChatHistory::ChatHistory(std::filesystem::path storage_dir)
    : storage_dir_(normalize_base_dir(std::move(storage_dir))) {}

bool ChatHistory::ensure_storage_dir() const {
    if (storage_dir_.empty()) {
        last_error_ = "Storage directory path is empty.";
        return false;
    }

    std::error_code ec;
    if (std::filesystem::exists(storage_dir_, ec)) {
        if (!std::filesystem::is_directory(storage_dir_, ec)) {
            last_error_ = "Path exists as a file, not a directory: " + storage_dir_.string();
            return false;
        }
        return true;
    }

    if (!std::filesystem::create_directories(storage_dir_, ec) && ec) {
        last_error_ = "Failed to create directory " + storage_dir_.string() + ": " + ec.message();
        return false;
    }

    return true;
}

std::filesystem::path ChatHistory::index_path() const {
    return storage_dir_ / "conversations.json";
}

std::filesystem::path ChatHistory::conversation_file_path(const std::string& conversation_id) const {
    return storage_dir_ / (conversation_id + ".jsonl");
}

std::filesystem::path ChatHistory::active_history_path() const {
    return conversation_file_path(active_id_);
}

const std::string& ChatHistory::last_error() const noexcept {
    return last_error_;
}

std::string ChatHistory::sanitize_title(const std::string& raw_title) {
    std::string cleaned = raw_title;
    cleaned.erase(
        std::remove_if(cleaned.begin(), cleaned.end(), [](char ch) {
            return ch == '\r' || ch == '\n' || ch == '"' || ch == '\'';
        }),
        cleaned.end());

    const auto first = cleaned.find_first_not_of(" \t:.-");
    if (first == std::string::npos) {
        return "New chat";
    }
    const auto last = cleaned.find_last_not_of(" \t:.-");
    cleaned = cleaned.substr(first, last - first + 1);

    if (cleaned.size() > 60) {
        cleaned.resize(60);
        const auto space = cleaned.find_last_of(' ');
        if (space != std::string::npos && space > 12) {
            cleaned.resize(space);
        }
    }

    return cleaned.empty() ? "New chat" : cleaned;
}

bool ChatHistory::load() {
    conversations_.clear();
    messages_.clear();
    active_id_.clear();
    last_error_.clear();

    if (!ensure_storage_dir()) {
        return false;
    }

    std::error_code ec;
    if (std::filesystem::exists(index_path(), ec) &&
        std::filesystem::is_regular_file(index_path(), ec)) {
        std::ifstream input(index_path());
        if (input.is_open()) {
            try {
                nlohmann::json j;
                input >> j;
                active_id_ = j.value("active_id", "");

                if (j.contains("conversations") && j["conversations"].is_array()) {
                    for (const auto& item : j["conversations"]) {
                        ConversationSummary conv;
                        conv.id = item.value("id", "");
                        conv.title = item.value("title", "New chat");
                        conv.updated_at = item.value("updated_at", std::int64_t{0});
                        conv.title_generated = item.value("title_generated", false);
                        if (!conv.id.empty()) {
                            conversations_.push_back(std::move(conv));
                        }
                    }
                }
            } catch (const nlohmann::json::exception&) {
                conversations_.clear();
            }
        }
    }

    if (conversations_.empty()) {
        create_conversation("New chat");
        return true;
    }

    const bool has_active = std::any_of(
        conversations_.begin(),
        conversations_.end(),
        [this](const ConversationSummary& c) { return c.id == active_id_; });

    if (!has_active) {
        active_id_ = conversations_.front().id;
    }

    return load_messages_for(active_id_);
}

std::string ChatHistory::create_conversation(const std::string& initial_title) {
    if (!ensure_storage_dir()) {
        return {};
    }

    ConversationSummary conv;
    conv.id = generate_conversation_id();
    conv.title = sanitize_title(initial_title);
    conv.updated_at = current_unix_timestamp();
    conv.title_generated = false;

    const std::filesystem::path conv_path = conversation_file_path(conv.id);
    std::error_code ec;
    if (std::filesystem::exists(conv_path, ec) && std::filesystem::is_directory(conv_path, ec)) {
        last_error_ = "Target JSONL path is a directory: " + conv_path.string();
        return {};
    }

    errno = 0;
    std::ofstream out(conv_path, std::ios::trunc);
    if (!out.is_open()) {
        last_error_ = "open(" + conv_path.string() + "): " + std::strerror(errno);
        return {};
    }
    out.flush();

    active_id_ = conv.id;
    messages_.clear();
    conversations_.insert(conversations_.begin(), conv);
    save_index();

    return active_id_;
}

bool ChatHistory::select_conversation(const std::string& conversation_id) {
    const bool exists = std::any_of(
        conversations_.begin(),
        conversations_.end(),
        [&conversation_id](const ConversationSummary& c) { return c.id == conversation_id; });

    if (!exists) {
        return false;
    }

    active_id_ = conversation_id;
    save_index();
    return load_messages_for(active_id_);
}

bool ChatHistory::set_conversation_title(const std::string& conversation_id,
                                         const std::string& title,
                                         bool mark_generated) {
    for (auto& conv : conversations_) {
        if (conv.id == conversation_id) {
            conv.title = sanitize_title(title);
            conv.updated_at = current_unix_timestamp();
            if (mark_generated) {
                conv.title_generated = true;
            }
            return save_index();
        }
    }
    return false;
}

bool ChatHistory::load_messages_for(const std::string& conversation_id) {
    messages_.clear();

    const std::filesystem::path path = conversation_file_path(conversation_id);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
        return true;
    }

    std::ifstream input(path);
    if (!input.is_open()) {
        return false;
    }

    std::string line;
    while (std::getline(input, line)) {
        if (line.empty()) {
            continue;
        }

        try {
            const auto j = nlohmann::json::parse(line);
            ChatMessage msg;
            msg.role = j.value("role", "user");
            msg.content = j.value("content", "");
            msg.timestamp_unix = j.value("timestamp_unix", std::int64_t{0});
            msg.estimated_tokens = j.value("estimated_tokens", std::size_t{0});
            messages_.push_back(std::move(msg));
        } catch (const nlohmann::json::exception&) {
            continue;
        }
    }

    return true;
}

bool ChatHistory::append(const ChatMessage& message) {
    last_error_.clear();

    if (!ensure_storage_dir()) {
        return false;
    }

    if (active_id_.empty()) {
        if (create_conversation("New chat").empty()) {
            return false;
        }
    }

    ChatMessage entry = message;
    if (entry.timestamp_unix == 0) {
        entry.timestamp_unix = current_unix_timestamp();
    }

    const nlohmann::json j{
        {"role", entry.role},
        {"content", entry.content},
        {"timestamp_unix", entry.timestamp_unix},
        {"estimated_tokens", entry.estimated_tokens}
    };

    const std::filesystem::path target_file = conversation_file_path(active_id_);
    std::error_code ec;
    if (std::filesystem::exists(target_file, ec) &&
        std::filesystem::is_directory(target_file, ec)) {
        last_error_ = "Cannot write JSONL because a directory exists at: " + target_file.string();
        return false;
    }

    errno = 0;
    std::ofstream output(target_file, std::ios::app);
    if (!output.is_open()) {
        last_error_ = "open(" + target_file.string() + "): " + std::strerror(errno);
        return false;
    }

    errno = 0;
    output << j.dump() << '\n';
    output.flush();
    if (!output.good()) {
        last_error_ = "write(" + target_file.string() + "): " + std::strerror(errno);
        return false;
    }

    messages_.push_back(std::move(entry));

    for (auto& conv : conversations_) {
        if (conv.id == active_id_) {
            conv.updated_at = current_unix_timestamp();
            break;
        }
    }
    save_index();

    return true;
}

bool ChatHistory::clear() {
    if (active_id_.empty()) {
        return true;
    }

    messages_.clear();
    const std::filesystem::path target_file = conversation_file_path(active_id_);
    std::ofstream output(target_file, std::ios::trunc);
    if (output.is_open()) {
        output.flush();
    }
    for (auto& conv : conversations_) {
        if (conv.id == active_id_) {
            conv.title = "New chat";
            conv.title_generated = false;
            conv.updated_at = current_unix_timestamp();
            break;
        }
    }
    save_index();
    return output.is_open() && output.good();
}

bool ChatHistory::clear_all() {
    if (!ensure_storage_dir()) {
        return false;
    }

    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(storage_dir_, ec)) {
        const auto filename = entry.path().filename();
        if (filename == "conversations.json" || is_jsonl_filename(filename)) {
            std::filesystem::remove_all(entry.path(), ec);
        }
    }

    conversations_.clear();
    messages_.clear();
    active_id_.clear();
    create_conversation("New chat");
    return true;
}

bool ChatHistory::save_index() const {
    if (!ensure_storage_dir()) {
        return false;
    }

    nlohmann::json conv_array = nlohmann::json::array();
    for (const auto& conv : conversations_) {
        conv_array.push_back({
            {"id", conv.id},
            {"title", conv.title},
            {"updated_at", conv.updated_at},
            {"title_generated", conv.title_generated}
        });
    }

    const nlohmann::json root{
        {"active_id", active_id_},
        {"conversations", std::move(conv_array)}
    };

    errno = 0;
    std::ofstream output(index_path(), std::ios::trunc);
    if (!output.is_open()) {
        last_error_ = "open(" + index_path().string() + "): " + std::strerror(errno);
        return false;
    }

    output << root.dump(2) << '\n';
    output.flush();
    if (!output.good()) {
        last_error_ = "write(" + index_path().string() + "): " + std::strerror(errno);
        return false;
    }
    return true;
}

const std::string& ChatHistory::active_conversation_id() const noexcept {
    return active_id_;
}

const std::vector<ConversationSummary>& ChatHistory::conversations() const noexcept {
    return conversations_;
}

const std::vector<ChatMessage>& ChatHistory::messages() const noexcept {
    return messages_;
}

} // namespace flatchat
