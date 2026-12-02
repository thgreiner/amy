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
   IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE,
   ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
   LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
   CONSEQUENTIAL DAMAGES (INCLUDING BUT NOT LIMITED TO, PROCUREMENT OF
   SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
   INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
   CONTRACT STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
   ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
   POSSIBILITY OF SUCH DAMAGE.

*/

/*
 * test_next.c - tests for the move generators next_move() and
 * next_evasion() in next.c.
 *
 * The generators do not produce strictly legal moves. They produce a
 * set of candidate moves (pseudo-legal moves for next_move(), and
 * candidate evasions for next_evasion()); the search (search.c) rejects
 * candidates that leave the side to move in check by making the move,
 * testing dbase_in_check() and undoing it.
 *
 * The invariants under test are therefore:
 *
 *   next_move() (any position):
 *     generated set == pseudo-legal set (dbase_plegal_moves())
 *
 *   next_evasion() (positions in which the side to move is in check,
 *   as used in search.c):
 *     generated set contains no duplicates
 *     generated set is a subset of the pseudo-legal set, i.e. the
 *       generator never emits a structurally invalid move
 *     the legal set (dbase_legal_moves()) is a subset of the
 *       generated set, i.e. no legal evasion is ever missed
 *
 *   next_evasion() in a double check:
 *     no interposition can be legal in a double check (one piece
 *     cannot block two lines to the king), whether the checkers
 *     are a knight plus a slider, or two sliders - the latter
 *     happens when a single move exposes one slider's check while
 *     delivering the other. The generator must therefore emit
 *     exactly the legal (king) evasions and no more; in particular
 *     it must not emit interpositions against either checker.
 */

#include "test_next.h"
#include "dbase.h"
#include "inline.h"
#include "intset_sorted.h"
#include "next.h"
#include "tests.h"
#include "utils.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void fail(const char *what, char *epd, move_t move) {
    fprintf(stderr, "test_next: %s (move %s, epd: %s)\n", what,
            dbase_ics_san(move), epd);
    exit(1);
}

/*
 * Collect the moves produced by a generator until it returns M_NONE,
 * into a sorted set. A duplicate generated move is a test failure.
 * (Test positions must stay below IntSetSorted capacity.)
 */
static void collect_generated(SearchData *sd, move_t (*generator)(SearchData *),
                              IntSetSorted *s, char *epd) {
    next_enter_node(sd);
    for (;;) {
        move_t move = generator(sd);
        if (move == M_NONE)
            break;
        intset_sorted_result_t r = intset_sorted_add(s, move);
        if (r == INTSET_SORTED_PRESENT)
            fail("duplicate generated move", epd, move);
        assert(r == INTSET_SORTED_ADDED);
    }
    next_leave_node(sd);
}

/*
 * Reference move sets, computed independently of next.c via
 * dbase_plegal_moves() / dbase_legal_moves() (the latter makes each
 * move, tests dbase_in_check() and undoes it).
 */
static void reference_moves(Position *p, bool legal, IntSetSorted *s) {
    heap_t heap = heap_allocate();
    heap_push_section(heap);

    if (legal)
        dbase_legal_moves(p, heap);
    else
        dbase_plegal_moves(p, heap);

    for (unsigned i = heap->current_section->start;
         i < heap->current_section->end; i++)
        assert(intset_sorted_add(s, heap->data[i]) == INTSET_SORTED_ADDED);

    heap_pop_section(heap);
    heap_free(heap);
}

/*
 * Set invariants over the sorted move sets: A is a subset of B iff
 * A \ B is empty; A == B iff both differences are empty. The first
 * (smallest) offending element is reported.
 */
static void check_subset(char *epd, const char *what, const IntSetSorted *a,
                         const IntSetSorted *b) {
    IntSetSorted missing;
    intset_sorted_diff(a, b, &missing);
    if (missing.count > 0)
        fail(what, epd, missing.data[0]);
}

