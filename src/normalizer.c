#include "normalizer.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

// Sets everything to 0, n is a pointer, so this changes the original struct and not a copy.
void norm_init(struct normalizer *n) {
    memset(n, 0, sizeof(*n));
}

// Runs in the second thread. Applies one message to the book.
void norm_apply(struct normalizer *n, const struct md_msg *m) {
    // Part 1: gaps. After 5 we expect 6; if 9 arrives, that is one gap (not three).
    // have_seq skips the check for the first message. The cast handles seq wrapping back to 0.
    // Possible improvement: a late message counts as a gap but still overwrites newer data.
    if (n->have_seq && m->seq != (uint32_t)(n->last_seq + 1)) n->gaps++; // not the number expected
    n->last_seq = m->seq; // avoid counting one gap again
    n->have_seq = 1; // from now on there is a number to compare with

    // Rejecting unknown symbols. Apparently without this,
    // a bad ID from the network would access memory outside the books array.
    if (m->symbol_id >= MAX_SYMBOLS) { // slots are numbered 0 to 255
        n->rejected++; // count it, so it isn't silent
        return; // never touch the book with a bad ID
    }
    struct symbol_book *b = &n->books[m->symbol_id]; // the ID is the array index, so finding it is instant. Pointer, so we change the original
    struct book_level *level = (m->flags & MSG_FLAG_ASK) ? &b->ask : &b->bid; // & picks out one bit of flags: 1 = ask, 0 = bid
    b->seen = 1; // for counting active symbols in the summary

    // Part 3: update the book. bid = what buyers offer, ask = what sellers want, and level
    // already points at the right one. ADD and MODIFY share the same code, DELETE marks the
    // price as not valid, TRADE is only counted. Simplified: real books keep many price levels.
    switch (m->type) { // no default needed, the decoder already threw away unknown types
    case MSG_ADD: // no break, so it continues into MODIFY on purpose
    case MSG_MODIFY: // both just set the newest values
        level->price = m->price; // whole number = price * 10000, because floats can't store most decimals exactly
        level->qty = m->qty; // how many are offered at that price
        level->valid = 1; // there is a real price here now
        break; // done, don't fall into DELETE
    case MSG_DELETE: // the offer is gone
        level->valid = 0; // the old numbers stay, but this says to ignore them
        break; // done
    case MSG_TRADE: // someone bought or sold
        break; // nothing to change in this simple version
    }
    // Messages applied. Rejected ones returned earlier, so they are not counted here
    n->msgs++;
}

// Prints the counters. The number of symbols is a sanity check: if the feed has 8, we should
// see 8.
void norm_print_summary(const struct normalizer *n) {
    int active = 0; // symbols that had at least one message
    for (int i = 0; i < MAX_SYMBOLS; i++) // checks all 256, fine because it runs once at the end
        if (n->books[i].seen) active++; // set in norm_apply
    // PRIu64 is the right format for uint64_t on each system (llu on Mac, lu on Linux), and C
    // glues strings next to each other together
    printf("symbols=%d msgs=%" PRIu64 " gaps=%" PRIu64 " rejected=%" PRIu64 "\n",
           active, n->msgs, n->gaps, n->rejected); // same order as in the text above
}
