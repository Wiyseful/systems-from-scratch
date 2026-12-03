#include "rate_limiter.h"

#include <algorithm>

bool TokenBucketRateLimiter::allow() {
    auto now = std::chrono::steady_clock::now();
    double seconds_passed = std::chrono::duration<double>(now - last_updated_).count();

    current_size_ = std::min((current_size_ + (seconds_passed * refill_speed_)), max_capacity_);
    last_updated_ = now;

    if (current_size_ >= 1) {
        current_size_ -= 1;
        return true;
    }
    return false;
}


bool FixedWindowRateLimiter::allow() {
    auto now = std::chrono::steady_clock::now();
    auto seconds_passed = std::chrono::duration<double>(now - window_start_).count();

    if (seconds_passed >= window_duration_) {
        current_size_ = 0;
        window_start_ = now;
    }
    if (current_size_ < max_capacity_) {
        current_size_++;
        return true;
    }
    return false;
}

bool SlidingWindowRateLimiter::allow() {
    auto now = std::chrono::steady_clock::now();

    while (!time_stamps_.empty() &&
           std::chrono::duration<double>(now - time_stamps_.front()).count() >= window_length_) {
        time_stamps_.pop_front();
    }

    if (time_stamps_.size() < max_capacity_) {
        time_stamps_.push_back(now);
        return true;
    }
    return false;
}