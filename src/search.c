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

/*
 * search.c - tree searching routines
 */

#include "search.h"
#include "bookup.h"
#include "bpd.h"
#include "commands.h"
#include "config.h"
#include "dbase.h"
#include "hashtable.h"
#include "heap.h"
#include "init.h"
#include "inline.h"
#include "mates.h"
#include "neural_net.h"
#include "next.h"
#include "outlier.h"
#include "probe.h"
#include "random.h"
#include "recog.h"
#include "search_io.h"
#include "state_machine.h"
#include "swap.h"
#include "time_ctl.h"
#include "utils.h"

#include <stdint.h>
#include <string.h>

#if HAVE_LIBPTHREAD
#include "safe_malloc.h"
#include <pthread.h>
#endif

#if HAVE_UNISTD_H
#include <unistd.h>
#endif

#define NULLMOVE 1
#define FUTILITY 1
#define EXTENDED_FUTILITY 1
#define RAZORING 1
#define HISTORY_MALUS 1

#define REVERSE "\x1B[7m"
#define NORMAL "\x1B[0m"

#define DEFERRED_DEPTH_OFFSET 32768

/*
 * We use fractional ply extensions.
 * See D. Levy, D. Broughton and M. Taylor: The SEX Algorithm in Computer Chess
 * ICCA Journal, Volume 2, No. 1, pp. 10-22.
 */
static const int OnePly = 16;

/*
 * Check extensions. Every check is extended one ply. Additional extensions
 * are awarded if there is only one legal reply or if it is a double or
 * discovered check.
 */

static const int ExtendInCheck = 16;
static const int ExtendDoubleCheck = 4;
static const int ExtendDiscoveredCheck = 4;
static const int ExtendSingularReply = 12;

/*
 * A passed pawn push to the seventh rank is extended.
 */

static const int ExtendPassedPawn = 14;
static const int ExtendZugzwang = 12;

/*
 * The tree below a null move is searched with reduced search depth.
 */

static const int ReduceNullMove = 65;

/*
 * Captures and recaptures are extended.
 */

static const int16_t ExtendRecapture[] = {0, 4, 6, 6, 8, 10};

static const int PVWindow = 250;
static const int ResearchWindow = 1500;

/**
 * search tree data
 */

OPTIONAL_ATOMIC int MaxDepth;

OPTIONAL_ATOMIC unsigned long RCExt, ChkExt, DiscExt, DblExt, SingExt, PPExt,
    ZZExt;
OPTIONAL_ATOMIC unsigned long NMTry, NMCut;
unsigned long HardLimit, SoftLimit, SoftLimit2;
unsigned long StartTime, WallTimeStart;
unsigned long CurTime;
unsigned long FHTime;

bool AbortSearch;
bool NeedTime = false;
int PrintOK;
static int MaxSearchDepth = MAX_TREE_SIZE - 1;
int DoneAtRoot;
static int EGTBDepth = 0;

static int NodesPerCheck;

static OPTIONAL_ATOMIC unsigned long TotalNodes;

#if MP
int NumberOfCPUs;
#endif

/*
 * Search stati
 */

enum {
    Searching = 1,
    Pondering = 2,
    Puzzling = 3,
    Analyzing = 4,
    Interrupted = 5
};

enum { PVNode = 0, AllNode = 1, CutNode = 2, CutNodeNoNull = 3 };

static int SearchMode = Searching;

/* Permanent Brain Variables */
int PBMove, PBActMove;
int PBHit;
int PBAltMove;

static char BestLine[2048];
static char ShortBestLine[2048];
static char AnalysisLine[4096];

OPTIONAL_ATOMIC unsigned long HTry, HHit, STry, SHit;

/* prototypes for search routines */

static int search_quies(SearchData *, int, int, int);
#if MP
static int search_negascout(SearchData *, int, int, int, int, int);
#else
static int search_negascout(SearchData *, int, int, int, int);
#endif

/*
 * Threshold for bpd logging: log only "quiet" positions, i.e. those
 * where the search evaluation is within this many millipawns of the
 * static evaluation. This filters out tactical positions, mate and
 * EGTB scores.
 */
static const int bpd_log_eval_diff_threshold = 650;

/* search routines */

/*
 * Check if search should be terminated
 *
 * Here we also handle the case that we are in Permanent Brain and have to
 * check for user input.
 *
 */
static bool search_terminate(SearchData *sd) {
    if ((sd->nodes_cnt + sd->qnodes_cnt) > sd->check_nodes_cnt) {
        unsigned long now = utils_get_time();

        sd->check_nodes_cnt = sd->nodes_cnt + sd->qnodes_cnt + NodesPerCheck;
        if (AbortSearch)
            return true;

        CurTime = now;
        if (CurTime > (StartTime + ONE_SECOND))
            PrintOK = true;

        if (sd->master && utils_input_ready()) {
            char buffer[64];
            Command *theCommand;

            utils_read_line(buffer, 64);

            /*
             * the '.' command can only be handled here
             */

            if (buffer[0] == '.') {
                print_no_log(0, "stat01: %d %ld %d %d %d\n",
                             (CurTime - StartTime), TotalNodes, sd->depth,
                             sd->nrootmoves - sd->movenum - 1, sd->nrootmoves);
            }

            theCommand = cmd_parse_input(buffer);

            if (theCommand) {
                if (SearchMode == Pondering && theCommand->move != M_NONE) {
                    if (theCommand->move == PBActMove) {
                        PBHit = true;
                        SearchMode = Searching;
                        print(1, "OK!\n");
                        WallTimeStart = now;

                        if (CurTime >= HardLimit)
                            return true;
                        if (DoneAtRoot)
                            return true;

                        return false;
                    } else {
                        PBHit = false;
                        PBAltMove = theCommand->move;
                        return true;
                    }
                }

                if (SearchMode == Puzzling && theCommand->move != M_NONE) {
                    PBAltMove = theCommand->move;
                    return true;
                }

                if (SearchMode == Analyzing && theCommand->move != M_NONE) {
                    cmd_execute(theCommand);
                    return true;
                }

                if (theCommand->allowed_during_search) {
                    cmd_execute(theCommand);

                    if (theCommand->interrupts_search) {
                        SearchMode = Interrupted;
                        return true;
                    }
                }
            }
        }

        if (SearchMode == Searching) {
            if (CurTime >= HardLimit)
                return true;
        }
    }
    return false;
}

static int search_mate_depth(int score) {
    if (score > CMLIMIT) {
        return INF - score + 1;
    } else if (score < -CMLIMIT) {
        return score + INF + 1;
    }
    return MaxDepth;
}

/*
 * Support routine for recpature extensions
 */

static bool search_is_recapture(int piece1, int piece2) {
    switch (TYPE(piece1)) {
    case Knight:
    case Bishop:
        return (TYPE(piece2) == Knight || TYPE(piece2) == Bishop);
    default:
        return TYPE(piece1) == TYPE(piece2);
    }
}

/*
 * Decide wether to extend the check due to the following conditions:
 *  - double check
 *  - discovered check
 *  - check with only one legal response
 *
 */

