#ifndef ATTACK_MAP_H
#define ATTACK_MAP_H

#include "dbase.h"
#include "intset_sorted.h"

#define N_ATTACK_FEATURES (56 * 4096)

void am_compute_attack_maps(const Position *, IntSetSorted *, IntSetSorted *);

void am_update_clear_attacks(Position *, int, int, int);
void am_update_add_attacks(Position *, int, int, int);

/*
 * Attack feature indices of one side into out (count, or -1 on
 * overflow of cap).  Single definition, shared with nn_extract.c.
 */
int am_compute_attack_indices(const Position *p, int side, int *out, int cap);

void am_attack_index_to_string(const Position *p, int side, int index,
                               char *buffer);

#endif
