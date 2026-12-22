# Welcome

I will showcase my knowledge of C for networks on this repo. I will handwrite comments explaining the code, and why I think its the way it is, and if I can see any improvements or think is odd. The code itself is AI due to me creating this in 1 day and not having written pure C ever before. All the comments in /src are my conclusions to showcase my thinking.

The project itself is a UDP data feed normalizer, with a lock-free SPSC ring buffer between the I/O thread and the normalizer thread.
Less of a term jungle to say it: A translator for a datastream coming from an unreliable and unordered but fast data stream (UDP data stream) with a lock-free Single-Producer Single-Consumer ring buffer to have one thread drain the socket and parse it, and another one to update the state to avoid mutex stalls etc. which could happen in Multi-Producer Multi-Consumer queue. C11 was chosen, as it seems to be a good default for stable C systems on linux, and due to it having atomics and alignemnt.

From my understanding, the code should be as fast, accurate and predicatble as possible for maximum stability and usability, so my comments will be regarding that + understanding the logic.

---

AI slop description + run instrcutions, not done by me, but gives good info of what was done(or at least attempted here) 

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

## Design trade-offs

- **Fixed-size ring, no malloc per message.** The ring holds 1023 messages
  (1024 slots, one kept empty to tell full from empty) and all symbol books are
  pre-allocated. Memory use is bounded and the message path never allocates;
  the cost is a hard limit on burst size and on symbols (256).
- **Full-ring policy depends on the source.** Live UDP drops the message and
  counts it, because stalling the reader would only move the loss into the
  kernel buffer, where this program can't count it. Replay waits, because a
  file can.
- **Gaps are counted, not repaired.** `seq` is per feed, so continuity is
  checked across all symbols. `gaps` counts discontinuities, not the number of
  missing messages, and reordered or duplicate packets count too. There is no
  retransmission or snapshot recovery.
- **Explicit memory ordering.** Each index has one writer. A release store
  publishes a slot and the matching acquire load observes it; no locks or
  read-modify-write operations are needed. The indices sit 128 bytes apart to
  avoid false sharing (Apple Silicon has 128-byte cache lines).
- **Byte-wise decoding.** Fields are read with shifts instead of casting the
  buffer to a struct, so parsing doesn't depend on alignment or endianness.
  Bad magic, bad type and truncated messages are counted as malformed.
- **Replayable wire format.** Replay and UDP share the same decoder, so a
  generated file reproduces the same run every time.

## Scope

A focused prototype, not production HFT. The book is top-of-book only, and the
consumer sleeps when idle instead of busy-polling. FIX parsing, epoll/kqueue
and real exchange protocols are future work.