static int search_check_extend(Position *p) {
    int kp = p->kingSq[p->turn];
    BitBoard att;

    att = p->atkFr[kp] & p->mask[OPP(p->turn)][0];

    if (bitboard_count_bits(att) > 1) {

        /*
         * double check, the king has to move
         * count no. of flight squares, if only one, extend deeper
         *
         */

        BitBoard ff;

        int i;
        int cnt = 0;

        DblExt++;

        ff = KingEPM[kp] & ~p->mask[p->turn][0];
        att &= p->slidingPieces;

        while (att) {
            i = bitboard_find_set_bit(att);
            att &= att - 1;
            ff &= ~Ray[i][kp];
        }

        while (ff) {
            i = bitboard_find_set_bit(ff);
            ff &= ff - 1;
            if (!(p->atkFr[i] & p->mask[OPP(p->turn)][0]))
                cnt++;
            if (cnt > 1)
                return ExtendDoubleCheck;
        }
    } else {
        BitBoard ff;
        BitBoard def;
        BitBoard tmp;

        int atp = bitboard_find_set_bit(att);
        int cnt = 0;
        int i;
        int nd = 0;

        /* discovered check */
        if (atp != M_TO((p->actLog - 1)->gl_Move)) {
            DiscExt++;
            nd = ExtendDiscoveredCheck;
        }

        ff = KingEPM[kp] & ~p->mask[p->turn][0];

        i = bitboard_find_set_bit(att);
        if (bitboard_tst_bit(p->slidingPieces, i))
            ff &= ~Ray[i][kp];

        /* check for king flight squares */
        while (ff) {
            i = bitboard_find_set_bit(ff);
            ff &= ff - 1;
            if (!(p->atkFr[i] & p->mask[OPP(p->turn)][0]))
                cnt++;
            if (cnt > 1)
                return nd;
        }

        /* Find all non-pinned defenders */
        def = p->mask[p->turn][0] & ~p->mask[p->turn][King];

        tmp = (p->mask[OPP(p->turn)][Bishop] | p->mask[OPP(p->turn)][Queen]) &
              BishopEPM[kp];
        while (tmp) {
            BitBoard tmp2;
            i = bitboard_find_set_bit(tmp);
            tmp &= tmp - 1;
            tmp2 = InterPath[i][kp];
            if (tmp2 && !(p->mask[OPP(p->turn)][0] & tmp2)) {
                tmp2 &= p->mask[p->turn][0];
                if (bitboard_count_bits(tmp2) == 1) {
                    bitboard_clr_bit(def, bitboard_find_set_bit(tmp2));
                }
            }
        }

        tmp = (p->mask[OPP(p->turn)][Rook] | p->mask[OPP(p->turn)][Queen]) &
              RookEPM[kp];
        while (tmp) {
            BitBoard tmp2;
            i = bitboard_find_set_bit(tmp);
            tmp &= tmp - 1;
            tmp2 = InterPath[i][kp];
            if (tmp2 && !(p->mask[OPP(p->turn)][0] & tmp2)) {
                tmp2 &= p->mask[p->turn][0];
                if (bitboard_count_bits(tmp2) == 1) {
                    bitboard_clr_bit(def, bitboard_find_set_bit(tmp2));
                }
            }
        }

        /* All non-pinned defenders are in 'def' */
        tmp = p->atkFr[atp] & def;

        cnt += bitboard_count_bits(tmp);
        if (cnt > 1)
            return nd;

        /* if possible, try an interposition */
        if (bitboard_tst_bit(p->slidingPieces, atp)) {
            tmp = InterPath[atp][kp];
            while (tmp) {
                BitBoard tmp2;
                i = bitboard_find_set_bit(tmp);
                tmp &= tmp - 1;
                if ((tmp2 = p->atkFr[i] & def)) {
                    cnt += bitboard_count_bits(tmp2);
                }
                if (p->turn == White && (i - 8) > 0 &&
                    bitboard_tst_bit(p->mask[White][Pawn], i - 8) &&
                    bitboard_tst_bit(def, i - 8))
                    cnt++;
                if (p->turn == Black && (i + 8) < 64 &&
                    bitboard_tst_bit(p->mask[Black][Pawn], i + 8) &&
                    bitboard_tst_bit(def, i + 8))
                    cnt++;
                if (cnt > 1)
                    return nd;
            }
        }
    }

    /* If we get here, we have only one legal move. */

    SingExt++;
    return ExtendSingularReply;
}

/*
 * Compute an optimistic score for a move.
 */

static int search_score_move(Position *p, move_t move) {
    int score = 0;

    if (move & M_CAPTURE)
        score += Value[TYPE(p->piece[M_TO(move)])];
    if (move & M_PROMOTION_MASK)
        score += Value[dbase_promo_type(move)] - Value[Pawn];
    else if (TYPE(p->piece[M_FROM(move)]) == Pawn) {
        if (p->turn == White && M_TO(move) >= a7) {
            score += Value[Bishop];
        }
        if (p->turn == Black && M_TO(move) <= h2) {
            score += Value[Bishop];
        }
    }

    if (move & M_ENPASSANT)
        score += Value[Pawn];

    return score;
}

#ifdef DEBUG_HISTORY
static int history_max = 0;
static int history_min = 0;
#endif

const int max_history_value = 32767;

/*
 * Update the history entry with the given value.
 */
static void search_update_history(int16_t *entry, int value) {
    if (value > max_history_value) {
        value = max_history_value;
    } else if (value < -max_history_value) {
        value = -max_history_value;
    }

    *entry += (int16_t)(value - ABS(value) * (*entry) / max_history_value);
}

/*
 * Store the result of the full width search
 */
static void search_store_result(SearchData *sd, int score, int alpha, int beta,
                                move_t move, int depth, int threat) {
    const Position *p = sd->position;

    if (!(move & M_TACTICAL) && score >= beta) {

        int bonus = depth / 5 + 1;

        if (bonus <= 0) {
            print(1, "bonus = %d\n", bonus);
            exit(1);
        }

        int move_masked = move & 4095;

        search_update_history(&sd->historyTab[p->turn][move_masked], bonus);

#ifdef DEBUG_HISTORY
        if (sd->historyTab[p->turn][move_masked] > history_max) {
            history_max = sd->historyTab[p->turn][move_masked];
            print(1, "history min = %d max = %d \r", history_min, history_max);
        }
#endif

#ifdef HISTORY_MALUS
        SearchStatus *st = sd->current;

        if (st->st_phase == HistoryMoves) {
            heap_section_t s = sd->non_tactical_moves_heap->current_section;
            for (unsigned int i = s->start; i < s->end; i++) {
                int previous_move_masked =
                    sd->non_tactical_moves_heap->data[i] & 4095;
                if (previous_move_masked != move_masked) {
                    search_update_history(
                        &sd->historyTab[p->turn][previous_move_masked], -bonus);

#ifdef DEBUG_HISTORY
                    if (sd->historyTab[p->turn][previous_move_masked] <
                        history_min) {
                        history_min =
                            sd->historyTab[p->turn][previous_move_masked];
                        print(1, "history min = %d max = %d \r", history_min,
                              history_max);
                    }
#endif
                }
            }
        }
#endif
    }

    ht_store(p->hkey, score, alpha, beta, move, depth, threat, sd->ply
#if MP
             ,
             sd->localHashTable
#endif
    );
}

