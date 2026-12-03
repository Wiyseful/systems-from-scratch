#include <iostream>
#include <thread>

#include "rate_limiter.h"

int main() {
    RateLimiter bucket(5, 1);

    for (int i{1}; i <= 7; ++i) {
        std::cout << "request: " << i << ": " << (bucket.allow() ? "allowed" : "rejected") << '\n';
    }

    std::cout << "Waiting 3 seconds..." << '\n';
    std::this_thread::sleep_for(std::chrono::seconds(3));

    for (int i{8}; i <= 1000; ++i) {
        std::cout << "request " << i << ": " << (bucket.allow() ? "allowed" : "rejected") << '\n';
    }

    return 0;
}
