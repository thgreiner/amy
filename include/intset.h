#ifndef INTSET_H
#define INTSET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef INTSET_MAX
#define INTSET_MAX 48
#endif

/*
 * IntSet — a small, fixed-capacity set of int32_t, kept sorted.
 *
 * Dense int32_t array + count, no allocation, zero-copy access via
 * intset_data; the invariant is that data[0..count) is sorted ascending.
 *
 *   - add / remove / contains: binary search + memmove.
 *   - union / intersect / diff: O(n+m) two-pointer merges.
 */
typedef struct IntSet {
    int32_t data[INTSET_MAX];
    size_t count;
} IntSet;

typedef enum { INTSET_ADDED, INTSET_PRESENT, INTSET_FULL } intset_result_t;

static inline void intset_init(IntSet *s) { s->count = 0; }

intset_result_t intset_add(IntSet *s, int32_t value);

bool intset_remove(IntSet *s, int32_t value);

bool intset_contains(const IntSet *s, int32_t value);

static inline size_t intset_count(const IntSet *s) { return s->count; }

/* dense, sorted, count elems */
static inline const int32_t *intset_data(const IntSet *s) { return s->data; }

/* Result written to *dst (must be distinct from *a and *b).
 * union may return false if the result exceeds capacity (leaves *dst empty);
 * diff and intersect can never overflow. */
bool intset_diff(const IntSet *a, const IntSet *b, IntSet *dst);
bool intset_intersect(const IntSet *a, const IntSet *b, IntSet *dst);
bool intset_union(const IntSet *a, const IntSet *b, IntSet *dst);

#endif /* INTSET_H */
