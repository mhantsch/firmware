#ifndef __MACROS_STRING_READER_H__
#define __MACROS_STRING_READER_H__


// Includes:

    #include <stdint.h>
    #include <stdbool.h>
    #include "attributes.h"
    #include "key_action.h"
    #include "key_states.h"
    #include "str_utils.h"
    #include "macros/typedefs.h"
    #include "macros/vars.h"

// Macros:

    #define MACRO_VARIABLE_COUNT_MAX 32

// Typedefs:

typedef enum {
    StrReadMode_Verbatim, // do not expand anything in the string. Reads until end of context.
    StrReadMode_Literal,  // read a string literal, with support for quotes, escapes and $-expansions.
} string_reader_mode_t;

typedef enum {
    StringType_Undetermined = 0,
    StringType_Raw,
    StringType_DoubleQuote,
    StringType_SingleQuote,
    StringType_Verbatim,
} string_type_t;

typedef struct {
    const char* at;
    uint16_t stringOffset;
    uint16_t index;
    uint16_t subIndex;
    string_type_t stringType;

    // Streaming cursor state for reading a string variable's interpolated text
    // (StrRead_ConsumeVariableString). The cursor points into the variable's
    // raw source segment and advances one output character at a time; nested
    // $-references are expanded by re-entering the parser at the '$'.
    // valid flags whether the cursor is currently active.
    bool cursorValid;
    parser_context_t cursorCtx;
} string_reader_context_t;

// Variables:

// Functions:

    char Macros_ConsumeCharOfString(parser_context_t* ctx, uint16_t* stringOffset, uint16_t* index, uint16_t* subIndex);
    bool Macros_CompareStringRefs(string_ref_t ref1, string_ref_t ref2);
    bool Macros_CompareStringToken(parser_context_t* ctx, string_segment_t str);
    void Macros_ConsumeStringToken(parser_context_t* ctx);

    void StrRead_InitContext(parser_context_t* ctx, string_reader_context_t* stringCtx, string_reader_mode_t mode);
    char StrRead_ConsumeCharOfString(parser_context_t* ctx, string_reader_context_t* stringCtx);

    // Streaming cursor over a string variable's fully interpolated text.
    // Each call returns the next output character; nested $-references are
    // expanded by re-entering the parser at the '$'. Returns '\0' at the end
    // of the variable's text and invalidates the cursor (the next call
    // returns '\0' again). One cursor per string_reader_context_t.
    char StrRead_ConsumeVariableString(parser_context_t* ctx, string_reader_context_t* stringCtx, const macro_variable_t* variable);

#endif