static void check_equal_sets(char *epd, const IntSetSorted *a,
                             const IntSetSorted *b) {
    IntSetSorted d;
    intset_sorted_diff(a, b, &d);
    if (d.count > 0)
        fail("move in first set missing from second set", epd, d.data[0]);
    intset_sorted_diff(b, a, &d);
    if (d.count > 0)
        fail("move in second set missing from first set", epd, d.data[0]);
}

/*
 * next_move() must generate exactly the pseudo-legal move set.
 */
static void test_next_move_position(char *epd) {
    Position *p = dbase_create_position_from_epd(epd);
    IntSetSorted pseudo, generated;
    intset_sorted_init(&pseudo);
    intset_sorted_init(&generated);

    reference_moves(p, false, &pseudo);

    SearchData *sd = next_create_data(p);
    collect_generated(sd, next_move, &generated, epd);
    next_free_data(sd);

    check_equal_sets(epd, &generated, &pseudo);

    dbase_free_position(p);
}

/*
 * next_evasion() must generate all legal evasions and nothing that is
 * not pseudo-legal.
 */
static void test_next_evasion_position(char *epd) {
    Position *p = dbase_create_position_from_epd(epd);

    /* next_evasion() is only used for positions in check */
    assert(dbase_in_check(p, p->turn));

    IntSetSorted pseudo, legal, generated;
    intset_sorted_init(&pseudo);
    intset_sorted_init(&legal);
    intset_sorted_init(&generated);

    reference_moves(p, false, &pseudo);
    reference_moves(p, true, &legal);

    SearchData *sd = next_create_data(p);
    collect_generated(sd, next_evasion, &generated, epd);
    next_free_data(sd);

    check_subset(epd, "generated move is not pseudo-legal", &generated,
                 &pseudo);
    check_subset(epd, "legal evasion not generated", &legal, &generated);

    dbase_free_position(p);
}

/*
 * As test_next_evasion_position(), but with the generated set required
 * to be exactly the legal move set. Used for positions in which no
 * candidate other than legal evasions can be generated (no pawns, no
 * capturable pieces, no en passant); any extra generated move - e.g.
 * an illegal interposition in a double check - makes the test fail.
 */
static void test_next_evasion_position_strict(char *epd) {
    Position *p = dbase_create_position_from_epd(epd);

    assert(dbase_in_check(p, p->turn));

    IntSetSorted pseudo, legal, generated;
    intset_sorted_init(&pseudo);
    intset_sorted_init(&legal);
    intset_sorted_init(&generated);

    reference_moves(p, false, &pseudo);
    reference_moves(p, true, &legal);

    SearchData *sd = next_create_data(p);
    collect_generated(sd, next_evasion, &generated, epd);
    next_free_data(sd);

    check_subset(epd, "generated move is not pseudo-legal", &generated,
                 &pseudo);
    check_equal_sets(epd, &generated, &legal);

    dbase_free_position(p);
}

