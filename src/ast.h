#ifndef JABU_AST_H
#define JABU_AST_H

#include "lexer.h"

typedef struct Expr Expr;
typedef struct Stmt Stmt;

typedef struct {
    Stmt **items;
    int count;
} Block;

typedef enum {
    EXPR_INT,
    EXPR_STRING,
    EXPR_BOOL,
    EXPR_NAME,
    EXPR_UNARY,
    EXPR_BINARY,
    EXPR_CALL,
    EXPR_FIELD,
    EXPR_INTERP,
    EXPR_STRUCT,
    EXPR_LIST,
    EXPR_INDEX,
    EXPR_MAP,
    EXPR_NONE,      /* none */
    EXPR_TRY,       /* value? : stop here and pass the error (or none) up */
    EXPR_CATCH,     /* value catch fallback, or value catch e { ... } */
    EXPR_IS,        /* value is int: the type is in name */
    EXPR_IF         /* if cond { a } else { b } as a value: left is cond, args[0] and args[1] the two values */
} ExprKind;

struct Expr {
    ExprKind kind;
    Token token;
    Expr *left;
    Expr *right;
    Expr **args;
    int arg_count;
    Token *names;  /* struct literal: the fields; call: the names of named values (length 0 when positional) */
    Expr **keys;   /* the keys of a map literal; the values are in args */
    int is_piece;
    Block *block;  /* the block of "catch e { ... }" */
    int has_name;  /* "catch e": the name is in name */
    Token name;
};



typedef enum {
    STMT_LET,
    STMT_ASSIGN,
    STMT_EXPR,
    STMT_RETURN,
    STMT_IF,
    STMT_FOR,
    STMT_WHILE,
    STMT_BREAK,
    STMT_CONTINUE,
    STMT_MATCH
} StmtKind;

/* One line of a match: int => ..., "get", "post" => ..., else => ... */
typedef struct {
    Token *patterns;   /* types for int | str and any, or fixed values: "get", 1, -1, true */
    int pattern_count;
    int is_else;
    int line;
    Block body;
} MatchArm;

struct Stmt {
    StmtKind kind;
    int line;
    Token name;
    Token second;    /* for key, value in map / for i, item in list */
    int has_second;
    Expr *target;
    Token type;
    int has_type;
    int is_var;
    Expr *value;
    Expr *from;
    Expr *to;
    Block body;
    Block else_body;
    int has_else;
    int is_let;      /* if let name = optional { ... } */
    MatchArm *arms;  /* match value { ... } */
    int arm_count;
};

typedef struct {
    Token name;
    Token type;
    Expr *value;   /* the default, as in "ativo: bool = true" or "timeout: int = 30" (NULL when there is none) */
} Param;

typedef struct {
    Token name;
    Param *params;
    int param_count;
    Token return_type;
    int has_return_type;
    Block body;
    const char *path;
    int is_pub;
    int is_extern;  /* written in C by the runtime; only the standard library has these */
    int is_anon;    /* fn(x: int) { ... } written inside other code, under a hidden name */
    int is_const;   /* const LIMITE = 10: a function with no parameters, called where the name is used */
    int is_test;    /* test "soma" { ... }: run by jabu test, under a hidden name */
    Token test_name;
} FnDecl;

typedef struct {
    Token name;
    Param *fields;
    int field_count;
    const char *path;
    int is_pub;
} StructDecl;

/* import math, or import "libs/math": the module is called by the last part of the path,
   or by the name after 'as'.
   import math: dobro, Ponto as P brings only those names, used without "math.". */
typedef struct {
    Token path;
    Token name;
    Token *picks;      /* the names in the module */
    Token *aliases;    /* the names in this file (the same, or the one after 'as') */
    int pick_count;
    int is_selective;
    int is_folder;   /* import "./eventos/": every .jabu file of the folder */
    int is_pub;      /* pub import "./client.jabu": its pub names are also names of this file's module */
} Import;

typedef struct {
    FnDecl *fns;
    int fn_count;
    StructDecl *structs;
    int struct_count;
    Import *imports;
    int import_count;
} Program;

void ast_print(const Program *program);

#endif
