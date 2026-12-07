#include <array>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <format>
#include <iostream>
#include <mutex>
#include <queue>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/time.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include "file_descriptor.h"
#include "net.h"
#include "rate_limiter.h"

struct Job {
    FileDescriptor fd_;
    std::string_view response;
};


void handle_client(const FileDescriptor& client, std::string_view response) {
    static std::atomic<int> connection_count{0};
    const int count = ++connection_count;
    std::cout << count << (count == 1 ? " person has connected" : " people have connected") << '\n';
    std::array<char, 1024> buffer{};
    if (ssize_t n = ::read(client.get(), buffer.data(), buffer.size()); n > 0) {
        std::cout << std::string_view(buffer.data(), n);
        ::write(client.get(), response.data(), response.size());
    }
}

class ThreadPool {
private:
    std::mutex lock_;
    std::vector<std::thread> thread_container_{};
    std::queue<Job> fd_queue_{};
    std::condition_variable alert_;

public:
    explicit ThreadPool(int max_capacity) : thread_container_() {
        for (int i{0}; i < max_capacity; ++i) {
            thread_container_.emplace_back(&ThreadPool::worker_loop, this);
        }
    }

    void worker_loop() {
        while (true) {
            std::unique_lock<std::mutex> guard(lock_);
            alert_.wait(guard, [this] {return !fd_queue_.empty(); });
            Job front_client = std::move(fd_queue_.front());
            fd_queue_.pop();
            guard.unlock();
            handle_client(front_client.fd_, front_client.response);
        }
    }

    void add(Job request) {
        std::unique_lock<std::mutex> guard(lock_);
        this->fd_queue_.push(std::move(request));
        guard.unlock();
        alert_.notify_one();
    }

};

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << std::format("usage: {} <port> <name>\n", argv[0]);
        return 1;
    }

    try {
        const int port = parse_port(argv[1]);
        const std::string_view name = argv[2];

        const std::string body = std::format("Your connection with {} has finished.\n", name);
        const std::string reply = std::format(
            "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",
            body.size(), body);

        constexpr std::string_view limited = "Too many requests\n";
        const std::string error_429 = std::format(
            "HTTP/1.1 429 Too Many Requests\r\nContent-Length: {}\r\nRetry-After: 1\r\nConnection: close\r\n\r\n{}",
            limited.size(), limited);

        const FileDescriptor server = listen_on(port);

        std::cout << std::format("Listening on port {}\n", port);

        TokenBucketRateLimiter bucket(5, 1);
        ThreadPool pool(4);

        while (true) {
            FileDescriptor client{::accept(server.get(), nullptr, nullptr)};

            if (client.get() < 0) continue;

            timeval timeout{};
            timeout.tv_sec = 5;

            if (::setsockopt(client.get(), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
                std::cerr << std::format("setsockopt SO_RCVTIMEO: {}\n", std::generic_category().message(errno));
                continue;
            }

            const std::string_view res = bucket.allow() ? reply : error_429;
            pool.add(Job{std::move(client), res});
        }
    }
    catch (const std::exception& e) {
        std::cerr << std::format("Error: {}\n", e.what());
        return 1;
    }
}
