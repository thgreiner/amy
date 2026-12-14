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

#include <assert.h>
#include <string.h>

#include "search.h"
#include "test_utils.h"
#include "tests.h"
#include "utils.h"

static void test_strip_null(void) { assert(utils_strip(NULL) == NULL); }

static void test_strip_empty(void) {
    char buf[] = "";
    const char *result = utils_strip(buf);
    assert(result == buf);
    assert(result[0] == 0);
}

static void test_strip_only_whitespace(void) {
    char buf[] = "   \t  ";
    const char *result = utils_strip(buf);
    assert(result != NULL);
    assert(result[0] == 0);
}

static void test_strip_leading_and_trailing_spaces(void) {
    char buf[] = "   hello world   ";
    const char *result = utils_strip(buf);
    assert(!strcmp(result, "hello world"));
}

static void test_strip_leading_only(void) {
    char buf[] = "    hello";
    const char *result = utils_strip(buf);
    assert(!strcmp(result, "hello"));
}

static void test_strip_trailing_only(void) {
    char buf[] = "hello    ";
    const char *result = utils_strip(buf);
    assert(!strcmp(result, "hello"));
}

static void test_strip_mixed_whitespace(void) {
    char buf[] = "\t\n\r  value \t\n";
    const char *result = utils_strip(buf);
    assert(!strcmp(result, "value"));
}

static void test_strip_preserves_internal_whitespace(void) {
    char buf[] = "  a b\tc  ";
    const char *result = utils_strip(buf);
    assert(!strcmp(result, "a b\tc"));
}

static void test_strip_single_char(void) {
    char buf[] = " x ";
    const char *result = utils_strip(buf);
    assert(!strcmp(result, "x"));
}

static void test_xboard_score_normal(void) {
    assert(utils_score_to_xboard(0) == 0);
    assert(utils_score_to_xboard(1234) == 123);
    assert(utils_score_to_xboard(-2500) == -250);
    assert(utils_score_to_xboard(CMLIMIT - 1) == 9999);
    assert(utils_score_to_xboard(-CMLIMIT + 1) == -9999);
}

static void test_xboard_score_mate(void) {
    assert(utils_score_to_xboard(INF - 1) == 100001);
    assert(utils_score_to_xboard(INF - 5) == 100003);
    assert(utils_score_to_xboard(-INF + 2) == -100001);
    assert(utils_score_to_xboard(-INF) == -100000);
}

static void test_is_true(void) {
    assert(utils_is_true("true"));
    assert(utils_is_true("1"));
    assert(!utils_is_true("false"));
    assert(!utils_is_true("0"));
    assert(!utils_is_true("True"));
    assert(!utils_is_true(""));
    assert(!utils_is_true("yes"));
    assert(!utils_is_true(NULL));
}

static void test_is_false(void) {
    assert(utils_is_false("false"));
    assert(utils_is_false("0"));
    assert(!utils_is_false("true"));
    assert(!utils_is_false("1"));
    assert(!utils_is_false("False"));
    assert(!utils_is_false(""));
    assert(!utils_is_false("no"));
    assert(!utils_is_false(NULL));
}

void test_all_utils(void) {
    RUN_TEST(test_strip_null);
    RUN_TEST(test_strip_empty);
    RUN_TEST(test_strip_only_whitespace);
    RUN_TEST(test_strip_leading_and_trailing_spaces);
    RUN_TEST(test_strip_leading_only);
    RUN_TEST(test_strip_trailing_only);
    RUN_TEST(test_strip_mixed_whitespace);
    RUN_TEST(test_strip_preserves_internal_whitespace);
    RUN_TEST(test_strip_single_char);
    RUN_TEST(test_xboard_score_normal);
    RUN_TEST(test_xboard_score_mate);
    RUN_TEST(test_is_true);
    RUN_TEST(test_is_false);
}