/*
 * The quiescence search.
 *
 * we only do a full width search if the side to move was in check since
 * the horizon, otherwise we do only a capture search.
 *
 */

static int search_quies(SearchData *sd, int alpha, int beta, int depth) {
    Position *p = sd->position;
    int best;
    move_t move;
    int talpha;
    int tmp;

    next_enter_node(sd);

    sd->qnodes_cnt++;
    TotalNodes++;

    /* max search depth reached */
    if (sd->ply >= MaxDepth || dbase_repeated(p, false)) {
        best = 0;
        goto EXIT;
    }

    /*
     * Probe recognizers. If the probe is successful, use the
     * recognizer score as evaluation score.
     *
     * Otherwise, use nn_evaluate_position()
     */

    switch (recog_probe(p, &tmp)) {
    case ExactScore:
        best = tmp;
        goto EXIT;
    case LowerBound:
        best = tmp;
        if (best >= beta) {
            goto EXIT;
        }
        break;
    case UpperBound:
        best = tmp;
        if (best <= alpha) {
            goto EXIT;
        }
        break;
    default:
        best = nn_evaluate_position(p);
        break;
    }

    if (best >= beta) {
        goto EXIT;
    }

    talpha = MAX(alpha, best);

    while ((move = next_move_q(sd, alpha)) != M_NONE) {
        dbase_do_move(p, move);
        if (dbase_in_check(p, OPP(p->turn)))
            dbase_undo_move(p, move);
        else {
            tmp = -search_quies(sd, -beta, -talpha, depth - 1);
            dbase_undo_move(p, move);
            if (tmp >= beta) {
                best = tmp;
                goto EXIT;
            }
            if (tmp > best) {
                best = tmp;
                if (best > talpha) {
                    talpha = best;
                }
            }
        }
    }

EXIT:

    next_leave_node(sd);

    return best;
}

/*
 * Determines whether the side to move is unlikely to be in zugzwang.
 */
static bool is_zugzwang_unlikely(Position *p) {
    return (bitboard_count_bits(p->mask[p->turn][Queen]) > 0) ||
           (bitboard_count_bits(p->mask[p->turn][Knight] |
                                p->mask[p->turn][Bishop] |
                                p->mask[p->turn][Rook]) >= 2);
}

#include "safe_malloc.h"

static void search_print_moves_leading_to_position(SearchData *sd) {
    Position *p = sd->position;

    move_t *history = safe_malloc(sd->ply * sizeof(move_t));

    for (int i = sd->ply-1; i >=0; i--) {
        move_t move = (p->actLog - 1)->gl_Move;
        history[i] = move;

        if (move == M_NULL) {
            dbase_undo_null(p);
        } else {
            dbase_undo_move(p, move);
        }
    }

    for (int i=0; i <sd->ply; i++) {
        char buffer[16];

        move_t move = history[i];

        if (move == M_NULL) {
            print(1, "<null> ");
            dbase_do_null(p);
        } else {
            print(1, "%s ", dbase_san(p, move, buffer));
            dbase_do_move(p, move);
        }
    }

    free(history);
}
/*
 * The main search_negascout routine with handles things like
 * search extensions, hash table lookup etc.
 *
 * It recursively calls itself until depth is exhausted.
 * Than `search_quies` is called.
 *
 * This is modified to perform an 'ABDADA' search if MP is defined.
 * See Jean-Christophe Weill, "The ABDADA Distributed Minimax-Search Algorithm"
 * ICCA Journal, Volume 19, No. 1, pp. 3-16
 */
