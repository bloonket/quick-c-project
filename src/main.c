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

//top level variables, why?
static struct spsc_ring g_ring;
static struct normalizer g_norm;
static atomic_int g_running = 1;
static atomic_int g_producer_done = 0;

static void on_sigint(int sig) { //this will ah what a helper for what
    (void)sig;
    atomic_store(&g_running, 0);
}

static void *consumer_thread(void *arg) { //this points to the tthread that consumes? so ig its the analyzer thread, werent we supposed to only have 2 threads?
    (void)arg;
    struct md_msg m;
    for (;;) {
        int done = atomic_load(&g_producer_done);
        while (spsc_pop(&g_ring, &m) == 0) norm_apply(&g_norm, &m);
        if (done) return NULL;
        usleep(100);
    }
}

static int run_udp(uint16_t port, struct feed_stats *st) { //i guess this is for what, listening it?
    int fd = udp_open(port);
    if (fd < 0) return -1;
    fprintf(stderr, "listening on udp port %u, Ctrl-C to stop\n", (unsigned)port);

    int rc = 0;
    uint8_t buf[65536];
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

static int usage(const char *prog) { //and this is for what :D
    fprintf(stderr, "usage: %s --replay FILE | --udp PORT\n", prog);
    return 2;
}



int main(int argc, char **argv) {
    if (argc != 3) return usage(argv[0]); //why?

    const char *replay = NULL; //constant pointer defenition for the replay for what??
    uint16_t port = 0; //port for the incoming datastream??
    if (!strcmp(argv[1], "--replay")) { //wtf going on here :D
        replay = argv[2];
    } else if (!strcmp(argv[1], "--udp")) {
        char *end;  //last char of the stream? Or the section of the stream?
        long v = strtol(argv[2], &end, 10);
        if (*end != '\0' || v < 1 || v > 65535) {
            fprintf(stderr, "invalid port: %s\n", argv[2]);
            return 2;
        }
        port = (uint16_t)v;
    } else {
        return usage(argv[0]);
    }
    
    //what are these for :D
    struct sigaction sa = {0};
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);

    spsc_init(&g_ring);
    norm_init(&g_norm);

    pthread_t cons; //whats this for
    int err = pthread_create(&cons, NULL, consumer_thread, NULL);
    if (err) {
        fprintf(stderr, "pthread_create: %s\n", strerror(err));
        return 1;
    }

    //this is for printing things
    struct feed_stats st = {0};
    int rc = replay ? replay_file(replay, &g_ring, &g_running, &st)
                    : run_udp(port, &st);

    atomic_store(&g_producer_done, 1);
    pthread_join(cons, NULL);

    //yeah ig we just print the stuff
    norm_print_summary(&g_norm);
    printf("dropped=%" PRIu64 " malformed=%" PRIu64 "\n", st.dropped, st.malformed);
    return rc == 0 ? 0 : 1;
}
