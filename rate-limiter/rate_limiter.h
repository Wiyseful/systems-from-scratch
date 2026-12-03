#pragma once

#include <cstddef>
#include <chrono>

class RateLimiter {
private:
    double max_capacity_{};
    double refill_speed_{};
    double current_size_{max_capacity_};
    std::chrono::steady_clock::time_point last_updated_{std::chrono::steady_clock::now()};

public:
    explicit RateLimiter(double max_capacity, double refill_speed)
    : max_capacity_(max_capacity), refill_speed_(refill_speed) {}

    bool allow();
};