static int search_negascout(SearchData *sd, const int alpha, const int beta,
                            const int depth, int node_type
#if MP
                            ,
                            int exclusiveP
#endif /* MP  */
) {
    Position *p = sd->position;
    SearchStatus *st;
    int best = -INF;
    move_t bestm = M_NONE;
    int tmp;
    int talpha;
    int lmove;
    move_t move;
    int extend = 0;
    bool threat = false;
    int next_type;
    bool was_futile = false;
    unsigned int moves_tried = 0;
#if FUTILITY
    int is_futile;
    int optimistic = 0;
#endif

    next_enter_node(sd);

    sd->nodes_cnt++;
    TotalNodes++;

    unsigned long nodes_at_start = TotalNodes;

    /* check for search termination */
    if (sd->master && search_terminate(sd)) {
        AbortSearch = true;
        goto EXIT;
    }

    /* max search depth reached */
    if (sd->ply >= MaxDepth)
        goto EXIT;

    if (dbase_repeated(p, false)) {
        best = 0;
        goto EXIT;
    }

    /*
     * check extension
     */

    const bool incheck = dbase_in_check(p, p->turn);
    if (incheck && p->material[p->turn] > 0) {
        extend += search_check_extend(p);
        ChkExt++;
    }

    /*
     * Check the hashtable
     */

    st = sd->current;

    HTry++;
#if MP
    switch (ht_probe(p->hkey, &tmp, depth, &(st->st_hashmove), &threat, sd->ply,
                     exclusiveP, sd->localHashTable))
#else
    switch (
        ht_probe(p->hkey, &tmp, depth, &(st->st_hashmove), &threat, sd->ply))
#endif /* MP */
    {
    case ExactScore:
        HHit++;
        best = tmp;
        goto EXIT;
    case UpperBound:
        if (tmp <= alpha) {
            HHit++;
            best = tmp;
            goto EXIT;
        }
        break;
    case LowerBound:
        if (tmp >= beta) {
            HHit++;
            best = tmp;
            goto EXIT;
        }
        break;
    case Useless:
        threat = !incheck && mates_threat(p, OPP(p->turn));
        break;
#if MP
    case OnEvaluation:
        best = -ON_EVALUATION;
        goto EXIT;
#endif
    default:
        break;
    }

    /*
     * Probe EGTB
     */

    if (depth > EGTBDepth && probe_egtb(p, &tmp, sd->ply)) {
        best = tmp;
        goto EXIT;
    }

    /*
     * Probe recognizers
     */

    switch (recog_probe(p, &tmp)) {
    case ExactScore:
        best = tmp;
        goto EXIT;
    case LowerBound:
        if (tmp >= beta) {
            best = tmp;
            goto EXIT;
        }
        break;
    case UpperBound:
        if (tmp <= alpha) {
            best = tmp;
            goto EXIT;
        }
        break;
    }

#if NULLMOVE

    /*
     * Null move search.
     * See Christian Donninger, "Null Move and Deep Search"
     * ICCA Journal Volume 16, No. 3, pp. 137-143
     */

    if (!incheck && node_type == CutNode && !threat) {
        int next_depth;
        int nms;

        NMTry++;

        next_depth = depth - ReduceNullMove;
        moves_tried++;

        dbase_do_null(p);
        if (next_depth < 0) {
            nms = -search_quies(sd, -beta, -beta + 1, 0);
        } else {
#if MP
            nms =
                -search_negascout(sd, -beta, -beta + 1, next_depth, AllNode, 0);
#else
            nms = -search_negascout(sd, -beta, -beta + 1, next_depth, AllNode);
#endif
        }
        dbase_undo_null(p);

        if (AbortSearch)
            goto EXIT;
        if (nms >= beta) {
            if (is_zugzwang_unlikely(p)) {
                NMCut++;
                best = nms;
                goto EXIT;
            } else {
                if (next_depth < 0) {
                    nms = search_quies(sd, beta - 1, beta, 0);
                } else {
#if MP
                    nms = search_negascout(sd, beta - 1, beta, next_depth,
                                           CutNodeNoNull, 0);
#else
                    nms = search_negascout(sd, beta - 1, beta, next_depth,
                                           CutNodeNoNull);
#endif
                }

                if (nms >= beta) {
                    NMCut++;
                    best = nms;
                    goto EXIT;
                } else {
                    extend += ExtendZugzwang;
                    ZZExt++;
                }
            }
        } else if (nms <= -CMLIMIT) {
            threat = true;
        }
    }
#endif /* NULLMOVE */

    lmove = (p->actLog - 1)->gl_Move;
    int reduce_extensions = (sd->ply > 2 * sd->depth);

    talpha = alpha;

    switch (node_type) {
    case AllNode:
        next_type = CutNode;
        break;
    case CutNode:
    case CutNodeNoNull:
        next_type = AllNode;
        break;
    default:
        next_type = PVNode;
        break;
    }

#if FUTILITY
    is_futile = !incheck && !threat && alpha < CMLIMIT && alpha > -CMLIMIT;
    if (is_futile) {
        optimistic = eval_material_balance(p) + p->maxpos_state.maxpos;
    }
#endif /* FUTILITY */

    /*
     * Internal iterative deepening. If we do not have a move, we try
     * a shallow search to find a good candidate.
     */

    if (depth > 3 * OnePly && ((alpha + 1) != beta) &&
        st->st_hashmove != M_NULL && /* !incheck && */
        !dbase_legal_move(p, st->st_hashmove)) {
#if MP
        search_negascout(sd, alpha, beta, depth / 2, PVNode, 0);
#else
        search_negascout(sd, alpha, beta, depth / 2, PVNode);
#endif
        st->st_hashmove = sd->pv_save[sd->ply + 1];
    }

    /*
     * Search all legal moves
     */
    while ((move = incheck ? next_evasion(sd) : next_move(sd)) != M_NONE) {
        int next_depth = extend;

        if (move & M_CANY && !dbase_may_castle(p, move))
            continue;

        moves_tried++;

        /*
         * recapture extension
         */

        if ((move & M_CAPTURE) && (lmove & M_CAPTURE) &&
            M_TO(move) == M_TO(lmove) &&
            search_is_recapture(p->piece[M_TO(move)],
                                (p->actLog - 1)->gl_Piece)) {
            RCExt += 1;
            next_depth += ExtendRecapture[TYPE(p->piece[M_TO(move)])];
        }

        /*
         * passed pawn push extension
         */

        if (TYPE(p->piece[M_FROM(move)]) == Pawn && nn_phase_index(p) < 2) {
            int to = M_TO(move);

            if (((p->turn == White && to >= a7) ||
                 (p->turn == Black && to <= h2)) &&
                dbase_is_passed(p, to, p->turn) && swap_off(p, move) >= 0) {
                next_depth += ExtendPassedPawn;
                PPExt += 1;
            }
        }

        /*
         * limit extensions to sensible range.
         */

        if (reduce_extensions)
            next_depth /= 2;

        next_depth += depth - OnePly;

#if FUTILITY

        /*
         * Futility cutoffs
         */

        if (is_futile) {
            if (next_depth < 0 && !dbase_is_checking_move(p, move)) {
                tmp = optimistic + search_score_move(p, move);
                if (tmp <= alpha) {
                    if (tmp > best) {
                        best = tmp;
                        bestm = move;
                        was_futile = true;
                    }
                    continue;
                }
            }
#if EXTENDED_FUTILITY

            /*
             * Extended futility cutoffs and limited razoring.
             * See Ernst A. Heinz, "Extended Futility Pruning"
             * ICCA Journal Volume 21, No. 2, pp 75-83
             */

            else if (next_depth >= 0 && next_depth < OnePly &&
                     !dbase_is_checking_move(p, move)) {
                tmp =
                    optimistic + search_score_move(p, move) + (3 * Value[Pawn]);
                if (tmp <= alpha) {
                    if (tmp > best) {
                        best = tmp;
                        bestm = move;
                        was_futile = true;
                    }
                    continue;
                }
            }
#if RAZORING
            else if (next_depth >= OnePly && next_depth < 2 * OnePly &&
                     !dbase_is_checking_move(p, move)) {
                tmp =
                    optimistic + search_score_move(p, move) + (6 * Value[Pawn]);
                if (tmp <= alpha) {
                    next_depth -= OnePly;
                }
            }
#endif /* RAZORING */
#endif /* EXTENDED_FUTILITY */
        }

#endif /* FUTILITY */

        dbase_do_move(p, move);
        if (dbase_in_check(p, OPP(p->turn))) {
            dbase_undo_move(p, move);
            continue;
        }

        if (!(move & M_TACTICAL)) {
            heap_append(sd->non_tactical_moves_heap, move);
        }

        /*
         * Check extension
         */

        if (p->material[p->turn] > 0 && dbase_in_check(p, p->turn)) {
            next_depth +=
                (reduce_extensions) ? ExtendInCheck >> 1 : ExtendInCheck;
        }

        /*
         * Recursively search this position. If depth is exhausted, use
         * search_quies, otherwise use search_negascout.
         */

        if (next_depth < 0) {
            tmp = -search_quies(sd, -beta, -talpha, 0);
        } else if (bestm != M_NONE && !was_futile) {
#if MP
            tmp = -search_negascout(sd, -talpha - 1, -talpha, next_depth,
                                    next_type, bestm != M_NONE);
            if (tmp != ON_EVALUATION && tmp > talpha && tmp < beta) {
                tmp = -search_negascout(sd, -beta, -tmp, next_depth,
                                        node_type == PVNode ? PVNode : AllNode,
                                        bestm != M_NONE);
            }
#else
            tmp = -search_negascout(sd, -talpha - 1, -talpha, next_depth,
                                    next_type);
            if (tmp > talpha && tmp < beta) {
                tmp = -search_negascout(sd, -beta, -tmp, next_depth,
                                        node_type == PVNode ? PVNode : AllNode);
            }
#endif /* MP */
        } else {
#if MP
            tmp = -search_negascout(sd, -beta, -talpha, next_depth, next_type,
                                    bestm != M_NONE);
#else
            tmp = -search_negascout(sd, -beta, -talpha, next_depth, next_type);
#endif /* MP */
        }

        dbase_undo_move(p, move);

        if (AbortSearch)
            goto EXIT;

#if MP
        if (tmp == ON_EVALUATION) {
            /*
             * This child is ON_EVALUATION. Remember move and
             * depth.
             */
            heap_append(sd->deferred_heap, move);
            heap_append(sd->deferred_heap, next_depth + DEFERRED_DEPTH_OFFSET);
        } else {
#endif /* MP */

            /*
             * beta cutoff, enter move in Killer/Countermove table
             */

            if (tmp >= beta) {
                if (!(move & M_TACTICAL)) {
                    next_put_killer(sd, move);
                    sd->counterTab[p->turn][lmove & 4095] = move;
                }
                search_store_result(sd, tmp, alpha, beta, move, depth, threat);
                bestm = move;
                best = tmp;
                goto EXIT;
            }

            /*
             * Improvement on best move to date
             */

            if (tmp > best) {
                best = tmp;
                bestm = move;
                was_futile = false;

                if (best > talpha) {
                    talpha = best;
                }
            }

            next_type = CutNode;
#if MP
        }
#endif /* MP */
    }

#if MP

    /*
     * Now search all moves which were ON_EVALUATION in pass one.
     */
    for (unsigned int deferred_index =
             sd->deferred_heap->current_section->start;
         deferred_index < sd->deferred_heap->current_section->end;
         deferred_index += 2) {

        move = sd->deferred_heap->data[deferred_index];
        int next_depth =
            sd->deferred_heap->data[deferred_index + 1] - DEFERRED_DEPTH_OFFSET;

        dbase_do_move(p, move);

        tmp = -search_negascout(sd, -talpha - 1, -talpha, next_depth, next_type,
                                0);

        if (tmp == ON_EVALUATION) {
            printf("Oops...\n");
        }

        if (tmp > talpha && tmp < beta) {
            tmp = -search_negascout(sd, -beta, -talpha, next_depth,
                                    node_type == PVNode ? PVNode : AllNode, 0);
        }

        dbase_undo_move(p, move);

        /*
         * beta cutoff, enter move in Killer/Countermove table
         */

        if (tmp >= beta) {
            if (!(move & M_TACTICAL)) {
                next_put_killer(sd, move);
                sd->counterTab[p->turn][lmove & 4095] = move;
            }
            search_store_result(sd, tmp, alpha, beta, move, depth, threat);
            bestm = move;
            best = tmp;
            goto EXIT;
        }

        /*
         * Improvement on best move to date
         */

        if (tmp > best) {
            best = tmp;
            bestm = move;
            was_futile = false;

            if (best > talpha) {
                talpha = best;
            }
        }

        next_type = CutNode;
    }
#endif /* MP */

    /*
     * If we get here, no legal move was found.
     * Score this position as mate or draw.
     */

    if (bestm == M_NONE) {
        if (incheck)
            best = -INF + sd->ply;
        else
            best = 0;
    }

    if (!was_futile) {
        search_store_result(sd, best, alpha, beta, bestm, depth, threat);
    }

EXIT:

    unsigned long nodes_per_position = TotalNodes - nodes_at_start;

    if (outlier_is_outlier(nodes_per_position) && sd->ply > 1 && nodes_per_position > 500000 && best >= beta && moves_tried > 1
        && st->st_generated != HashMove) {
        // dbase_show_position(p);
        search_print_moves_leading_to_position(sd);

        char best_move[16] = "<null>";

        if (bestm != M_NONE && bestm != M_NULL) {
            dbase_san(p, bestm, best_move);
        }

        print(1, "... %s    \n", best_move);

        const char *result = "in-window";

        if (best >= beta) {
            result = "fail-high";
        } else if(best <=alpha) {
            result = "fail-low";
        }

        print(1, "Outlier position detected at ply=%d depth=%d result=%s best=%d moves_tried: %u phase: %s nodes=%lu\n",
            sd->ply, depth, result, best, moves_tried, search_phase_names[st->st_generated], nodes_per_position);
    }

    if (node_type == PVNode) {
        sd->pv_save[sd->ply] = bestm;
    }

    next_leave_node(sd);
    return best;
}