static void test_next_move(void) {
    /* start position */
    test_next_move_position(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

    /* middlegame, black to move, all pieces on the board */
    test_next_move_position(
        "rnbqkbnr/pp1ppppp/8/2p5/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 2");

    /* white to move, en passant target square available (1.e4 e5 2.e5 d5) */
    test_next_move_position(
        "rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 2");

    /* promotion and castling in one position */
    test_next_move_position("3k4/1P6/8/6p1/8/8/8/R3K2R w K g6 0 1");
}

static void test_next_evasion(void) {
    /*
     * Rook check on the 1st rank. Legal evasions: king moves Kd1,
     * Kd2, Ke2, Kf2 (Kf1 is attacked by the rook), and the rook
     * interposition Rf1. The second interposition square (g1) cannot
     * be reached by the rook.
     */
    test_next_evasion_position("5R4/8/8/k7/8/8/8/4K2r w - - 0 1");

    /*
     * Queen check on the e-file. Legal evasions: captures Nxe4 and
     * Re4, the knight interposition Ne6 (the rook cannot reach the
     * other interposition squares e5/e7 because the queen blocks the
     * e-file), and king moves Kd8, Kf8.
     */
    test_next_evasion_position("4K2k/8/8/2N5/4q3/8/8/4R3 w - - 0 1");

    /*
     * Rook check on the 8th rank; the only way to interpose is a
     * promotion (c8=Q/R/B/N). Plus king moves Kd7, Ke7, Kf7, Kf8.
     */
    test_next_evasion_position("r3K2k/2P5/8/8/8/8/8/8 w - - 0 1");

    /* knight check: no interposition is possible, only king moves */
    test_next_evasion_position("7k/8/8/8/4K3/8/5n2/8 w - - 0 1");

    /* pawn check: Kxd6 plus the seven remaining king moves */
    test_next_evasion_position("7k/8/3p4/4K3/8/8/8/8 w - - 0 1");

    /*
     * Pawn check by the pawn that just played d7-d5; besides the eight
     * king moves, the en passant capture exd6 removes the checking
     * pawn and is a legal evasion.
     */
    test_next_evasion_position("7k/8/8/3pP3/2K5/8/8/8 w d6 - 0 1");

    /*
     * Black to move: rook check on the 1st rank; the only
     * interpositions are promotions (c1=Q/R/B/N), plus king moves
     * Kd2, Ke2, Kf2 (Kd1 and Kf1 are attacked by the rook).
     */
    test_next_evasion_position("8/8/8/8/8/8/2p4/R3k2K b - - 0 1");

    /*
     * Rook check; a second black rook (c5) is on the board but does
     * not check the king and must not interfere with the
     * interpositions. Legal: Kd2, Ke2, Kf2, Rb1.
     */
    test_next_evasion_position("1R6/8/8/2r5/8/8/8/r3K3 w - - 0 1");
}

static void test_next_evasion_double_check(void) {
    /*
     * Double check by the rook on a2 and the knight on d4. In a
     * double check only king moves are legal; interpositions are
     * never legal and must not be generated. The white knight on
     * f2 attacks neither checker (so no illegal capture candidates
     * are generated) and occupies the only king flight square that
     * the attack map does not see through the king (f2, behind the
     * king on the rook's rank). The position has no pawns and no
     * en passant, so the generated set must be exactly the five
     * legal king moves Kd1, Kd3, Ke1, Ke3, Kf1.
     *
     * Before the fix for the interposition generation in
     * next_evasion(), this test fails because the generator emits
     * the (illegal) rook interposition Rb2 against the rook check,
     * even though the knight keeps checking the king.
     */
    test_next_evasion_position_strict("7k/8/8/8/3n4/8/r3KN2/1R6 w - - 0 1");
}

static void test_next_evasion_double_check_sliders(void) {
    /*
     * Double check by two sliders: the rook on h1 and the bishop on
     * h4. This is the case a single move can produce by exposing one
     * slider's check while delivering the other (e.g. a bishop move
     * that uncovers a rook check while attacking the king, or a rook
     * move that does the same along a different line). Only the king
     * moves are legal: Kd2 and Ke2 (Kf1 and Kf2 are attacked by the
     * rook and the bishop). The white knight on d1 occupies the only
     * flight square the attack map does not see through the king
     * (d1, behind the king on the rook's rank) and attacks neither
     * checker. There are no pawns and no en passant, so the
     * generated set must be exactly {Kd2, Ke2}.
     *
     * Before the fix, the generator emitted the (illegal)
     * interpositions Nf2 and Rf2 against the bishop check, even
     * though the rook on h1 kept checking the king.
     */
    test_next_evasion_position_strict("5R2/8/8/k7/7b/8/8/3NK2r w - - 0 1");

    /*
     * Same case, rook variant: the rook on a5 and the bishop on g8
     * check the king on a2. This position arises exactly the way
     * the case is described: the rook just moved along the 5th rank
     * (Rd5-a5+), uncovering the bishop's check along the a2-g8
     * diagonal while checking along the a-file. Note that this form
     * requires the rook's checking line (the a-file) to differ from
     * its travel line (the 5th rank).
     *
     * Only Kb1 and Kb2 are legal (Ka3 and Kb3 are attacked by the
     * rook and the bishop; Ka1 is occupied by the white knight, which
     * also covers the flight square the attack map does not see
     * through the king, and attacks neither checker). The generated
     * set must be exactly {Kb1, Kb2}.
     *
     * Before the fix, the generator emitted the (illegal)
     * interpositions Rb3 and Rc4 against the bishop check, even
     * though the rook on a5 kept checking the king.
     */
    test_next_evasion_position_strict("6b1/8/8/r6/1R6/8/K7/N6k w - - 0 1");
}

static unsigned long test_next_search_fully(SearchData *sd, int depth) {
    if (depth == 0)
        return 1;

    unsigned long count = 0;

    next_enter_node(sd);

    Position *p = sd->position;
    bool incheck = dbase_in_check(p, p->turn);
    move_t move;

    while ((move = incheck ? next_evasion(sd) : next_move(sd)) != M_NONE) {
        if (move & M_CANY && !dbase_may_castle(p, move))
            continue;

        /*
        for (int i = 0; i < (10 - depth); i++) {
            char buffer[16];

            print_no_log(1, "  ");
            print_no_log(1, "%s\n", dbase_san(sd->position, move, buffer));
        }
        */

        dbase_do_move(p, move);

        if (!dbase_in_check(p, OPP(p->turn))) {
            count += test_next_search_fully(sd, depth - 1);
        }

        dbase_undo_move(p, move);
    }

    next_leave_node(sd);

    return count;
}

static const char *PERFT_POSITIONS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - -",
    "8/3k4/6N1/8/2N3N1/3K4/8/8 w - -",
    "8/3k3b/6N1/8/2N3N1/3K4/8/8 w - - ",
    "5k2/8/2R2K2/8/8/8/8/8 w - -",
    "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq d6"};

