#pragma once

#include <string_view>

#include "file_descriptor.h"

// Throws std::invalid_argument unless text is a whole number from 1 to 65535.
[[nodiscard]] int parse_port(std::string_view text);

// A socket bound to the port on every address and listening. Throws std::system_error on failure.
[[nodiscard]] FileDescriptor listen_on(int port);

// Makes a socket non-blocking
void make_non_blocking(int fd);
