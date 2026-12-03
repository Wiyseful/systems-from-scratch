# systems from scratch

I'm learning how the stuff under web apps actually works by building it myself in C++, starting from raw Linux calls. No frameworks, no networking libraries.

The goal is a load balancer. Most of what's on this list either ends up inside it or is practice for it.

## Done

**A tiny web server** (`server/`). `socket`, `bind`, `listen`, then `accept`, `read`, `write` and `close` in a loop. It takes a port and a name, so I can run a few copies at once:

    cmake -S . -B build && cmake --build build
    ./build/server 8001 "server 1"
    ./build/server 8002 "server 2"

Then from another terminal:

    curl http://localhost:8001
    Hello from server 1!

It answers one person at a time, so one slow client blocks everyone. Fixing that is part of the plan.

## Up next

- **Rate limiter.** Token bucket first, then fixed window and sliding window.
- **LRU cache** where entries expire after a while.
- **Consistent hashing.** Add and remove servers and count how many keys have to move.

## Then the load balancer

- Forward requests to the servers, taking turns.
- Handle lots of clients at once. I want to try it three ways and compare them: a process per client with `fork`, then a thread pool, then `epoll`.
- Health checks, so a dead server stops getting traffic.
- Send each request to whichever server is least busy.
- Plug in the rate limiter, cache and consistent hashing from above.
- Load test it and find out where it slows down.

## Maybe later

- A key-value store that doesn't lose data if it crashes mid-write.
- A message queue.
- Replication with leader election (Raft). Probably the hardest thing here.
- Run it on a real server instead of my laptop.
