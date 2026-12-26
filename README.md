# Welcome

I will showcase my knowledge of C for networks on this repo. I will handwrite comments explaining the code, and why I think its the way it is, and if I can see any improvements or think something is odd. The code itself is AI due to that seemingly being the future of coding. All the comments in /src are my conclusions to showcase my thinking.

The project itself is a UDP data feed normalizer, with a lock-free SPSC ring buffer between the I/O thread and the normalizer thread.
Less of a term jungle to say it: A translator for a datastream coming from an unreliable and unordered but fast data stream (UDP data stream) with a lock-free Single-Producer Single-Consumer ring buffer to have one thread drain the socket and parse it, and another one to update the state. No Multi-Producer Multi-Consumer queue to avoid mutex stalls etc. which could happen. C11 was chosen, as it seems to be a good default for stable C systems on linux, and due to it having atomics and alignemnt which are useful.

From my understanding, the code should be as fast, accurate and predicatble as possible for maximum stability and usability, so my comments will be regarding that in addition to showing my understanding of the code.

ps. there is a small difference on how the tests work vs actual run, which is a choice from the AI. The tests just wait when the ring is full during the tests, which isn't something that happens during normal run, because the datastream can't wait, but the way the tests have been setup with files can.

---

AI description + run instrcutions, not done by me, but gives good info of what was done(or at least attempted here) 

# The Project

Tiny C11 prototype: a UDP market-data feed normalizer with a lock-free SPSC
ring buffer between the I/O thread and the normalizer thread. Developed and
tested on macOS (Apple Silicon); written to be portable to Linux.

    file / UDP socket -> decode -> SPSC ring -> normalizer -> top-of-book state
    |------- main thread -------|            |------ consumer thread ------|

## Build and run

    make
    python3 tools/gen_feed.py --out feed.bin --count 10000
    ./project --replay feed.bin

Expected output (the generator uses a fixed seed, so this is exact):

    symbols=8 msgs=10000 gaps=18 rejected=0
    dropped=0 malformed=0

Live UDP: start the listener, send from another terminal, then press Ctrl-C in
the first one to print the summary.

    ./project --udp 9999
    python3 tools/gen_feed.py --udp 9999 --count 10000

## Tests and sanitizers

    make test   # ring unit test + two-thread stress test (1M messages)
    make asan   # rebuild with ASan + UBSan, run the tests
    make tsan   # rebuild with ThreadSanitizer, run the tests

`asan` and `tsan` leave an instrumented `project` behind, so you can replay
a feed through it. Run `make clean` before returning to a normal build.


## Scope

A focused prototype, not production HFT. The book is top-of-book only, and the
consumer sleeps when idle instead of busy-polling. FIX parsing, epoll/kqueue
and real exchange protocols are future work.

## PS: replay and tests behave differently from live UDP

The difference is what happens when the ring is full:

- **Live UDP** throws the message away and counts it as `dropped`, because
  network packets keep coming whether we are ready or not.
- **Replay** waits for free space, because a file can wait. That way nothing is
  lost and every run gives the same result.
- **`make test`** only tests the ring itself, and tries again until there is room.

So neither replay nor `make test` covers the dropping. Everything else in a
replay (decoding, ring, gap check, saving prices) is the same code as live.
