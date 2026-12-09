#include <array>
#include <cerrno>
#include <chrono>
#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>
#include <unordered_map>

#include "file_descriptor.h"
#include "net.h"
#include "rate_limiter.h"

struct Visitor {
    FileDescriptor client_fd_;
    std::string request_so_far_{};
    std::chrono::steady_clock::time_point last_active_{};
};

using Visitors = std::unordered_map<int, Visitor>;

constexpr auto quiet_limit = std::chrono::seconds(10);

void watch(int watch_list, int fd) {
    epoll_event signup{};
    signup.events = EPOLLIN;
    signup.data.fd = fd;
    if (::epoll_ctl(watch_list, EPOLL_CTL_ADD, fd, &signup) < 0) {
        throw std::system_error(errno, std::generic_category(), "epoll_ctl");
    }
}

void let_in_new_visitors(int server, int watch_list, Visitors& clients) {
    while (true) {
        FileDescriptor client{::accept4(server, nullptr, nullptr, SOCK_NONBLOCK)};
        if (client.get() < 0) break;
        const int client_fd = client.get();
        std::cout << std::format("Someone connected (fd {})\n", client_fd);

        watch(watch_list, client_fd);
        clients.emplace(client_fd, Visitor{std::move(client), {}, std::chrono::steady_clock::now()});
    }
}

void handle_visitor(int client_fd, Visitors& clients, TokenBucketRateLimiter& bucket,
                    std::string_view reply, std::string_view error_429) {
    Visitor& visitor = clients.at(client_fd);

    std::array<char, 1024> buffer{};
    if (const ssize_t n = ::read(client_fd, buffer.data(), buffer.size()); n > 0) {
        visitor.request_so_far_.append(buffer.data(), n);
        visitor.last_active_ = std::chrono::steady_clock::now();
        if (visitor.request_so_far_.find("\r\n\r\n") != std::string::npos) {
            std::cout << visitor.request_so_far_ << '\n';
            const std::string_view response = bucket.allow() ? reply : error_429;
            ::write(client_fd, response.data(), response.size());
            clients.erase(client_fd);
        }
    }
    else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
        clients.erase(client_fd);
    }
}

void drop_quiet_visitors(Visitors& clients) {
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(clients, [now](const auto& entry) {
        return now - entry.second.last_active_ > quiet_limit;
    });
}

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
        make_non_blocking(server.get());

        std::cout << std::format("Listening on port {}\n", port);

        TokenBucketRateLimiter bucket(5, 1);

        const FileDescriptor watch_list(::epoll_create1(0));
        if (watch_list.get() < 0) {
            throw std::system_error(errno, std::generic_category(), "epoll_create1");
        }
        watch(watch_list.get(), server.get());

        std::array<epoll_event, 64> ready_now{};
        Visitors clients;

        while (true) {
            const int ready_now_count = ::epoll_wait(watch_list.get(), ready_now.data(), ready_now.size(), 1000);
            if (ready_now_count < 0) {
                if (errno == EINTR) continue;
                throw std::system_error(errno, std::generic_category(), "epoll_wait");
            }
            for (int i{0}; i < ready_now_count; ++i) {
                if (ready_now[i].data.fd == server.get()) {
                    let_in_new_visitors(server.get(), watch_list.get(), clients);
                } else {
                    handle_visitor(ready_now[i].data.fd, clients, bucket, reply, error_429);
                }
            }
            drop_quiet_visitors(clients);
        }
    }
    catch (const std::exception& e) {
        std::cerr << std::format("Error: {}\n", e.what());
        return 1;
    }
}
