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


// Main thread (producer): receives bytes, decodes them, pushes messages into the ring.
// The receiving thread has to stay quick: if it falls behind, the OS
// throws away UDP packets. Updating the book is the part that would grow in a real system,
// so it gets its own thread, and the ring absorbs bursts in between.
// Decoding is only a few byte shifts, much cheaper than
// the recvfrom() call before it. It also means the ring only holds valid 24-byte messages,
// instead of raw packets of any size. If decoding was slow (other formats), 
// moving it to the other thread would make sense.

// Second thread (consumer): pops messages, checks for gaps, updates the book.

// These variables are global because both threads need them (static so only this file can see
// them). They could also go in a struct and be passed through the thread's arg.
static struct spsc_ring g_ring; // the ring queue between the threads
static struct normalizer g_norm; // the results: book + counters

// Stop flags, each set in one place and read in another. 
// Atomic, so the change is guaranteed to be seen, because with a plain int it would be 
// a data race and a loop might never notice it.
// An atomic bool would work here too instead of ints, its smaller too, but this probably looks more C like to the ai, clear regradless.
// The naming of the running variable could imply more of booleaniness though, like is_running, still fine though, this is a nitpick.
static atomic_int g_running = 1; // g_running = 0: Ctrl-C was pressed, stop reading input. 
static atomic_int g_producer_done = 0; // g_producer_done = 1: nothing more will be pushed into the ring.

// Runs on Ctrl-C. Only sets a flag, so the loops can finish cleanly and we still get the
// summary. Without it, Ctrl-C would kill the program and lose what is left in the ring.
static void on_sigint(int sig) { 
    (void)sig; // unused, avoids a compiler warning
    atomic_store(&g_running, 0); // the only thing we do, we don't want to do things like print that could intercept another print command and cause the program to hang.
}

// The second thread (consumer): empties the ring, naps, repeats.
// Only this thread writes the ring's head and g_norm while it is running.
static void *consumer_thread(void *arg) { 
    (void)arg; // pthreads requires this parameter, but we use the globals instead
    struct md_msg m; // each message is copied here, so its slot in the ring is free again right away
    for (;;) { // loop forever, the way out is the return below
        // Read the flag before emptying the ring. The other way round, a message could arrive
        // right after emptying and just before the flag is set, and it would be lost.
        int done = atomic_load(&g_producer_done); // giving pointer to the atomic_load, it can load the value safely even if main is changning it at the moment. The done itself is just an int copy of the value, so it only changes when the loop runs and updates the copy of the original value, and we can empty the ring in time.
        while (spsc_pop(&g_ring, &m) == 0) norm_apply(&g_norm, &m); // 0 = got a message, keep going until the ring is empty
        if (done) return NULL; // nothing more is coming and the ring is empty, so the thread ends. 
        // Claude is fan of making this sleep to just not burn CPU while idle, silly thing to do in a demonstration, 
        // I would assume real low-latency systems don't sleep like this, due to them having to react as fast as possible. 
        // Important data can be missed while asleep, the code is literally made to be as fast as possible to catch everything important as efficiently and accurately as possible.
        // Also this project isn't so heavy that it would crash anything, just max out the CPU and potential of catching data exactly when it arrives
        usleep(100); 
    }
}

// The main thread's loop in UDP mode (producer): waits for a packet, then hands the raw bytes
// to feed_buffer, which decodes them and pushes them into the ring. Runs until Ctrl-C.
static int run_udp(uint16_t port, struct feed_stats *st) { 
    int fd = udp_open(port); // fd = the number the OS gives our socket
    if (fd < 0) return -1; // No error message here, because udp_open already printed the reason
    fprintf(stderr, "listening on udp port %u, Ctrl-C to stop\n", (unsigned)port); // stderr, so status messages don't mix with the results

    int rc = 0; // result: 0 = fine so far, -1 would be error, and rc means return code
    uint8_t buf[65536]; // bigger than any UDP packet, so nothing gets cut off, could be just exactly the size of biggest possible buffer, but defenietly bigger is fine too.
    while (atomic_load(&g_running)) { // until Ctrl-C
        ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, NULL, NULL); // waits for one packet, n = its size in bytes. NULLs = we don't need to know who sent it
        if (n < 0) { // ssize_t can be negative (size_t can't), which is how errors are reported
            // Not real errors: EAGAIN/EWOULDBLOCK = timed out, EINTR = interrupted by a signal
            // nothing arriving or interrupted by a signla is not an error we care about, any other error is sign of something being broken, which we do want
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
            perror("recvfrom"); // a real error: print the reason
            rc = -1; // remember that it failed, we can't print the error yet, because the socket has to be closed first, and then return it.
            break; // leave the loop, but still close the socket below
        }
        //take the n bytes that were recieved, cut them onto messages, and put them to the ring. 
        // If the ring is full, throw the message away with FULL_DROP and count it. 
        // Not everything can be caught always, so we prefer to know when we miss something 
        // rahter than it getting lost in the buffer or elsewhere.
        // But it's still bad to miss things, delete is the worst one to miss, due to showing a price that doesn't exist anymore
        // add an modify are rather critical too, because its good to know about existance of a price and its current actual rate
        // trade is the safest one to miss, because it doesn't affect this script or its behavior, but still not a good one, because it's missed information.
        // There can be repairs done to restore accuracy of data, and also markings of possible inaccuracy, but this example doesn't do any of that, just counts how much was lost. That would be an improvement to this.
        feed_buffer(&g_ring, buf, (size_t)n, FULL_DROP, &g_running, st); 
    }
    close(fd); // give the socket back to the OS
    return rc; // tell main how it went
}

