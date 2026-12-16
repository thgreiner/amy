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
 * utils.c - utility routines
 */

#include "config.h"

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#if HAVE_SYS_TIME_H
#include <sys/time.h>
#endif
#include <time.h>

#include "amy.h"
#include "inline.h"
#include "search.h"
#include "utils.h"
#ifdef HAVE_LINENOISE
#include "linenoise.h"
#endif

FILE *LogFile = NULL;
int Verbosity = 9;

/**
 * Open a log file, remember fp in global variable LogFile
 */
void utils_open_log_file(const char *name) {
    if (LogFile) {
        fclose(LogFile);
    }
    LogFile = fopen(name, "w");
}

/**
 * print something to stdout and to the logfile.
 */
void CDECL print(int vb, char *fmt, ...) {
    if (vb < Verbosity) {
        va_list va;
        va_start(va, fmt);
        vprintf(fmt, va);
        fflush(stdout);
        va_end(va);
    }
    if (LogFile) {
        va_list va;
        va_start(va, fmt);
        vfprintf(LogFile, fmt, va);
        fflush(LogFile);
        va_end(va);
    }
}

/**
 * print to stdout only.
 */
void CDECL print_no_log(int vb, char *fmt, ...) {
    va_list va;
    va_start(va, fmt);
    if (vb < Verbosity) {
        vprintf(fmt, va);
        fflush(stdout);
    }
    va_end(va);
}

/**
 * Read a line from stdin.
 */
int utils_read_line(char *buffer, int cnt) {
    return fgets(buffer, cnt, stdin) != NULL;
}

/**
 * Read a line from stdin, showing the given prompt.
 *
 * On POSIX systems with a usable terminal this uses linenoise(3) command
 * line editing (history recall, in-line editing). On non-tty input (pipes,
 * redirected stdin, xboard connections) and on systems where linenoise is
 * not available (e.g. Windows) it falls back to a plain fgets() read.
 */
int utils_read_line_prompt(char *buffer, int cnt, const char *prompt) {
#ifndef HAVE_LINENOISE
    printf("%s", prompt);
    return fgets(buffer, cnt, stdin) != NULL;
#else
    char *line = linenoise(prompt ? prompt : "");

    if (line == NULL)
        return 0;

    size_t len = strlen(line);

    if (len >= (size_t)cnt)
        len = cnt - 1;
    memcpy(buffer, line, len);
    buffer[len] = 0;

    linenoiseHistoryAdd(line);
    linenoiseFree(line);

    return 1;
#endif
}

void utils_enable_history(void) {
#ifdef HAVE_LINENOISE
    linenoiseHistorySetMaxLen(10);
#endif
}
/**
 * Convert an int representing a time in seconds to a string.
 */
char *utils_format_time(unsigned long secs, char *buffer, size_t len) {
    if (secs >= 60 * ONE_SECOND) {
        long mins;
        secs = secs / ONE_SECOND;
        mins = secs / 60;
        secs -= mins * 60;

        if (mins >= 100)
            snprintf(buffer, len, "%ld:%02ld", mins, secs);
        else if (mins >= 10)
            snprintf(buffer, len, " %ld:%02ld", mins, secs);
        else
            snprintf(buffer, len, "  %ld:%02ld", mins, secs);
    } else {
        int tsecs = (secs % ONE_SECOND) / 10;
        secs = secs / ONE_SECOND;

        snprintf(buffer, len, "  %2ld.%d", secs, tsecs);
    }
    return buffer;
}

/**
 * Convert a score to a string.
 */
char *utils_format_score(int score, char *buffer, size_t len) {
    if (score > CMLIMIT) {
        snprintf(buffer, len, "+M%d", (INF - score) / 2 + 1);
    } else if (score < -CMLIMIT) {
        snprintf(buffer, len, "-M%d", (score + INF) / 2);
    } else if (score == CMLIMIT) {
        snprintf(buffer, len, "+Mate");
    } else if (score == -CMLIMIT) {
        snprintf(buffer, len, "-Mate");
    } else if (score >= 0) {
        snprintf(buffer, len, "+%d.%03d", score / 1000, score % 1000);
    } else {
        snprintf(buffer, len, "-%d.%03d", (-score) / 1000, (-score) % 1000);
    }
    return buffer;
}

int utils_score_to_xboard(int score) {
    int s;

    if (score > CMLIMIT) {
        return 100000 + (INF - score) / 2 + 1;
    } else if (score < -CMLIMIT) {
        return -(100000 + (score + INF) / 2);
    }

    s = score / 10;
    return clamp(s, -9999, 9999);
}

/**
 * Convert a count to a string.
 *
 * Args:
 *     count: the count to format
 *     buffer: the buffer to write the formatted string to
 *     len: the length of the buffer
 *
 * Returns:
 *     the pointer to the buffer
 */
