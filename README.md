# tcp latency monitor

low-level tcp rtt benchmark in c for linux/wsl.  
it runs a local echo server + client, sends timestamped payloads, and reports latency stats.

## stack

- c (posix sockets)
- linux / wsl
- gcc

## project files

- `latency_server.c` - single-thread tcp echo server on port `8080`
- `latency_client.c` - rtt probe client with min/avg/max + `p50/p90/p99`

## features

- tcp socket lifecycle: `socket`, `bind`, `listen`, `accept`, `connect`
- robust io with partial send/recv handling (`send_all`, `recv_all`)
- monotonic timing with `clock_gettime(CLOCK_MONOTONIC, ...)`
- iterative probes (default `1000`, configurable via cli arg)
- summary stats:
  - `min`
  - `avg`
  - `max`
  - `p50`
  - `p90`
  - `p99`

## architecture

1. server starts on `0.0.0.0:8080`
2. client connects to `127.0.0.1:8080`
3. client loop:
   - capture send time
   - send fixed-size payload
   - receive full echo
   - capture end time
   - compute and print `rtt`
4. after loop, client sorts all samples and prints aggregate stats

## setup (wsl)

install wsl + toolchain once:

```bash
wsl --install
```

inside ubuntu:

```bash
sudo apt update
sudo apt install -y build-essential
```

## build

from wsl terminal:

```bash
cd /mnt/c/Users/kpnke/Downloads/TCP
gcc latency_server.c -o server
gcc latency_client.c -o client -lm
```

## run

terminal 1:

```bash
./server
```

terminal 2:

```bash
./client
```

optional: custom probe count:

```bash
./client 200
```

## sample output

```text
RTT: 0.451 ms
RTT: 0.382 ms
...

Average: 0.410 ms
Min: 0.320 ms
Max: 0.600 ms
p50: 0.401 ms
p90: 0.520 ms
p99: 0.590 ms
```

## troubleshooting

- `gcc not found` on windows cmd:
  - use wsl terminal, or install a native windows gcc toolchain
- `bind: address already in use`:
  - stop prior server process, then restart
- `connect: connection refused`:
  - make sure server is already running on port `8080`

## performance notes

- localhost rtt is usually sub-millisecond on modern systems
- first few samples can be slightly higher due to warm-up/scheduling
- percentile stats are better than just average for tail latency visibility

## resume-ready blurb

**tcp latency monitor - systems programming project**  
**c | linux (wsl)**

- developed a low-level tcp client-server app in c to measure round-trip latency (rtt)
- implemented socket programming, monotonic timestamp measurement, and min/avg/max + p50/p90/p99 analysis
- demonstrated practical understanding of linux system calls, tcp flow, and performance profiling
# TCP-Latency-Monitor
