#include "context_window.hpp"

#include <algorithm>

namespace flatchat {

ContextWindowBuilder::ContextWindowBuilder(ContextBudget budget)
    : budget_(budget) {}

std::size_t ContextWindowBuilder::estimate_tokens(std::string_view text) noexcept {
    if (text.empty()) {
        return 0;
    }
    // Conservative UTF-8 byte-based heuristic (~3.5 chars/token on average).
    const std::size_t bytes = text.size();
    return (bytes * 2 + 6) / 7;
}

ContextSelection ContextWindowBuilder::build(const std::vector<ChatMessage>& history,
                                             std::string_view system_prompt) const {
    ContextSelection result;

    const std::size_t usable_budget =
        (budget_.max_context_tokens > budget_.reserved_output_tokens)
            ? (budget_.max_context_tokens - budget_.reserved_output_tokens)
            : 0;

    result.available_tokens = usable_budget;

    std::size_t used = 0;
    std::vector<ChatMessage> selected_reversed;
    selected_reversed.reserve(history.size() + 1);

    // Walk backward from newest to oldest so oldest turns drop out of the context window.
    std::size_t included_history = 0;
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        if (it->role == "system") {
            continue;
        }

        const std::size_t msg_tokens =
            (it->estimated_tokens > 0 ? it->estimated_tokens : estimate_tokens(it->content)) +
            budget_.per_message_overhead_tokens;

        if (used + msg_tokens > usable_budget) {
            break;
        }

        used += msg_tokens;
        selected_reversed.push_back(*it);
        ++included_history;
    }

    // Count non-system history messages that did not fit into the active window.
    std::size_t total_non_system = 0;
    for (const auto& msg : history) {
        if (msg.role != "system") {
            ++total_non_system;
        }
    }
    result.dropped_messages =
        (total_non_system > included_history) ? (total_non_system - included_history) : 0;

    // Include system prompt if space remains.
    if (!system_prompt.empty()) {
        const std::size_t sys_tokens =
            estimate_tokens(system_prompt) + budget_.per_message_overhead_tokens;
        if (used + sys_tokens <= usable_budget) {
            ChatMessage sys_msg;
            sys_msg.role = "system";
            sys_msg.content = std::string(system_prompt);
            sys_msg.estimated_tokens = sys_tokens;
            selected_reversed.push_back(std::move(sys_msg));
            used += sys_tokens;
        }
    }

    std::reverse(selected_reversed.begin(), selected_reversed.end());
    result.messages = std::move(selected_reversed);
    result.used_tokens = used;

    return result;
}

const ContextBudget& ContextWindowBuilder::budget() const noexcept {
    return budget_;
}

void ContextWindowBuilder::set_budget(ContextBudget budget) noexcept {
    budget_ = budget;
}

} // namespace flatchat
