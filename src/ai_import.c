#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "ai_import.h"
#include "ai_embedded.h"
#include "json.h"
#include "lexer.h"
#include "std_embedded.h"
#include "system.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <process.h>
#define jabu_pid() _getpid()
#else
#include <unistd.h>
#define jabu_pid() getpid()
#endif

#define ROUNDS 3
#define HEADER "// Written by AI (jabu/ai), from how the program uses it. Read it before trusting it.\n" \
               "// Delete this file and Jabu writes it again.\n\n"

static char self_path[1100];
static char temp_folder[1100];
static int enabled = 0;

/* what the program writes in ai.configure */
static char configured[3][1024];
static const char *const configured_fields[3] = { "url", "key", "model" };
static const char *const configured_variables[3] = {
    "JABU_AI_CONFIGURED_URL", "JABU_AI_CONFIGURED_KEY", "JABU_AI_CONFIGURED_MODEL"
};

void text_add(Text *text, const char *start, size_t length) {
    if (text->length + length + 1 > text->capacity) {
        size_t capacity = (text->length + length + 1) * 2;
        char *grown = realloc(text->text, capacity);
        if (grown == NULL) {
            fprintf(stderr, "error: out of memory\n");
            exit(1);
        }
        text->text = grown;
        text->capacity = capacity;
    }
    memcpy(text->text + text->length, start, length);
    text->length += length;
    text->text[text->length] = '\0';
}

void text_puts(Text *text, const char *string) {
    text_add(text, string, strlen(string));
}

static void text_free(Text *text) {
    free(text->text);
    memset(text, 0, sizeof(*text));
}

static int set_variable(const char *name, const char *value) {
#ifdef _WIN32
    return _putenv_s(name, value) == 0;
#else
    return setenv(name, value, 1) == 0;
#endif
}

void ai_import_enable(const char *self, const char *temp) {
    snprintf(self_path, sizeof(self_path), "%s", self);
    snprintf(temp_folder, sizeof(temp_folder), "%s" DIR_SEPARATOR "ai-%d", temp, (int)jabu_pid());
    enabled = 1;
}

int ai_import_ready(void) {
    if (!enabled) return 0;
    for (int i = 0; i < 3; i++) {
        if (configured[i][0] != '\0') return 1;
    }
    static const char *const variables[] = { "JABU_AI_URL", "JABU_AI_KEY", "JABU_AI_MODEL" };
    for (int i = 0; i < 3; i++) {
        const char *value = getenv(variables[i]);
        if (value != NULL && value[0] != '\0') return 1;
    }
    /* only a hint that it is worth trying: jabu/env reads these files for real */
    const char *mode = getenv("JABU_ENV");
    if (mode == NULL || mode[0] == '\0') mode = "development";
    char files[4][200];
    snprintf(files[0], sizeof(files[0]), ".env");
    snprintf(files[1], sizeof(files[1]), ".env.local");
    snprintf(files[2], sizeof(files[2]), ".env.%s", mode);
    snprintf(files[3], sizeof(files[3]), ".env.%s.local", mode);
    int found = 0;
    for (int i = 0; i < 4 && !found; i++) {
        char *text = file_exists(files[i]) ? read_file(files[i]) : NULL;
        if (text != NULL && strstr(text, "JABU_AI_") != NULL) found = 1;
        free(text);
    }
    return found;
}

void ai_import_configure(const char *source) {
    Lexer lexer;
    lexer_init(&lexer, source);
    Token before = { TOKEN_EOF, "", 0, 0 };
    int depth = 0;   /* above 0 inside configure( ... ) */
    int field = -1;
    for (Token token = lexer_next(&lexer); token.kind != TOKEN_EOF; token = lexer_next(&lexer)) {
        if (depth == 0) {
            if (token.kind == TOKEN_LPAREN && before.kind == TOKEN_IDENT && before.length == 9 &&
                memcmp(before.start, "configure", 9) == 0) depth = 1;
        } else if (token.kind == TOKEN_LPAREN) {
            depth++;
        } else if (token.kind == TOKEN_RPAREN) {
            depth--;
        } else if (token.kind == TOKEN_COLON && before.kind == TOKEN_IDENT) {
            field = -1;
            for (int i = 0; i < 3; i++) {
                if ((size_t)before.length == strlen(configured_fields[i]) &&
                    memcmp(before.start, configured_fields[i], (size_t)before.length) == 0) field = i;
            }
        } else if (token.kind == TOKEN_STRING && before.kind == TOKEN_COLON && field >= 0) {
            /* only plain text: the value of anything else is known when the program runs */
            int length = token.length - 2;
            if (length > 0 && length < (int)sizeof(configured[0]) && memchr(token.start, '\\', (size_t)token.length) == NULL &&
                memchr(token.start, '{', (size_t)token.length) == NULL) {
                memcpy(configured[field], token.start + 1, (size_t)length);
                configured[field][length] = '\0';
            }
        }
        before = token;
    }
}