static const unsigned long expected_visits[][7] = {
    {1, 20, 400, 8902, 197281, 4865609, 119060324},
    {1, 48, 2039, 97862, 4085603, 193690690, 8031647685UL},
    {1, 14, 191, 2812, 43238, 674624, 11030083},
    {1, 6, 264, 9467, 422333, 15833292, 706045033},
    {1, 44, 1486, 62379, 2103487, 89941194, 3048196529},
    {1, 46, 2079, 89890, 3894594, 164075551, 6923051137},
    {1, 27, 164, 4185, 19132, 471178, 2496867},
    {1, 21, 161, 3288, 25206, 528832, 5131014},
    {1, 16, 40, 771, 2876, 57307, 219980},
    {1, 31, 704, 21542, 519896, 16284091, 416503988}};

static void test_next_perft(int max_depth) {
    for (unsigned long i = 0; i < sizeof(PERFT_POSITIONS) / sizeof(char *);
         i++) {
        const char *epd = PERFT_POSITIONS[i];

        Position *p = dbase_create_position_from_epd(epd);
        SearchData *sd = next_create_data(p);

        for (int depth = 1; depth < max_depth; depth++) {
            unsigned long visits = test_next_search_fully(sd, depth);

            assert(visits == expected_visits[i][depth]);

            print(0, "    Perft postiton %2d to depth %d count = %12llu OK\n",
                  i + 1, depth, visits);
        }

        next_free_data(sd);
        dbase_free_position(p);
    }
}

static void test_next_perft_shallow(void) { test_next_perft(5); }

void test_all_next(void) {
    RUN_TEST(test_next_move);
    RUN_TEST(test_next_evasion);
    RUN_TEST(test_next_evasion_double_check);
    RUN_TEST(test_next_evasion_double_check_sliders);
    RUN_TEST(test_next_perft_shallow);
}
