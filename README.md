# TCP Chat (C)

A multi-client chat server and terminal client written in C using POSIX
sockets and `poll()`. The server runs on a single thread and handles up to
32 simultaneous clients.

## Features

- Multiple concurrent clients handled with `poll()` (no threads)
- Nicknames (the first message a client sends is its nickname)
- Messages are broadcast to all other connected clients
- Join/leave notifications
- Graceful shutdown on `Ctrl+C` (SIGINT)
- Handles abrupt client disconnects (`SIGPIPE` ignored, `recv`/`send` errors checked)
- Clean build with `-Wall -Wextra -Werror`, tested with AddressSanitizer and UBSan

## Requirements

- Linux (or WSL on Windows)
- `gcc` and `make`

## Build

```bash
make            # builds ./server and ./client
make debug      # same, with AddressSanitizer and UBSan enabled
make clean
```

## Usage

Start the server (listens on port 8080):

```bash
./server
```

Connect one or more clients, each in its own terminal:

```bash
./client 127.0.0.1 8080
```

The first line you type is your nickname. Every following line is sent to
everyone else. Type `/quit` to leave.

Any plain TCP client works too, e.g. `nc localhost 8080`.

## Example session

```
$ ./client 127.0.0.1 8080
Connected. First message is your nickname. Type /quit to exit.
ana
* marko se pridružio/la
[marko] bok!
bok marko
/quit
```

## How it works

- The server keeps an array of `struct pollfd`: index 0 is the listening
  socket, the rest are connected clients. A parallel `client_t` array holds
  each client's nickname.
- `poll()` blocks until a new connection arrives or a client sends data or
  disconnects. The server handles each ready descriptor in turn.
- When a client disconnects, the last array entry is moved into its slot
  (O(1) removal) and the loop re-checks that index.
- The client uses `poll()` on `stdin` and the socket, so it can read what you
  type and print incoming messages at the same time.

## Limitations

- TCP is a byte stream, not a message stream. The server treats each
  `recv()` as one message, so two lines arriving in a single read (or one
  line split across two reads) are not separated correctly. A per-client
  line buffer would fix this.
- `send()` is blocking, so a client that stops reading can stall the server.
  Non-blocking sockets with `POLLOUT` would solve it.
- Single-threaded: uses one CPU core. For thousands of clients, `epoll` would
  be a better fit than `poll()`.
- No encryption (plain TCP) and no authentication.

## Project structure

```
.
├── src/
│   ├── server.c
│   └── client.c
├── Makefile
└── README.md
```