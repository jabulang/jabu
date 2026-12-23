#include "fmt.h"

#include <stdlib.h>
#include <string.h>

#include "lexer.h"

/* jabu fmt works line by line, so comments and blank lines stay where they are:
   - each line gets the indentation of the brackets that are still open, 4 spaces each;
   - the tokens of each line are written again with one space where the docs put one;
   - two or more blank lines become one, and blocks don't start or end with a blank line.
   At the end it reads the result again and checks that the tokens are the same. */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} Out;

static int put(Out *out, const char *text, size_t length) {
    if (out->length + length + 1 > out->capacity) {
        size_t capacity = out->capacity == 0 ? 4096 : out->capacity;
        while (out->length + length + 1 > capacity) capacity *= 2;
        char *grown = realloc(out->data, capacity);
        if (grown == NULL) return 0;
        out->data = grown;
        out->capacity = capacity;
    }
    memcpy(out->data + out->length, text, length);
    out->length += length;
    out->data[out->length] = '\0';
    return 1;
}

static int put_text(Out *out, const char *text) {
    return put(out, text, strlen(text));
}

typedef struct {
    Token *items;
    int count;
} Tokens;

static int read_tokens(const char *source, Tokens *tokens) {
    int capacity = 0;
    Lexer lexer;
    lexer_init(&lexer, source);
    tokens->items = NULL;
    tokens->count = 0;
    for (;;) {
        Token token = lexer_next(&lexer);
        if (token.kind == TOKEN_ERROR) return 0;
        if (tokens->count == capacity) {
            capacity = capacity == 0 ? 256 : capacity * 2;
            Token *grown = realloc(tokens->items, sizeof(Token) * (size_t)capacity);
            if (grown == NULL) return 0;
            tokens->items = grown;
        }
        tokens->items[tokens->count++] = token;
        if (token.kind == TOKEN_EOF) return 1;
    }
}

static int is_opener(TokenKind kind) {
    return kind == TOKEN_LPAREN || kind == TOKEN_LBRACKET || kind == TOKEN_LBRACE;
}

static int is_closer(TokenKind kind) {
    return kind == TOKEN_RPAREN || kind == TOKEN_RBRACKET || kind == TOKEN_RBRACE;
}

/* a token after which a '-' or '!' is between two values, not in front of one */
static int ends_value(TokenKind kind) {
    return kind == TOKEN_IDENT || kind == TOKEN_INT || kind == TOKEN_STRING || kind == TOKEN_TRUE ||
           kind == TOKEN_FALSE || kind == TOKEN_NONE || kind == TOKEN_RPAREN || kind == TOKEN_RBRACKET ||
           kind == TOKEN_RBRACE || kind == TOKEN_QUESTION;
}

/* a line that starts with one of these goes on with the line before: + b, and c, .method() */
static int continues(TokenKind kind) {
    return kind == TOKEN_PLUS || kind == TOKEN_STAR || kind == TOKEN_SLASH || kind == TOKEN_PERCENT ||
           kind == TOKEN_AND || kind == TOKEN_OR || kind == TOKEN_DOT || kind == TOKEN_EQUAL_EQUAL ||
           kind == TOKEN_BANG_EQUAL || kind == TOKEN_QUESTION_QUESTION || kind == TOKEN_PIPE ||
           kind == TOKEN_LESS || kind == TOKEN_LESS_EQUAL || kind == TOKEN_GREATER || kind == TOKEN_GREATER_EQUAL;
}

static int token_is(const Token *token, const char *text) {
    return token != NULL && token->length == (int)strlen(text) && memcmp(token->start, text, strlen(text)) == 0;
}

/* {"a": 1} and {str: int} are written tight. { ... } after a name, ')' or else is a block, and
   { x: 1 } is a struct (with or without its name): those get spaces inside. */
static int opens_map(const Token *before, const Token *after, const Token *after_that) {
    if (before == NULL) return 0;
    if (ends_value(before->kind) || before->kind == TOKEN_ELSE || before->kind == TOKEN_ARROW) return 0;
    if (after != NULL && after->kind == TOKEN_IDENT && after_that != NULL && after_that->kind == TOKEN_COLON) {
        /* {str: int} is a type; { x: 1 } is a struct */
        return token_is(after, "str") || token_is(after, "int") || token_is(after, "bool");
    }
    return 1;
}

typedef struct {
    int indent;   /* of the line where the bracket opened */
    int is_map;
} Open;

typedef struct {
    Open *items;
    int count;
    int capacity;
} Stack;

