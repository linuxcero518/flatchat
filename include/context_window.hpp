#pragma once

#include "chat_history.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace flatchat {

// Configures token budgets for building a single LLM request payload.
struct ContextBudget {
    std::size_t max_context_tokens = 8192;
    std::size_t reserved_output_tokens = 1024;
    std::size_t per_message_overhead_tokens = 4;
};

// Output summary for inspecting context window selection and token usage.
struct ContextSelection {
    std::vector<ChatMessage> messages;
    std::size_t used_tokens = 0;
    std::size_t available_tokens = 0;
    std::size_t dropped_messages = 0;
};

// Estimates token counts and builds a sliding-window slice from full history.
class ContextWindowBuilder {
public:
    explicit ContextWindowBuilder(ContextBudget budget);

    // Heuristic token estimator tuned for lightweight local operation.
    static std::size_t estimate_tokens(std::string_view text) noexcept;

    // Selects system prompt plus newest messages that fit within the token budget.
    ContextSelection build(const std::vector<ChatMessage>& history,
                           std::string_view system_prompt) const;

    const ContextBudget& budget() const noexcept;
    void set_budget(ContextBudget budget) noexcept;

private:
    ContextBudget budget_;
};

} // namespace flatchat
