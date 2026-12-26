#include "net_udp.h"

#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

// Runs in the main thread. Splits a buffer into 24-byte messages, decodes each one
// and pushes it into the ring. decode_and_push could be a more self explanatory name.
// If the ring is full: a file just sits on the disk, so replay waits for free space. Network packets
// keep coming whether we are ready or not, so UDP throws the message away and counts it as lost.
void feed_buffer(struct spsc_ring *r, const uint8_t *buf, size_t len,
                 enum full_policy policy, const atomic_int *running,
                 struct feed_stats *st) {
    size_t off = 0; // how many bytes were handled so far
    for (; len - off >= MD_MSG_SIZE; off += MD_MSG_SIZE) { // while a full message is left, move 24 bytes at a time
        struct md_msg m; // the decoded message
        // Not a valid message: count it and move on to the next one
        if (md_msg_decode(buf + off, MD_MSG_SIZE, &m) != 0) { // buf + off = where this message starts
            st->malformed++; // -> because st is a pointer, so main sees the new count
            continue; // skip only this message, the next one may be fine
        }
        // Only loops while the ring is full
        while (spsc_push(r, &m) != 0) { // -1 means full
            if (policy == FULL_DROP) { // live UDP
                st->dropped++; // gets counted, so the loss is visible and not silent
                break; // continue with the next
            }

            // Ctrl-C was pressed while waiting
            if (!atomic_load(running)) return; // stop waiting

            //Claude loves to sleep, again, probably we prefer to work as fast as possible and are fine with wasting some core. But here the difference is more minimal, because this only affects the tests and their file reading speed.
            //This sleep at least doesn't have the risk of losing data, but it is possibly late with it.
            usleep(50);
        }
    }
    // Leftover bytes that don't make a full message which means it was cut off
    if (off != len) st->malformed++; // counted once as malformed, there is difference between lost and malformed messages, while both are lost, reasoning is different, so different actions may have to be taken.
}

// For testing: a recorded file stands in for the network, so every run gets the same input
int replay_file(const char *path, struct spsc_ring *r,
                const atomic_int *running, struct feed_stats *st) {
    FILE *f = fopen(path, "rb"); // rb = read, binary (raw bytes, not text)
    if (!f) { // NULL means it couldn't be opened
        perror(path); // prints the path and the reason
        return -1; // the file never opened, so there is nothing to close
    }
    
    // 256 messages at a time keeps memory use small. A multiple of the message size, so a
    // message is never split between two reads
    uint8_t buf[MD_MSG_SIZE * 256]; // uint8_t = exactly one byte, so this is 6144 bytes
    size_t n; // how many bytes we actually got
    while (atomic_load(running) && (n = fread(buf, 1, sizeof(buf), f)) > 0) // until Ctrl-C or nothing left to read
        feed_buffer(r, buf, n, FULL_WAIT, running, st); // FULL_WAIT: if the ring is full, wait for space instead of throwing messages away

    // The loop stops when fread returns 0, but that can mean "finished" (good) or "reading failed" (bad).
    // ferror tells which one it was: 0 = no error
    int err = ferror(f);
    if (err) perror(path); // it was an error
    fclose(f); // we opened the file, so we give it back to the OS, no matter if reading worked
    return err ? -1 : 0; // 0 = whole file read (or stopped by Ctrl-C)
}

// Opens a UDP socket on the given port. Anyone can send to it.
// Returns the socket's number, or -1 if it failed.
int udp_open(uint16_t port) {
    // AF_INET = IPv4, SOCK_DGRAM = datagrams, which means UDP
    int fd = socket(AF_INET, SOCK_DGRAM, 0); 
    if (fd < 0) { // negative means it failed
        perror("socket"); // print the reason
        return -1; // no socket was opened, so no need to close anything
    }
    
    // Without a timeout, recvfrom could sleep forever on a quiet network and never notice Ctrl-C.
    // This wakes it up every 200 ms so the loop can check. Possible optimizations recarding the timeout timing etc.? Since the goal is to be as efficent as possible.
    struct timeval tv = {.tv_sec = 0, .tv_usec = 200 * 1000};
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt"); // print the reason first: it is stored in errno, and close could overwrite it
        close(fd); // then close
        return -1; // without the timeout Ctrl-C could hang, so failure
    }

    // Address to listen on: IPv4, any of this computer's network interfaces, our port.
    struct sockaddr_in addr = {0}; // zero first, so no field has garbage in it
    addr.sin_family = AF_INET; // IPv4, same as the socket
    addr.sin_addr.s_addr = htonl(INADDR_ANY); // any interface: Wi-Fi, Ethernet, localhost
    addr.sin_port = htons(port);
    // bind claims the port, and fails if it is already taken. It accepts many address types
    // through one generic pointer, so we cast ours and pass its real size.
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind"); // print the reason first
        close(fd); //then close
        return -1; // the caller stops here
    }
    return fd; // ready to receive, run_udp closes it later
}
