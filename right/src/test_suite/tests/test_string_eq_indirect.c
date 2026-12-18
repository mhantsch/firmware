#include "tests.h"
#include "test_suite/test_suite.h"
#include "macros/core.h"
#include <string.h>

// Characterization test for indirect string equality ($a == $b where $a's raw
// source is a reference to another variable). This documents the CURRENT
// (pre-migration) behavior: computeStringEqOperation compares the raw stored
// source text of both sides, so "$x" != "ABC" even though $x holds "ABC".
// Phase 2 of the string-reader migration is planned to change this to
// compare interpolated values (the test must then be updated to expect the
// tap to fire) - see STRING-READER-MIGRATION.md.

static const test_action_t test_eq_indirect_current[] = {
    TEST_SET_MACRO("u",
        "setVar x \"ABC\"\n"
        "setVar a \"$x\"\n"
        "setVar b \"ABC\"\n"
        "if ($a == $b) tapKey u\n"
    ),
    TEST_PRESS______("u"),
    TEST_DELAY__(60),
    // Current behavior: the raw sources "$x" and "ABC" differ, so tapKey does NOT fire.
    // No TEST_EXPECT entries: any emitted report fails the test.
    TEST_RELEASE__U("u"),
    TEST_DELAY__(60),
    TEST_END()
};

static const test_t eq_indirect_tests[] = {
    { .name = "eq_indirect_current", .actions = test_eq_indirect_current },
};

const test_module_t TestModule_StringEqIndirect = {
    .name = "StringEqIndirect",
    .tests = eq_indirect_tests,
    .testCount = sizeof(eq_indirect_tests) / sizeof(eq_indirect_tests[0])
};