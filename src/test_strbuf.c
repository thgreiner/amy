/*

    Amy - a chess playing program

    Copyright (c) 2002-2026, Thorsten Greiner
    All rights reserved.

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions are
    met:

    * Redistributions of source code must retain the above copyright
      notice, this list of conditions and the following disclaimer.

    * Redistributions in binary form must reproduce the above copyright
      notice, this list of conditions and the following disclaimer in the
      documentation and/or other materials provided with the distribution.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS
    IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
    THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
    PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR
    CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
    EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
    PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
    PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
    LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
    NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
    SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*/

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "strbuf.h"
#include "test_strbuf.h"
#include "tests.h"

static void test_init_and_release(void) {
    StrBuf b;

    strbuf_init(&b);
    assert(b.data == NULL);
    assert(b.len == 0);
    assert(b.cap == 0);

    strbuf_release(&b);
    assert(b.data == NULL);
    assert(b.len == 0);
    assert(b.cap == 0);
}

static void test_addstr(void) {
    StrBuf b;

    strbuf_init(&b);
    strbuf_addstr(&b, "hello");
    assert(!strcmp(b.data, "hello"));
    assert(b.len == 5);

    strbuf_addstr(&b, " world");
    assert(!strcmp(b.data, "hello world"));
    assert(b.len == 11);

    strbuf_release(&b);
}

static void test_addstr_empty(void) {
    StrBuf b;

    strbuf_init(&b);
    strbuf_addstr(&b, "");
    assert(b.data != NULL);
    assert(b.len == 0);
    assert(b.data[0] == 0);

    strbuf_release(&b);
}

static void test_addf(void) {
    StrBuf b;

    strbuf_init(&b);
    strbuf_addf(&b, "%d. ", 17);
    strbuf_addf(&b, "%s", "Qd5");
    assert(!strcmp(b.data, "17. Qd5"));
    assert(b.len == 7);

    strbuf_release(&b);
}

static void test_addf_negative_number(void) {
    StrBuf b;

    strbuf_init(&b);
    strbuf_addf(&b, "%d", -42);
    assert(!strcmp(b.data, "-42"));
    assert(b.len == 3);

    strbuf_release(&b);
}

static void test_growth_preserves_content(void) {
    StrBuf b;
    char expected[4096];
    size_t expected_len = 0;

    strbuf_init(&b);
    for (int i = 0; i < 200; i++) {
        strbuf_addf(&b, "move%d ", i);
        expected_len +=
            (size_t)snprintf(expected + expected_len,
                             sizeof(expected) - expected_len, "move%d ", i);
    }
    assert(!strcmp(b.data, expected));
    assert(b.len == expected_len);

    strbuf_release(&b);
}

void test_all_strbuf(void) {
    RUN_TEST(test_init_and_release);
    RUN_TEST(test_addstr);
    RUN_TEST(test_addstr_empty);
    RUN_TEST(test_addf);
    RUN_TEST(test_addf_negative_number);
    RUN_TEST(test_growth_preserves_content);
}