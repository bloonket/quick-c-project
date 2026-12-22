#include "net_udp.h"

#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

void feed_buffer(struct spsc_ring *r, const uint8_t *buf, size_t len,
                 enum full_policy policy, const atomic_int *running,
                 struct feed_stats *st) {
    size_t off = 0;
    for (; len - off >= MD_MSG_SIZE; off += MD_MSG_SIZE) {
        struct md_msg m;
        if (md_msg_decode(buf + off, MD_MSG_SIZE, &m) != 0) {
            st->malformed++;
            continue;
        }
        while (spsc_push(r, &m) != 0) {
            if (policy == FULL_DROP) {
                st->dropped++;
                break;
            }
            if (!atomic_load(running)) return; /* interrupted while waiting */
            usleep(50);
        }
    }
    if (off != len) st->malformed++; /* trailing partial message */
}

int replay_file(const char *path, struct spsc_ring *r,
                const atomic_int *running, struct feed_stats *st) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return -1;
    }
    /* A multiple of the message size, so messages never straddle two reads. */
    uint8_t buf[MD_MSG_SIZE * 256];
    size_t n;
    while (atomic_load(running) && (n = fread(buf, 1, sizeof(buf), f)) > 0)
        feed_buffer(r, buf, n, FULL_WAIT, running, st);

    int err = ferror(f);
    if (err) perror(path);
    fclose(f);
    return err ? -1 : 0;
}

int udp_open(uint16_t port) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }
    /* Wake up regularly so the reader loop notices the shutdown flag even if
     * SIGINT lands just before recvfrom() blocks. */
    struct timeval tv = {.tv_sec = 0, .tv_usec = 200 * 1000};
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt");
        close(fd);
        return -1;
    }
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(fd);
        return -1;
    }
    return fd;
}
