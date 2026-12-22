#include "net_udp.h"

#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

//Feeds a buffer into the ring(a bit confusing naming? is it standard? ). 
//Cuts the bytes into 24-byte messages (bytes into 24-byte messages, does that even make sense? if one byte is cut its not a byte anymore or am i missing something?), 
//Decodes each and pushes the 24-byte message (are they really always 24 bytes?). 
// If the ring is full,eplay waits and UDP drops.
//help me comment more on this, like what happense where exactly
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
            if (!atomic_load(running)) return; 
            usleep(50);
        }
    }
    if (off != len) st->malformed++; 
}

//ok so this is a replay, we should put single line comments. BUT what do we need it for exactly?? is it to not stuck the queue and still be able to read the messages?
int replay_file(const char *path, struct spsc_ring *r,
                const atomic_int *running, struct feed_stats *st) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return -1;
    }
    
    uint8_t buf[MD_MSG_SIZE * 256];
    size_t n;
    while (atomic_load(running) && (n = fread(buf, 1, sizeof(buf), f)) > 0)
        feed_buffer(r, buf, n, FULL_WAIT, running, st);

    int err = ferror(f);
    if (err) perror(path);
    fclose(f);
    return err ? -1 : 0;
}

//opens a port, anything can send to it, lets go to more details line by line and also why different variable types were chosen
int udp_open(uint16_t port) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }
    
    //check every 200ms, if ctrl+c was pressed to avoid leaving sockets open, open sockets can cause memory smth smth.. (lets continue why its bad)
    struct timeval tv = {.tv_sec = 0, .tv_usec = 200 * 1000};
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt");
        close(fd);
        return -1;
    }

    //defining adress to listne on in any ntework
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { //this is for closing, but why exactly like this? why is it done like this? Need to go line by line again?
        perror("bind");
        close(fd);
        return -1;
    }
    return fd; //what are we returning?
}
