/*

    Amy - a chess playing program

    Copyright (c) 2002-2026, Thorsten Greiner
    All rights reserved.

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions are met:

    * Redistributions of source code must retain the above copyright notice,
      this list of conditions and the following disclaimer.

    * Redistributions in binary form must reproduce the above copyright notice,
      this list of conditions and the following disclaimer in the documentation
      and/or other materials provided with the distribution.

   THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
   AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
   IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
   ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
   LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
   CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
   SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
   INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
   CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
   ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
   POSSIBILITY OF SUCH DAMAGE.

*/

#include "attack_map.h"
#include "bitboard.h"
#include "dbase.h"
#include "init.h"
#include "intset_sorted.h"
#include "utils.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// Maps (attacker, defender) to plane index
static int8_t am_plane_index[Queen + 1][Queen + 1];

// Maps plane index to attacker
static int8_t am_attacker_by_plane_index[21];

// Maps plane index to defender
static int8_t am_defender_by_plane_index[21];

// Maps attacker + from/to square to index
static uint16_t am_attack_index[Queen][4096];

// Maps attacker + index to from/to
static uint16_t am_attack_index_reverse[Queen][AM_PLANE_SIZE];

static int am_index(int attacker, int defender, int from, int to, int offset) {
    int plane = am_plane_index[attacker][defender];

    assert(plane != -1);

    int sq = from * 64 + to;
    int index = am_attack_index[attacker - 1][sq];

    assert(index != UINT16_MAX);

    return AM_PLANE_SIZE * (plane + offset) + index;
}

/*
 * The side's canonical frame flip: black squares are rank-flipped
 * (0x38), and the frame is additionally mirrored horizontally (7) when
 * the side's king stands on files e..h.  The two masks commute.
 */
static int am_side_mirror(const Position *p, int side) {
    int mirror = (p->kingSq[side] & 7) > 3 ? 7 : 0;
    if (side == Black) {
        mirror |= 0x38;
    }
    return mirror;
}

static void am_compute_attacks(int from, int attacker, int victim,
                               BitBoard attacks, IntSetSorted *indexes,
                               int mirror, int offset) {
    while (attacks) {
        int to = bitboard_find_set_bit(attacks);
        attacks &= attacks - 1;

        // Deduplicate attacks of equal pieces, keep the one with from < to
        if (attacker == victim && from > to)
            continue;

        int index =
            am_index(attacker, victim, from ^ mirror, to ^ mirror, offset);

        /* The set capacity is a hard bound on the number of attack
         * features per side; reaching it means a real position has
         * more attacks than the network can represent.  Fail loudly
         * instead of silently truncating the map (and with it the
         * accumulator contribution).
         */
        if (intset_sorted_add(indexes, index) == INTSET_SORTED_FULL) {
            print(0,
                  "Attack map overflow: more than %d attack "
                  "features in one position.\n",
                  INTSET_SORTED_MAX);
            exit(1);
        }
    }
}

