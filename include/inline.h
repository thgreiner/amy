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

#ifndef INLINE_H
#define INLINE_H

#include "bitboard.h"
#include "dbase.h"
#include "types.h"
#include <stdint.h>

#define ABS(x) ((x) < 0 ? -(x) : (x))
#define MAX(x, y) ((x) > (y) ? (x) : (y))
#define MIN(x, y) ((x) < (y) ? (x) : (y))

static const BitBoard ShiftUpMask = 0xffffffffffffff00;
static const BitBoard ShiftDownMask = 0xffffffffffffff;
static const BitBoard ShiftLeftMask = 0xfefefefefefefefe;
static const BitBoard ShiftRightMask = 0x7f7f7f7f7f7f7f7f;

static inline BitBoard bitboard_shift_up(BitBoard x) {
    return (x << 8) & ShiftUpMask;
}

static inline BitBoard bitboard_shift_down(BitBoard x) {
    return (x >> 8) & ShiftDownMask;
}

static inline BitBoard bitboard_shift_left(BitBoard x) {
    return (x << 1) & ShiftLeftMask;
}

static inline BitBoard bitboard_shift_right(BitBoard x) {
    return (x >> 1) & ShiftRightMask;
}

/**
 * Calculate the 'king distance' between two squares.
 * This the number of king moves to go from sq1 to sq2.
 */
static inline int dbase_king_dist(int sq1, int sq2) {
    int file_dist = ABS((sq1 & 7) - (sq2 & 7));
    int rank_dist = ABS((sq1 >> 3) - (sq2 >> 3));

    return MAX(file_dist, rank_dist);
}

/**
 * Calculate the distance of 'sq' to any edge on the chessboard
 */
static inline int dbase_edge_dist(int sq) {
    int filedist = MIN(sq & 7, 7 - (sq & 7));
    int rankdist = MIN(sq >> 3, 7 - (sq >> 3));

    return MAX(filedist, rankdist);
}

/**
 * Create a move from from square, to square and flags.
 */
static inline move_t dbase_make_move(int from, int to, int flags) {
    return (move_t)(from | (to << 6) | flags);
}

/**
 * Create a promotion move from from square, to square and flags.
 */
static inline move_t dbase_make_promotion(int from, int to, int type,
                                          int flags) {
    return (move_t)(from | (to << 6) | (type << M_PROMOTION_OFFSET) | flags);
}

/**
 * Returns if the square is a promotion square.
 */
static inline bool dbase_is_promo_square(int sq) {
    int rank = sq >> 3;
    return rank == 0 || rank == 7;
}

/*
 * Test whether a side is in check
 */
static inline bool dbase_in_check(Position *p, int side) {
    int sq = p->kingSq[side];
    return (p->atkFr[sq] & p->mask[!side][0]);
}

/*
 * Determine type of promotion from move
 */
static inline int8_t dbase_promo_type(move_t move) {
    return (move & M_PROMOTION_MASK) >> M_PROMOTION_OFFSET;
}

/*
 * Fast square root of an integer.
 */
static inline int int_sqrt(int x) {
    if (x <= 0) {
        return 0;
    }
#if HAVE___BUILTIN_CLZ
    int estimate = 1 << ((32 - __builtin_clz(x)) / 2);
#else
    int estimate = x / 2;
#endif
    estimate = (estimate + x / estimate) / 2;
    return (estimate + x / estimate) / 2;
}

static inline int clamp(int value, int min_value, int max_value) {
    if (value <= min_value) {
        return min_value;
    } else if (value >= max_value) {
        return max_value;
    } else {
        return value;
    }
}

#endif /* INLINE_H */
