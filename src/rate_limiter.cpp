#include "rate_limiter.hpp"

namespace flatchat {

namespace {

constexpr auto kWindowDuration = std::chrono::seconds(60);

} // namespace

RateLimiter::RateLimiter(std::size_t max_requests_per_minute)
    : max_rpm_(max_requests_per_minute) {}

void RateLimiter::set_max_requests_per_minute(std::size_t max_requests_per_minute) noexcept {
    max_rpm_ = max_requests_per_minute;
}

std::size_t RateLimiter::max_requests_per_minute() const noexcept {
    return max_rpm_;
}

void RateLimiter::prune_expired(clock_type::time_point now) const {
    while (!timestamps_.empty() && (now - timestamps_.front()) >= kWindowDuration) {
        timestamps_.pop_front();
    }
}

bool RateLimiter::try_acquire(clock_type::time_point now) {
    prune_expired(now);

    if (max_rpm_ == 0) {
        return false;
    }

    if (timestamps_.size() >= max_rpm_) {
        return false;
    }

    timestamps_.push_back(now);
    return true;
}

RateLimiter::clock_type::duration RateLimiter::time_until_available(
    clock_type::time_point now) const {
    prune_expired(now);

    if (max_rpm_ == 0 || timestamps_.size() < max_rpm_ || timestamps_.empty()) {
        return clock_type::duration::zero();
    }

    const auto elapsed = now - timestamps_.front();
    if (elapsed >= kWindowDuration) {
        return clock_type::duration::zero();
    }

    return kWindowDuration - elapsed;
}

} // namespace flatchat
