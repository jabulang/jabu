#include "ast.h"
#include <stdio.h>

static void print_expr(const Expr *expr) {
    switch (expr->kind) {
        case EXPR_STRING:
            if (expr->is_piece) {
                printf("\"%.*s\"", expr->token.length, expr->token.start);
            } else {
                printf("%.*s", expr->token.length, expr->token.start);
            }
            break;
        case EXPR_INT:
        case EXPR_BOOL:
        case EXPR_NAME:
            printf("%.*s", expr->token.length, expr->token.start);
            break;
        case EXPR_UNARY:
            printf("(%.*s ", expr->token.length, expr->token.start);
            print_expr(expr->right);
            printf(")");
            break;
        case EXPR_BINARY:
            printf("(%.*s ", expr->token.length, expr->token.start);
            print_expr(expr->left);
            printf(" ");
            print_expr(expr->right);
            printf(")");
            break;
        case EXPR_CALL:
            printf("(call ");
            print_expr(expr->left);
            for (int i = 0; i < expr->arg_count; i++) {
                printf(" ");
                print_expr(expr->args[i]);
            }
            printf(")");
            break;
        case EXPR_FIELD:
            printf("(. ");
            print_expr(expr->left);
            printf(" %.*s)", expr->token.length, expr->token.start);
            break;
        case EXPR_STRUCT:
            printf("(%.*s", expr->token.length, expr->token.start);
            for (int i = 0; i < expr->arg_count; i++) {
                printf(" %.*s:", expr->names[i].length, expr->names[i].start);
                print_expr(expr->args[i]);
            }
            printf(")");
            break;
        case EXPR_LIST:
            printf("[");
            for (int i = 0; i < expr->arg_count; i++) {
                if (i > 0) printf(" ");
                print_expr(expr->args[i]);
            }
            printf("]");
            break;
        case EXPR_NONE:
            printf("none");
            break;
        case EXPR_TRY:
            print_expr(expr->left);
            printf("?");
            break;
        case EXPR_IF:
            printf("(if ");
            print_expr(expr->left);
            printf(" ");
            print_expr(expr->args[0]);
            printf(" ");
            print_expr(expr->args[1]);
            printf(")");
            break;
        case EXPR_IS:
            printf("(");
            print_expr(expr->left);
            printf(" is %.*s)", expr->name.length, expr->name.start);
            break;
        case EXPR_CATCH:
            printf("(catch ");
            print_expr(expr->left);
            if (expr->block != NULL) {
                printf(" %.*s { ... })", expr->has_name ? expr->name.length : 0, expr->has_name ? expr->name.start : "");
            } else {
                printf(" ");
                print_expr(expr->right);
                printf(")");
            }
            break;
        case EXPR_MAP:
            printf("{");
            for (int i = 0; i < expr->arg_count; i++) {
                if (i > 0) printf(", ");
                print_expr(expr->keys[i]);
                printf(": ");
                print_expr(expr->args[i]);
            }
            printf("}");
            break;
        case EXPR_INDEX:
            printf("(index ");
            print_expr(expr->left);
            printf(" ");
            print_expr(expr->right);
            printf(")");
            break;
        case EXPR_INTERP:
            printf("(text");
            for (int i = 0; i < expr->arg_count; i++) {
                printf(" ");
                print_expr(expr->args[i]);
            }
            printf(")");
            break;
    }
}

static void indent(int depth) {
    for (int i = 0; i < depth; i++) {
        printf("    ");
    }
}

static void print_block(const Block *block, int depth);

static void print_stmt(const Stmt *stmt, int depth) {
    indent(depth);
    switch (stmt->kind) {
        case STMT_LET:
            printf("%s %.*s", stmt->is_var ? "var" : "let", stmt->name.length, stmt->name.start);
            if (stmt->has_type) {
                printf(": %.*s", stmt->type.length, stmt->type.start);
            }
            printf(" = ");
            print_expr(stmt->value);
            printf("\n");
            break;
        case STMT_ASSIGN:
            printf("set ");
            if (stmt->target != NULL) {
                print_expr(stmt->target);
            } else {
                printf("%.*s", stmt->name.length, stmt->name.start);
            }
            printf(" = ");
            print_expr(stmt->value);
            printf("\n");
            break;
        case STMT_EXPR:
            print_expr(stmt->value);
            printf("\n");
            break;
        case STMT_RETURN:
            printf("return");
            if (stmt->value != NULL) {
                printf(" ");
                print_expr(stmt->value);
            }
            printf("\n");
            break;
        case STMT_IF:
            printf("if ");
            print_expr(stmt->value);
            printf("\n");
            print_block(&stmt->body, depth + 1);
            if (stmt->has_else) {
                indent(depth);
                printf("else\n");
                print_block(&stmt->else_body, depth + 1);
            }
            break;
        case STMT_FOR:
            printf("for %.*s", stmt->name.length, stmt->name.start);
            if (stmt->has_second) printf(", %.*s", stmt->second.length, stmt->second.start);
            printf(" in ");
            print_expr(stmt->from);
            if (stmt->to != NULL) {
                printf(" to ");
                print_expr(stmt->to);
            }
            printf("\n");
            print_block(&stmt->body, depth + 1);
            break;
        case STMT_MATCH:
            printf("match ");
            print_expr(stmt->value);
            printf("\n");
            for (int a = 0; a < stmt->arm_count; a++) {
                indent(depth + 1);
                if (stmt->arms[a].is_else) printf("else");
                for (int p = 0; p < stmt->arms[a].pattern_count; p++) {
                    printf("%s%.*s", p > 0 ? ", " : "", stmt->arms[a].patterns[p].length, stmt->arms[a].patterns[p].start);
                }
                printf(" =>\n");
                print_block(&stmt->arms[a].body, depth + 2);
            }
            break;
        case STMT_WHILE:
            printf("while ");
            print_expr(stmt->value);
            printf("\n");
            print_block(&stmt->body, depth + 1);
            break;
        case STMT_BREAK:
            printf("break\n");
            break;
        case STMT_CONTINUE:
            printf("continue\n");
            break;
    }
}

static void print_block(const Block *block, int depth) {
    for (int i = 0; i < block->count; i++) {
        print_stmt(block->items[i], depth);
    }
}

void ast_print(const Program *program) {
    for (int i = 0; i < program->struct_count; i++) {
        const StructDecl *decl = &program->structs[i];
        printf("struct %.*s\n", decl->name.length, decl->name.start);
        for (int f = 0; f < decl->field_count; f++) {
            printf("    %.*s: %.*s\n", decl->fields[f].name.length, decl->fields[f].name.start,
                   decl->fields[f].type.length, decl->fields[f].type.start);
        }
    }
    for (int i = 0; i < program->fn_count; i++) {
        const FnDecl *fn = &program->fns[i];
        printf("fn %.*s(", fn->name.length, fn->name.start);
        for (int p = 0; p < fn->param_count; p++) {
            if (p > 0) printf(", ");
            printf("%.*s: %.*s", fn->params[p].name.length, fn->params[p].name.start,
                   fn->params[p].type.length, fn->params[p].type.start);
        }
        printf(")");
        if (fn->has_return_type) {
            printf(": %.*s", fn->return_type.length, fn->return_type.start);
        }
        printf("\n");
        print_block(&fn->body, 1);
    }
}