static int push(Stack *stack, Open open) {
    if (stack->count == stack->capacity) {
        int capacity = stack->capacity == 0 ? 64 : stack->capacity * 2;
        Open *grown = realloc(stack->items, sizeof(Open) * (size_t)capacity);
        if (grown == NULL) return 0;
        stack->items = grown;
        stack->capacity = capacity;
    }
    stack->items[stack->count++] = open;
    return 1;
}

static int same_tokens(const Tokens *a, const Tokens *b) {
    if (a->count != b->count) return 0;
    for (int i = 0; i < a->count; i++) {
        if (a->items[i].kind != b->items[i].kind || a->items[i].length != b->items[i].length) return 0;
        if (memcmp(a->items[i].start, b->items[i].start, (size_t)a->items[i].length) != 0) return 0;
    }
    return 1;
}

/* the line (from 1) of a place in the source */
static int line_of(const char **starts, int line_count, const char *at) {
    int low = 0, high = line_count - 1;
    while (low < high) {
        int middle = (low + high + 1) / 2;
        if (starts[middle] <= at) low = middle;
        else high = middle - 1;
    }
    return low + 1;
}

char *format_source(const char *source, const char **error) {
    *error = NULL;
    Tokens tokens;
    if (!read_tokens(source, &tokens)) {
        free(tokens.items);
        *error = "this file has an error the lexer can't read: run jabu check on it";
        return NULL;
    }

    /* where each line starts */
    int line_count = 1;
    for (const char *p = source; *p != '\0'; p++) line_count += *p == '\n';
    const char **starts = malloc(sizeof(char *) * (size_t)(line_count + 1));
    if (starts == NULL) {
        free(tokens.items);
        *error = "out of memory";
        return NULL;
    }
    starts[0] = source;
    int n = 1;
    for (const char *p = source; *p != '\0'; p++) {
        if (*p == '\n') starts[n++] = p + 1;
    }
    starts[line_count] = source + strlen(source) + 1;

    Out out = { NULL, 0, 0 };
    Stack stack = { NULL, 0, 0 };
    int t = 0;                     /* the next token */
    int blank = 0;                 /* blank lines waiting to be written */
    int wrote_any = 0;
    TokenKind last_kind = TOKEN_EOF;   /* the last token of the last line with code */
    int ok = 1;

    for (int line = 1; line <= line_count && ok; line++) {
        const char *begin = starts[line - 1];

        /* the tokens that start on this line; a text with line breaks takes the next lines along */
        int first = t;
        int last_line = line;
        while (t < tokens.count && tokens.items[t].kind != TOKEN_EOF &&
               line_of(starts, line_count, tokens.items[t].start) <= last_line) {
            const Token *token = &tokens.items[t];
            int ends_on = line_of(starts, line_count, token->start + (token->length > 0 ? token->length - 1 : 0));
            if (ends_on > last_line) last_line = ends_on;
            t++;
        }
        int last = t;   /* tokens first .. last-1 are on this line (or lines) */
        const char *end = starts[last_line] - 1;   /* the '\n', or the '\0' at the end */
        if (end > begin && end[-1] == '\r') end--;
        int group_end = last_line;

        /* the comment after the code, or the whole line */
        const char *code_end = last > first ? tokens.items[last - 1].start + tokens.items[last - 1].length : begin;
        const char *comment = NULL;
        size_t gap = 1;
        for (const char *p = code_end; p + 1 < end; p++) {
            if (p[0] == '/' && p[1] == '/') {
                comment = p;
                break;
            }
        }
        if (comment != NULL && last > first) {
            gap = (size_t)(comment - code_end);
            if (gap < 1) gap = 1;
        }
        const char *comment_end = end;
        while (comment != NULL && comment_end > comment && (comment_end[-1] == ' ' || comment_end[-1] == '\t')) comment_end--;

        if (last == first && comment == NULL) {
            blank++;
            continue;
        }

        /* the indentation: the brackets still open, one level for each line that opened some */
        TokenKind first_kind = last > first ? tokens.items[first].kind : TOKEN_EOF;
        int indent;
        if (last > first && is_closer(first_kind) && stack.count > 0) {
            indent = stack.items[stack.count - 1].indent;
        } else {
            indent = stack.count > 0 ? stack.items[stack.count - 1].indent + 1 : 0;
            if (last > first && continues(first_kind) && wrote_any) indent++;
        }

        /* blank lines: at most one, and none right after '{' or right before '}' */
        if (blank > 0 && wrote_any && last_kind != TOKEN_LBRACE && first_kind != TOKEN_RBRACE) {
            ok &= put_text(&out, "\n");
        }
        blank = 0;

        for (int i = 0; i < indent; i++) ok &= put_text(&out, "    ");

        /* the tokens, with the spaces of the docs */
        int unary_before = 0;   /* the token before was a '-' or '!' in front of a value */
        int in_import = last > first && tokens.items[first].kind == TOKEN_IMPORT;
        int bang_type = 0;      /* "! str" in a type: a space after the '!' */
        int line_indent = indent;
        for (int i = first; i < last; i++) {
            const Token *token = &tokens.items[i];
            const Token *before = i > first ? &tokens.items[i - 1] : NULL;
            const Token *previous = i > 0 ? &tokens.items[i - 1] : NULL;
            int space = before != NULL;
            if (before != NULL) {
                TokenKind a = before->kind, b = token->kind;
                int map_close = b == TOKEN_RBRACE && stack.count > 0 && stack.items[stack.count - 1].is_map;
                if (b == TOKEN_COMMA || b == TOKEN_RPAREN || b == TOKEN_RBRACKET || b == TOKEN_DOT ||
                    b == TOKEN_COLON || b == TOKEN_QUESTION) {
                    space = 0;
                } else if (a == TOKEN_LPAREN || a == TOKEN_LBRACKET || a == TOKEN_DOT) {
                    space = 0;
                } else if (unary_before && !bang_type) {
                    space = 0;
                } else if (b == TOKEN_LPAREN) {
                    space = !(a == TOKEN_IDENT || a == TOKEN_FN || a == TOKEN_RPAREN || a == TOKEN_RBRACKET ||
                              a == TOKEN_QUESTION || a == TOKEN_RBRACE);
                } else if (b == TOKEN_LBRACKET) {
                    space = !((a == TOKEN_IDENT && !token_is(before, "is")) || a == TOKEN_RPAREN || a == TOKEN_RBRACKET ||
                              a == TOKEN_QUESTION || a == TOKEN_INT || a == TOKEN_STRING);
                } else if (in_import && (a == TOKEN_SLASH || b == TOKEN_SLASH)) {
                    space = 0;   /* import jabu/http */
                } else if (a == TOKEN_LBRACE) {
                    int map_open = stack.count > 0 && stack.items[stack.count - 1].is_map;
                    space = !(map_open || b == TOKEN_RBRACE);
                } else if (b == TOKEN_RBRACE) {
                    space = !map_close;
                }
            }
            if (space) ok &= put_text(&out, " ");
            ok &= put(&out, token->start, (size_t)token->length);

            /* a '-' or '!' in front of a value: nothing between them */
            if (token->kind == TOKEN_MINUS || token->kind == TOKEN_BANG) {
                unary_before = previous == NULL || !ends_value(previous->kind) || before == NULL;
                bang_type = token->kind == TOKEN_BANG && before != NULL && before->kind == TOKEN_COLON;
                if (token->kind == TOKEN_BANG && before != NULL && ends_value(before->kind)) {
                    /* int ! str */
                    unary_before = 0;
                    bang_type = 0;
                }
            } else {
                unary_before = 0;
                bang_type = 0;
            }

            if (is_opener(token->kind)) {
                const Token *after = i + 1 < tokens.count ? &tokens.items[i + 1] : NULL;
                const Token *after_that = i + 2 < tokens.count ? &tokens.items[i + 2] : NULL;
                Open open = { line_indent, token->kind == TOKEN_LBRACE && opens_map(previous, after, after_that) };
                if (!push(&stack, open)) ok = 0;
            } else if (is_closer(token->kind) && stack.count > 0) {
                stack.count--;
            }

        }

        if (comment != NULL) {
            if (last > first) {
                for (size_t g = 0; g < gap; g++) ok &= put_text(&out, " ");
            }
            ok &= put(&out, comment, (size_t)(comment_end - comment));
        }
        ok &= put_text(&out, "\n");
        wrote_any = 1;
        if (last > first) last_kind = tokens.items[last - 1].kind;
        line = group_end;
    }

    free(starts);
    free(stack.items);
    if (!ok) {
        free(tokens.items);
        free(out.data);
        *error = "out of memory";
        return NULL;
    }
    if (out.data == NULL) {
        out.data = malloc(1);
        if (out.data != NULL) out.data[0] = '\0';
    }

    /* the same tokens, in the same order: otherwise give up */
    Tokens again;
    int same = read_tokens(out.data, &again) && same_tokens(&tokens, &again);
    free(again.items);
    free(tokens.items);
    if (!same) {
        free(out.data);
        *error = "could not format this file without changing its code";
        return NULL;
    }
    return out.data;
}
