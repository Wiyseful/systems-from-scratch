#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <format>
#include <iostream>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

#include <sys/epoll.h>
#include <sys/mman.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern "C" {
#include <sys/pidfd.h>
}

#include "file_descriptor.h"
#include "http.h"
#include "net.h"
#include "rate_limiter.h"
#include <new>



struct Visitor {
    FileDescriptor client_fd_;
    std::string request_so_far_{};
    std::chrono::steady_clock::time_point last_active_{};
};

struct Worker {
    FileDescriptor pidfd;
    pid_t pid;
};

struct WorkerContext {
    const FileDescriptor& server_fd_;
    const std::string_view reply_;
    const std::string_view error_;
    std::atomic<int>* shared_memory_region;
};
using Visitors = std::unordered_map<int, Visitor>;

using Workers = std::unordered_map<int, Worker>;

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

int wait_for_events(const FileDescriptor& watch_list, std::span<epoll_event> ready_now, int timeout) {
    while (true) {
        const int ready_now_count = ::epoll_wait(watch_list.get(), ready_now.data(), ready_now.size(), timeout);
        if (ready_now_count >= 0) return ready_now_count;
        if (errno != EINTR) {
            throw std::system_error(errno, std::generic_category(), "epoll_wait");
        }
    }
}

void run_worker(const WorkerContext& context) {
    const int server = context.server_fd_.get();

    TokenBucketRateLimiter bucket(5, 1);

    const FileDescriptor watch_list(::epoll_create1(0));
    if (watch_list.get() < 0) {
        throw std::system_error(errno, std::generic_category(), "epoll_create_worker");
    }

    watch(watch_list.get(), server);

    std::array<epoll_event, 64> ready_now{};
    Visitors clients;

    while (true) {
        const int ready_now_count = wait_for_events(watch_list, ready_now, 1000);
        for (int i{0}; i < ready_now_count; ++i) {
            if (ready_now[i].data.fd == server) {
                let_in_new_visitors(server, watch_list.get(), clients);
            } else {
                handle_visitor(ready_now[i].data.fd, clients, bucket, context.reply_, context.error_);
            }
        }
        drop_quiet_visitors(clients);
    }
}

pid_t start_worker(const WorkerContext& context, sigset_t old_mask) {
    pid_t worker = fork();
    if (worker < 0) { throw std::system_error(errno, std::generic_category(), "fork"); }
    if (worker > 0) {
        return worker;
    }
    sigprocmask(SIG_SETMASK, &old_mask, nullptr);

    // close every fd copied from the master except front door fd
    const unsigned int front_door = context.server_fd_.get();
    ::close_range(3, front_door - 1, 0);
    ::close_range(front_door + 1, ~0U, 0);

    run_worker(context);
    _exit(0);
}

void add_worker(Workers& workers, const WorkerContext& context, const sigset_t& old_mask, const FileDescriptor& watch_list) {
    const pid_t pid = start_worker(context, old_mask);

    FileDescriptor pidfd{::pidfd_open(pid, 0)};
    if (pidfd.get() < 0) {
        throw std::system_error(errno, std::generic_category(), "pidfd_open");
    }
    // add worker's fd to watch list
    watch(watch_list.get(), pidfd.get());
    const int pidfd_number = pidfd.get();

    // store fd -> worker object in struct
    workers.emplace(pidfd_number, Worker{std::move(pidfd), pid});
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        std::cerr << std::format("usage: {} <port> <name> <workers>\n", argv[0]);
        return 1;
    }

    try {
        sigset_t stop_signals;

        sigemptyset(&stop_signals);
        sigaddset(&stop_signals, SIGTERM);
        sigaddset(&stop_signals, SIGINT);

        sigset_t old_mask;
        sigprocmask(SIG_BLOCK, &stop_signals, &old_mask);

        const FileDescriptor signals{::signalfd(-1, &stop_signals, 0)};
        if (signals.get() < 0) {
            throw std::system_error(errno, std::generic_category(), "signalfd");
        }

        const int port = parse_port(argv[1]);
        const std::string_view name = argv[2];
        const int worker_count = parse_number(argv[3], 1, 256, "workers");
        const std::string reply = ok_response(name);
        const std::string error_429 = too_many_requests_response();
        const FileDescriptor server = listen_on(port);
        make_non_blocking(server.get());

        const FileDescriptor watch_list(epoll_create1(0));
        if (watch_list.get() < 0) {
            throw std::system_error(errno, std::generic_category(), "epoll_create_master");
        }

        watch(watch_list.get(), signals.get());

        // make shared memory region for all workers to see to keep track of workload
        void* memory = ::mmap(nullptr, (worker_count * sizeof(std::atomic<int>)), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        if (memory == MAP_FAILED) {
            throw std::system_error(errno, std::generic_category(), "mmap");
        }

        auto* counts = new (memory) std::atomic<int>[worker_count]{};

        const WorkerContext context{server, reply, error_429, counts};

        Workers workers;
        for (int i{0}; i < worker_count; ++i) {
            add_worker(workers, context, old_mask, watch_list);
        }

        std::cout << std::format("Listening on port {}\n", port);



        std::array<epoll_event, 32> ready_now{};

        while (true) {
            const int ready_now_count = wait_for_events(watch_list, ready_now, -1);
            for (int i{0}; i < ready_now_count; ++i) {
                if (ready_now[i].data.fd == signals.get()) {
                    signalfd_siginfo info{};
                    ::read(signals.get(), &info, sizeof(info));
                    std::cout << std::format("Got signal {}, stopping {} workers\n", info.ssi_signo, workers.size());

                    for (const auto& [pidfd, pid] : workers | std::views::values) {
                        ::kill(pid, SIGTERM);
                    }
                    for (const auto& [pidfd, pid] : workers | std::views::values) {
                        ::waitpid(pid, nullptr, 0);
                    }
                    return 0;
                } else {
                    const int pidfd_number = ready_now[i].data.fd;
                    const pid_t dead = workers.at(pidfd_number).pid;
                    waitpid(dead, nullptr, 0);
                    if (::epoll_ctl(watch_list.get(), EPOLL_CTL_DEL, pidfd_number, nullptr) < 0) {
                        throw std::system_error(errno, std::generic_category(), "epoll_ctl");
                    }
                    workers.erase(pidfd_number);
                    add_worker(workers, context, old_mask, watch_list);
                }
            }
        }
    }
    catch (const std::exception& e) {
        std::cerr << std::format("Error: {}\n", e.what());
        return 1;
    }
}

