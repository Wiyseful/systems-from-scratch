cmake_minimum_required(VERSION 3.20)
project(systems_from_scratch CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

# In Debug builds, catch memory bugs and undefined behavior the moment they happen.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(rate_limiting rate-limiter/rate_limiter.cpp)
target_include_directories(rate_limiting PUBLIC rate-limiter)

add_library(net server/net.cpp server/http.cpp)
target_include_directories(net PUBLIC server)

add_executable(server server/main.cpp)
target_link_libraries(server PRIVATE rate_limiting net)

add_executable(rate_limiter rate-limiter/main.cpp)
target_link_libraries(rate_limiter PRIVATE rate_limiting)

add_executable(epoll_server server/epoll_server.cpp)
target_link_libraries(epoll_server PRIVATE rate_limiting net)
