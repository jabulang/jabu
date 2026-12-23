#ifndef JABU_CODEGEN_H
#define JABU_CODEGEN_H

#include <stdio.h>

#include "ast.h"

/* Writes the program as C to out. With out NULL it only looks for errors,
   and the program does not need a main (for libraries). */
int codegen_c(const Program *program, const char *path, FILE *out);

/* jabu test: the program runs the test "..." { } blocks of the file instead of main. */
void codegen_test_mode(int on);

/* For the editor: while checking, write to out what each name in text is, so hovering a name
   shows its type. One JSON object per line: {"line":3,"col":8,"length":4,"text":"nome: str"}.
   col counts bytes from 0. */
void codegen_info(const char *text, FILE *out);

/* Writes what codegen_info collected. */
void codegen_info_flush(void);

#endif
