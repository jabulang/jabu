/* std/ai: the values of ai.configure, and stopping when an ai function can't give an error back. */
#ifndef JABU_RUNTIME
#include "../editor.h"
#include "../gc.c"
#include "../text.c"
#include "core.c"
#endif


static void jabu_std__ai__stop(const char *message) {
    fflush(stdout);
    fprintf(stderr, "error: %s\n", message);
    exit(101);
}

/* url, key, model, system and timeout. Copies outside the garbage collector, which doesn't look at statics. */
static struct { const char *name; char *value; } jabu_ai_values[8];

static void jabu_std__ai__keep(const char *name, const char *value) {
    for (int i = 0; i < 8; i++) {
        if (jabu_ai_values[i].name != NULL && strcmp(jabu_ai_values[i].name, name) != 0) continue;
        size_t size = strlen(value) + 1;
        char *copy = malloc(size);
        if (copy == NULL) return;
        memcpy(copy, value, size);
        free(jabu_ai_values[i].value);
        jabu_ai_values[i].name = name;
        jabu_ai_values[i].value = copy;
        return;
    }
}

static const char *jabu_std__ai__kept(const char *name) {
    for (int i = 0; i < 8 && jabu_ai_values[i].name != NULL; i++) {
        /* a copy, because ai.configure can be called again while it is in use */
        if (strcmp(jabu_ai_values[i].name, name) == 0) return jabu_concat(jabu_ai_values[i].value, "");
    }
    return "";
}
