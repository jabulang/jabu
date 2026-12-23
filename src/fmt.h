#ifndef JABU_FMT_H
#define JABU_FMT_H

/* jabu fmt: the same code with the spacing and indentation of the Jabu docs. Comments, strings
   and blank lines between blocks stay. Gives a new text (free it), or NULL with *error set when
   the file can't be formatted safely. The tokens of the result are always the same as the source's. */
char *format_source(const char *source, const char **error);

#endif
