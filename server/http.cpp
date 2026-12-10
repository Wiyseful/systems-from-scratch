#include "http.h"

#include <format>

std::string http_response(int status, std::string_view reason, std::string_view body,
                          std::string_view extra_headers) {
    return std::format(
        "HTTP/1.1 {} {}\r\n"
        "Server: systems-from-scratch\r\n"
        "Content-Type: text/plain; charset=utf-8\r\n"
        "Content-Length: {}\r\n"
        "{}"
        "Connection: close\r\n"
        "\r\n"
        "{}",
        status, reason, body.size(), extra_headers, body);
}

std::string ok_response(std::string_view server_name) {
    return http_response(200, "OK", std::format("Your connection with {} has finished.\n", server_name));
}

std::string too_many_requests_response() {
    return http_response(429, "Too Many Requests", "Too many requests. Try again in a second.\n",
                         "Retry-After: 1\r\n");
}
