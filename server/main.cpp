#include <cstdio>
#include <iostream>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string>
#include "../rate-limiter/rate_limiter.h"

int main(int argc, char* argv[]) {

    TokenRateLimiter bucket(10, 1);

    if (argc < 3) {
        std::cerr << "usage: " << argv[0] << " <port> <name>\n";
        return 1;
    }

    int port = std::stoi(argv[1]);
    std::string name = argv[2];
    std::string message = "Hello from " + name + "!\n";
    std::string reply = "HTTP/1.1 200 OK\r\n"
                        "Content-Length: " + std::to_string(message.size()) + "\r\n"
                        "\r\n" + message;

    std::string limited_message = "Too many requests\n";
    std::string error_429 = "HTTP/1.1 429 Too Many Requests\r\n"
                            "Content-Length: " + std::to_string(limited_message.size()) + "\r\n"
                            "Retry-After: 1\r\n"
                            "\r\n" + limited_message;

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

    std::cout << "socket created" << '\n';

    int yes = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) < 0) {
        perror("setsockopt");
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(server_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        perror("bind");
        return 1;
    }
    std::cout << "bound to port " << port << '\n';

    if (listen(server_fd, 10) < 0) {
        perror("listen");
        return 1;
    }

    std::cout << "the server is listening" << '\n';



    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd < 0) {
            perror("accept");
            continue;
        }

        std::cout << "someone connected on socket " << client_fd << '\n';

        char buffer[1024];
        ssize_t bytes_read = read(client_fd, buffer, sizeof(buffer));
        if (bytes_read < 0) {
            perror("read");
            close(client_fd);
            continue;
        }

        std::cout << "got " << bytes_read << " bytes:\n";
        std::cout.write(buffer, bytes_read);

        if (bucket.allow() == false) {
            write(client_fd, error_429.data(), error_429.size());
            close(client_fd);
            continue;
        }

        if (write(client_fd, reply.data(), reply.size()) < 0) {
            perror("write");
            close(client_fd);
            continue;
        }

        close(client_fd);
    }

    return 0;
}