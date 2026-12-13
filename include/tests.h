#ifndef TESTS_H
#define TESTS_H

#include <stdio.h>

#define RUN_TEST(test_name)                                                    \
    printf("  %s\n", #test_name);                                              \
    fflush(stdout);                                                            \
    test_name();

#endif