/**
 * print the SAN of a move prefixed by the move number.
 */
static char *search_numbered_san(Position *p, int move, char *buffer,
                                 size_t len) {
    char san_buffer[16];
    if (p->turn == White)
        snprintf(buffer, len, "%d. %s", 1 + (p->ply + 1) / 2,
                 dbase_san(p, move, san_buffer));
    else
        snprintf(buffer, len, "%d. .. %s", 1 + p->ply / 2,
                 dbase_san(p, move, san_buffer));

    return buffer;
}

/*
 * Analyze the hashtable to find the principal variation.
 */

static void search_analysis_loop(Position *p, int depth) {
    move_t move;
    bool dummy = false;
    int score;

#if MP
    if (ht_probe(p->hkey, &score, 0, &move, &dummy, 0, 0, NULL) == Useless)
        return;
#else
    if (ht_probe(p->hkey, &score, 0, &move, &dummy, 0) == Useless)
        return;
#endif

    if (dbase_repeated(p, true) >= 2)
        return;

    if (dbase_legal_move(p, move)) {
        int incheck;
        char buffer[16];

        dbase_do_move(p, move);
        incheck = dbase_in_check(p, OPP(p->turn));
        dbase_undo_move(p, move);

        if (p->turn == White) {
            snprintf(buffer, sizeof(buffer), "%d. ", 1 + (p->ply + 1) / 2);
            strcat(BestLine, buffer);
        }

        if (incheck) {
            strcat(BestLine, "<ill>");
            strcat(ShortBestLine, "<ill>");
            return;
        }

        const char *san = dbase_san(p, move, buffer);
        strcat(BestLine, san);
        strcat(BestLine, " ");
        strcat(ShortBestLine, san);
        strcat(ShortBestLine, " ");

        /* save move to ponder on ... */
        if (depth == 1)
            PBMove = move;

        dbase_do_move(p, move);
        search_analysis_loop(p, depth + 1);
        dbase_undo_move(p, move);
    } else if (move == M_HASHED) {
        strcat(BestLine, "..");
        strcat(ShortBestLine, "..");
    } else if (move == M_NULL) {
        strcat(BestLine, "<null>");
        strcat(ShortBestLine, "<null>");
    }
}

static void search_analyze_ht(Position *p, move_t move) {
    search_numbered_san(p, move, BestLine, sizeof(BestLine));
    strcat(BestLine, " ");
    char san_buffer[16];
    strcpy(ShortBestLine, dbase_san(p, move, san_buffer));
    strcat(ShortBestLine, " ");
    dbase_do_move(p, move);
    search_analysis_loop(p, 1);
    dbase_undo_move(p, move);
}

/**
 * Initialize the search variables.
 */
static void search_init(SearchData *sd) {
    sd->ply = 0;
    sd->nodes_cnt = sd->qnodes_cnt = sd->check_nodes_cnt = 0;
    RCExt = ChkExt = DiscExt = DblExt = SingExt = PPExt = ZZExt = 0;
    NMTry = NMCut = 0;
    PrintOK = (SearchMode == Analyzing) ? true : false;
    DoneAtRoot = false;
    EGTBProbe = EGTBProbeSucc = 0;

#ifdef DEBUG_HISTORY
    history_max = history_min = 0;
#endif

    /* Initialize scoring tables */

    HTry = HHit = STry = SHit = 0;

    outlier_reset();
}

// Marcin Ciura's gap sequence for shell sort
static int gaps[] = {57, 23, 10, 4, 1};

/**
 * Resort the root move list. Keeps the first element unchanged,
 * and sorts the remaining moves by number of nodes searched
 * in decreasing order.
 */
