#pragma once

#include <string>
#include <string_view>

// A complete HTTP/1.1 response with a plain text body. The connection is closed after it.
[[nodiscard]] std::string http_response(int status, std::string_view reason, std::string_view body,
                                        std::string_view extra_headers = "");

[[nodiscard]] std::string ok_response(std::string_view server_name);

[[nodiscard]] std::string too_many_requests_response();
