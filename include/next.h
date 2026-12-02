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

#ifndef NEXT_H
#define NEXT_H

#include "config.h"
#include "dbase.h"
#include "hashtable.h"
#include "heap.h"
#include "types.h"
#include <stdbool.h>

#define LOW_PLY_HISTORY_SIZE 4

typedef enum {
    HashMove,
    GenerateCaptures,
    GainingCapture,
    Killer1,
    Killer2,
    CounterMv,
    Killer3,
    GenerateRest,
    LoosingCapture,
    HistoryMoves,
    Done,
    GenerateQChecks,
    QChecks
} SearchPhase;

typedef struct {
    SearchPhase st_phase;
    SearchPhase st_generated; // The SearchPhase that generated the last move
    move_t st_hashmove;
    move_t st_k1, st_k2, st_kl, st_cm, st_k3;
    unsigned int history_index;
} SearchStatus;

typedef struct {
    move_t killer1, killer2;   /* killer moves */
    uint32_t kcount1, kcount2; /* killer count */
} KillerEntry;

typedef struct {
    Position *position;

    SearchStatus *current;
    SearchStatus *statusTable;
    KillerEntry *killer;
    KillerEntry *killerTable;
#if MP
    HTEntry *localHashTable;
    heap_t deferred_heap;
#endif

    heap_t moves_heap;
    heap_t non_tactical_moves_heap;
    int32_t *data_heap;
    unsigned int data_heap_size;

    unsigned int counter_tab[2][4096]; /* counter moves per side */
    int16_t history_tab[2][4096];      /* history moves per side */
    int16_t low_ply_history_tab[LOW_PLY_HISTORY_SIZE][4096];

    int pv_save[64];

    uint16_t ply;

    bool master; /* true if a master process */
    unsigned long nodes_cnt, qnodes_cnt, check_nodes_cnt;

    move_t best_move;
    int best_score;
    uint16_t depth;

    uint16_t nrootmoves;
    uint16_t movenum;
} SearchData;

extern const char *search_phase_names[];

SearchData *next_create_data(Position *);
void next_free_data(SearchData *);
void next_enter_node(SearchData *);
void next_leave_node(SearchData *);
void next_update_history(SearchData *, int, int);
int next_move(SearchData *);
int next_evasion(SearchData *);
int next_move_q(SearchData *, int);
void next_put_killer(SearchData *, move_t);
void next_test_generators(Position *);

#endif
