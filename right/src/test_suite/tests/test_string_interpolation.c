#include "tests.h"
#include "test_suite/test_suite.h"
#include "macros/core.h"
#include "macros/vars.h"
#include "macros/status_buffer.h"
#include "wormhole.h"
#include <string.h>

// Baseline characterization tests for string interpolation. These capture the
// behavior the string reader migration must preserve: the old
// Macros_ConsumeCharOfString family recursively expands $refs at read time, so
// setVar chains "feel allocated". If any of these fail after the migration, the
// new StrRead_* path changed observable behavior.
//
// Design note on `write`: its output goes through Macros_DispatchText, which
// batches up to 3 scancodes per USB report and accumulates them in the macro's
// own report buffer (cleared only at 3 scancodes, a modifier change, or a
// repeated character). The exact report sequence a `write` produces is therefore
// not a simple one-character-per-report stream, and there is no existing test in
// this suite to copy a reliable expectation from. So these tests assert the
// interpolation through expectVar (which reads a variable back through
// Macros_SerializeVar -> the string reader, independent of USB report timing),
// and exercise `write` only as a smoke test (it must run without erroring). The
// precise `write` report sequence is left for hardware verification.
//
// Macro variables are NOT reset between tests (startTest only stops macros and
// resets config/layers/postponer), so each test uses its own variable names.

// macroVariables[]/macroVariableCount are not exported by any header.
// MACRO_VARIABLE_COUNT_MAX comes from macros/vars.h.
extern macro_variable_t macroVariables[];
extern uint8_t macroVariableCount;

// Types the string reader may hand back.
typedef enum {
    ExpectType_None,    // unset variable: reading it yields '?'
    ExpectType_Int,     // decimal digits
    ExpectType_Bool,    // "true" / "false"
    ExpectType_String,  // fully interpolated text
} expect_type_t;

static const macro_variable_t* findVariable(const char *name) {
    for (uint8_t i = 0; i < macroVariableCount && i < MACRO_VARIABLE_COUNT_MAX; i++) {
        parser_context_t nameCtx = { .at = name, .end = name + strlen(name) };
        if (ConsumeIdentifierByRef(&nameCtx, macroVariables[i].name)) {
            return &macroVariables[i];
        }
    }
    return NULL;
}

static bool expectVar(const char *name, expect_type_t type, int32_t num, bool boolean, const char *text) {
    const macro_variable_t *var = findVariable(name);
    if (var == NULL) {
        LOG_FAILURE("[TEST] FAIL: variable '%s' not found\n", name);
        return false;
    }

    bool ok = false;
    switch (type) {
        case ExpectType_None:   ok = var->type == MacroVariableType_None; break;
        case ExpectType_Int:    ok = var->type == MacroVariableType_Int && var->asInt == num; break;
        case ExpectType_Bool:   ok = var->type == MacroVariableType_Bool && var->asBool == boolean; break;
        case ExpectType_String: ok = var->type == MacroVariableType_String; break;
    }
    if (!ok) {
        LOG_FAILURE("[TEST] FAIL: variable '%s' has unexpected type/value\n", name);
        return false;
    }

    if (type == ExpectType_String) {
        char buffer[128];
        Macros_SerializeVar(buffer, sizeof(buffer), *var);
        if (strcmp(buffer, text) != 0) {
            LOG_FAILURE("[TEST] FAIL: variable '%s' = '%s', expected '%s'\n", name, buffer, text);
            return false;
        }
    }
    return true;
}

// The status buffer must hold exactly this text. setStatus always appends '\n', so
// callers include it in the expected string.
static bool expectStatus(const char *text) {
    size_t textLen = strlen(text);
    if (StateWormhole.statusBuffer.len != textLen ||
        memcmp(StateWormhole.statusBuffer.data, text, textLen) != 0) {
        LOG_FAILURE("[TEST] FAIL: status buffer is '%.*s', expected '%s'\n",
            StateWormhole.statusBuffer.len, StateWormhole.statusBuffer.data, text);
        return false;
    }
    return true;
}

// TEST_CALL stores a bool (*)(void) pointer, so each check gets a zero-argument
// wrapper that bakes in the expected values.
static bool check_interpolated_chain(void) {
    return expectVar("z", ExpectType_String, 0, false,
        "the final result is another string containing a string and nothing else.");
}

static bool check_escapes_and_nested_ref(void) {
    return expectVar("e", ExpectType_String, 0, false, "A\"B q C\nD");
}

static bool check_setstatus_interpolated(void) {
    return expectStatus("[status]\n");
}

static bool check_unset_arithmetic_is_none(void) {
    return expectVar("n", ExpectType_None, 0, false, NULL);
}

