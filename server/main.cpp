#include <array>
#include <atomic>
#include <charconv>
#include <cerrno>
#include <condition_variable>
#include <format>
#include <iostream>
#include <queue>
#include <netinet/in.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/time.h>
#include <system_error>
#include <unistd.h>
#include <utility>
#include "rate_limiter.h"
#include <sys/wait.h>
#include <thread>
#include <mutex>
#include <vector>


class FileDescriptor {
public:
    explicit FileDescriptor(int fd) : fd_(fd) {}

    ~FileDescriptor() {
        if (fd_ >= 0) ::close(fd_);
    }

    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;

    FileDescriptor(FileDescriptor&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}

    FileDescriptor& operator=(FileDescriptor&& other) noexcept {
        if (this != &other) {
            if (fd_ >= 0) ::close(fd_);
            fd_ = std::exchange(other.fd_, -1);
        }
        return *this;
    }

    int get() const noexcept { return fd_; }

private:
    int fd_;
};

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
        const std::string_view port_text = argv[1];
        int port{};
        const auto [end, error] = std::from_chars(port_text.data(), port_text.data() + port_text.size(), port);
        if (error != std::errc{} || end != port_text.data() + port_text.size() || port <= 0 || port > 65535) {
            throw std::invalid_argument(std::format("port must be a number from 1 to 65535, got \"{}\"", port_text));
        }
        const std::string_view name = argv[2];

        const std::string body = std::format("Your connection with {} has finished.\n", name);
        const std::string reply = std::format(
            "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",
            body.size(), body);

        constexpr std::string_view limited = "Too many requests\n";
        const std::string error_429 = std::format(
            "HTTP/1.1 429 Too Many Requests\r\nContent-Length: {}\r\nRetry-After: 1\r\nConnection: close\r\n\r\n{}",
            limited.size(), limited);

        const FileDescriptor server{::socket(AF_INET, SOCK_STREAM, 0)};

        if (server.get() < 0) {
            throw std::system_error(errno, std::generic_category(), "socket");
        }

        constexpr int yes = 1;
        if (::setsockopt(server.get(), SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) < 0) {
            throw std::system_error(errno, std::generic_category(), "setsockopt");
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = htonl(INADDR_ANY);

        if (::bind(server.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
            throw std::system_error(errno, std::generic_category(), "bind");
        }

        if (::listen(server.get(), 10) < 0) {
            throw std::system_error(errno, std::generic_category(), "listen");
        }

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

