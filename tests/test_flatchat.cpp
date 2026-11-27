#include "chat_history.hpp"
#include "context_window.hpp"
#include "rate_limiter.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

static void test_chat_history_persistence_and_conversations() {
    const fs::path temp_dir = fs::temp_directory_path() / "flatchat_test_history";
    std::error_code ec;
    fs::remove_all(temp_dir, ec);

    flatchat::ChatHistory history(temp_dir);
    assert(history.load());
    assert(!history.active_conversation_id().empty());
    assert(history.conversations().size() == 1);

    flatchat::ChatMessage m1{"user", "Hello C++20", 1700000001, 4};
    flatchat::ChatMessage m2{"assistant", "Hi there!", 1700000002, 3};
    assert(history.append(m1));
    assert(history.append(m2));
    assert(history.messages().size() == 2);

    const std::string first_id = history.active_conversation_id();
    assert(history.set_conversation_title(first_id, "C++20 Greeting", true));

    const std::string second_id = history.create_conversation("Second chat");
    assert(!second_id.empty());
    assert(history.active_conversation_id() == second_id);
    assert(history.messages().empty());

    flatchat::ChatHistory reloaded(temp_dir);
    assert(reloaded.load());
    assert(reloaded.conversations().size() == 2);
    assert(reloaded.select_conversation(first_id));
    assert(reloaded.messages().size() == 2);
    assert(reloaded.messages()[0].content == "Hello C++20");

    assert(reloaded.clear_all());
    fs::remove_all(temp_dir, ec);
}

static void test_chat_history_normalizes_jsonl_path_to_parent() {
    const fs::path base_dir = fs::temp_directory_path() / "flatchat_test_base";
    std::error_code ec;
    fs::remove_all(base_dir, ec);
    fs::create_directories(base_dir, ec);

    const fs::path passed_file_path = base_dir / "history.jsonl";
    flatchat::ChatHistory history(passed_file_path);
    assert(history.load());
    assert(history.append(flatchat::ChatMessage{"user", "Test entry", 1700000010, 3}));

    assert(fs::exists(base_dir / "conversations.json", ec));
    assert(!fs::exists(base_dir / "history.jsonl", ec));

    fs::remove_all(base_dir, ec);
}

static void test_context_window_and_rate_limiter() {
    flatchat::ContextWindowBuilder builder(flatchat::ContextBudget{40, 10, 2});
    std::vector<flatchat::ChatMessage> msgs{
        {"user", std::string(120, 'a'), 1, 30},
        {"assistant", std::string(120, 'b'), 2, 30},
        {"user", "Short prompt", 3, 4}
    };

    const auto sel = builder.build(msgs, "System rule");
    assert(sel.available_tokens == 30);
    assert(sel.dropped_messages >= 1);
    assert(!sel.messages.empty());
    assert(sel.messages.back().content == "Short prompt");

    flatchat::RateLimiter limiter(2);
    assert(limiter.try_acquire());
    assert(limiter.try_acquire());
    assert(!limiter.try_acquire());
}

int main() {
    test_chat_history_persistence_and_conversations();
    test_chat_history_normalizes_jsonl_path_to_parent();
    test_context_window_and_rate_limiter();
    std::cout << "All flatchat unit tests passed.\n";
    return 0;
}