/* Goes to the folder above. Gives 0 at the top. */
static int go_up(char *folder) {
    char *last = NULL;
    for (char *p = folder; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') last = p;
    }
    if (last == NULL || last == folder || (last == folder + 2 && folder[1] == ':')) return 0;
    *last = '\0';
    return 1;
}

char *ai_module_path(const char *folder, const char *name) {
    char current[1024];
    snprintf(current, sizeof(current), "%s", folder);
    do {
        char path[1200];
        snprintf(path, sizeof(path), "%s" DIR_SEPARATOR "ai_modules" DIR_SEPARATOR "%s.jabu", current, name);
        if (file_exists(path)) {
            char *result = malloc(strlen(path) + 1);
            if (result != NULL) strcpy(result, path);
            return result;
        }
    } while (go_up(current));
    return NULL;
}

int ai_module_place(const char *folder, const char *name, char *out, size_t size) {
    size_t length = strlen(name);
    if (length == 0 || length >= 60 || isdigit((unsigned char)name[0])) return 0;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x80 && !isalnum(c) && c != '_') return 0;
    }

    char root[1024];
    char current[1024];
    snprintf(root, sizeof(root), "%s", folder);
    snprintf(current, sizeof(current), "%s", folder);
    do {
        char path[1100];
        snprintf(path, sizeof(path), "%s" DIR_SEPARATOR "jabu.json", current);
        if (!file_exists(path)) continue;
        snprintf(root, sizeof(root), "%s", current);
        char *text = read_file(path);
        char problem[100];
        Json *project = text != NULL ? json_parse(text, problem, sizeof(problem)) : NULL;
        free(text);
        Json *packages = project != NULL ? json_get(project, "dependencies") : NULL;
        int listed = packages != NULL && json_get(packages, name) != NULL;
        json_free(project);
        if (listed) return 0;
        break;
    } while (go_up(current));
    snprintf(out, size, "%s" DIR_SEPARATOR "ai_modules" DIR_SEPARATOR "%s.jabu", root, name);
    return 1;
}

void ai_module_needs(AiModule *module, const char *name, size_t length) {
    const char *at = module->names.text;
    while (at != NULL && *at != '\0') {
        const char *end = strchr(at, ',');
        size_t size = end != NULL ? (size_t)(end - at) : strlen(at);
        if (size == length && memcmp(at, name, length) == 0) return;
        if (end == NULL) break;
        at = end + 2;
    }
    if (module->names.length > 0) text_puts(&module->names, ", ");
    text_add(&module->names, name, length);
}

static int name_char(char c) {
    return c == '_' || (unsigned char)c >= 0x80 || isalnum((unsigned char)c);
}

void ai_module_uses(const char *source, const char *module, size_t length,
                    void (*each)(const char *name, size_t length, void *data), void *data) {
    /* "text {code "text" code}": each level is a string or the code inside one */
    char levels[64];
    int depth = 0;
    levels[0] = 'c';
    for (const char *p = source; *p != '\0'; p++) {
        if (levels[depth] == 's') {
            if (*p == '\\' && p[1] != '\0') p++;
            else if (*p == '"') depth--;
            else if (*p == '{' && depth < 63) levels[++depth] = 'c';
            continue;
        }
        if (*p == '"' && depth < 63) {
            levels[++depth] = 's';
        } else if (*p == '{' && depth < 63) {
            levels[++depth] = 'c';
        } else if (*p == '}' && depth > 0) {
            depth--;
        } else if (*p == '/' && p[1] == '/') {
            while (p[1] != '\0' && p[1] != '\n') p++;
        } else if (name_char(*p)) {
            const char *start = p;
            while (name_char(p[1])) p++;
            int after_dot = start > source && start[-1] == '.';
            if (!after_dot && (size_t)(p - start + 1) == length && memcmp(start, module, length) == 0 &&
                p[1] == '.' && name_char(p[2])) {
                const char *name = p + 2;
                size_t size = 0;
                while (name_char(name[size])) size++;
                each(name, size, data);
                p = name + size - 1;
            }
        }
    }
}

/* Asking */

static int write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    if (file == NULL) return 0;
    fputs(text, file);
    return fclose(file) == 0;
}

