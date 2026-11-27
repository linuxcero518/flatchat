#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace flatchat {

// Represents a single message stored in the persistent local history.
struct ChatMessage {
    std::string role;
    std::string content;
    std::int64_t timestamp_unix = 0;
    std::size_t estimated_tokens = 0;
};

// Metadata entry shown in the history drawer list.
struct ConversationSummary {
    std::string id;
    std::string title;
    std::int64_t updated_at = 0;
    bool title_generated = false;
};

// Manages multiple local conversations inside the base directory using JSONL logs.
class ChatHistory {
public:
    explicit ChatHistory(std::filesystem::path storage_dir);

    // Loads conversation index and active conversation messages from disk.
    bool load();

    // Creates and switches to a new conversation with a default placeholder title.
    std::string create_conversation(const std::string& initial_title = "New chat");

    // Switches active conversation by id and loads its messages from disk.
    bool select_conversation(const std::string& conversation_id);

    // Updates and persists the AI-generated title for a conversation.
    bool set_conversation_title(const std::string& conversation_id,
                              const std::string& title,
                              bool mark_generated = true);

    // Appends a message to the active conversation and persists it as JSONL.
    bool append(const ChatMessage& message);

    // Clears messages of the active conversation on disk.
    bool clear();

    // Deletes conversation files in the base directory and resets to a fresh empty chat.
    bool clear_all();

    const std::string& active_conversation_id() const noexcept;
    const std::vector<ConversationSummary>& conversations() const noexcept;
    const std::vector<ChatMessage>& messages() const noexcept;
    std::filesystem::path active_history_path() const;
    const std::string& last_error() const noexcept;

private:
    static std::filesystem::path normalize_base_dir(std::filesystem::path path);
    bool ensure_storage_dir() const;
    std::filesystem::path index_path() const;
    std::filesystem::path conversation_file_path(const std::string& conversation_id) const;
    bool save_index() const;
    bool load_messages_for(const std::string& conversation_id);
    static std::string sanitize_title(const std::string& raw_title);

    std::filesystem::path storage_dir_;
    std::string active_id_;
    std::vector<ConversationSummary> conversations_;
    std::vector<ChatMessage> messages_;
    mutable std::string last_error_;
};

} // namespace flatchat
