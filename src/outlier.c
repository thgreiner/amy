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

#include "utils.h"
#include <stdbool.h>

#define NUM_BUCKETS 32

static unsigned long node_counts[NUM_BUCKETS];

static void outlier_update_counts(const unsigned long count) {
    unsigned long x = (count + 511) >> 10;

    for (int b = 0; b < NUM_BUCKETS; b++) {
        if (x == 0) {
            node_counts[b]++;
            break;
        }

        x >>= 1;
    }
}

static bool outlier_is_over_p99(const unsigned long count) {
    unsigned long sum = 0;
    unsigned long sum_exceeding = 0;
    unsigned long x = (count + 511) >> 10;

    for (int b = 0; b < NUM_BUCKETS; b++) {
        sum += node_counts[b];
        if (x == 0) {
            sum_exceeding += node_counts[b];
        }
    }

    if (sum < 100) {
        return false;
    }

    return (sum - sum_exceeding) > (sum / 100);
}

bool outlier_is_outlier(const unsigned long count) {
    outlier_update_counts(count);

    return outlier_is_over_p99(count);
}

void outlier_reset(void) {
    for (int b = 0; b < NUM_BUCKETS; b++) {
        node_counts[b] = 0;
    }
}

void outlier_print_stats(void) {
    unsigned long sum = 0;

    for (int b = 0; b < NUM_BUCKETS; b++) {
        sum += node_counts[b];
    }

    unsigned long cum_sum = 0;

    for (int b = 0; b < NUM_BUCKETS && cum_sum < sum; b++) {
        cum_sum += node_counts[b];

        print(0, "  %2d %10lu %3d %% %3d %%\n", b, cum_sum,
              utils_percentage(node_counts[b], sum),
              utils_percentage(cum_sum, sum));
    }
}