static void am_compute_all_attacks_of_side(const Position *p, int attacker,
                                           int defender, IntSetSorted *indexes,
                                           int mirror, int offset) {

    // Pawn attacks - include all pawn attacks to pieces
    BitBoard attackers = p->mask[attacker][Pawn];
    while (attackers) {
        int from = bitboard_find_set_bit(attackers);
        attackers &= attackers - 1;

        am_compute_attacks(from, Pawn, Knight,
                           p->atkTo[from] & p->mask[defender][Knight], indexes,
                           mirror, offset);
        am_compute_attacks(from, Pawn, Rook,
                           p->atkTo[from] & p->mask[defender][Rook], indexes,
                           mirror, offset);
    }

    // Knight attacks - include all knight attacks to pieces and pawns
    attackers = p->mask[attacker][Knight];
    while (attackers) {
        int from = bitboard_find_set_bit(attackers);
        attackers &= attackers - 1;

        for (int tp = Pawn; tp <= Queen; tp++) {
            am_compute_attacks(from, Knight, tp,
                               p->atkTo[from] & p->mask[defender][tp], indexes,
                               mirror, offset);
        }
    }

    // Bishop attacks - include all attacks to knights, bishops, rooks and pawns
    attackers = p->mask[attacker][Bishop];
    while (attackers) {
        int from = bitboard_find_set_bit(attackers);
        attackers &= attackers - 1;

        for (int tp = Pawn; tp <= Rook; tp++) {
            am_compute_attacks(from, Bishop, tp,
                               p->atkTo[from] & p->mask[defender][tp], indexes,
                               mirror, offset);
        }
    }

    // Rook attacks - include all attacks to pieces and pawns
    attackers = p->mask[attacker][Rook];
    while (attackers) {
        int from = bitboard_find_set_bit(attackers);
        attackers &= attackers - 1;

        for (int tp = Pawn; tp <= Rook; tp++) {
            am_compute_attacks(from, Rook, tp,
                               p->atkTo[from] & p->mask[defender][tp], indexes,
                               mirror, offset);
        }
    }

    // Queen attacks - include all attacks to pieces and pawns
    attackers = p->mask[attacker][Queen];
    while (attackers) {
        int from = bitboard_find_set_bit(attackers);
        attackers &= attackers - 1;

        for (int tp = Pawn; tp <= Queen; tp++) {
            am_compute_attacks(from, Queen, tp,
                               p->atkTo[from] & p->mask[defender][tp], indexes,
                               mirror, offset);
        }
    }
}

void am_compute_attack_maps(const Position *p, IntSetSorted *indexes_w,
                            IntSetSorted *indexes_b) {
    am_compute_all_attacks_of_side(p, Black, White, indexes_w,
                                   am_side_mirror(p, White), 0);
    am_compute_all_attacks_of_side(p, White, White, indexes_w,
                                   am_side_mirror(p, White),
                                   AM_OFFSET_DEFENDER);
    am_compute_all_attacks_of_side(p, White, Black, indexes_b,
                                   am_side_mirror(p, Black), 0);
    am_compute_all_attacks_of_side(p, Black, Black, indexes_b,
                                   am_side_mirror(p, Black),
                                   AM_OFFSET_DEFENDER);
}

/*
 * Compute the attack feature indices of the given side (own pieces
 * attacking opponent pieces/pawns) into out.  Returns the count, or -1
 * if it would exceed cap.  Shared with nn_extract.c.
 */
int am_compute_attack_indices(const Position *p, int side, int *out, int cap) {
    IntSetSorted indexes;

    intset_sorted_init(&indexes);
    am_compute_all_attacks_of_side(p, !side, side, &indexes,
                                   am_side_mirror(p, side), 0);
    am_compute_all_attacks_of_side(p, side, side, &indexes,
                                   am_side_mirror(p, side), AM_OFFSET_DEFENDER);

    size_t n = intset_sorted_count(&indexes);
    if ((int)n > cap) {
        return -1;
    }
    for (size_t i = 0; i < n; i++) {
        out[i] = intset_sorted_data(&indexes)[i];
    }
    return (int)n;
}

#define RIGHT_ARROW_UTF8 "\xe2\x86\x92"

/*
 * For the given index, return a textual representation in the given position,
 * e.g. "Ne5->f7".
 */
void am_attack_index_to_string(const Position *p, int side, int index,
                               char *buffer) {

    int plane = index / AM_PLANE_SIZE;
    const char *symbol = "x";

    if (plane >= AM_OFFSET_DEFENDER) {
        plane -= AM_OFFSET_DEFENDER;
        symbol = RIGHT_ARROW_UTF8;
    }

    int attacker = am_attacker_by_plane_index[plane];
    int defender = am_defender_by_plane_index[plane];

    int mirror = am_side_mirror(p, side);
    int from_to = am_attack_index_reverse[attacker - 1][index % AM_PLANE_SIZE];

    int to = (from_to & 63) ^ mirror;
    int from = ((from_to >> 6) & 63) ^ mirror;

    assert(defender == TYPE(p->piece[to]));

    snprintf(buffer, 9, "%c%c%c%s%c%c", PieceName[attacker], SQUARE(from),
             symbol, SQUARE(to));
}

