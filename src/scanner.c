#include "tree_sitter/alloc.h"
#include "tree_sitter/array.h"
#include "tree_sitter/parser.h"

typedef enum {
    CLOSE_PARAGRAPH,
    BLOCK_CLOSE,
    DIV_MARKER_BEGIN,
    DIV_MARKER_END,
    IGNORED
} TokenType;

// In a real implementation we'll have more block types.
typedef enum {
    DIV
} BlockType;

typedef struct {
    BlockType type;
    uint8_t   level;
} Block;

typedef struct {
    Array(Block *) * open_blocks;
    uint8_t blocks_to_close;

    TokenType delayed_token;
    uint8_t delayed_token_width;
} Scanner;

static void
push_block(Scanner *s, BlockType type, uint8_t level)
{
    Block *block = ts_malloc(sizeof(Block));
    block->type  = type;
    block->level = level;

    array_push(s->open_blocks, block);
}

static void
remove_block(Scanner *s)
{
    if (s->open_blocks->size > 0)
    {
        ts_free(array_pop(s->open_blocks));
        if (s->blocks_to_close > 0)
        {
            --s->blocks_to_close;
        }
    }
}

static uint8_t
consume_chars(TSLexer *lexer, char c)
{
    uint8_t count = 0;

    while (lexer->lookahead == c)
    {
        lexer->advance(lexer, false);

        ++count;
    }

    return count;
}

static bool
handle_blocks_to_close(Scanner *s, TSLexer *lexer)
{
    if (s->open_blocks->size == 0)
        return false;

    // If we reach eof with open blocks, we should close them all.
    if (lexer->eof(lexer) || s->blocks_to_close > 0)
    {
        lexer->result_symbol = BLOCK_CLOSE;

        remove_block(s);

        return true;
    }

    return false;
}

static void
close_blocks_with_final_token(Scanner *s, TSLexer *lexer, size_t count, TokenType final, uint8_t final_width)
{
    remove_block(s);

    s->blocks_to_close = s->blocks_to_close + count - 1;
    s->delayed_token = final;
    s->delayed_token_width = final_width;

    lexer->result_symbol = BLOCK_CLOSE;
}

static size_t
number_of_blocks_from_top(Scanner *s, BlockType type, uint8_t level)
{
    for (int i = s->open_blocks->size - 1; i >= 0; --i)
    {
        Block *b = *array_get(s->open_blocks, i);

        if (b->type == type && b->level == level)
            return s->open_blocks->size - i;
    }

    return 0;
}

static bool
output_delayed_token(Scanner *s, TSLexer *lexer, const bool *valid_symbols)
{
    if (s->delayed_token == IGNORED || !valid_symbols[s->delayed_token])
        return false;

    lexer->result_symbol = s->delayed_token;
    s->delayed_token = IGNORED;

    while(s->delayed_token_width--)
        lexer->advance(lexer, false);

    lexer->mark_end(lexer);

    return true;
}

static bool
parse_close_paragraph(TSLexer *lexer)
{
    lexer->mark_end(lexer);

    uint8_t colons = consume_chars(lexer, ':');
    if (colons < 3) return false;

    lexer->result_symbol = CLOSE_PARAGRAPH;

    return true;
}

static bool
parse_div(Scanner *s, TSLexer *lexer, const bool *valid_symbols)
{
    if (!valid_symbols[DIV_MARKER_BEGIN] && !valid_symbols[DIV_MARKER_END])
        return false;

    uint8_t colons = consume_chars(lexer, ':');
    if (colons < 3) return false;

    size_t from_top = number_of_blocks_from_top(s, DIV, colons);

    if (from_top > 0) {
        // Close the current div, and all blocks above.
        close_blocks_with_final_token(s, lexer, from_top, DIV_MARKER_END, colons);
    } else {
        // No matching div to close, let's open one.
        push_block(s, DIV, colons);

        lexer->mark_end(lexer);
        lexer->result_symbol = DIV_MARKER_BEGIN;

    }

    return true;
}

bool
tree_sitter_sdjot_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols)
{
    Scanner *s = (Scanner *)payload;

    lexer->mark_end(lexer);

    if (valid_symbols[BLOCK_CLOSE] && handle_blocks_to_close(s, lexer))
        return true;

    if (output_delayed_token(s, lexer, valid_symbols))
        return true;

    if (valid_symbols[CLOSE_PARAGRAPH] && parse_close_paragraph(lexer))
        return true;

    if (parse_div(s, lexer, valid_symbols))
        return true;

    return false;
}

void *
tree_sitter_sdjot_external_scanner_create()
{
    Scanner *s = (Scanner *)ts_malloc(sizeof(Scanner));

    s->open_blocks = ts_malloc(sizeof(Array(Block *)));
    array_init(s->open_blocks);

    s->blocks_to_close     = 0;
    s->delayed_token       = IGNORED;
    s->delayed_token_width = 0;

    return s;
}

void
tree_sitter_sdjot_external_scanner_destroy(void *payload)
{
    Scanner *s = (Scanner *)payload;

    // `array_delete` doesn't deallocate any memory stored
    // in the array itself!
    for (size_t i = 0; i < s->open_blocks->size; ++i)
    {
        ts_free(array_get(s->open_blocks, i));
    }

    array_delete(s->open_blocks);

    ts_free(s);
}

unsigned
tree_sitter_sdjot_external_scanner_serialize(void *payload, char *buffer)
{
    Scanner *s = (Scanner *)payload;
    unsigned size = 0;

    buffer[size++] = (char)s->blocks_to_close;
    buffer[size++] = (char)s->delayed_token;
    buffer[size++] = (char)s->delayed_token_width;

    for (size_t i = 0; i < s->open_blocks->size; ++i)
    {
        Block *b = *array_get(s->open_blocks, i);

        buffer[size++] = (char)b->type;
        buffer[size++] = (char)b->level;
    }

    return size;
}

void
tree_sitter_sdjot_external_scanner_deserialize(void *payload, const char *buffer, unsigned length)
{
    Scanner *s = (Scanner *)payload;
    size_t size = 0;

    array_init(s->open_blocks);

    if (length == 0) return;

    s->blocks_to_close     = (uint8_t)buffer[size++];
    s->delayed_token       = (TokenType)buffer[size++];
    s->delayed_token_width = (uint8_t)buffer[size++];

    while (size < length)
    {
        BlockType type = (BlockType)buffer[size++];
        uint8_t   level = (uint8_t)buffer[size++];

        push_block(s, type, level);
    }
}