// Prints how to run the program and returns 2, the usual exit code for wrong usage
static int usage(const char *prog) { 
    fprintf(stderr, "usage: %s --replay FILE | --udp PORT\n", prog); // prog = the name the program was started with
    return 2; // 2 = used wrong, 1 = failed while running, 0 = fine
}

//entrypoint for the project
int main(int argc, char **argv) {
    // Program name + option + value = 3. Only checks the count, the contents are checked below
    if (argc != 3) return usage(argv[0]);

    // Path of the recorded file to replay. NULL means no file, so use UDP
    // The recorded file is for the tests and keeping the tests consistent
    const char *replay = NULL;
    // Port to listen on. Ports go from 0 to 65535, which is exactly what 16 bits can hold
    uint16_t port = 0;
    // strcmp returns 0 when the strings are equal, so !strcmp means "they match"
    // process of deciding if we want to replay, like as in testing, or do the reaal process of opening up the socket
    if (!strcmp(argv[1], "--replay")) {
        replay = argv[2]; // the text after --replay is the file path
    } else if (!strcmp(argv[1], "--udp")) { // not a replay, so is it live mode?
        // strtol turns the text into a number, and points end at the first character it could
        // not use. "9999" stops at the end of the text ('\0'), "99abc" stops at 'a' = rejected
        char *end; // strtol fills this in
        long v = strtol(argv[2], &end, 10); // 10, to read in base 10
        if (*end != '\0' || v < 1 || v > 65535) { // check that the gotten port is in range, and not unrealistic
            fprintf(stderr, "invalid port: %s\n", argv[2]); // show what was typed, so the typo is easy to spot
            return 2; // 2 means used wrong
        }
        // Safe only after the range check: 70000 would silently become 4464
        port = (uint16_t)v;
    } else {
        // Neither --replay nor --udp
        return usage(argv[0]);
    }
    
    // Tell the OS to call on_sigint on Ctrl-C instead of killing the program
    struct sigaction sa = {0}; // all settings off to begin with
    sa.sa_handler = on_sigint; // the function to call
    sigemptyset(&sa.sa_mask); // don't block any extra signals while it runs
    sigaction(SIGINT, &sa, NULL); // switch it on. NULL = we don't need the old setting

    // Start with an empty ring and an empty book. Has to happen before the second thread starts, since the second thread assumes the ring exists already.
    spsc_init(&g_ring); // & = pass the address, so the original is changed and not a copy
    norm_init(&g_norm); // same here

    // Start the second thread. cons is the handle we use later to wait for it.
    // Arguments: handle, settings (NULL = default), function to run, its argument (NULL = none)
    pthread_t cons; // short for consumer, slightly questionable to shorten variable names while possibly sacrificing clarity
    int err = pthread_create(&cons, NULL, consumer_thread, NULL); // from here on two threads are running
    // Creating a thread can fail, for example if the system is out of memory or threads
    if (err) {
        fprintf(stderr, "pthread_create: %s\n", strerror(err)); // pthreads returns the error instead of setting errno, so perror wouldn't work
        return 1; // can't do anything without the second thread, failed
    }

    // This is where the main thread does all its work, during testing, replay the file
    // otherwise listen on UDP. The main thread stays here until the input ends.
    // st counts dropped and malformed messages, rc is 0 if it went well and -1 if not.
    struct feed_stats st = {0}; // only the main thread uses it, so it doesn't have to be atomic
    int rc = replay ? replay_file(replay, &g_ring, &g_running, &st) // a ? b : c means: if a then b, else c
                    : run_udp(port, &st); // no file given, so go live

    // Shutdown order matters:
    // 1. Say that nothing more is coming, otherwise the consumer never exits and join hangs
    // 2. Wait for the consumer to empty the ring and exit
    // 3. Print. Any earlier and the numbers could still be changing
    atomic_store(&g_producer_done, 1); // step 1
    pthread_join(cons, NULL); // step 2. NULL = the thread has no result to collect

    // The consumer has exited, so g_norm is safe to read from this thread
    norm_print_summary(&g_norm); // step 3
    printf("dropped=%" PRIu64 " malformed=%" PRIu64 "\n", st.dropped, st.malformed); //  the messages we didn't catch, aka how many dropped due to ring being full, and how many couldn't be read due to them being malformed.
    return rc == 0 ? 0 : 1; 
}
