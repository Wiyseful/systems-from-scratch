#include <array>
#include <cerrno>
#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>

#include "file_descriptor.h"
#include "net.h"
#include "rate_limiter.h"
#include <unordered_map>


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

        FileDescriptor watch_list(::epoll_create1(0));
        if (watch_list.get() < 0) {
            throw std::system_error(errno, std::generic_category(), "epoll_create1");
        }

        epoll_event event{};
        event.events = EPOLLIN;
        event.data.fd = server.get();

        if (::epoll_ctl(watch_list.get(), EPOLL_CTL_ADD, server.get(), &event) < 0) {
            throw std::system_error(errno, std::generic_category(), "epoll_ctl");
        }
        std::array<epoll_event, 64> ready{};
        std::unordered_map<int, FileDescriptor> clients;

        while (true) {
            const int ready_count = ::epoll_wait(watch_list.get(), ready.data(), ready.size(), -1);
            if (ready_count < 0) {
                if (errno == EINTR) continue;
                throw std::system_error(errno, std::generic_category(), "epoll_wait");
            }
            for (int i{0}; i < ready_count; ++i) {
                if (ready[i].data.fd == server.get()) {
                    FileDescriptor client{::accept(server.get(), nullptr, nullptr)};
                    if (client.get() < 0) continue;
                    const int client_fd = client.get();

                    event.data.fd = client_fd;
                    if (::epoll_ctl(watch_list.get(), EPOLL_CTL_ADD, client_fd, &event) < 0) {
                        throw std::system_error(errno, std::generic_category(), "epoll_ctl");
                    }
                    clients.emplace(client_fd, std::move(client));
                } else {
                    const int client_fd = ready[i].data.fd;

                    std::array<char, 1024> buffer{};
                    if (const ssize_t n = ::read(client_fd, buffer.data(), buffer.size()); n > 0) {
                        std::cout << std::string_view(buffer.data(), n);
                        const std::string_view response = bucket.allow() ? reply : error_429;
                        ::write(client_fd, response.data(), response.size());
                    }

                    clients.erase(client_fd);
                }
            }
        }


    }
    catch (const std::exception& e) {
        std::cerr << std::format("Error: {}\n", e.what());
        return 1;
    }
}
