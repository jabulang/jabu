#include "parser.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    Lexer lexer;
    Arena *arena;
    const char *path;
    Token current;
    Token previous;
    int had_error;
    int panic;
    int in_text;
    FnDecl *anon;       /* the fn(...) { } written inside expressions; they join the file's functions at the end */
    int anon_count;
    int anon_capacity;
    int one_line;       /* a line of a match without { }: '-', '[' and '(' on the next line start the next line */
} Parser;

static int next_line(Parser *parser) {
    return parser->one_line && parser->current.line > parser->previous.line;
}

static void error_at(Parser *parser, Token token, const char *message) {
    if (parser->panic) return;
    parser->panic = 1;
    parser->had_error = 1;

    fprintf(stderr, "%s:%d: error: %s", parser->path, token.line, message);
    if (token.kind == TOKEN_EOF) {
        fprintf(stderr, parser->in_text ? " inside '{}'\n" : " at end of file\n");
    } else {
        fprintf(stderr, " near '%.*s'\n", token.length, token.start);
    }
}

static void advance(Parser *parser) {
    parser->previous = parser->current;
    for (;;) {
        parser->current = lexer_next(&parser->lexer);
        if (parser->current.kind != TOKEN_ERROR) break;
        if ((unsigned char)parser->current.start[0] >= 0x80) {
            /* an emoji or a symbol in a name (letters with accents are fine) */
            if (!parser->panic) {
                parser->had_error = 1;
                fprintf(stderr, "%s:%d: error: '%.*s' can't be in a name: names use letters (with or without accents), numbers and _\n",
                        parser->path, parser->current.line, parser->current.length, parser->current.start);
            }
            parser->panic = 1;
            continue;
        }
        error_at(parser, parser->current, "unexpected character");
    }
}

static int check(Parser *parser, TokenKind kind) {
    return parser->current.kind == kind;
}

static int match(Parser *parser, TokenKind kind) {
    if (!check(parser, kind)) return 0;
    advance(parser);
    return 1;
}

static void expect(Parser *parser, TokenKind kind, const char *message) {
    if (check(parser, kind)) {
        advance(parser);
        return;
    }
    /* fn reply(to: Message): 'to' is a keyword, say so instead of a confusing error */
    Token token = parser->current;
    int word = kind == TOKEN_IDENT && token.length > 0 && token.length < 32 && isalpha((unsigned char)token.start[0]);
    for (int i = 0; word && i < token.length; i++) {
        word = isalpha((unsigned char)token.start[i]) || token.start[i] == '_';
    }
    if (word) {
        char text[160];
        snprintf(text, sizeof(text), "'%.*s' is a word of the Jabu language, so it cannot be a name. Pick another one, like '%.*s_'",
                 token.length, token.start, token.length, token.start);
        if (!parser->panic) {
            parser->had_error = 1;
            fprintf(stderr, "%s:%d: error: %s\n", parser->path, token.line, text);
        }
        advance(parser);   /* use it as the name and go on, so the next errors are real ones */
        return;
    }
    error_at(parser, parser->current, message);
}

static void *grow(Parser *parser, void *items, int count, int *capacity, size_t size) {
    if (count < *capacity) return items;
    int new_capacity = *capacity == 0 ? 4 : *capacity * 2;
    void *bigger = arena_alloc(parser->arena, (size_t)new_capacity * size);
    if (items != NULL) memcpy(bigger, items, (size_t)count * size);
    *capacity = new_capacity;
    return bigger;
}

static Expr *new_expr(Parser *parser, ExprKind kind, Token token) {
    Expr *expr = arena_alloc(parser->arena, sizeof(Expr));
    expr->kind = kind;
    expr->token = token;
    return expr;
}

static Stmt *new_stmt(Parser *parser, StmtKind kind) {
    Stmt *stmt = arena_alloc(parser->arena, sizeof(Stmt));
    stmt->kind = kind;
    stmt->line = parser->previous.line;
    return stmt;
}

static Expr *parse_expr(Parser *parser);
static Token parse_type(Parser *parser);

static void add_part(Parser *parser, Expr *interp, int *capacity, Expr *part) {
    interp->args = grow(parser, interp->args, interp->arg_count, capacity, sizeof(Expr *));
    interp->args[interp->arg_count++] = part;
}

static void add_piece(Parser *parser, Expr *interp, int *capacity, Token literal, const char *start, const char *end) {
    if (end <= start) return;
    Token token = { TOKEN_STRING, start, (int)(end - start), literal.line };
    Expr *piece = new_expr(parser, EXPR_STRING, token);
    piece->is_piece = 1;
    add_part(parser, interp, capacity, piece);
}

static Expr *parse_inner(Parser *parser, Token literal, const char *start, const char *end) {
    size_t length = (size_t)(end - start);
    char *copy = arena_alloc(parser->arena, length + 1);
    memcpy(copy, start, length);
    copy[length] = '\0';

    Parser inner;
    memset(&inner, 0, sizeof(inner));
    inner.arena = parser->arena;
    inner.path = parser->path;
    inner.in_text = 1;
    lexer_init(&inner.lexer, copy);
    inner.lexer.line = literal.line;
    advance(&inner);

    Expr *expr;
    if (check(&inner, TOKEN_EOF)) {
        error_at(parser, literal, "empty '{}' in text");
        expr = new_expr(parser, EXPR_STRING, literal);
    } else {
        expr = parse_expr(&inner);
        if (!check(&inner, TOKEN_EOF)) {
            error_at(&inner, inner.current, "unexpected text inside '{}'");
        }
    }

    if (inner.had_error) parser->had_error = 1;
    return expr;
}

/* Moves past an escape at p, including the braces of \u{...}. */
static const char *skip_escape(const char *p, const char *end) {
    if (p + 2 < end && p[1] == 'u' && p[2] == '{') {
        p += 3;
        while (p < end && *p != '}') p++;
        return p < end ? p + 1 : end;
    }
    return p + 2 <= end ? p + 2 : end;
}

