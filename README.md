# Systems from scratch

Learning systems engineering in C++ by building small, working versions of common system design pieces, from raw Linux calls up. Everything comes together in one load balancer.

Sizes are rough. Expect them to take about twice as long while learning C++.

## Part 1: Tiny web server (done)

- [x] `socket`, `bind`, `listen`
- [x] `accept` and `read`
- [x] `setsockopt` with `SO_REUSEADDR`, so restarts don't hit "Address already in use"
- [x] `write`: send "hello" back, test with `nc localhost 8001`
- [x] Send a proper HTTP reply, test with `curl`
- [x] `close`, and a loop so it answers caller after caller
- [x] Take the port and name from the command line, then run three copies on 8001, 8002 and 8003

## Part 2: Standalone builds, no sockets

| # | Build | Concepts it teaches | Size |
|---|---|---|---|
| 1 | Rate limiter: token bucket and sliding window | Token bucket, Sliding-window rate limiting, Fixed-window rate limiting | a weekend |
| 2 | LRU cache with a TTL | Caching, LRU eviction, Cache TTL, Cache hit ratio | a weekend |
| 3 | Consistent hashing ring with virtual nodes. Add and remove servers and count how many keys move. | Consistent hashing, Virtual node, Rebalancing, Hot spot | a weekend |

## Part 3: The load balancer

1. A basic forwarder on port 8000 that passes one request at a time to a server.
2. Round robin: take turns between the servers.
3. Many users at once, three ways, each fixing the last one's weakness. Load-test each and watch latency climb. Concepts: Thread pool, Latency, P99 latency, Backpressure, Load testing.
   - Fork per caller: `accept`, then `fork`. The child handles the caller and exits, and the parent goes back to `accept`. Fixes the "one slow caller blocks everyone" problem (try it with `nc`). Teaches processes, `fork`, `waitpid` and zombie processes.
   - Thread pool (ladder #4): a few threads share the work instead of one process per caller. Cheaper than forking.
   - epoll: one thread watches thousands of connections at once. How nginx and Node work.
4. Health checks: stop sending traffic to a dead server, and bring it back when it returns.
5. Least connections: send each request to the least busy server.
6. Measure it under load and find where it slows down with perf.

## Part 4: Plug Part 2 into the load balancer

- Rate limiter: block clients who send too many requests.
- Cache: answer repeat requests without bothering the servers.
- Consistent hashing: send the same user to the same server every time.
- Stretch: put it in front of three copies of Olumino's dev server (ports 3000 to 3002), on this laptop only.

## Part 5: Bigger builds

| # | Build | Concepts it teaches | Size |
|---|---|---|---|
| 5 | Key-value store with a write-ahead log, then an LSM tree. Kill it mid-write and check nothing's lost. | Write-ahead log, LSM tree, Durability, Database compaction | 2 to 3 weeks |
| 6 | Message queue with acknowledgments and a dead-letter queue | Message queue, At-least-once delivery, Visibility timeout, Dead-letter queue | 1 to 2 weeks |
| 7 | Replication: a leader and two followers, then a simple Raft-style leader election. Cut the network between them on purpose. | Leader election, Raft, Quorum, Split-brain, Network partition | a month, as a stretch goal |

## Later

Rent a small VPS and run the load balancer there for real, behind Caddy or nginx for HTTPS.

## Run the server

Build and run `server` in CLion, or from a terminal:

    cmake -S . -B build && cmake --build build
    ./build/server 8001 "server 1"
    ./build/server 8002 "server 2"
    ./build/server 8003 "server 3"

Run each one in its own terminal. Test them from another terminal:

    curl http://localhost:8001
    curl http://localhost:8002
    curl http://localhost:8003
