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
 * main.c - main program for Amy
 */

#include <string.h>

#include "attack_map.h"
#include "bookup.h"
#include "bpd.h"
#include "hashtable.h"
#include "init.h"
#include "learn.h"
#include "movedata.h"
#include "neural_net.h"
#include "probe.h"
#include "random.h"
#include "recog.h"
#include "search.h"
#include "state_machine.h"
#include "test_attack_map.h"
#include "test_bpd.h"
#include "test_dbase.h"
#include "test_intset.h"
#include "test_neural_net.h"
#include "test_next.h"
#include "test_nn_extract.h"
#include "test_pgn_write.h"
#include "test_running_average.h"
#include "test_strbuf.h"
#include "test_utils.h"
#include "utils.h"

static char CopyrightNotice[] =
    "    Amy version " VERSION ", Copyright (c) 2002-2026, Thorsten Greiner\n"
    "    Amy comes with ABSOLUTELY NO WARRANTY; for details type 'warranty'.\n"
    "    This is free software, and you are welcome to redistribute it\n"
    "    under certain conditions; type 'distribution' for details.\n\n"
    "    Amy contains table base access code which is copyrighted\n"
    "    by Eugene Nalimov and not free software.\n\n";

static char EGTBPath[1024] = "TB";

static void main_run_tests(void) {
    test_all_attack_map();
    test_all_dbase();
    test_all_intset();
    test_all_bpd();
    test_all_neural_net();
    test_all_next();
    test_all_nn_extract();
    test_all_pgn_write();
    test_all_running_average();
    test_all_strbuf();
    test_all_utils();
    print(0, "All tests passed.\n");
}

static void main_process_options(int argc, char *argv[]) {
    int i;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-ht")) {
            i++;
            if (i < argc) {
                ht_guess_sizes(argv[i]);
            }
        }

        if (!strcmp(argv[i], "--test")) {
            main_run_tests();
            exit(0);
        }
#if MP
        if (!strcmp(argv[i], "-cpu")) {
            i++;
            if (i < argc) {
                NumberOfCPUs = atoi(argv[i]);
            }
        }
#endif
    }
}

static void main_process_rc_file(void) {
    FILE *rcFile = fopen(".amyrc", "r");
    char buf[1024];

    if (!rcFile) {

        /*
         * Windows people have problems naming files .amyrc
         * So lets look for 'Amy.ini' too.
         */

        rcFile = fopen("Amy.ini", "r");
    }

    if (!rcFile)
        return;

    while (fgets(buf, 1023, rcFile)) {
        char *x = buf;
        const char *key, *value;

        if (buf[0] == '#')
            continue;

        key = utils_next_token(&x, "=\t\n\r");
        if (key == NULL)
            continue;

        value = utils_next_token(&x, "\n\n\r");
        if (value == NULL)
            continue;

        if (!strcmp(key, "ht")) {
            ht_guess_sizes(value);
        } else if (!strcmp(key, "tbpath")) {
            strncpy(EGTBPath, value, sizeof(EGTBPath) - 1);
        } else if (!strcmp(key, "cpu")) {
#if MP
            NumberOfCPUs = atoi(value);
#endif /* MP */
        } else if (!strcmp(key, "autosave")) {
            AutoSave = utils_is_true(value);
            if (AutoSave) {
                print(0, "Autosave is enabled.");
            }
        } else if (!strcmp(key, "evallog")) {
            EvalLog = utils_is_true(value);
        } else if (!strcmp(key, "fuzz")) {
            bool on = utils_is_true(value);
            wide_book_selection = on;
            fuzz_evaluation = on;
        } else if (!strcmp(key, "book")) {
            use_own_book = utils_is_true(value);
        }
    }

    fclose(rcFile);
}

/**
 * Show the version of Amy.
 */
static void main_show_version(void) {
    print(0, "\n");
    print(0, CopyrightNotice);
#if MP
    print(0, "    Multiprocessor support (%d CPUs).\n\n", NumberOfCPUs);
#else
    print(0, "    No multiprocessor support.\n\n");
#endif
}

static void load_net(void) {
    const char *file_name;
    NnLoadWeightsResult result = nn_read_weights(&file_name);

    if (result == NN_LWR_OK) {
        char buffer[128];
        print(0, "Net is \"%s\", loaded from '%s'.\n\n",
              nn_net_name(buffer, sizeof(buffer)), file_name);
    } else if (result == NN_LWR_FILE_NOT_FOUND) {
        print(0, "No net found.\n\n");
    } else {
        char buffer[128];
        print(0, "Couldn't load net from %s: %s\n\n", file_name,
              nn_result_to_string(result, buffer, sizeof(buffer)));
    }
}

int main(int argc, char *argv[]) {
#if HAVE_SETBUF
    setbuf(stdin, NULL);
#endif

    utils_open_log_file("Amy.log");

    movedata_init();

    init_all();
    ht_init();
    am_init_indexes();

    /*
     * Process rc file first, then command line options. This way command
     * line options can override rc file settings.
     */

    main_process_rc_file();
    main_process_options(argc, argv);

    main_show_version();

    load_net();

    ht_allocate();
    probe_init(EGTBPath);
    recog_init();

    learn_book();

    print(0, "\n");

    /* Ensure true random behavior. */
    random_init(utils_get_random_seed());

    utils_enable_history();

    state_machine_run();

    return 0;
}