// The setVar x/y/z chain from the migration doc. setVar does NOT eagerly interpolate;
// the value is interpolated when read. Reading z back through the string reader must
// yield the fully expanded chain. `write $z` is included only as a smoke test that the
// write path runs without erroring; its report sequence is not asserted.
static const test_action_t test_interpolated_chain[] = {
    TEST_SET_MACRO("u",
        "setVar x \"a string\"\n"
        "setVar y \"another string containing $x\"\n"
        "setVar z \"the final result is $y and nothing else.\"\n"
        "write $z\n"
    ),
    TEST_PRESS______("u"),
    TEST_DELAY__(60),
    TEST_RELEASE__U("u"),
    TEST_DELAY__(60),
    TEST_CALL(check_interpolated_chain),
    TEST_END()
};

// Escape sequences and a nested $ref inside a double-quoted string, read back through
// the string reader. The stored source is "A\"B $x C\nD" with x=q; reading it must
// process the escapes and expand $x, giving: A"B q C<newline>D
static const test_action_t test_escapes_and_nested_ref[] = {
    TEST_SET_MACRO("u",
        "setVar x \"q\"\n"
        "setVar e \"A\\\"B $x C\\nD\"\n"
    ),
    TEST_PRESS______("u"),
    TEST_DELAY__(60),
    TEST_RELEASE__U("u"),
    TEST_DELAY__(60),
    TEST_CALL(check_escapes_and_nested_ref),
    TEST_END()
};

// setStatus interpolates its argument, then appends '\n'. setStatus appends to the
// buffer, so clearStatus first to start from an empty buffer.
// a is a string variable whose value is the text "status"; b interpolates $a.
static const test_action_t test_setstatus_interpolated[] = {
    TEST_SET_MACRO("u",
        "clearStatus\n"
        "setVar a \"status\"\n"
        "setVar b \"[$a]\"\n"
        "setStatus \"$b\"\n"
    ),
    TEST_PRESS______("u"),
    TEST_DELAY__(60),
    TEST_RELEASE__U("u"),
    TEST_DELAY__(60),
    // setStatus appends '\n', so the buffer is "[status]\n".
    TEST_CALL(check_setstatus_interpolated),
    TEST_END()
};

// computeStringEqOperation must expand both sides. $a holds the raw source '$x';
// comparing $a == $b must interpolate $a to 'ABC' so the comparison is true.
static const test_action_t test_string_eq_expands_both_sides[] = {
    TEST_SET_MACRO("u",
        "setVar x \"ABC\"\n"
        "setVar a \"$x\"\n"
        "setVar b \"ABC\"\n"
        "if ($a == $b) tapKey u\n"
    ),
    TEST_PRESS______("u"),
    TEST_DELAY__(60),
    // The comparison is true, so tapKey u fires: the pressed key is re-emitted.
    TEST_EXPECT__________("u"),
    TEST_EXPECT__________(""),
    TEST_RELEASE__U("u"),
    TEST_DELAY__(60),
    TEST_END()
};

// Negative control: unequal strings must not fire the tapKey.
static const test_action_t test_string_eq_negative_control[] = {
    TEST_SET_MACRO("u",
        "setVar x \"ABC\"\n"
        "setVar b \"ABD\"\n"
        "if ($x == $b) tapKey u\n"
    ),
    TEST_PRESS______("u"),
    TEST_DELAY__(60),
    // The comparison is false, so no report is produced.
    TEST_RELEASE__U("u"),
    TEST_DELAY__(60),
    TEST_END()
};

// Undefined refs read as no value at all: arithmetic on an unset variable yields None.
static const test_action_t test_unset_arithmetic_is_none[] = {
    TEST_SET_MACRO("u",
        "setVar n ($x+1)\n"
    ),
    TEST_PRESS______("u"),
    TEST_DELAY__(60),
    TEST_RELEASE__U("u"),
    TEST_DELAY__(60),
    TEST_CALL(check_unset_arithmetic_is_none),
    TEST_END()
};

static const test_t interpolation_tests[] = {
    { .name = "interpolated_chain", .actions = test_interpolated_chain },
    { .name = "escapes_and_nested_ref", .actions = test_escapes_and_nested_ref },
    { .name = "setstatus_interpolated", .actions = test_setstatus_interpolated },
    { .name = "string_eq_expands_both_sides", .actions = test_string_eq_expands_both_sides },
    { .name = "string_eq_negative_control", .actions = test_string_eq_negative_control },
    { .name = "unset_arithmetic_is_none", .actions = test_unset_arithmetic_is_none },
};

const test_module_t TestModule_StringInterpolation = {
    .name = "StringInterpolation",
    .tests = interpolation_tests,
    .testCount = sizeof(interpolation_tests) / sizeof(interpolation_tests[0])
};