/* The escapes text can have: \n \t \r \\ \" \{ \} \e (for terminal colors) and \u{1F600}. */
static int check_escapes(Parser *parser, Token literal, const char *p, const char *end) {
    int depth = 0;
    for (; p < end; p++) {
        if (*p == '{') depth++;
        if (*p == '}' && depth > 0) depth--;
        if (*p != '\\' || depth > 0) continue;
        p++;
        if (p >= end) break;
        if (strchr("ntr\\\"{}e", *p) != NULL) continue;
        if (*p == 'u' && p + 1 < end && p[1] == '{') {
            const char *close = p + 2;
            unsigned long code = 0;
            int digits = 0;
            while (close < end && isxdigit((unsigned char)*close) && digits < 7) {
                code = code * 16 + (unsigned long)(isdigit((unsigned char)*close) ? *close - '0' : (tolower((unsigned char)*close) - 'a' + 10));
                close++;
                digits++;
            }
            if (close < end && *close == '}' && digits > 0 && code <= 0x10FFFF && (code < 0xD800 || code > 0xDFFF)) {
                p = close;
                continue;
            }
            error_at(parser, literal, "bad \\u{...} in text: use 1 to 6 hex digits, like \\u{1F600}");
            return 0;
        }
        char message[80];
        snprintf(message, sizeof(message), "unknown escape '\\%c' in text (write '\\\\' for a backslash)", *p);
        error_at(parser, literal, message);
        return 0;
    }
    return 1;
}

static Expr *parse_string(Parser *parser) {
    Token literal = parser->previous;
    const char *p = literal.start + 1;
    const char *end = literal.start + literal.length - 1;

    if (!check_escapes(parser, literal, p, end)) {
        return new_expr(parser, EXPR_STRING, literal);
    }

    /* Only an unescaped '{' starts a value inside the text. */
    int has_value = 0;
    for (const char *q = p; q < end;) {
        if (*q == '\\') {
            q = skip_escape(q, end);
            continue;
        }
        if (*q == '{') has_value = 1;
        q++;
    }
    if (!has_value) {
        return new_expr(parser, EXPR_STRING, literal);
    }

    Expr *interp = new_expr(parser, EXPR_INTERP, literal);
    int capacity = 0;
    const char *piece = p;

    while (p < end) {
        if (*p == '\\') {
            p = skip_escape(p, end);
            continue;
        }
        if (*p != '{') {
            p++;
            continue;
        }
        /* The matching '}', skipping text in quotes and inner '{}'. */
        const char *close = p + 1;
        int depth = 0;
        while (close < end && (*close != '}' || depth > 0)) {
            if (*close == '"') {
                close++;
                while (close < end && *close != '"') {
                    if (*close == '\\') close++;
                    close++;
                }
            } else if (*close == '{') {
                depth++;
            } else if (*close == '}') {
                depth--;
            }
            if (close < end) close++;
        }
        if (close >= end) {
            error_at(parser, literal, "missing '}' in text");
            return interp;
        }
        add_piece(parser, interp, &capacity, literal, piece, p);
        add_part(parser, interp, &capacity, parse_inner(parser, literal, p + 1, close));
        p = close + 1;
        piece = p;
    }
    add_piece(parser, interp, &capacity, literal, piece, end);
    return interp;
}

static int starts_struct_literal(Parser *parser) {
    Token name = parser->previous;
    if (name.length == 0 || name.start[0] < 'A' || name.start[0] > 'Z') return 0;
    if (!check(parser, TOKEN_LBRACE)) return 0;

    Lexer peek = parser->lexer;
    Token first = lexer_next(&peek);
    if (first.kind == TOKEN_RBRACE) return 1;
    Token second = lexer_next(&peek);
    return first.kind == TOKEN_IDENT && second.kind == TOKEN_COLON;
}

static Expr *parse_struct_literal(Parser *parser) {
    Expr *expr = new_expr(parser, EXPR_STRUCT, parser->previous);
    int capacity = 0;
    int name_capacity = 0;

    expect(parser, TOKEN_LBRACE, "expected '{'");
    while (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_EOF)) {
        expect(parser, TOKEN_IDENT, "expected a field name");
        Token name = parser->previous;
        expect(parser, TOKEN_COLON, "expected ':' after the field name");
        Expr *value = parse_expr(parser);

        expr->names = grow(parser, expr->names, expr->arg_count, &name_capacity, sizeof(Token));
        expr->names[expr->arg_count] = name;
        expr->args = grow(parser, expr->args, expr->arg_count, &capacity, sizeof(Expr *));
        expr->args[expr->arg_count++] = value;

        if (!match(parser, TOKEN_COMMA)) break;
        if (parser->panic) break;
    }
    expect(parser, TOKEN_RBRACE, "expected '}' after the fields");
    return expr;
}

static Expr *parse_anon_fn(Parser *parser);

/* let cor = if escuro { "#fff" } else { "#000" }: one value in each side, and the else is required */
static Expr *parse_if_value(Parser *parser) {
    Expr *expr = new_expr(parser, EXPR_IF, parser->previous);
    expr->left = parse_expr(parser);
    expr->args = arena_alloc(parser->arena, sizeof(Expr *) * 2);
    expr->arg_count = 2;
    expect(parser, TOKEN_LBRACE, "expected '{' after the condition");
    expr->args[0] = parse_expr(parser);
    expect(parser, TOKEN_RBRACE, "an 'if' used as a value has one value inside { }");
    if (!match(parser, TOKEN_ELSE)) {
        error_at(parser, parser->current, "an 'if' used as a value needs an 'else'");
        return expr;
    }
    if (match(parser, TOKEN_IF)) {
        expr->args[1] = parse_if_value(parser);
        return expr;
    }
    expect(parser, TOKEN_LBRACE, "expected '{' after 'else'");
    expr->args[1] = parse_expr(parser);
    expect(parser, TOKEN_RBRACE, "an 'if' used as a value has one value inside { }");
    return expr;
}

