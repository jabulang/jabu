#include "lexer.h"
#include <ctype.h>
#include <string.h>

typedef struct {
    const char *word;
    TokenKind kind;
} Keyword;

static const Keyword keywords[] = {
    { "fn", TOKEN_FN },
    { "import", TOKEN_IMPORT },
    { "pub", TOKEN_PUB },
    { "as", TOKEN_AS },
    { "none", TOKEN_NONE },
    { "catch", TOKEN_CATCH },
    { "and", TOKEN_AND },
    { "or", TOKEN_OR },
    { "extern", TOKEN_EXTERN },
    { "struct", TOKEN_STRUCT },
    { "let", TOKEN_LET },
    { "var", TOKEN_VAR },
    { "if", TOKEN_IF },
    { "else", TOKEN_ELSE },
    { "for", TOKEN_FOR },
    { "while", TOKEN_WHILE },
    { "break", TOKEN_BREAK },
    { "continue", TOKEN_CONTINUE },
    { "in", TOKEN_IN },
    { "to", TOKEN_TO },
    { "return", TOKEN_RETURN },
    { "true", TOKEN_TRUE },
    { "false", TOKEN_FALSE },
};

static const char *kind_names[] = {
    [TOKEN_FN] = "FN",
    [TOKEN_IMPORT] = "IMPORT",
    [TOKEN_PUB] = "PUB",
    [TOKEN_AS] = "AS",
    [TOKEN_NONE] = "NONE",
    [TOKEN_CATCH] = "CATCH",
    [TOKEN_AND] = "AND",
    [TOKEN_OR] = "OR",
    [TOKEN_EXTERN] = "EXTERN",
    [TOKEN_STRUCT] = "STRUCT",
    [TOKEN_LET] = "LET",
    [TOKEN_VAR] = "VAR",
    [TOKEN_IF] = "IF",
    [TOKEN_ELSE] = "ELSE",
    [TOKEN_FOR] = "FOR",
    [TOKEN_WHILE] = "WHILE",
    [TOKEN_BREAK] = "BREAK",
    [TOKEN_CONTINUE] = "CONTINUE",
    [TOKEN_IN] = "IN",
    [TOKEN_TO] = "TO",
    [TOKEN_RETURN] = "RETURN",
    [TOKEN_TRUE] = "TRUE",
    [TOKEN_FALSE] = "FALSE",
    [TOKEN_IDENT] = "IDENT",
    [TOKEN_INT] = "INT",
    [TOKEN_STRING] = "STRING",
    [TOKEN_LPAREN] = "LPAREN",
    [TOKEN_RPAREN] = "RPAREN",
    [TOKEN_LBRACE] = "LBRACE",
    [TOKEN_RBRACE] = "RBRACE",
    [TOKEN_LBRACKET] = "LBRACKET",
    [TOKEN_RBRACKET] = "RBRACKET",
    [TOKEN_COMMA] = "COMMA",
    [TOKEN_DOT] = "DOT",
    [TOKEN_COLON] = "COLON",
    [TOKEN_PLUS] = "PLUS",
    [TOKEN_MINUS] = "MINUS",
    [TOKEN_STAR] = "STAR",
    [TOKEN_SLASH] = "SLASH",
    [TOKEN_PERCENT] = "PERCENT",
    [TOKEN_QUESTION] = "QUESTION",
    [TOKEN_QUESTION_QUESTION] = "QUESTION_QUESTION",
    [TOKEN_PIPE] = "PIPE",
    [TOKEN_ARROW] = "ARROW",
    [TOKEN_EQUAL] = "EQUAL",
    [TOKEN_EQUAL_EQUAL] = "EQUAL_EQUAL",
    [TOKEN_BANG] = "BANG",
    [TOKEN_BANG_EQUAL] = "BANG_EQUAL",
    [TOKEN_LESS] = "LESS",
    [TOKEN_LESS_EQUAL] = "LESS_EQUAL",
    [TOKEN_GREATER] = "GREATER",
    [TOKEN_GREATER_EQUAL] = "GREATER_EQUAL",
    [TOKEN_EOF] = "EOF",
    [TOKEN_ERROR] = "ERROR",
};

const char *token_kind_name(TokenKind kind) {
    return kind_names[kind];
}

void lexer_init(Lexer *lexer, const char *source) {
    lexer->current = source;
    lexer->line = 1;
}

static void skip_whitespace(Lexer *lexer) {
    for (;;) {
        char c = *lexer->current;
        if (c == '\n') {
            lexer->line++;
            lexer->current++;
        } else if (c == ' ' || c == '\t' || c == '\r') {
            lexer->current++;
        } else if (c == '/' && lexer->current[1] == '/') {
            while (*lexer->current != '\n' && *lexer->current != '\0') {
                lexer->current++;
            }
        } else {
            return;
        }
    }
}

static Token make_token(Lexer *lexer, TokenKind kind, int length) {
    Token token = { kind, lexer->current, length, lexer->line };
    lexer->current += length;
    return token;
}

static int is_name_start(char c) {
    return isalpha((unsigned char)c) || c == '_';
}

/* "ação", "preço", "usuário": the letters with accents of Portuguese and Spanish (À to ÿ, which in
   UTF-8 are 0xC3 followed by one more byte) can be in names. gcc, clang, tcc and mingw all accept
   them in C names too. ×  and ÷ are not letters. */
