#include "rate_limiter.h"

#include <algorithm>

bool RateLimiter::allow() {
    auto now = std::chrono::steady_clock::now();
    double seconds_passed = std::chrono::duration<double>(now - last_updated_).count();

    current_size_ = std::min(current_size_ + seconds_passed * refill_speed_, max_capacity_);
    last_updated_ = now;

    if (current_size_ >= 1) {
        current_size_ -= 1;
        return true;
    }
    return false;
}