static Expr *parse_primary(Parser *parser) {
    if (match(parser, TOKEN_INT)) return new_expr(parser, EXPR_INT, parser->previous);
    if (match(parser, TOKEN_STRING)) return parse_string(parser);
    if (match(parser, TOKEN_TRUE) || match(parser, TOKEN_FALSE)) return new_expr(parser, EXPR_BOOL, parser->previous);
    if (match(parser, TOKEN_NONE)) return new_expr(parser, EXPR_NONE, parser->previous);
    if (match(parser, TOKEN_IDENT)) {
        if (starts_struct_literal(parser)) return parse_struct_literal(parser);
        return new_expr(parser, EXPR_NAME, parser->previous);
    }
    if (match(parser, TOKEN_FN)) return parse_anon_fn(parser);
    if (match(parser, TOKEN_IF)) return parse_if_value(parser);

    if (match(parser, TOKEN_LPAREN)) {
        Expr *inner = parse_expr(parser);
        expect(parser, TOKEN_RPAREN, "expected ')'");
        return inner;
    }

    if (match(parser, TOKEN_LBRACE)) {
        /* {"Ana": 20, "Bia": 25} */
        Expr *map = new_expr(parser, EXPR_MAP, parser->previous);
        int capacity = 0;
        int key_capacity = 0;
        while (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_EOF)) {
            Expr *key = parse_expr(parser);
            expect(parser, TOKEN_COLON, "expected ':' between the key and the value");
            Expr *value = parse_expr(parser);
            map->keys = grow(parser, map->keys, map->arg_count, &key_capacity, sizeof(Expr *));
            map->keys[map->arg_count] = key;
            map->args = grow(parser, map->args, map->arg_count, &capacity, sizeof(Expr *));
            map->args[map->arg_count++] = value;
            if (!match(parser, TOKEN_COMMA)) break;
            if (parser->panic) break;
        }
        expect(parser, TOKEN_RBRACE, "expected '}' after the map");
        return map;
    }

    if (match(parser, TOKEN_LBRACKET)) {
        Expr *list = new_expr(parser, EXPR_LIST, parser->previous);
        int capacity = 0;
        while (!check(parser, TOKEN_RBRACKET) && !check(parser, TOKEN_EOF)) {
            list->args = grow(parser, list->args, list->arg_count, &capacity, sizeof(Expr *));
            list->args[list->arg_count++] = parse_expr(parser);
            if (!match(parser, TOKEN_COMMA)) break;
            if (parser->panic) break;
        }
        expect(parser, TOKEN_RBRACKET, "expected ']' after the list items");
        return list;
    }

    error_at(parser, parser->current, "expected a value");
    advance(parser);
    return new_expr(parser, EXPR_INT, parser->previous);
}

static Expr *parse_call(Parser *parser) {
    Expr *expr = parse_primary(parser);

    for (;;) {
        if (match(parser, TOKEN_DOT)) {
            expect(parser, TOKEN_IDENT, "expected a name after '.'");
            if (expr->kind == EXPR_NAME && starts_struct_literal(parser)) {
                Token module = expr->token;
                expr = parse_struct_literal(parser);
                Token name = expr->token;
                expr->token.start = module.start;
                expr->token.length = (int)(name.start + name.length - module.start);
                continue;
            }
            Expr *field = new_expr(parser, EXPR_FIELD, parser->previous);
            field->left = expr;
            expr = field;
            continue;
        }
        if (next_line(parser) && (check(parser, TOKEN_LBRACKET) || check(parser, TOKEN_LPAREN))) break;
        if (match(parser, TOKEN_LBRACKET)) {
            Expr *index = new_expr(parser, EXPR_INDEX, parser->previous);
            index->left = expr;
            index->right = parse_expr(parser);
            expect(parser, TOKEN_RBRACKET, "expected ']' after the index");
            expr = index;
            continue;
        }
        if (match(parser, TOKEN_QUESTION)) {
            Expr *attempt = new_expr(parser, EXPR_TRY, parser->previous);
            attempt->left = expr;
            expr = attempt;
            continue;
        }
        if (!match(parser, TOKEN_LPAREN)) break;
        Expr *call = new_expr(parser, EXPR_CALL, parser->previous);
        call->left = expr;
        int capacity = 0;
        if (!check(parser, TOKEN_RPAREN)) {
            int names_capacity = 0;
            int named = 0;
            do {
                /* test("x", value: 7): a value with the name of the parameter it goes to */
                Token name = { TOKEN_IDENT, parser->current.start, 0, parser->current.line };
                if (check(parser, TOKEN_IDENT)) {
                    Lexer ahead = parser->lexer;
                    if (lexer_next(&ahead).kind == TOKEN_COLON) {
                        name = parser->current;
                        advance(parser);
                        advance(parser);
                    }
                }
                if (name.length > 0) {
                    named = 1;
                } else if (named) {
                    error_at(parser, parser->current, "values without a name go before the ones with a name");
                }
                call->args = grow(parser, call->args, call->arg_count, &capacity, sizeof(Expr *));
                call->names = grow(parser, call->names, call->arg_count, &names_capacity, sizeof(Token));
                call->names[call->arg_count] = name;
                call->args[call->arg_count++] = parse_expr(parser);
            } while (match(parser, TOKEN_COMMA));
            if (!named) call->names = NULL;
        }
        expect(parser, TOKEN_RPAREN, "expected ')' after arguments");
        expr = call;
    }

    return expr;
}

static Expr *parse_unary(Parser *parser) {
    if (match(parser, TOKEN_MINUS) || match(parser, TOKEN_BANG)) {
        Expr *expr = new_expr(parser, EXPR_UNARY, parser->previous);
        expr->right = parse_unary(parser);
        return expr;
    }
    return parse_call(parser);
}

