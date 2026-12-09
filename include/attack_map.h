#ifndef ATTACK_MAP_H
#define ATTACK_MAP_H

#include "dbase.h"
#include "intset_sorted.h"

#define AM_OFFSET_DEFENDER 20

#define AM_PLANE_SIZE 1456

#define N_ATTACK_FEATURES (2 * AM_OFFSET_DEFENDER * AM_PLANE_SIZE)

void am_init_indexes(void);

void am_compute_attack_maps(const Position *, IntSetSorted *, IntSetSorted *);

/*
 * Attack feature indices of one side into out (count, or -1 on
 * overflow of cap).  Single definition, shared with nn_extract.c.
 */
int am_compute_attack_indices(const Position *p, int side, int *out, int cap);

void am_attack_index_to_string(const Position *p, int side, int index,
                               char *buffer);

#endif
