#include "net.h"

#include <cerrno>
#include <charconv>
#include <format>
#include <netinet/in.h>
#include <stdexcept>
#include <sys/socket.h>
#include <system_error>
#include <fcntl.h>

int parse_port(std::string_view text) {
    int port{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);
    if (error != std::errc{} || end != text.data() + text.size() || port <= 0 || port > 65535) {
        throw std::invalid_argument(std::format("port must be a number from 1 to 65535, got \"{}\"", text));
    }
    return port;
}

FileDescriptor listen_on(int port) {
    FileDescriptor server{::socket(AF_INET, SOCK_STREAM, 0)};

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

    if (::listen(server.get(), SOMAXCONN) < 0) {
        throw std::system_error(errno, std::generic_category(), "listen");
    }

    return server;
}

void make_non_blocking(int fd) {
    if (::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK) < 0) {
        throw std::system_error(errno, std::generic_category(), "fcntl");
    }
}
