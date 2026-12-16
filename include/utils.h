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

#ifndef UTILS_H
#define UTILS_H

#include "types.h"
#include <stdbool.h>
#include <stddef.h>

#define ONE_SECOND 100u

extern int Verbosity;

void utils_open_log_file(const char *name);
void print(int, char *, ...);
void print_no_log(int, char *, ...);
int utils_input_ready(void);
int utils_read_line(char *buffer, int cnt);
int utils_read_line_prompt(char *buffer, int cnt, const char *prompt);
void utils_enable_history(void);
char *utils_format_time(unsigned long, char *, size_t);
char *utils_format_score(int, char *, size_t);
int utils_score_to_xboard(int);
char *utils_format_count(unsigned long, char *, size_t);
unsigned long utils_get_time(void);
ran_t utils_get_random_seed(void);
void utils_get_tmp_file_name(char *, size_t);
char *utils_next_token(char **, const char *);
bool utils_is_true(const char *);
bool utils_is_false(const char *);
int utils_percentage(unsigned long, unsigned long);
char *utils_strip(char *);

#endif
