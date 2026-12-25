/* Named test cases, so that a test program can run one case rather than all of
 * them and the build can register each as a test of its own. A failure then
 * names the behaviour that broke, and where the build runs each case as a test,
 * giving it a process of its own, a case cannot hide the cases after it or leave
 * state behind for them. A build that runs every case in one process, below, has
 * the naming without the isolation.
 *
 * The case list in a test's tests.cmake entry has to match the cases here,
 * which an unknown name enforces: it fails rather than passing quietly, so a
 * case renamed on one side alone cannot leave a test registered that runs
 * nothing.
 *
 * A program built for a target gets no command line, so it defines main()
 * without arguments and runs every case in one process; the target build selects
 * that form with ZULE_TEST_NO_ARGV, and registers the program as a single test.
 * A case there can therefore leave state for the cases after it, and a failing
 * one ends the program before they run. Selecting a case needs a way to pass a
 * name into the emulator, which is a target concern rather than a test one. */
#ifndef ZULE_TEST_CASES_H
#define ZULE_TEST_CASES_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* One case: the name the build registers it under, and what it runs. */
typedef struct {
    const char *name;
    void (*function)(void);
} zule_test_case_t;

/* Run every case in order, naming each as it starts so that output read after
 * a failure says which case produced it. */
static void zule_test_cases_run_all(const zule_test_case_t *cases, size_t count) {
    for (size_t index = 0U; index < count; ++index) {
        (void)printf("case: %s\n", cases[index].name);
        cases[index].function();
    }
}

#ifdef ZULE_TEST_NO_ARGV

/* Define main() for a test program that takes no arguments: it runs every case. */
#define ZULE_TEST_CASES_MAIN(cases)                                                                \
    int main(void) {                                                                               \
        zule_test_cases_run_all((cases), sizeof(cases) / sizeof((cases)[0]));                      \
        return 0;                                                                                  \
    }

#else

/* Run the named case, or every case when no name is given. Returns what main()
 * returns: zero when the cases that ran passed, since a failed assertion ends
 * the program instead, and non-zero when the arguments name no case. */
static int zule_test_cases_run(const zule_test_case_t *cases, size_t count, int argc, char **argv) {
    if (argc == 1) {
        zule_test_cases_run_all(cases, count);
        return 0;
    }
    if (argc != 2) {
        (void)fprintf(stderr, "usage: %s [case]\n", argv[0]);
        return 1;
    }
    for (size_t index = 0U; index < count; ++index) {
        if (strcmp(argv[1], cases[index].name) == 0) {
            (void)printf("case: %s\n", cases[index].name);
            cases[index].function();
            return 0;
        }
    }
    (void)fprintf(stderr, "unknown case: %s\n", argv[1]);
    return 1;
}

/* Define main() for a test program that takes an optional case name. */
#define ZULE_TEST_CASES_MAIN(cases)                                                                \
    int main(int argc, char **argv) {                                                              \
        return zule_test_cases_run((cases), sizeof(cases) / sizeof((cases)[0]), argc, argv);       \
    }

#endif

#endif
