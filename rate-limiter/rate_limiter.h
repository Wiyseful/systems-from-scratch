#pragma once

#include <cstddef>
#include <chrono>

class TokenRateLimiter {
private:
    double max_capacity_{};
    double refill_speed_{};
    double current_size_{max_capacity_};
    std::chrono::steady_clock::time_point last_updated_{std::chrono::steady_clock::now()};

public:
    explicit TokenRateLimiter(double max_capacity, double refill_speed)
    : max_capacity_(max_capacity), refill_speed_(refill_speed) {}
    bool allow();
};


class FixedWindowRateLimiter {
private:
    double max_capacity_{};
    double window_duration_{};
    double current_size_{0};
    std::chrono::steady_clock::time_point window_start_{std::chrono::steady_clock::now()};

public:
    explicit FixedWindowRateLimiter(double max_capacity, double window_duration)
    : max_capacity_(max_capacity), window_duration_(window_duration) {}
    bool allow();
};