static void temp_path(char *out, size_t size, const char *name) {
    snprintf(out, size, "%s" DIR_SEPARATOR "%s", temp_folder, name);
}

static void add_lines(Text *text, const char *const *lines) {
    for (int i = 0; lines[i] != NULL; i++) text_puts(text, lines[i]);
}

/* What the model has to know about Jabu: the guide, and what each std module has for others. */
static void add_guide(Text *out) {
    add_lines(out, ai_guide);
    for (int s = 0; std_sources[s].name != NULL; s++) {
        if (strcmp(std_sources[s].name, "ai") == 0) continue;
        text_puts(out, "\n## jabu/");
        text_puts(out, std_sources[s].name);
        text_puts(out, "\n\n```\n");
        int in_struct = 0;
        for (int l = 0; std_sources[s].lines[l] != NULL; l++) {
            const char *line = std_sources[s].lines[l];
            if (in_struct) {
                text_puts(out, line);
                if (line[0] == '}') in_struct = 0;
            } else if (strncmp(line, "pub struct ", 11) == 0) {
                text_puts(out, line);
                in_struct = strchr(line, '}') == NULL;
            } else if (strncmp(line, "pub fn ", 7) == 0) {
                /* without the " {" that opens the body */
                size_t length = strlen(line);
                while (length > 0 && isspace((unsigned char)line[length - 1])) length--;
                if (length > 0 && line[length - 1] == '{') length--;
                text_add(out, line, length);
                text_puts(out, "\n");
            }
        }
        text_puts(out, "```\n");
    }
}

/* The key written in the code doesn't go in the question. */
static void hide_key(char *text) {
    size_t length = strlen(configured[1]);
    if (length == 0) return;
    for (char *at = strstr(text, configured[1]); at != NULL; at = strstr(at + length, configured[1])) {
        memset(at, '*', length);
    }
}

/* The lines of code, without the imports that base already has. */
static void add_new_code(Text *out, const char *base, const char *code) {
    while (*code != '\0') {
        const char *end = strchr(code, '\n');
        size_t length = end != NULL ? (size_t)(end - code) : strlen(code);
        size_t trimmed = length;
        while (trimmed > 0 && isspace((unsigned char)code[trimmed - 1])) trimmed--;
        int repeated = 0;
        if (trimmed > 7 && memcmp(code, "import ", 7) == 0) {
            for (const char *line = base; line != NULL && *line != '\0';) {
                if (strncmp(line, code, trimmed) == 0 && (line[trimmed] == '\n' || line[trimmed] == '\r' || line[trimmed] == '\0')) {
                    repeated = 1;
                    break;
                }
                line = strchr(line, '\n');
                if (line != NULL) line++;
            }
        }
        if (!repeated) {
            text_add(out, code, length);
            text_puts(out, "\n");
        }
        if (end == NULL) break;
        code = end + 1;
    }
}

/* Asks for the module and writes it. problems is what was wrong with the last answer, or NULL. */
static int ask(const AiModule *module, const char *problems) {
    char user_path[1200], answer_path[1200], error_path[1200], writer_path[1200];
    temp_path(user_path, sizeof(user_path), "user.txt");
    temp_path(answer_path, sizeof(answer_path), "answer.txt");
    temp_path(error_path, sizeof(error_path), "error.txt");
    temp_path(writer_path, sizeof(writer_path), "writer.jabu");
    char *last = problems != NULL ? read_file(module->path) : NULL;
    remove(answer_path);
    remove(error_path);

    Text user = { 0 };
    text_puts(&user, "Write the module '");
    text_puts(&user, module->name);
    text_puts(&user, "'.\n\nNames the program uses from it: ");
    text_puts(&user, module->names.length > 0 ? module->names.text : "none yet, so choose a few useful ones");
    text_puts(&user, "\n\n");
    if (module->base != NULL) {
        text_puts(&user, "The module already exists, and only those names are missing. Answer with only the new code, "
                         "which goes at the end of the file. Don't repeat what is there. The file:\n\n```\n");
        text_puts(&user, module->base);
        text_puts(&user, "```\n\n");
    }
    text_puts(&user, "The files that import it:\n");
    text_puts(&user, module->users.text);
    if (last != NULL) {
        text_puts(&user, "\nYour last try left the file like this:\n\n```\n");
        text_puts(&user, last);
        text_puts(&user, "```\n\nThe compiler said:\n\n");
        text_puts(&user, problems);
        text_puts(&user, "\nAnswer again with the fixed code, following the same rules. If an error is not about this module, ignore it.\n");
    }
    free(last);
    hide_key(user.text);

    int ok = write_text(user_path, user.text);
    text_free(&user);
    char *args[] = { self_path, "run", writer_path, temp_folder, NULL };
    if (ok) ok = run_process(args) == 0;
    char *answer = ok ? read_file(answer_path) : NULL;
    if (answer == NULL || answer[0] == '\0' || answer[0] == '\n') {
        char *problem = read_file(error_path);
        fprintf(stderr, "error: AI could not write the module '%s': %s\n", module->name,
                problem != NULL ? problem : answer != NULL ? "the answer has no code" : "the request failed");
        free(problem);
        free(answer);
        return 0;
    }

    Text code = { 0 };
    if (module->base != NULL) {
        text_puts(&code, module->base);
        if (code.length > 0 && code.text[code.length - 1] != '\n') text_puts(&code, "\n");
        text_puts(&code, "\n");
    } else {
        text_puts(&code, HEADER);
    }
    add_new_code(&code, module->base, answer);
    free(answer);
    ok = write_text(module->path, code.text);
    text_free(&code);
    if (!ok) fprintf(stderr, "error: could not write %s\n", module->path);
    return ok;
}