static Expr *binary(Parser *parser, Expr *left, Expr *(*next)(Parser *)) {
    Expr *expr = new_expr(parser, EXPR_BINARY, parser->previous);
    expr->left = left;
    expr->right = next(parser);
    return expr;
}

static Expr *parse_factor(Parser *parser) {
    Expr *expr = parse_unary(parser);
    while (match(parser, TOKEN_STAR) || match(parser, TOKEN_SLASH) || match(parser, TOKEN_PERCENT)) {
        expr = binary(parser, expr, parse_unary);
    }
    return expr;
}

static Expr *parse_term(Parser *parser) {
    Expr *expr = parse_factor(parser);
    while (!(next_line(parser) && check(parser, TOKEN_MINUS)) && (match(parser, TOKEN_PLUS) || match(parser, TOKEN_MINUS))) {
        expr = binary(parser, expr, parse_factor);
    }
    return expr;
}

static int current_is(Parser *parser, const char *word) {
    return parser->current.kind == TOKEN_IDENT && parser->current.length == (int)strlen(word) &&
           memcmp(parser->current.start, word, strlen(word)) == 0;
}

static Expr *parse_comparison(Parser *parser) {
    Expr *expr = parse_term(parser);
    for (;;) {
        if (match(parser, TOKEN_LESS) || match(parser, TOKEN_LESS_EQUAL) ||
            match(parser, TOKEN_GREATER) || match(parser, TOKEN_GREATER_EQUAL)) {
            expr = binary(parser, expr, parse_term);
        } else if (current_is(parser, "is")) {
            /* value is int: what a value of int | str (or any) holds now */
            advance(parser);
            Expr *is = new_expr(parser, EXPR_IS, parser->previous);
            is->left = expr;
            is->name = parse_type(parser);
            is->has_name = 1;
            expr = is;
        } else {
            break;
        }
    }
    return expr;
}

static Expr *parse_equality(Parser *parser) {
    Expr *expr = parse_comparison(parser);
    while (match(parser, TOKEN_EQUAL_EQUAL) || match(parser, TOKEN_BANG_EQUAL)) {
        expr = binary(parser, expr, parse_comparison);
    }
    return expr;
}

static Block parse_block(Parser *parser);

static Expr *parse_and(Parser *parser) {
    Expr *expr = parse_equality(parser);
    while (match(parser, TOKEN_AND)) {
        expr = binary(parser, expr, parse_equality);
    }
    return expr;
}

static Expr *parse_or(Parser *parser) {
    Expr *expr = parse_and(parser);
    while (match(parser, TOKEN_OR)) {
        expr = binary(parser, expr, parse_and);
    }
    return expr;
}

/* value ?? fallback */
static Expr *parse_default(Parser *parser) {
    Expr *expr = parse_or(parser);
    while (match(parser, TOKEN_QUESTION_QUESTION)) {
        expr = binary(parser, expr, parse_or);
    }
    return expr;
}

/* value catch fallback, value catch e { ... }, value catch { ... } */
static Expr *parse_expr(Parser *parser) {
    Expr *expr = parse_default(parser);
    if (!match(parser, TOKEN_CATCH)) return expr;

    Expr *caught = new_expr(parser, EXPR_CATCH, parser->previous);
    caught->left = expr;
    int named_block = 0;
    if (check(parser, TOKEN_IDENT)) {
        Lexer peek = parser->lexer;
        named_block = lexer_next(&peek).kind == TOKEN_LBRACE;
    }
    if (named_block) {
        advance(parser);
        caught->name = parser->previous;
        caught->has_name = 1;
    }
    if (named_block || check(parser, TOKEN_LBRACE)) {
        caught->block = arena_alloc(parser->arena, sizeof(Block));
        *caught->block = parse_block(parser);
    } else {
        caught->right = parse_default(parser);
    }
    return caught;
}

static Stmt *parse_stmt(Parser *parser);

static Token parse_base_type(Parser *parser);

/* A type, then ? for optional (int?), then ! and the error type (int ! str). "! str" alone can fail and gives nothing. */
static Token parse_type(Parser *parser) {
    Token start = parser->current;
    if (match(parser, TOKEN_BANG)) {
        parse_base_type(parser);
    } else {
        /* int | str | bool, or the only values allowed: "get" | "post" */
        do {
            if (match(parser, TOKEN_MINUS)) {
                expect(parser, TOKEN_INT, "expected a number after '-'");
            } else if (!match(parser, TOKEN_STRING) && !match(parser, TOKEN_INT)) {
                parse_base_type(parser);
                match(parser, TOKEN_QUESTION);
            }
        } while (match(parser, TOKEN_PIPE));
        if (match(parser, TOKEN_BANG)) parse_base_type(parser);
    }
    Token end = parser->previous;
    Token type = { TOKEN_IDENT, start.start, (int)(end.start + end.length - start.start), start.line };
    return type;
}