char *utils_format_count(unsigned long count, char *buffer, size_t len) {
    if (count < 1000) {
        snprintf(buffer, len, "%lu", count);
    } else if (count < 10000ull) {
        double scaled = (double)count * 1e-3;
        snprintf(buffer, len, "%.2fk", scaled);
    } else if (count < 100000ull) {
        double scaled = (double)count * 1e-3;
        snprintf(buffer, len, "%.1fk", scaled);
    } else if (count < 1000000ull) {
        int scaled = (int)((double)count * 1e-3);
        snprintf(buffer, len, "%dk", scaled);
    } else if (count < 10000000ull) {
        double scaled = (double)count * 1e-6;
        snprintf(buffer, len, "%.2fM", scaled);
    } else if (count < 100000000ull) {
        double scaled = (double)count * 1e-6;
        snprintf(buffer, len, "%.1fM", scaled);
    } else if (count < 1000000000ull) {
        int scaled = (int)((double)count * 1e-6);
        snprintf(buffer, len, "%dM", scaled);
    } else {
        double scaled = (double)count * 1e-9;
        snprintf(buffer, len, "%.2fG", scaled);
    }
    return buffer;
}

/**
 * Get the current time.
 */
unsigned long utils_get_time(void) {
#if HAVE_GETTIMEOFDAY
    static struct timeval timeval;

    gettimeofday(&timeval, NULL);
    return timeval.tv_sec * 100 + (timeval.tv_usec / 10000L);
#else
#ifdef _WIN32
    return ((unsigned long)GetTickCount() / 10);
#else
#error TIME COUNTING MUST BE IMPLEMENTED
#endif
#endif
}

ran_t utils_get_random_seed(void) {
#ifdef HAVE__DEV_URANDOM
    FILE *fin = fopen("/dev/urandom", "r");

    if (fin) {
        ran_t seed;

        size_t items = fread(&seed, sizeof(seed), 1, fin);
        fclose(fin);

        if (items == 1) {
            return seed;
        }
    }
#endif

    return (ran_t)utils_get_time();
}

/**
 * Create a filename for a temporary file
 */
void utils_get_tmp_file_name(char *file_name, size_t len) {
    for (int cnt = 0;; cnt++) {
        int result;
        struct stat dummy;

        snprintf(file_name, len, "save_%03d.pgn", cnt);
        result = stat(file_name, &dummy);

        if (result < 0)
            return;
    }
}
/**
 * Check if we can read from stdin without blocking.
 */
int utils_input_ready(void) {
#if HAVE_SELECT
    fd_set rfd;
    struct timeval timeout;
    timeout.tv_sec = timeout.tv_usec = 0;
    FD_ZERO(&rfd);
    FD_SET(0, &rfd);

    return select(1, &rfd, NULL, NULL, &timeout) > 0;
#else
#ifdef _WIN32
    int i;
    static int init = 0, pipe;
    static HANDLE inh;
    DWORD dw;

    if (!XBoardMode && !isatty(fileno(stdin)))
        return (0);
    if (XBoardMode) {
#if defined(FILE_CNT)
        if (stdin->_cnt > 0)
            return stdin->_cnt;
#endif
        if (!init) {
            init = 1;
            inh = GetStdHandle(STD_INPUT_HANDLE);
            pipe = !GetConsoleMode(inh, &dw);
            if (!pipe) {
                SetConsoleMode(
                    inh, dw & ~(ENABLE_MOUSE_INPUT | ENABLE_WINDOW_INPUT));
                FlushConsoleInputBuffer(inh);
            }
        }
        if (pipe) {
            if (!PeekNamedPipe(inh, NULL, 0, NULL, &dw, NULL)) {
                return 1;
            }
            return dw;
        } else {
            GetNumberOfConsoleInputEvents(inh, &dw);
            return dw <= 1 ? 0 : dw;
        }
    } else {
        i = _kbhit();
    }
    return (i);
#else
    return 1;
#endif
#endif /* HAVE_SELECT */
}

/**
 * Tokenize a string.
 */
char *utils_next_token(char **string, const char *delim) {
    char *start = *string;
    char *end;
    const char *t;
    bool flag = true;

    if (start == NULL)
        return NULL;

    while (flag) {
        flag = false;
        if (*start == '\0')
            return NULL;
        for (t = delim; *t; t++) {
            if (*t == *start) {
                flag = true;
                start++;
                break;
            }
        }
    }

    end = start + 1;

    for (;;) {
        if (*end == '\0') {
            *string = end;
            return start;
        }
        for (t = delim; *t; t++) {
            if (*t == *end) {
                *end = 0;
                *string = end + 1;
                return start;
            }
        }

        end++;
    }

    /* NEVER REACHED */
}

/**
 * Returns the ratio of dividend / divisor as utils_percentage.
 * Handles some edge cases for convenience.
 */
int utils_percentage(unsigned long dividend, unsigned long divisor) {
    if (dividend == 0) {
        return 0;
    }

    if (divisor == 0) {
        return INT_MAX;
    }

    double ratio = (double)dividend / (double)divisor;
    return (int)(ratio * 100.0 + 0.5);
}

char *utils_strip(char *buffer) {
    if (!buffer)
        return NULL;

    while (isspace((unsigned char)*buffer))
        buffer++;

    char *end = buffer + strlen(buffer);
    while (end > buffer && isspace((unsigned char)end[-1]))
        end--;

    *end = 0;
    return buffer;
}

bool utils_is_true(const char *value) {
    return value != NULL && (!strcmp(value, "true") || !strcmp(value, "1"));
}

bool utils_is_false(const char *value) {
    return value != NULL && (!strcmp(value, "false") || !strcmp(value, "0"));
}
