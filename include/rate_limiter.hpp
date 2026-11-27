#pragma once

#include <chrono>
#include <cstddef>
#include <deque>

namespace flatchat {

// Enforces a sliding 60-second request-per-minute (RPM) cap using a steady clock.
class RateLimiter {
public:
    using clock_type = std::chrono::steady_clock;

    explicit RateLimiter(std::size_t max_requests_per_minute);

    void set_max_requests_per_minute(std::size_t max_requests_per_minute) noexcept;
    std::size_t max_requests_per_minute() const noexcept;

    // Returns true if a request can be sent right now and records the timestamp.
    bool try_acquire(clock_type::time_point now = clock_type::now());

    // Returns remaining wait duration before another request is permitted.
    clock_type::duration time_until_available(clock_type::time_point now = clock_type::now()) const;

private:
    void prune_expired(clock_type::time_point now) const;

    std::size_t max_rpm_ = 15;
    mutable std::deque<clock_type::time_point> timestamps_;
};

} // namespace flatchat
