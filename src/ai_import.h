#ifndef JABU_AI_IMPORT_H
#define JABU_AI_IMPORT_H

#include <stddef.h>

/* import anything: a module that doesn't exist is written by a model, from how the program uses it,
   and saved in ai_modules/, next to jabu.json. Only "jabu run" and "jabu build" do it. */

#define MAX_AI_MODULES 16

/* Text that grows. */
typedef struct {
    char *text;
    size_t length;
    size_t capacity;
} Text;

void text_add(Text *text, const char *start, size_t length);
void text_puts(Text *text, const char *string);

typedef struct {
    char name[64];
    char path[1200];   /* where it is, or will be */
    char *base;        /* what is already there, or NULL for a new module */
    Text names;        /* the names the program uses and the module doesn't have: "add, User" */
    Text users;        /* the files that import it */
} AiModule;

/* Lets load_program write modules. self is this jabu, temp a folder for the files of the request. */
void ai_import_enable(const char *self, const char *temp);

/* 1 when it is enabled and there is a JABU_AI_... in the environment or .env, or an ai.configure in the code. */
int ai_import_ready(void);

/* Looks for ai.configure({ url: "...", key: "...", model: "..." }) in a file of the program. */
void ai_import_configure(const char *source);

/* The file of a module in the ai_modules of folder or of a folder above, or NULL. */
char *ai_module_path(const char *folder, const char *name);

/* Where a new module goes: ai_modules in the folder with jabu.json, or in folder when there is none.
   Gives 0 if the name can't be a module, or if jabu.json has it as a package that isn't installed. */
int ai_module_place(const char *folder, const char *name, char *out, size_t size);

/* Adds a name to the list, if it isn't there. */
void ai_module_needs(AiModule *module, const char *name, size_t length);

/* Finds every "module.name" in the code (not in comments or plain text) and calls each. */
void ai_module_uses(const char *source, const char *module, size_t length,
                    void (*each)(const char *name, size_t length, void *data), void *data);

/* Writes the modules, checks the program with them, and asks again when there are errors.
   Gives 1 if they were written. main_path is the program. */
int ai_import_write(AiModule *modules, int count, const char *main_path);

void ai_module_free(AiModule *module);

#endif