static Token parse_base_type(Parser *parser) {
    if (match(parser, TOKEN_FN)) {
        /* fn(int, str): bool, or with names that only explain: fn(req: Request, id: int): bool */
        Token start = parser->previous;
        expect(parser, TOKEN_LPAREN, "expected '(' after 'fn' in a type");
        if (!check(parser, TOKEN_RPAREN)) {
            do {
                Token first = parser->current;
                parse_type(parser);
                if (match(parser, TOKEN_COLON)) {
                    /* what came before ':' was the parameter's name */
                    if (first.kind != TOKEN_IDENT || parser->previous.start != first.start + first.length) {
                        error_at(parser, first, "before ':' goes the parameter's name, like fn(req: http.Request)");
                    }
                    parse_type(parser);
                }
            } while (match(parser, TOKEN_COMMA));
        }
        expect(parser, TOKEN_RPAREN, "expected ')' after the parameter types");
        if (match(parser, TOKEN_COLON)) parse_type(parser);
        Token end = parser->previous;
        Token type = { TOKEN_IDENT, start.start, (int)(end.start + end.length - start.start), start.line };
        return type;
    }
    if (match(parser, TOKEN_LPAREN)) {
        /* (int | str)? */
        Token open = parser->previous;
        parse_type(parser);
        expect(parser, TOKEN_RPAREN, "expected ')' after the type");
        Token close = parser->previous;
        Token type = { TOKEN_IDENT, open.start, (int)(close.start + close.length - open.start), open.line };
        return type;
    }
    if (match(parser, TOKEN_LBRACE)) {
        /* {str: int} */
        Token open = parser->previous;
        parse_type(parser);
        expect(parser, TOKEN_COLON, "expected ':' in the map type, like {str: int}");
        parse_type(parser);
        expect(parser, TOKEN_RBRACE, "expected '}' after the map type");
        Token close = parser->previous;
        Token type = { TOKEN_IDENT, open.start, (int)(close.start + close.length - open.start), open.line };
        return type;
    }
    if (match(parser, TOKEN_LBRACKET)) {
        Token open = parser->previous;
        parse_type(parser);
        expect(parser, TOKEN_RBRACKET, "expected ']' after the list type");
        Token close = parser->previous;
        Token type = { TOKEN_IDENT, open.start, (int)(close.start + close.length - open.start), open.line };
        return type;
    }
    expect(parser, TOKEN_IDENT, "expected a type");
    Token type = parser->previous;
    if (match(parser, TOKEN_DOT)) {
        expect(parser, TOKEN_IDENT, "expected a type name after '.'");
        type.length = (int)(parser->previous.start + parser->previous.length - type.start);
    }
    return type;
}

static Block parse_block(Parser *parser) {
    Block block = { NULL, 0 };
    int capacity = 0;

    expect(parser, TOKEN_LBRACE, "expected '{'");
    while (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_EOF)) {
        Token before = parser->current;
        Stmt *stmt = parse_stmt(parser);
        block.items = grow(parser, block.items, block.count, &capacity, sizeof(Stmt *));
        block.items[block.count++] = stmt;

        if (parser->panic) {
            if (parser->current.start == before.start) advance(parser);
            parser->panic = 0;
        }
    }
    expect(parser, TOKEN_RBRACE, "expected '}'");
    return block;
}

static Stmt *parse_let(Parser *parser, int is_var) {
    Stmt *stmt = new_stmt(parser, STMT_LET);
    stmt->is_var = is_var;
    expect(parser, TOKEN_IDENT, "expected a name after 'let' or 'var'");
    stmt->name = parser->previous;
    if (match(parser, TOKEN_COLON)) {
        stmt->type = parse_type(parser);
        stmt->has_type = 1;
    }
    expect(parser, TOKEN_EQUAL, "expected '=' after the name");
    stmt->value = parse_expr(parser);
    return stmt;
}

static Stmt *parse_if(Parser *parser) {
    Stmt *stmt = new_stmt(parser, STMT_IF);
    if (match(parser, TOKEN_LET)) {
        /* if let name = optional { ... } */
        expect(parser, TOKEN_IDENT, "expected a name after 'if let'");
        stmt->name = parser->previous;
        stmt->is_let = 1;
        expect(parser, TOKEN_EQUAL, "expected '=' after the name");
    }
    stmt->value = parse_expr(parser);
    stmt->body = parse_block(parser);

    if (match(parser, TOKEN_ELSE)) {
        stmt->has_else = 1;
        if (match(parser, TOKEN_IF)) {
            Stmt *nested = parse_if(parser);
            stmt->else_body.items = arena_alloc(parser->arena, sizeof(Stmt *));
            stmt->else_body.items[0] = nested;
            stmt->else_body.count = 1;
        } else {
            stmt->else_body = parse_block(parser);
        }
    }
    return stmt;
}

static Stmt *parse_for(Parser *parser) {
    Stmt *stmt = new_stmt(parser, STMT_FOR);
    expect(parser, TOKEN_IDENT, "expected a name after 'for'");
    stmt->name = parser->previous;
    if (match(parser, TOKEN_COMMA)) {
        expect(parser, TOKEN_IDENT, "expected a second name after ','");
        stmt->second = parser->previous;
        stmt->has_second = 1;
    }
    expect(parser, TOKEN_IN, "expected 'in'");
    stmt->from = parse_expr(parser);
    if (match(parser, TOKEN_TO)) {
        stmt->to = parse_expr(parser);
    }
    stmt->body = parse_block(parser);
    return stmt;
}

static Stmt *parse_while(Parser *parser) {
    Stmt *stmt = new_stmt(parser, STMT_WHILE);
    stmt->value = parse_expr(parser);
    stmt->body = parse_block(parser);
    return stmt;
}

/* match value {
       int => print("número")
       "get", "post" => { ... }
       else => print("outro")
   } */
