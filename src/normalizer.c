#include "normalizer.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

// Sets everything to 0, n is a pointer, so this changes the original struct and not a copy.
void norm_init(struct normalizer *n) {
    memset(n, 0, sizeof(*n));
}

// Runs in the second thread, once per message: check that nothing went missing, then save
// the newest price for that product.
void norm_apply(struct normalizer *n, const struct md_msg *m) {
    // Miss anything? Messages are numbered, so after 5 6 is expcted. If 9 comes instead, some got lost on the way.
    // The very first message has nothing before it to compare with, so have_seq skips the check.
    if (n->have_seq && m->seq != (uint32_t)(n->last_seq + 1)) n->gaps++;
    n->last_seq = m->seq;
    n->have_seq = 1;

    // Is the product ID valid? It comes from the network, so it could be anything, and it is
    // used as an array index below. A too big one would read and write memory that isn't ours.
    if (m->symbol_id >= MAX_SYMBOLS) {
        n->rejected++;
        return;
    }

    // Find what to update. Each product has two prices: what buyers want to pay (bid) and
    // what sellers want to get (ask). One bit in flags says which one this message is about.
    struct symbol_book *b = &n->books[m->symbol_id];
    struct book_level *level = (m->flags & MSG_FLAG_ASK) ? &b->ask : &b->bid;
    b->seen = 1;

    // Update it. Keep only the newest price, so adding and changing are the same thing.
    switch (m->type) {
    case MSG_ADD:
    case MSG_MODIFY:
        level->price = m->price; // stored as price * 10000, because floats would round it
        level->qty = m->qty;
        level->valid = 1;
        break;
    case MSG_DELETE:
        level->valid = 0; // the old numbers are still there, this marks them as outdated
        break;
    case MSG_TRADE:
        break; // a sale doesn't change the prices in this version :(
    }
    n->msgs++;
}

// Prints the counters. The number of symbols is a sanity check
void norm_print_summary(const struct normalizer *n) {
    int active = 0; // symbols that had at least one message
    for (int i = 0; i < MAX_SYMBOLS; i++) // checks all 256, fine because it runs once at the end
        if (n->books[i].seen) active++; // set in norm_apply
    // PRIu64 is the right format for uint64_t on each system (llu on Mac, lu on Linux)
    printf("symbols=%d msgs=%" PRIu64 " gaps=%" PRIu64 " rejected=%" PRIu64 "\n",
           active, n->msgs, n->gaps, n->rejected);
}
