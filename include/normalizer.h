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
    uint64_t msgs;     
    uint64_t gaps;    
    uint64_t rejected; 
    uint32_t last_seq; 
    int      have_seq;
};

void norm_init(struct normalizer *n);
void norm_apply(struct normalizer *n, const struct md_msg *m);
void norm_print_summary(const struct normalizer *n);

#endif /* NORMALIZER_H */
