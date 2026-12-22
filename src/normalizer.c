#include "normalizer.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

void norm_init(struct normalizer *n) {
    memset(n, 0, sizeof(*n));
}

void norm_apply(struct normalizer *n, const struct md_msg *m) {
    /* The cast keeps the comparison correct when seq wraps at 2^32. */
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
        /* Trades don't move the book in this toy model; just counted. */
        break;
    }
    n->msgs++;
}

void norm_print_summary(const struct normalizer *n) {
    int active = 0;
    for (int i = 0; i < MAX_SYMBOLS; i++)
        if (n->books[i].seen) active++;
    printf("symbols=%d msgs=%" PRIu64 " gaps=%" PRIu64 " rejected=%" PRIu64 "\n",
           active, n->msgs, n->gaps, n->rejected);
}
