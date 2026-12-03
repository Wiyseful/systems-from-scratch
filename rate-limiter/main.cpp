#include <iostream>
#include <thread>

#include "rate_limiter.h"

int main() {
    TokenBucketRateLimiter bucket(5, 1);
    FixedWindowRateLimiter limiter(5, 1);

    for (int i{0}; i <= 100000; ++i) {
        std::cout << "request " << i << (limiter.allow() ? ": allowed" : ": denied") << '\n';
    }

    return 0;
}