static int accented(const char *at) {
    if ((unsigned char)at[0] != 0xC3) return 0;   /* only then is there a second byte to look at */
    unsigned char second = (unsigned char)at[1];
    return second >= 0x80 && second <= 0xBF && second != 0x97 && second != 0xB7;
}

static int is_name_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static TokenKind keyword_or_ident(const char *start, int length) {
    int count = sizeof(keywords) / sizeof(keywords[0]);
    for (int i = 0; i < count; i++) {
        if ((int)strlen(keywords[i].word) == length && memcmp(start, keywords[i].word, length) == 0) {
            return keywords[i].kind;
        }
    }
    return TOKEN_IDENT;
}

static Token one_or_two(Lexer *lexer, TokenKind single, TokenKind with_equal) {
    if (lexer->current[1] == '=') {
        return make_token(lexer, with_equal, 2);
    }
    return make_token(lexer, single, 1);
}

/* Finds the closing quote of the text that starts at p. Inside {} there can be more text,
   like "{greet("Ana")}", so a quote there starts a new text instead of ending this one.
   Text inside {} has to end on the same line; if it doesn't, the quote ends the outer text. */
static const char *string_end(const char *p, int inside) {
    int depth = 0;
    for (p++; *p != '\0'; p++) {
        if (inside && *p == '\n') return NULL;
        if (*p == '\\') {
            if (p[1] == '\0') return NULL;
            p++;
            continue;
        }
        if (*p == '"') {
            if (depth == 0) return p;
            const char *nested = string_end(p, 1);
            if (nested == NULL) return p;
            p = nested;
        } else if (*p == '{') {
            depth++;
        } else if (*p == '}' && depth > 0) {
            depth--;
        }
    }
    return NULL;
}

Token lexer_next(Lexer *lexer) {
    skip_whitespace(lexer);

    char c = *lexer->current;

    if (isdigit((unsigned char)c)) {
        int length = 1;
        while (isdigit((unsigned char)lexer->current[length])) {
            length++;
        }
        return make_token(lexer, TOKEN_INT, length);
    }

    if (is_name_start(c) || accented(lexer->current)) {
        int length = accented(lexer->current) ? 2 : 1;
        for (;;) {
            if (is_name_char(lexer->current[length])) {
                length++;
            } else if (accented(lexer->current + length)) {
                length += 2;
            } else {
                break;
            }
        }
        return make_token(lexer, keyword_or_ident(lexer->current, length), length);
    }

    if (c == '"') {
        const char *end = string_end(lexer->current, 0);
        if (end == NULL) {
            return make_token(lexer, TOKEN_ERROR, (int)strlen(lexer->current));
        }
        return make_token(lexer, TOKEN_STRING, (int)(end - lexer->current) + 1);
    }

    switch (c) {
        case '\0': return make_token(lexer, TOKEN_EOF, 0);
        case '(': return make_token(lexer, TOKEN_LPAREN, 1);
        case ')': return make_token(lexer, TOKEN_RPAREN, 1);
        case '{': return make_token(lexer, TOKEN_LBRACE, 1);
        case '}': return make_token(lexer, TOKEN_RBRACE, 1);
        case '[': return make_token(lexer, TOKEN_LBRACKET, 1);
        case ']': return make_token(lexer, TOKEN_RBRACKET, 1);
        case ',': return make_token(lexer, TOKEN_COMMA, 1);
        case '.': return make_token(lexer, TOKEN_DOT, 1);
        case ':': return make_token(lexer, TOKEN_COLON, 1);
        case '+': return make_token(lexer, TOKEN_PLUS, 1);
        case '-': return make_token(lexer, TOKEN_MINUS, 1);
        case '*': return make_token(lexer, TOKEN_STAR, 1);
        case '/': return make_token(lexer, TOKEN_SLASH, 1);
        case '%': return make_token(lexer, TOKEN_PERCENT, 1);
        case '?': return lexer->current[1] == '?' ? make_token(lexer, TOKEN_QUESTION_QUESTION, 2) : make_token(lexer, TOKEN_QUESTION, 1);
        case '=':
            if (lexer->current[1] == '>') return make_token(lexer, TOKEN_ARROW, 2);
            return one_or_two(lexer, TOKEN_EQUAL, TOKEN_EQUAL_EQUAL);
        case '!': return one_or_two(lexer, TOKEN_BANG, TOKEN_BANG_EQUAL);
        case '<': return one_or_two(lexer, TOKEN_LESS, TOKEN_LESS_EQUAL);
        case '>': return one_or_two(lexer, TOKEN_GREATER, TOKEN_GREATER_EQUAL);
        /* || and && are the same as or and and, for whoever comes from JS, C or Java */
        case '|':
            if (lexer->current[1] == '|') return make_token(lexer, TOKEN_OR, 2);
            return make_token(lexer, TOKEN_PIPE, 1);   /* int | str, "get" | "post" */
        case '&':
            if (lexer->current[1] == '&') return make_token(lexer, TOKEN_AND, 2);
            break;
    }

    /* a letter with an accent or an emoji is 2 to 4 bytes: the error shows it whole */
    unsigned char first = (unsigned char)c;
    int length = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : first >= 0xC0 ? 2 : 1;
    for (int i = 1; i < length; i++) {
        if (((unsigned char)lexer->current[i] & 0xC0) != 0x80) {
            length = i;
            break;
        }
    }
    return make_token(lexer, TOKEN_ERROR, length);
}