/* 1 if some error of the compiler is inside the file. */
static int blames(const char *problems, const char *path) {
    size_t length = strlen(path);
    for (const char *line = problems; line != NULL && *line != '\0';) {
        if (strncmp(line, path, length) == 0 && line[length] == ':' &&
            strncmp(line + length + 1 + strspn(line + length + 1, "0123456789"), ": error", 7) == 0) return 1;
        line = strchr(line, '\n');
        if (line != NULL) line++;
    }
    return 0;
}

static void undo(const AiModule *module) {
    if (module->base != NULL) write_text(module->path, module->base);
    else remove(module->path);
}

int ai_import_write(AiModule *modules, int count, const char *main_path) {
    char path[1200], check_path[1200];
    if (!make_folders(temp_folder)) {
        fprintf(stderr, "error: could not create %s\n", temp_folder);
        return 0;
    }
    for (int i = 0; i < 3; i++) set_variable(configured_variables[i], configured[i]);

    Text guide = { 0 };
    Text writer = { 0 };
    add_guide(&guide);
    add_lines(&writer, ai_writer);
    temp_path(path, sizeof(path), "system.txt");
    int ok = write_text(path, guide.text);
    temp_path(path, sizeof(path), "writer.jabu");
    ok = write_text(path, writer.text) && ok;
    temp_path(check_path, sizeof(check_path), "check.txt");
    text_free(&guide);
    text_free(&writer);

    for (int i = 0; i < count && ok; i++) {
        char folder[1200];
        snprintf(folder, sizeof(folder), "%s", modules[i].path);
        go_up(folder);
        ok = make_folders(folder);
        if (!ok) fprintf(stderr, "error: could not create %s\n", folder);
    }

    int again[MAX_AI_MODULES];
    for (int i = 0; i < count; i++) again[i] = 1;
    char *problems = NULL;
    for (int round = 0; round < ROUNDS && ok; round++) {
        for (int i = 0; i < count && ok; i++) {
            if (!again[i]) continue;
            fprintf(stderr, round == 0 ? "AI is writing %s (%s)\n" : "AI is fixing %s (%s)\n", modules[i].path,
                    modules[i].names.length > 0 ? modules[i].names.text : "nothing used yet");
            ok = ask(&modules[i], problems);
        }
        if (!ok) break;

        free(problems);
        problems = NULL;
        char *args[] = { self_path, "check", (char *)main_path, NULL };
        int passed = run_process_to(args, check_path) == 0;
        if (passed) break;
        problems = read_file(check_path);
        if (problems == NULL) break;

        int wrong = 0;
        for (int i = 0; i < count; i++) {
            again[i] = blames(problems, modules[i].path);
            wrong += again[i];
        }
        if (wrong == 0) {
            /* The errors are in the program. The module may have the wrong types, so it gets one more
               chance; after that they are for who writes the program to see. */
            if (round > 0) break;
            for (int i = 0; i < count; i++) again[i] = 1;
        } else if (round == ROUNDS - 1) {
            fprintf(stderr, "error: AI could not write code that compiles, after %d tries. The last errors:\n%s", ROUNDS, problems);
            ok = 0;
        }
    }
    free(problems);
    if (!ok) {
        for (int i = 0; i < count; i++) undo(&modules[i]);
    }
    remove_tree(temp_folder);
    return ok;
}

void ai_module_free(AiModule *module) {
    free(module->base);
    text_free(&module->names);
    text_free(&module->users);
}