static void search_resort_moves_list(int cnt, move_t *mvs,
                                     unsigned long *nodes) {
    if (cnt <= 0)
        return;

    // Skip over the first element
    cnt -= 1;
    mvs++;
    nodes++;

    for (int gap_index = 0; gap_index < 5; gap_index++) {
        int gap = gaps[gap_index];
        for (int i = gap; i < cnt; i++) {
            int j;
            move_t mvs_tmp = mvs[i];
            unsigned long nodes_tmp = nodes[i];

            for (j = i; (j >= gap) && (nodes[j - gap] < nodes_tmp); j -= gap) {
                nodes[j] = nodes[j - gap];
                mvs[j] = mvs[j - gap];
            }
            nodes[j] = nodes_tmp;
            mvs[j] = mvs_tmp;
        }
    }
}

/*
 * This routine searches a chess position. It uses iterative deepening,
 * aspiration window and scout search.
 */

static void *search_iterate_int(void *x) {
    unsigned long nodes[256];
    int last = 0;
    double elapsed;
    SearchData *sd = x;
    Position *p;
    bool any_pv_printed = false;
    bool pv_valid = false;

    p = sd->position;

    search_init(sd);
    sd->nrootmoves = (uint16_t)dbase_legal_moves(p, sd->moves_heap);

    move_t *mvs = sd->moves_heap->data + sd->moves_heap->current_section->start;

    sd->best_score = p->material[p->turn] - p->material[OPP(p->turn)];

    if (!(mvs[0] & M_TACTICAL))
        next_put_killer(sd, mvs[0]);

    MaxDepth = MAX_TREE_SIZE - 1;

    for (sd->depth = 1; sd->depth < MaxSearchDepth; sd->depth++) {
        int alpha = sd->best_score - PVWindow;
        int beta = sd->best_score + PVWindow;
        bool is_pv = true;
        bool pv_stable = true;

        for (sd->movenum = 0; sd->movenum < sd->nrootmoves; sd->movenum++) {
            int tmp;
            int next_depth = (sd->depth - 2) * OnePly;
            move_t move = mvs[sd->movenum];

            nodes[sd->movenum] = sd->nodes_cnt;

            if (sd->master && PrintOK) {
                char time_buffer[16];
                char san_buffer[32];

                print_no_log(2, "%2d  %s   %2d/%2d  %s      \r", sd->depth,
                             utils_format_time(CurTime - StartTime, time_buffer,
                                               sizeof(time_buffer)),
                             sd->movenum + 1, sd->nrootmoves,
                             search_numbered_san(p, move, san_buffer,
                                                 sizeof(san_buffer)));
            }

            dbase_do_move(p, move);
            if (dbase_in_check(p, p->turn))
                next_depth += ExtendInCheck;

            if (next_depth >= 0) {
#if MP
                tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                        is_pv ? PVNode : CutNode, 0);
#else
                tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                        is_pv ? PVNode : CutNode);
#endif
            } else {
                tmp = -search_quies(sd, -beta, -alpha, 0);
            }
            dbase_undo_move(p, move);
            if (AbortSearch)
                goto final;

            if (is_pv && tmp <= alpha) {

                /*
                 * Fail low on principal variation.
                 * Open window, take some time, and re-search.
                 */

                pv_stable = false;

                if (sd->master && PrintOK) {
                    char san_buffer[32];
                    searchio_output_fail_high_low(
                        sd->depth, CurTime - StartTime, false,
                        search_numbered_san(p, move, san_buffer,
                                            sizeof(san_buffer)),
                        sd->nodes_cnt + sd->qnodes_cnt);
                }

                NeedTime = true;

                beta = tmp;
                alpha = tmp - ResearchWindow;

                dbase_do_move(p, move);
                if (next_depth >= 0) {
#if MP
                    tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                            PVNode, 0);
#else
                    tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                            PVNode);
#endif
                } else {
                    tmp = -search_quies(sd, -beta, -alpha, 0);
                }
                dbase_undo_move(p, move);
                if (AbortSearch)
                    goto final;

                if (tmp <= alpha) {
                    beta = tmp;
                    alpha = -INF;

                    dbase_do_move(p, move);
                    if (next_depth >= 0) {
#if MP
                        tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                                PVNode, 0);
#else
                        tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                                PVNode);
#endif
                    } else {
                        tmp = -search_quies(sd, -beta, -alpha, 0);
                    }
                    dbase_undo_move(p, move);
                    if (AbortSearch)
                        goto final;
                }
                nodes[sd->movenum] = sd->nodes_cnt - nodes[sd->movenum];
            } else if (tmp >= beta) {

                /*
                 * Fail high.
                 * Re-search with open window.
                 */

                pv_stable = false;

                if (sd->movenum != 0) {
                    unsigned long tn = nodes[sd->movenum];
                    int j;

                    for (j = sd->movenum; j > 0; j--) {
                        mvs[j] = mvs[j - 1];
                        nodes[j] = nodes[j - 1];
                    }
                    mvs[0] = move;
                    nodes[0] = tn;

                    if (!(move & M_TACTICAL))
                        next_put_killer(sd, move);
                    PBMove = M_NONE;
                    is_pv = true;

                    FHTime = (CurTime - StartTime) / ONE_SECOND;
                }

                if (sd->master && PrintOK) {
                    char san_buffer[32];
                    searchio_output_fail_high_low(
                        sd->depth, CurTime - StartTime, true,
                        search_numbered_san(p, mvs[0], san_buffer,
                                            sizeof(san_buffer)),
                        sd->nodes_cnt + sd->qnodes_cnt);
                }

                alpha = tmp;
                beta = tmp + ResearchWindow;

                dbase_do_move(p, move);
                if (next_depth >= 0) {
#if MP
                    tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                            PVNode, 0);
#else
                    tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                            PVNode);
