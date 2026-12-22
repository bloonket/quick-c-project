#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "net_udp.h"
#include "normalizer.h"
#include "spsc_ring.h"

static struct spsc_ring g_ring;
static struct normalizer g_norm; /* owned by the consumer until it is joined */
static atomic_int g_running = 1;       /* cleared by SIGINT: stop producing */
static atomic_int g_producer_done = 0; /* set once nothing more will be pushed */

static void on_sigint(int sig) {
    (void)sig;
    atomic_store(&g_running, 0);
}

static void *consumer_thread(void *arg) {
    (void)arg;
    struct md_msg m;
    for (;;) {
        /* Read the flag before draining: if it was already set, an empty ring
         * afterwards means every message has been consumed. */
        int done = atomic_load(&g_producer_done);
        while (spsc_pop(&g_ring, &m) == 0) norm_apply(&g_norm, &m);
        if (done) return NULL;
        usleep(100); /* idle backoff; prototype only */
    }
}

static int run_udp(uint16_t port, struct feed_stats *st) {
    int fd = udp_open(port);
    if (fd < 0) return -1;
    fprintf(stderr, "listening on udp port %u, Ctrl-C to stop\n", (unsigned)port);

    int rc = 0;
    uint8_t buf[65536]; /* larger than any UDP payload, so never truncated */
    while (atomic_load(&g_running)) {
        ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, NULL, NULL);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
            perror("recvfrom");
            rc = -1;
            break;
        }
        feed_buffer(&g_ring, buf, (size_t)n, FULL_DROP, &g_running, st);
    }
    close(fd);
    return rc;
}

static int usage(const char *prog) {
    fprintf(stderr, "usage: %s --replay FILE | --udp PORT\n", prog);
    return 2;
}

int main(int argc, char **argv) {
    if (argc != 3) return usage(argv[0]);

    const char *replay = NULL;
    uint16_t port = 0;
    if (!strcmp(argv[1], "--replay")) {
        replay = argv[2];
    } else if (!strcmp(argv[1], "--udp")) {
        char *end;
        long v = strtol(argv[2], &end, 10);
        if (*end != '\0' || v < 1 || v > 65535) {
            fprintf(stderr, "invalid port: %s\n", argv[2]);
            return 2;
        }
        port = (uint16_t)v;
    } else {
        return usage(argv[0]);
    }

    struct sigaction sa = {0};
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);

    spsc_init(&g_ring);
    norm_init(&g_norm);

    pthread_t cons;
    int err = pthread_create(&cons, NULL, consumer_thread, NULL);
    if (err) {
        fprintf(stderr, "pthread_create: %s\n", strerror(err));
        return 1;
    }

    struct feed_stats st = {0};
    int rc = replay ? replay_file(replay, &g_ring, &g_running, &st)
                    : run_udp(port, &st);

    atomic_store(&g_producer_done, 1);
    pthread_join(cons, NULL);

    norm_print_summary(&g_norm);
    printf("dropped=%" PRIu64 " malformed=%" PRIu64 "\n", st.dropped, st.malformed);
    return rc == 0 ? 0 : 1;
}
