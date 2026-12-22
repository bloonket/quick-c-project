#include "normalizer.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

//idk if i have anything to say about this, probably should have
void norm_init(struct normalizer *n) {
    memset(n, 0, sizeof(*n));
}

//ok why is this the way it is?
void norm_apply(struct normalizer *n, const struct md_msg *m) {
    if (n->have_seq && m->seq != (uint32_t)(n->last_seq + 1)) n->gaps++;
    n->last_seq = m->seq;
    n->have_seq = 1;

    if (m->symbol_id >= MAX_SYMBOLS) {
        n->rejected++;
        return;
    }
    struct symbol_book *b = &n->books[m->symbol_id];
    struct book_level *level = (m->flags & MSG_FLAG_ASK) ? &b->ask : &b->bid;
    b->seen = 1;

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
    n->msgs++;
}

//for printing result of the normalization aka translation aka whatsup
void norm_print_summary(const struct normalizer *n) {
    int active = 0;
    for (int i = 0; i < MAX_SYMBOLS; i++)
        if (n->books[i].seen) active++;
    printf("symbols=%d msgs=%" PRIu64 " gaps=%" PRIu64 " rejected=%" PRIu64 "\n",
           active, n->msgs, n->gaps, n->rejected);
}