#endif
                } else {
                    tmp = -search_quies(sd, -beta, -alpha, 0);
                }
                dbase_undo_move(p, move);
                if (AbortSearch)
                    goto final;

                if (tmp >= beta) {
                    alpha = tmp;
                    beta = INF;

                    dbase_do_move(p, move);
                    if (next_depth >= 0) {
#if MP
                        tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                                PVNode, 0);
#else
                        tmp = -search_negascout(sd, -beta, -alpha, next_depth,
                                                PVNode);
#endif
                    } else {
                        tmp = -search_quies(sd, -beta, -alpha, 0);
                    }
                    dbase_undo_move(p, move);
                    if (AbortSearch)
                        goto final;
                }
                nodes[0] = sd->nodes_cnt - nodes[0];
            } else {
                nodes[sd->movenum] = sd->nodes_cnt - nodes[sd->movenum];
            }

            if (AbortSearch)
                goto final;

            if (is_pv) {
                sd->best_score = tmp;

                if (sd->master) {
                    char score_as_text[16];
                    search_analyze_ht(p, mvs[0]);
                    pv_valid = true;

                    snprintf(AnalysisLine, sizeof(AnalysisLine),
                             "%2d: (%7s) %s", sd->depth,
                             utils_format_score(sd->best_score, score_as_text,
                                                sizeof(score_as_text)),
                             BestLine);

                    if (PrintOK) {
                        searchio_output(
                            sd->depth, CurTime - StartTime,
                            (p->turn) ? -sd->best_score : sd->best_score,
                            BestLine, sd->nodes_cnt + sd->qnodes_cnt);

                        any_pv_printed = true;
                    }
                }

                alpha = sd->best_score;
                beta = sd->best_score + 1;
                is_pv = false;
            }

            if (sd->master && sd->movenum == 0 && !NeedTime &&
                CurTime > SoftLimit) {
                if (SearchMode == Searching) {
                    AbortSearch = true;
                    goto final;
                } else if (SearchMode == Pondering) {
                    DoneAtRoot = true;
                }
            }
        }

        if (sd->master &&
            (PrintOK ||
             (sd->depth > search_mate_depth(sd->best_score) &&
              (sd->best_score < -CMLIMIT || sd->best_score > CMLIMIT)))) {
            searchio_output(sd->depth, CurTime - StartTime,
                            (p->turn) ? -sd->best_score : sd->best_score,
                            BestLine, sd->nodes_cnt + sd->qnodes_cnt);

            any_pv_printed = true;
        }

        if (sd->best_score < -CMLIMIT || sd->best_score > CMLIMIT) {
            if (last > CMLIMIT && sd->best_score >= last &&
                sd->depth > search_mate_depth(sd->best_score)) {
                if (SearchMode == Searching)
                    break;
                else
                    DoneAtRoot = true;
            }
            if (SearchMode == Searching && last < CMLIMIT &&
                sd->best_score <= last &&
                sd->depth > search_mate_depth(sd->best_score))
                break;
            last = sd->best_score;
        }

        NeedTime = false;

#if MP
        /* Randomly shuffle moves for helper threads */
        if (!sd->master) {
            for (int i = 0; i < sd->nrootmoves; i++) {
                nodes[i] = (unsigned long)random64_context(&p->random_context);
            }
        }
#endif

        search_resort_moves_list(sd->nrootmoves, mvs, nodes);

        /*
            if(Depth > 5 && pv_stable) {
                double pv_percentage;
                int matval = NPVal[Side] / Value[Knight];
                double easy_threshold;
                if(matval > 10) matval = 10;

                easy_threshold = 0.95 - matval * 0.017;

                nodes_per_iteration = Nodes - nodes_per_iteration;
                pv_percentage = (double) nodes[0] /
                                (double) (nodes_per_iteration);

                if(pv_percentage >= easy_threshold) {
                    print(1, "                    -> easy move\n");

                    SoftLimit = StartTime +
                                2 * (SoftLimit - StartTime) / 3;
                }
            }
        */

        CurTime = utils_get_time();

        if (sd->depth > 3) {
            /*
             * Do ten checks per second.
             */

            elapsed = (double)(CurTime - StartTime) / (double)ONE_SECOND;

            NodesPerCheck =
                (elapsed == 0.0)
                    ? 1000
                    : (int)((double)(sd->nodes_cnt + sd->qnodes_cnt) / elapsed /
                            10.0);
        }

        if (SearchMode == Puzzling && sd->depth > 4)
            break;

        if (sd->master &&
            ((CurTime > SoftLimit) || (pv_stable && CurTime > SoftLimit2))) {
            if (SearchMode == Searching) {
                AbortSearch = true;
                break;
            } else if (SearchMode == Pondering) {
                DoneAtRoot = true;
            }
        }
    }

final:

    if (CurTime <= StartTime)
        StartTime--;
    elapsed = (double)(CurTime - StartTime) / (double)ONE_SECOND;

    if (sd->master) {
        if (pv_valid && !any_pv_printed) {
            // Make sure there is a PV printed
            searchio_output(sd->depth, CurTime - StartTime,
                            (p->turn) ? -sd->best_score : sd->best_score,
                            BestLine, sd->nodes_cnt + sd->qnodes_cnt);
        }

        char buf1[16], buf2[16], buf3[16], buf4[16], buf5[16], buf6[16],
            buf7[16];

        unsigned long nps = (unsigned long)((double)TotalNodes / elapsed);

        print(2, "Nodes = %s, QPerc: %d %%, time = %g secs, %s nodes/s\n",
              utils_format_count(TotalNodes, buf1, sizeof(buf1)),
              utils_percentage(sd->qnodes_cnt, sd->nodes_cnt + sd->qnodes_cnt),
              elapsed, utils_format_count(nps, buf2, sizeof(buf2)));

        print(2,
              "Extensions: Check: %s  DblChk: %s  DiscChk: %s  SingReply: %s\n"
              "            Recapture: %s   Passed Pawn: %s   Zugzwang: %s\n",
              utils_format_count(ChkExt, buf1, sizeof(buf1)),
              utils_format_count(DblExt, buf2, sizeof(buf2)),
              utils_format_count(DiscExt, buf3, sizeof(buf3)),
              utils_format_count(SingExt, buf4, sizeof(buf4)),
              utils_format_count(RCExt, buf5, sizeof(buf5)),
              utils_format_count(PPExt, buf6, sizeof(buf6)),
              utils_format_count(ZZExt, buf7, sizeof(buf7)));

        print(2, "Selectivity: Null Move: %s / %s = %d %%\n",
              utils_format_count(NMCut, buf1, sizeof(buf1)),
              utils_format_count(NMTry, buf2, sizeof(buf2)),
              utils_percentage(NMCut, NMTry));

        print(2, "Hashing: Trans: %s/%s = %d %%  Eval: %s/%s = %d %%\n",
              utils_format_count(HHit, buf1, sizeof(buf1)),
              utils_format_count(HTry, buf2, sizeof(buf2)),
              utils_percentage(HHit, HTry),
              utils_format_count(SHit, buf3, sizeof(buf3)),
              utils_format_count(STry, buf4, sizeof(buf4)),
              utils_percentage(SHit, STry));

        if (EGTBProbe != 0) {
            print(2, "EGTB Hits/Probes = %s/%s\n",
                  utils_format_count(EGTBProbeSucc, buf1, sizeof(buf1)),
                  utils_format_count(EGTBProbe, buf2, sizeof(buf2)));
        }

        ht_show_statistics();

        if (EvalLog || SelfPlayMode) {
            int static_evaluation = nn_evaluate_position(p);
            int eval_diff = ABS(sd->best_score - static_evaluation);

            if (eval_diff < bpd_log_eval_diff_threshold) {
                bpd_log_evaluation(p, sd->best_score);
            }
        }
    }

    sd->best_move = mvs[0];

    if (!sd->master) {
        dbase_free_position(sd->position);
        next_free_data(sd);
    }

    return NULL;
}

#if MP && HAVE_LIBPTHREAD
pthread_t *tids = NULL;
#endif /* MP && HAVE_LIBPTHREAD */

#if MP

/*
 * In parallel search stop all helper threads
 */

void search_stop_helpers(void) {
#if HAVE_LIBPTHREAD
    if (tids) {
        int nthread;
        void *dummy;

        AbortSearch = true;
        for (nthread = 0; nthread < (NumberOfCPUs - 1); nthread++) {
            pthread_join(tids[nthread], &dummy);
        }
        free(tids);
        tids = NULL;
    }
#endif /* HAVE_LIBPTHREAD */
}

/*
 * In parallel search start up all helper threads
 */