static void am_add_attacker_defender_index(int attacker, int defender,
                                           int plane) {
    am_plane_index[attacker][defender] = (int8_t)plane;
    am_attacker_by_plane_index[plane] = (int8_t)attacker;
    am_defender_by_plane_index[plane] = (int8_t)defender;
}

static void am_add_attack_index(int attacker, int from_to, int index) {
    am_attack_index[attacker - 1][from_to] = (uint16_t)index;
    am_attack_index_reverse[attacker - 1][index] = (uint16_t)from_to;
}

void am_init_indexes(void) {
    for (int att = 0; att <= Queen; att++) {
        for (int def = 0; def <= Queen; def++) {
            am_plane_index[att][def] = -1;
        }
    }

    int16_t plane_index = 0;

    am_add_attacker_defender_index(Pawn, Knight, plane_index++);
    am_add_attacker_defender_index(Pawn, Rook, plane_index++);

    for (int def = Pawn; def <= Queen; def++) {
        am_add_attacker_defender_index(Knight, def, plane_index++);
    }

    for (int def = Pawn; def <= Rook; def++) {
        am_add_attacker_defender_index(Bishop, def, plane_index++);
    }

    for (int def = Pawn; def <= Rook; def++) {
        am_add_attacker_defender_index(Rook, def, plane_index++);
    }

    for (int def = Pawn; def <= Queen; def++) {
        am_add_attacker_defender_index(Queen, def, plane_index++);
    }

    print(1, "Created indexes for %d planes.\n", plane_index);

    for (int pc = Pawn; pc <= Queen; pc++) {
        for (int from_to = 0; from_to < 4096; from_to++) {
            am_attack_index[pc - 1][from_to] = UINT16_MAX;
        }
        for (int i = 0; i < AM_PLANE_SIZE; i++) {
            am_attack_index_reverse[pc - 1][i] = UINT16_MAX;
        }
    }

    uint16_t count = 0;
    for (int from = 0; from < 64; from++) {

        BitBoard targets = PawnEPM[White][from] | PawnEPM[Black][from];

        while (targets) {
            int to = bitboard_find_set_bit(targets);
            targets &= targets - 1;

            am_add_attack_index(Pawn, from * 64 + to, count++);
        }
    }

    print(1, "Created indexes for Pawns: %d\n", count);

    count = 0;
    for (int from = 0; from < 64; from++) {
        BitBoard targets = KnightEPM[from];

        while (targets) {
            int to = bitboard_find_set_bit(targets);
            targets &= targets - 1;

            am_add_attack_index(Knight, from * 64 + to, count++);
        }
    }
    print(1, "Created indexes for Knights: %d\n", count);

    count = 0;
    for (int from = 0; from < 64; from++) {
        BitBoard targets = BishopEPM[from];

        while (targets) {
            int to = bitboard_find_set_bit(targets);
            targets &= targets - 1;

            am_add_attack_index(Bishop, from * 64 + to, count++);
        }
    }

    print(1, "Created indexes for Bishops: %d\n", count);

    count = 0;
    for (int from = 0; from < 64; from++) {
        BitBoard targets = RookEPM[from];

        while (targets) {
            int to = bitboard_find_set_bit(targets);
            targets &= targets - 1;

            am_add_attack_index(Rook, from * 64 + to, count++);
        }
    }
    print(1, "Created indexes for Rooks: %d\n", count);

    count = 0;
    for (int from = 0; from < 64; from++) {
        BitBoard targets = QueenEPM[from];

        while (targets) {
            int to = bitboard_find_set_bit(targets);
            targets &= targets - 1;

            am_add_attack_index(Queen, from * 64 + to, count++);
        }
    }

    print(1, "Created indexes for Queens: %d\n", count);
}
