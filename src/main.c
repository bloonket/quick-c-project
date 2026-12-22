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

//top level variables (static to this file though), beacuse both threads need them. Could be placed in a struct and be passed trough the thread's arg.
static struct spsc_ring g_ring;
static struct normalizer g_norm;
//why? what for? why atomic int?
static atomic_int g_running = 1;
static atomic_int g_producer_done = 0;

//shouldnt we remove this? Or is this for comfyness of use?
static void on_sigint(int sig) { 
    (void)sig;
    atomic_store(&g_running, 0);
}

//second thread meant to consume the datastream anad analyze it?? more context??
static void *consumer_thread(void *arg) { 
    (void)arg;
    struct md_msg m;
    for (;;) {
        int done = atomic_load(&g_producer_done);
        while (spsc_pop(&g_ring, &m) == 0) norm_apply(&g_norm, &m);
        if (done) return NULL;
        usleep(100);
    }
}

//listens to the socket in the given port, waits for a packet and passes it to feed buffer (and why? also more details)
static int run_udp(uint16_t port, struct feed_stats *st) { 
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

//prints 2 for incorrect run when program is ran wrongly, awesome.
static int usage(const char *prog) { 
    fprintf(stderr, "usage: %s --replay FILE | --udp PORT\n", prog);
    return 2;
}

//entrypoint for the project
int main(int argc, char **argv) {
    if (argc != 3) return usage(argv[0]); //quit if anything is wrong with the arguments to avoid unpredictable behavior

    const char *replay = NULL; //constant pointer defenition for the replay for what??
    uint16_t port = 0; //port for the incoming datastream, need more context about why  uint16_t fits because ports go up to 65535.
    if (!strcmp(argv[1], "--replay")) { //string comparison, why? To decide what the program will do based on the input?
        replay = argv[2]; //what is this replay for?
    } else if (!strcmp(argv[1], "--udp")) { //another string comparison, why?
        char *end;  //sorry, i still dont get what this is for, im guessing the next operations are for it, to print something to communicate something :D
        long v = strtol(argv[2], &end, 10);
        if (*end != '\0' || v < 1 || v > 65535) {
            fprintf(stderr, "invalid port: %s\n", argv[2]);
            return 2;
        }
        port = (uint16_t)v; //yeah also these, what are we up to 
    } else {
        return usage(argv[0]); //and this, what are we up to
    }
    
    //sig int instead of quitting the program, should we also talk more details here?
    struct sigaction sa = {0};
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);

    //yeah what are these for :D
    spsc_init(&g_ring);
    norm_init(&g_norm);

    pthread_t cons; //we need way more details about this thread, etc. whats going on here
    int err = pthread_create(&cons, NULL, consumer_thread, NULL);
    if (err) { //well ok this is error handling, awesome, but what error are ew handling, if the thread fails to create for some reason?
        fprintf(stderr, "pthread_create: %s\n", strerror(err));
        return 1;
    }

    //this is for printing things, well apparently for a lot more, lets go more into it
    struct feed_stats st = {0};
    int rc = replay ? replay_file(replay, &g_ring, &g_running, &st) //what is this for exacrly?
                    : run_udp(port, &st);

    atomic_store(&g_producer_done, 1);
    pthread_join(cons, NULL);

    //printing the stuff, but we need to do it in this order, why exactly?? we can go to super nitpicky detail
    norm_print_summary(&g_norm);
    printf("dropped=%" PRIu64 " malformed=%" PRIu64 "\n", st.dropped, st.malformed);
    return rc == 0 ? 0 : 1;
}