static void search_start_helpers(Position *p) {
#if HAVE_LIBPTHREAD
    pthread_attr_t attr;
    int nthread;

    if (tids) {
        search_stop_helpers();
    }

    if (NumberOfCPUs < 2)
        return;

    tids = safe_calloc(NumberOfCPUs - 1, sizeof(pthread_t));

    pthread_attr_init(&attr);
    pthread_attr_setscope(&attr, PTHREAD_SCOPE_SYSTEM);

    /*
     * Start up the helper threads.
     */

    for (nthread = 0; nthread < (NumberOfCPUs - 1); nthread++) {
        SearchData *sd = next_create_data(dbase_clone_position(p));
        sd->master = false;
        pthread_create(tids + nthread, &attr, &search_iterate_int, sd);
    }

#endif /* HAVE_LIBPTHREAD */
}

#endif /* MP */

int search_iterate(Position *p) {
    float soft, hard;
    int cnt;
    SearchData *sd;

    FHTime = 0;

    StartTime = utils_get_time();
    CurTime = StartTime;
    WallTimeStart = StartTime;

    time_ctl_calc(p, &soft, &hard);

    heap_t heap = heap_allocate();
    cnt = dbase_legal_moves(p, heap);

    AbortSearch = false;
    NeedTime = false;

    TotalNodes = 0;

    /*
     * Check if we need to start searching at all
     */

    if (cnt == 0) {
        heap_free(heap);
        if (!dbase_in_check(p, p->turn))
            strcpy(AnalysisLine, "stalemate");
        else
            strcpy(AnalysisLine, "mate");
        return M_NONE;
    } else if (cnt == 1 && SearchMode != Analyzing) {
        move_t only_move = heap->data[heap->current_section->start];
        heap_free(heap);
        strcpy(AnalysisLine, "forced move");
        return only_move;
    }

    heap_free(heap);

    SoftLimit = StartTime + (int)(soft * ONE_SECOND);
    SoftLimit2 = StartTime + (int)(85 * soft);
    HardLimit = StartTime + (int)(hard * ONE_SECOND);

    nn_eval_init(p);
    ht_age();
    searchio_header();

#if MP
    search_start_helpers(p);
#endif /* MP */

    sd = next_create_data(p);
    sd->master = true;
    search_iterate_int(sd);

    move_t best_move = sd->best_move;

    next_free_data(sd);

#if MP
    search_stop_helpers();
#endif /* MP */

    return best_move;
}

/**
 * Search the root node.
 */
void search_root(Position *p) {
    move_t move = M_NONE;

    SearchMode = Searching;

    /* Test book first */
    if (p->outOfBookCnt[p->turn] < 3) {
        move = book_select(p);

        if (move != M_NONE) {
            char san_buffer[32];
            print(1, "Book move found: %s\n",
                  search_numbered_san(p, move, san_buffer, sizeof(san_buffer)));
            p->outOfBookCnt[p->turn] = 0;
        } else {
            p->outOfBookCnt[p->turn] += 1;
        }
    }

    if (move == M_NONE) {
        Position *q = dbase_clone_position(p);
        move = search_iterate(q);
        dbase_free_position(q);
    }

    if (move != M_NONE) {
        double elapsed = (double)(CurTime - StartTime) / (double)ONE_SECOND;
        time_ctl_update(p, (int)(elapsed + 0.5));

        char san_buffer[16];
        print_no_log(0, REVERSE);
        print(0, "%s(%d): %s", dbase_color_name(p->turn), (p->ply / 2) + 1,
              dbase_san(p, move, san_buffer));
        print_no_log(0, NORMAL);
        print(0, "\n");

        if (XBoardMode)
            print_no_log(0, "move %s\n", dbase_ics_san(move));

        dbase_do_move(p, move);
    }
}

/**
 * Implements the permanent brain.
 */
pb_result_t search_permanent_brain(Position *p) {
    if (!dbase_legal_move(p, PBMove)) {
        Position *q;

        q = dbase_clone_position(p);
        SearchMode = Puzzling;
        PBAltMove = M_NONE;

        print(2, "Puzzling over a move to ponder on...\n");
        PBMove = search_iterate(q);
        dbase_free_position(q);

        if (SearchMode == Interrupted) {
            return PB_NO_PB_MOVE;
        }

        if (PBAltMove != M_NONE) {
            dbase_do_move(p, PBAltMove);
            return PB_NO_PB_HIT;
        }

        if (!dbase_legal_move(p, PBMove)) {
            print(0, "No PB move.\n");
            return PB_NO_PB_MOVE;
        }
    }

    if (dbase_legal_move(p, PBMove)) {
        move_t move = M_NONE;
        Position *q;
        bool inbook = false;
        char san_buffer[16];

        q = dbase_clone_position(p);

        PBActMove = PBMove;
        PBAltMove = M_NONE;
        PBHit = false;

        print(0, "%s(%d): %s (in Permanent Brain)\n", dbase_color_name(p->turn),
              (p->ply / 2) + 1, dbase_san(p, PBActMove, san_buffer));

        dbase_do_move(q, PBActMove);

        if (q->outOfBookCnt[q->turn] < 3) {
            move = book_select(q);
            if (move != M_NONE) {
                PBHit = false;
                PBAltMove = M_NONE;
                inbook = true;
            }
        }

        SearchMode = Pondering;

        if (!inbook) {
            move = search_iterate(q);
        }

        dbase_free_position(q);

        if (SearchMode == Interrupted) {
            return PB_NO_PB_MOVE;
        }

        if (PBHit) {
            double elapsed =
                (double)(CurTime - WallTimeStart) / (double)ONE_SECOND;
            print(2, "PB Hit! (elapsed %g secs)\n", elapsed);

            print(0, "%s(%d): %s\n", dbase_color_name(p->turn),
                  (p->ply / 2) + 1, dbase_san(p, PBActMove, san_buffer));

            dbase_do_move(p, PBActMove);
            time_ctl_update(p, (int)(elapsed + 0.5));

            print_no_log(0, REVERSE);
            print(0, "%s(%d): %s", dbase_color_name(p->turn), (p->ply / 2) + 1,
                  dbase_san(p, move, san_buffer));
            print_no_log(0, NORMAL);
            print(0, "\n");

            if (XBoardMode) {
                print_no_log(0, "move %s\n", dbase_ics_san(move));
            }

            dbase_do_move(p, move);

            return PB_HIT;
        } else if (PBAltMove != M_NONE) {
            print(2, "PB not Hit! Alternate move is %s\n",
                  dbase_san(p, PBAltMove, san_buffer));

            dbase_do_move(p, PBAltMove);

            return PB_NO_PB_HIT;
        }
    }

    return PB_NO_PB_MOVE;
}

/**
 * Analysis mode for xboard.
 */
void search_analysis(const Position *p) {
    Position *q;

    SearchMode = Analyzing;

    q = dbase_clone_position(p);
    search_iterate(q);
    dbase_free_position(q);
}

/**
 * Set the maximum depth for the root search.
 */
void search_set_max_depth(int max_search_depth) {
    if (max_search_depth > 0 && max_search_depth < (MAX_TREE_SIZE - 1)) {
        MaxSearchDepth = max_search_depth;
    }
}