static Stmt *parse_match(Parser *parser) {
    Stmt *stmt = new_stmt(parser, STMT_MATCH);
    stmt->value = parse_expr(parser);
    expect(parser, TOKEN_LBRACE, "expected '{' after the value of the match");
    int capacity = 0;
    while (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_EOF)) {
        stmt->arms = grow(parser, stmt->arms, stmt->arm_count, &capacity, sizeof(MatchArm));
        MatchArm *arm = &stmt->arms[stmt->arm_count++];
        memset(arm, 0, sizeof(*arm));
        arm->line = parser->current.line;
        if (match(parser, TOKEN_ELSE)) {
            arm->is_else = 1;
        } else {
            int pattern_capacity = 0;
            do {
                Token pattern;
                if (match(parser, TOKEN_MINUS)) {
                    Token minus = parser->previous;
                    expect(parser, TOKEN_INT, "expected a number after '-'");
                    pattern = minus;
                    pattern.kind = TOKEN_INT;
                    pattern.length = (int)(parser->previous.start + parser->previous.length - minus.start);
                } else if (match(parser, TOKEN_STRING) || match(parser, TOKEN_INT) ||
                           match(parser, TOKEN_TRUE) || match(parser, TOKEN_FALSE)) {
                    pattern = parser->previous;
                } else {
                    pattern = parse_type(parser);
                    pattern.kind = TOKEN_IDENT;
                }
                arm->patterns = grow(parser, arm->patterns, arm->pattern_count, &pattern_capacity, sizeof(Token));
                arm->patterns[arm->pattern_count++] = pattern;
            } while (match(parser, TOKEN_COMMA));
        }
        expect(parser, TOKEN_ARROW, "expected '=>' after what this line of the match takes");
        if (check(parser, TOKEN_LBRACE)) {
            arm->body = parse_block(parser);
        } else {
            arm->body.items = arena_alloc(parser->arena, sizeof(Stmt *));
            int outer = parser->one_line;
            parser->one_line = 1;
            arm->body.items[0] = parse_stmt(parser);
            parser->one_line = outer;
            arm->body.count = 1;
        }
        if (parser->panic) break;
    }
    expect(parser, TOKEN_RBRACE, "expected '}' at the end of the match");
    return stmt;
}

static Stmt *parse_stmt(Parser *parser) {
    if (current_is(parser, "match")) {
        Lexer ahead = parser->lexer;
        TokenKind next = lexer_next(&ahead).kind;
        if (next != TOKEN_EQUAL && next != TOKEN_DOT && next != TOKEN_LPAREN && next != TOKEN_LBRACKET) {
            advance(parser);
            return parse_match(parser);
        }
    }
    if (match(parser, TOKEN_LET)) return parse_let(parser, 0);
    if (match(parser, TOKEN_VAR)) return parse_let(parser, 1);
    if (match(parser, TOKEN_IF)) return parse_if(parser);
    if (match(parser, TOKEN_FOR)) return parse_for(parser);
    if (match(parser, TOKEN_WHILE)) return parse_while(parser);
    if (match(parser, TOKEN_BREAK)) return new_stmt(parser, STMT_BREAK);
    if (match(parser, TOKEN_CONTINUE)) return new_stmt(parser, STMT_CONTINUE);

    if (match(parser, TOKEN_RETURN)) {
        Stmt *stmt = new_stmt(parser, STMT_RETURN);
        if (!check(parser, TOKEN_RBRACE)) {
            stmt->value = parse_expr(parser);
        }
        return stmt;
    }

    Expr *expr = parse_expr(parser);

    if (match(parser, TOKEN_EQUAL)) {
        Stmt *stmt = new_stmt(parser, STMT_ASSIGN);
        if (expr->kind == EXPR_FIELD || expr->kind == EXPR_INDEX) {
            stmt->target = expr;
        } else if (expr->kind != EXPR_NAME) {
            error_at(parser, parser->previous, "can only assign to a name or a field");
        }
        stmt->name = expr->token;
        stmt->value = parse_expr(parser);
        return stmt;
    }

    Stmt *stmt = new_stmt(parser, STMT_EXPR);
    stmt->value = expr;
    return stmt;
}

static void parse_struct(Parser *parser, StructDecl *decl) {
    expect(parser, TOKEN_IDENT, "expected a struct name after 'struct'");
    decl->name = parser->previous;
    decl->path = parser->path;
    expect(parser, TOKEN_LBRACE, "expected '{' after the struct name");

    int capacity = 0;
    while (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_EOF)) {
        decl->fields = grow(parser, decl->fields, decl->field_count, &capacity, sizeof(Param));
        Param *field = &decl->fields[decl->field_count++];
        expect(parser, TOKEN_IDENT, "expected a field name");
        field->name = parser->previous;
        expect(parser, TOKEN_COLON, "expected ':' and a type after the field name");
        field->type = parse_type(parser);
        field->value = match(parser, TOKEN_EQUAL) ? parse_expr(parser) : NULL;
        match(parser, TOKEN_COMMA);
        if (parser->panic) break;
    }
    expect(parser, TOKEN_RBRACE, "expected '}' after the fields");
}

