#include "normalizer.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

//sets the whole struct to 0 (for what, what does it mean whole strcut to 0, isnt struct just copied object instead of pointed at?) more context needed
void norm_init(struct normalizer *n) {
    memset(n, 0, sizeof(*n));
}

//normalizes the incoming message
void norm_apply(struct normalizer *n, const struct md_msg *m) {
    //part 1, checks if there are any gaps (lets go into more detail)
    if (n->have_seq && m->seq != (uint32_t)(n->last_seq + 1)) n->gaps++;
    n->last_seq = m->seq;
    n->have_seq = 1;

    //ig this is rejecting bad symols so huh whats up? idk 
    if (m->symbol_id >= MAX_SYMBOLS) {
        n->rejected++;
        return;
    }
    struct symbol_book *b = &n->books[m->symbol_id];
    struct book_level *level = (m->flags & MSG_FLAG_ASK) ? &b->ask : &b->bid;
    b->seen = 1;

    //yeah we need to go into high deail into thsi, what it means etc.
    switch (m->type) {
    case MSG_ADD:
    case MSG_MODIFY:
        level->price = m->price;
        level->qty = m->qty;
        level->valid = 1;
        break;
    case MSG_DELETE:
        level->valid = 0;
        break;
    case MSG_TRADE:
        break;
    }
    n->msgs++; //and yeah lets not forget to mention what this is for
}

//Prints the result of the normalization aka translation and how  mmany symbols appeared (why lol? for the output? is that standard fintech thingy?)
void norm_print_summary(const struct normalizer *n) {
    int active = 0;
    for (int i = 0; i < MAX_SYMBOLS; i++)
        if (n->books[i].seen) active++;
    printf("symbols=%d msgs=%" PRIu64 " gaps=%" PRIu64 " rejected=%" PRIu64 "\n", //we should probably go into detail on why the print looks like a mess like this haha
           active, n->msgs, n->gaps, n->rejected);
}
