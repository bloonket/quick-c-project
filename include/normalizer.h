#ifndef NORMALIZER_H
#define NORMALIZER_H

#include <stdint.h>
#include "protocol.h"

#define MAX_SYMBOLS 256

struct book_level {
    int64_t  price;
    uint32_t qty;
    int      valid;
};

struct symbol_book {
    struct book_level bid;
    struct book_level ask;
    int seen;
};

struct normalizer {
    struct symbol_book books[MAX_SYMBOLS];
    uint64_t msgs;     /* messages applied */
    uint64_t gaps;     /* sequence discontinuities, not messages missed */
    uint64_t rejected; /* symbol_id out of range */
    uint32_t last_seq; /* seq is per feed, so it is tracked here, not per book */
    int      have_seq;
};

void norm_init(struct normalizer *n);
void norm_apply(struct normalizer *n, const struct md_msg *m);
void norm_print_summary(const struct normalizer *n);

#endif /* NORMALIZER_H */