static void parse_import(Parser *parser, Import *import) {
    if (match(parser, TOKEN_STRING)) {
        import->path = parser->previous;
        import->path.start++;
        import->path.length -= 2;
    } else {
        expect(parser, TOKEN_IDENT, "expected a module name or a path in quotes after 'import'");
        import->path = parser->previous;
        /* import std/http: a path without quotes, written together */
        while (check(parser, TOKEN_SLASH) && parser->current.start == import->path.start + import->path.length) {
            advance(parser);
            Token slash = parser->previous;
            if (!check(parser, TOKEN_IDENT) || parser->current.start != slash.start + 1) {
                error_at(parser, parser->current, "expected a name after '/' in the import");
                break;
            }
            advance(parser);
            import->path.length = (int)(parser->previous.start + parser->previous.length - import->path.start);
        }
    }

    /* import "./eventos/": a folder, named by its last part */
    import->is_folder = 0;
    Token whole = import->path;
    if (whole.length > 1 && (whole.start[whole.length - 1] == '/' || whole.start[whole.length - 1] == '\\')) {
        import->is_folder = 1;
        whole.length--;
    }

    /* The module name is the last part of the path, without '.jabu'. */
    Token name = whole;
    for (int i = 0; i < whole.length; i++) {
        char c = whole.start[i];
        if (c == '/' || c == '\\') {
            name.start = whole.start + i + 1;
            name.length = whole.length - i - 1;
        }
    }
    if (name.length > 5 && memcmp(name.start + name.length - 5, ".jabu", 5) == 0) name.length -= 5;
    /* import "@/{config.locations.commands}/": called by the last name inside the braces */
    if (name.length > 2 && name.start[0] == '{' && name.start[name.length - 1] == '}') {
        int from = 1;
        for (int i = 1; i < name.length - 1; i++) {
            if (name.start[i] == '.') from = i + 1;
        }
        name.start += from;
        name.length -= from + 1;
    }
    int renamed = 0;
    if (match(parser, TOKEN_AS)) {
        expect(parser, TOKEN_IDENT, "expected a name after 'as'");
        name = parser->previous;
        renamed = 1;
    }
    import->name = name;
    import->picks = NULL;
    import->aliases = NULL;
    import->pick_count = 0;
    import->is_selective = 0;

    /* import jabcord: Client, send as enviar */
    if (import->is_folder && check(parser, TOKEN_COLON)) {
        error_at(parser, parser->current, "a folder import can't pick names: use folder.name() to call a function of every file");
    }
    if (match(parser, TOKEN_COLON)) {
        if (renamed) {
            error_at(parser, parser->previous, "use 'as' on each name instead: import module: name as other");
        }
        import->is_selective = 1;
        int pick_capacity = 0;
        int alias_capacity = 0;
        do {
            expect(parser, TOKEN_IDENT, "expected a name to import after ':' (import module: name, other)");
            Token pick = parser->previous;
            Token alias = pick;
            if (match(parser, TOKEN_AS)) {
                expect(parser, TOKEN_IDENT, "expected a name after 'as'");
                alias = parser->previous;
            }
            import->picks = grow(parser, import->picks, import->pick_count, &pick_capacity, sizeof(Token));
            import->aliases = grow(parser, import->aliases, import->pick_count, &alias_capacity, sizeof(Token));
            import->picks[import->pick_count] = pick;
            import->aliases[import->pick_count] = alias;
            import->pick_count++;
        } while (match(parser, TOKEN_COMMA));
    }

    int valid = name.length > 0 && (isalpha((unsigned char)name.start[0]) || name.start[0] == '_');
    for (int i = 0; i < name.length && valid; i++) {
        valid = isalnum((unsigned char)name.start[i]) || name.start[i] == '_';
    }
    if (!valid) {
        Token at = parser->previous;
        error_at(parser, at, "a module file name can only have letters, numbers and '_'");
    }
}

static Block parse_block(Parser *parser);
static Token parse_type(Parser *parser);
static void parse_fn_rest(Parser *parser, FnDecl *fn);

static void parse_fn(Parser *parser, FnDecl *fn) {
    expect(parser, TOKEN_IDENT, "expected a function name after 'fn'");
    fn->name = parser->previous;
    fn->path = parser->path;
    expect(parser, TOKEN_LPAREN, "expected '(' after the function name");
    parse_fn_rest(parser, fn);
}

/* fn(req: Request) { ... } in the middle of the code. It becomes a normal function with a hidden
   name, and the expression is just that name, like passing a named function. It sees only its
   parameters, the functions and the modules, not the variables around it. */
static Expr *parse_anon_fn(Parser *parser) {
    Token at = parser->previous;
    FnDecl fn;
    memset(&fn, 0, sizeof(fn));
    fn.path = parser->path;
    fn.is_anon = 1;

    char *name = arena_alloc(parser->arena, 32);
    snprintf(name, 32, "__fn%d_%d", parser->anon_count + 1, at.line);
    fn.name = at;
    fn.name.kind = TOKEN_IDENT;
    fn.name.start = name;
    fn.name.length = (int)strlen(name);

    expect(parser, TOKEN_LPAREN, "expected '(' after 'fn'");
    parse_fn_rest(parser, &fn);

    parser->anon = grow(parser, parser->anon, parser->anon_count, &parser->anon_capacity, sizeof(FnDecl));
    parser->anon[parser->anon_count++] = fn;
    return new_expr(parser, EXPR_NAME, fn.name);
}

static void parse_fn_rest(Parser *parser, FnDecl *fn) {
    int capacity = 0;
    if (!check(parser, TOKEN_RPAREN)) {
        do {
            fn->params = grow(parser, fn->params, fn->param_count, &capacity, sizeof(Param));
            Param *param = &fn->params[fn->param_count++];
            expect(parser, TOKEN_IDENT, "expected a parameter name");
            param->name = parser->previous;
            if (fn->is_anon && !check(parser, TOKEN_COLON)) {
                /* fn(req, res) { }: the types come from where the function goes */
                param->type = param->name;
                param->type.length = 0;
                continue;
            }
            expect(parser, TOKEN_COLON, "expected ':' and a type after the parameter name");
            param->type = parse_type(parser);
            param->value = NULL;
            if (match(parser, TOKEN_EQUAL)) param->value = parse_expr(parser);   /* timeout: int = 30 */
        } while (match(parser, TOKEN_COMMA));
    }
    expect(parser, TOKEN_RPAREN, "expected ')' after the parameters");

    if (match(parser, TOKEN_COLON)) {
        fn->return_type = parse_type(parser);
        fn->has_return_type = 1;
    }

    if (fn->is_extern) {
        fn->body.items = NULL;
        fn->body.count = 0;
        return;
    }
    if (!fn->is_anon && check(parser, TOKEN_EQUAL)) {
        error_at(parser, parser->current, "a function needs a body in { }: the '= ai' functions were removed in 1.12.2");
        return;
    }
    fn->body = parse_block(parser);
}

/* test "soma" { ... } becomes a function with a hidden name, that jabu test calls. */
static void parse_test(Parser *parser, FnDecl *fn) {
    static int count = 0;
    memset(fn, 0, sizeof(*fn));
    fn->is_test = 1;
    fn->path = parser->path;
    expect(parser, TOKEN_STRING, "expected the name of the test, in quotes");
    fn->test_name = parser->previous;
    char *name = arena_alloc(parser->arena, 32);
    int length = snprintf(name, 32, "__test_%d", count++);
    fn->name = (Token){ TOKEN_IDENT, name, length, fn->test_name.line };
    fn->body = parse_block(parser);
}

/* const LIMITE = 10 becomes fn LIMITE() { return 10 }, marked so that "LIMITE" alone calls it. */
static void parse_const(Parser *parser, FnDecl *fn, int is_pub) {
    memset(fn, 0, sizeof(*fn));
    fn->is_pub = is_pub;
    fn->is_const = 1;
    fn->path = parser->path;
    expect(parser, TOKEN_IDENT, "expected a name after 'const'");
    fn->name = parser->previous;
    if (match(parser, TOKEN_COLON)) {
        fn->return_type = parse_type(parser);
        fn->has_return_type = 1;
    }
    expect(parser, TOKEN_EQUAL, "expected '=' and a value after the name of the const");
    if (parser->panic) return;
    Stmt *stmt = new_stmt(parser, STMT_RETURN);
    stmt->value = parse_expr(parser);
    fn->body.items = arena_alloc(parser->arena, sizeof(Stmt *));
    fn->body.items[0] = stmt;
    fn->body.count = 1;
}

int parse_program(const char *source, const char *path, Arena *arena, Program *program) {
    Parser parser;
    memset(&parser, 0, sizeof(parser));
    parser.arena = arena;
    parser.path = path;
    lexer_init(&parser.lexer, source);
    advance(&parser);

    program->fns = NULL;
    program->fn_count = 0;
    program->structs = NULL;
    program->struct_count = 0;
    program->imports = NULL;
    program->import_count = 0;
    int capacity = 0;
    int struct_capacity = 0;
    int import_capacity = 0;

    while (!check(&parser, TOKEN_EOF)) {
        int is_pub = match(&parser, TOKEN_PUB);
        int is_extern = match(&parser, TOKEN_EXTERN);
        if (!is_pub && !is_extern && current_is(&parser, "test")) {
            Lexer ahead = parser.lexer;
            if (lexer_next(&ahead).kind == TOKEN_STRING) {
                /* test "soma dois números" { ... } */
                advance(&parser);
                program->fns = grow(&parser, program->fns, program->fn_count, &capacity, sizeof(FnDecl));
                parse_test(&parser, &program->fns[program->fn_count++]);
                parser.panic = 0;
                continue;
            }
        }
        if (!is_extern && current_is(&parser, "const")) {
            /* const LIMITE = 10, or pub const LIMITE: int = 10 */
            advance(&parser);
            program->fns = grow(&parser, program->fns, program->fn_count, &capacity, sizeof(FnDecl));
            parse_const(&parser, &program->fns[program->fn_count++], is_pub);
            if (parser.panic) {
                while (!check(&parser, TOKEN_FN) && !check(&parser, TOKEN_STRUCT) && !check(&parser, TOKEN_IMPORT) &&
                       !check(&parser, TOKEN_PUB) && !check(&parser, TOKEN_EOF) && !current_is(&parser, "const")) {
                    advance(&parser);
                }
            }
            parser.panic = 0;
            continue;
        }
        if ((is_pub || is_extern) && !check(&parser, TOKEN_FN) && !check(&parser, TOKEN_STRUCT) &&
            !(is_pub && !is_extern && check(&parser, TOKEN_IMPORT))) {
            error_at(&parser, parser.current, "expected 'fn', 'struct', 'const' or 'import' after 'pub'");
        }
        if (is_extern && !check(&parser, TOKEN_FN)) {
            error_at(&parser, parser.current, "expected 'fn' after 'extern'");
        }
        if (match(&parser, TOKEN_FN)) {
            program->fns = grow(&parser, program->fns, program->fn_count, &capacity, sizeof(FnDecl));
            program->fns[program->fn_count].is_pub = is_pub;
            program->fns[program->fn_count].is_extern = is_extern;
            parse_fn(&parser, &program->fns[program->fn_count++]);
        } else if (match(&parser, TOKEN_IMPORT)) {
            program->imports = grow(&parser, program->imports, program->import_count, &import_capacity, sizeof(Import));
            parse_import(&parser, &program->imports[program->import_count]);
            program->imports[program->import_count++].is_pub = is_pub;
        } else if (match(&parser, TOKEN_STRUCT)) {
            program->structs = grow(&parser, program->structs, program->struct_count, &struct_capacity, sizeof(StructDecl));
            program->structs[program->struct_count].is_pub = is_pub;
            parse_struct(&parser, &program->structs[program->struct_count++]);
        } else {
            if (check(&parser, TOKEN_LET) || check(&parser, TOKEN_VAR)) {
                /* a value for the whole file is a const; a variable that changes lives in a function */
                error_at(&parser, parser.current, check(&parser, TOKEN_LET)
                    ? "'let' only exists inside a function. For a value of the whole file, use 'const': const nome = \"jabu\""
                    : "'var' only exists inside a function: create it in main and pass it to who needs it. For a value that never changes, use 'const'");
            } else if (check(&parser, TOKEN_IDENT) || check(&parser, TOKEN_IF) || check(&parser, TOKEN_FOR) ||
                       check(&parser, TOKEN_WHILE)) {
                /* Code outside a function: the most common first mistake. */
                error_at(&parser, parser.current, "this code is outside a function. Put it inside 'fn main() { ... }'");
            } else {
                error_at(&parser, parser.current, "expected 'fn', 'struct' or 'import'");
            }
            while (!check(&parser, TOKEN_FN) && !check(&parser, TOKEN_STRUCT) && !check(&parser, TOKEN_IMPORT) &&
                   !check(&parser, TOKEN_PUB) && !check(&parser, TOKEN_EOF)) {
                advance(&parser);
            }
        }
        parser.panic = 0;
    }

    /* the fn(...) { } written inside the code join the functions of the file */
    for (int i = 0; i < parser.anon_count; i++) {
        program->fns = grow(&parser, program->fns, program->fn_count, &capacity, sizeof(FnDecl));
        program->fns[program->fn_count++] = parser.anon[i];
    }

    return !parser.had_error;
}
