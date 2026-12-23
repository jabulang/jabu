/* jabu lsp: the Language Server Protocol, so any editor (Neovim, Zed, Helix,
   Sublime, Emacs...) shows Jabu's errors and the type of each name on hover.

   The editor talks JSON-RPC on stdin and stdout. Every time a file changes,
   this runs "jabu info file --stdin" (the same the VS Code extension uses)
   and turns its answer into diagnostics and hovers. Running it as another
   process keeps each check clean: the compiler can stop at the first broken
   file without taking the server down with it. */
#ifndef _WIN32
#define _XOPEN_SOURCE 700
#endif

#include "lsp.h"
#include "fmt.h"
#include "json.h"
#include "system.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <process.h>
#define jabu_pid() _getpid()
#else
#include <unistd.h>
#define jabu_pid() getpid()
#endif

/* A text that grows. */
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} Text;

static void add_bytes(Text *text, const char *bytes, size_t length) {
    if (text->length + length + 1 > text->capacity) {
        size_t capacity = text->capacity == 0 ? 256 : text->capacity;
        while (text->length + length + 1 > capacity) capacity *= 2;
        char *grown = realloc(text->data, capacity);
        if (grown == NULL) return;
        text->data = grown;
        text->capacity = capacity;
    }
    memcpy(text->data + text->length, bytes, length);
    text->length += length;
    text->data[text->length] = '\0';
}

static void add(Text *text, const char *bytes) {
    add_bytes(text, bytes, strlen(bytes));
}

static void add_number(Text *text, long number) {
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%ld", number);
    add(text, buffer);
}

/* A JSON string, with the quotes. */
static void add_string(Text *text, const char *value) {
    add(text, "\"");
    for (const unsigned char *p = (const unsigned char *)value; *p != '\0'; p++) {
        char buffer[8];
        switch (*p) {
            case '"': add(text, "\\\""); break;
            case '\\': add(text, "\\\\"); break;
            case '\n': add(text, "\\n"); break;
            case '\r': add(text, "\\r"); break;
            case '\t': add(text, "\\t"); break;
            default:
                if (*p < 0x20) {
                    snprintf(buffer, sizeof(buffer), "\\u%04x", *p);
                    add(text, buffer);
                } else {
                    add_bytes(text, (const char *)p, 1);
                }
        }
    }
    add(text, "\"");
}

/* Messages */

static void send(const Text *body) {
    /* %lu and not %zu: the printf of older Windows does not know %zu */
    printf("Content-Length: %lu\r\n\r\n", (unsigned long)body->length);
    fwrite(body->data, 1, body->length, stdout);
    fflush(stdout);
}

/* The id exactly as it came: a number or a string. */
static void add_id(Text *text, const Json *id) {
    if (id == NULL) {
        add(text, "null");
    } else if (id->kind == JSON_STRING) {
        add_string(text, id->text);
    } else if (id->kind == JSON_NUMBER) {
        add(text, id->text);
    } else {
        add(text, "null");
    }
}

static void reply(const Json *id, const char *result) {
    Text body = { 0 };
    add(&body, "{\"jsonrpc\":\"2.0\",\"id\":");
    add_id(&body, id);
    add(&body, ",\"result\":");
    add(&body, result);
    add(&body, "}");
    send(&body);
    free(body.data);
}

static void reply_error(const Json *id, int code, const char *message) {
    Text body = { 0 };
    add(&body, "{\"jsonrpc\":\"2.0\",\"id\":");
    add_id(&body, id);
    add(&body, ",\"error\":{\"code\":");
    add_number(&body, code);
    add(&body, ",\"message\":");
    add_string(&body, message);
    add(&body, "}}");
    send(&body);
    free(body.data);
}

/* Reads one message: "Content-Length: N" lines, an empty line, then N bytes. */
static char *read_message(void) {
    long length = -1;
    char line[1024];
    for (;;) {
        if (fgets(line, sizeof(line), stdin) == NULL) return NULL;
        if (strcmp(line, "\r\n") == 0 || strcmp(line, "\n") == 0) {
            if (length >= 0) break;
            continue;
        }
        if (strncmp(line, "Content-Length:", 15) == 0) length = strtol(line + 15, NULL, 10);
    }
    if (length < 0 || length > 64L * 1024 * 1024) return NULL;
    char *body = malloc((size_t)length + 1);
    if (body == NULL) return NULL;
    size_t got = fread(body, 1, (size_t)length, stdin);
    body[got] = '\0';
    if ((long)got != length) {
        free(body);
        return NULL;
    }
    return body;
}

/* Paths and URIs */

static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* "file:///home/ana/bot%20novo/main.jabu" is "/home/ana/bot novo/main.jabu",
   and "file:///c%3A/Users/main.jabu" is "c:/Users/main.jabu". NULL if not a file. */
static char *uri_to_path(const char *uri) {
    if (strncmp(uri, "file://", 7) != 0) return NULL;
    const char *p = uri + 7;
    char *path = malloc(strlen(p) + 1);
    if (path == NULL) return NULL;
    size_t n = 0;
    for (; *p != '\0'; p++) {
        if (*p == '%' && hex(p[1]) >= 0 && hex(p[2]) >= 0) {
            path[n++] = (char)(hex(p[1]) * 16 + hex(p[2]));
            p += 2;
        } else {
            path[n++] = *p;
        }
    }
    path[n] = '\0';
    /* "/c:/Users" on Windows */
    if (path[0] == '/' && path[1] != '\0' && path[2] == ':') memmove(path, path + 1, n);
    return path;
}

/* Documents the editor has open */

typedef struct {
    char *uri;
    char *path;
    char *text;
    char *types;   /* what "jabu info" printed: one JSON line per name */
} Document;

#define MAX_DOCUMENTS 256
static Document documents[MAX_DOCUMENTS];
static int document_count = 0;

static Document *find_document(const char *uri) {
    for (int i = 0; i < document_count; i++) {
        if (strcmp(documents[i].uri, uri) == 0) return &documents[i];
    }
    return NULL;
}

static void close_document(const char *uri) {
    for (int i = 0; i < document_count; i++) {
        if (strcmp(documents[i].uri, uri) == 0) {
            free(documents[i].uri);
            free(documents[i].path);
            free(documents[i].text);
            free(documents[i].types);
            documents[i] = documents[--document_count];
            return;
        }
    }
}

/* Lines and positions. The editor counts columns in UTF-16 units; Jabu in bytes. */

static const char *line_start(const char *text, int line) {
    const char *p = text;
    for (int i = 0; i < line && p != NULL; i++) {
        p = strchr(p, '\n');
        if (p != NULL) p++;
    }
    return p;
}

static int line_length(const char *start) {
    int n = 0;
    while (start[n] != '\0' && start[n] != '\n' && start[n] != '\r') n++;
    return n;
}

static int bytes_to_units(const char *line, int bytes) {
    int units = 0;
    for (int i = 0; i < bytes && line[i] != '\0' && line[i] != '\n';) {
        unsigned char c = (unsigned char)line[i];
        int size = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        units += size == 4 ? 2 : 1;
        i += size;
    }
    return units;
}

static int units_to_bytes(const char *line, int units) {
    int i = 0;
    int seen = 0;
    while (seen < units && line[i] != '\0' && line[i] != '\n' && line[i] != '\r') {
        unsigned char c = (unsigned char)line[i];
        int size = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        seen += size == 4 ? 2 : 1;
        i += size;
    }
    return i;
}

static void add_range(Text *out, int line, int from, int to) {
    add(out, "{\"start\":{\"line\":");
    add_number(out, line);
    add(out, ",\"character\":");
    add_number(out, from);
    add(out, "},\"end\":{\"line\":");
    add_number(out, line);
    add(out, ",\"character\":");
    add_number(out, to);
    add(out, "}}");
}

/* Where on the line to underline: "near 'x'", or the first 'name' of the message
   that is on the line; otherwise the whole line. */
static void underline(Text *out, const char *text, int line, const char *message) {
    const char *start = line_start(text, line);
    if (start == NULL) start = "";
    int length = line_length(start);
    char *copy = malloc((size_t)length + 1);
    if (copy == NULL) return;
    memcpy(copy, start, (size_t)length);
    copy[length] = '\0';

    const char *near = strstr(message, "near '");
    const char *search = near != NULL ? near + 5 : message;
    for (int pass = 0; pass < 2; pass++) {
        for (const char *q = strchr(search, '\''); q != NULL; q = strchr(q + 1, '\'')) {
            const char *end = strchr(q + 1, '\'');
            if (end == NULL || end == q + 1) break;
            int size = (int)(end - q - 1);
            char word[256];
            if (size >= (int)sizeof(word)) size = (int)sizeof(word) - 1;
            memcpy(word, q + 1, (size_t)size);
            word[size] = '\0';
            const char *dot = strrchr(word, '.');
            const char *tries[2] = { word, dot != NULL ? dot + 1 : NULL };
            for (int t = 0; t < 2; t++) {
                if (tries[t] == NULL || tries[t][0] == '\0') continue;
                const char *at = strstr(copy, tries[t]);
                if (at != NULL) {
                    int from = bytes_to_units(copy, (int)(at - copy));
                    int to = from + bytes_to_units(at, (int)strlen(tries[t]));
                    add_range(out, line, from, to);
                    free(copy);
                    return;
                }
            }
            q = end;
        }
        if (search == message) break;
        search = message;
    }
    int indent = 0;
    while (copy[indent] == ' ' || copy[indent] == '\t') indent++;
    int end = bytes_to_units(copy, length);
    int from = bytes_to_units(copy, indent);
    add_range(out, line, from, end > from ? end : from + 1);
    free(copy);
}

/* Checking a file */

static char server_jabu[1024];
static char server_temp[1024];

static char *read_whole(const char *path) {
    char *text = read_file(path);
    if (text == NULL) {
        text = malloc(1);
        if (text != NULL) text[0] = '\0';
    }
    return text;
}

static int write_whole(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    if (file == NULL) return 0;
    fwrite(text, 1, strlen(text), file);
    fclose(file);
    return 1;
}

#ifndef _WIN32
/* 'text' for the shell, with any ' inside written as '\'' */
static const char *quoted(const char *text, char *out, size_t size) {
    size_t n = 0;
    if (size < 3) return "''";
    out[n++] = '\'';
    for (const char *p = text; *p != '\0' && n + 6 < size; p++) {
        if (*p == '\'') {
            memcpy(out + n, "'\\''", 4);
            n += 4;
        } else {
            out[n++] = *p;
        }
    }
    out[n++] = '\'';
    out[n] = '\0';
    return out;
}
#endif

/* Runs "jabu info path --stdin" with the editor's text; gives back its stdout and stderr. */
static void run_info(const char *path, const char *text, char **out, char **err) {
    char input[1200];
    char output[1200];
    char errors[1200];
    int id = (int)jabu_pid();
    snprintf(input, sizeof(input), "%s" DIR_SEPARATOR "lsp-%d-in.jabu", server_temp, id);
    snprintf(output, sizeof(output), "%s" DIR_SEPARATOR "lsp-%d-out.txt", server_temp, id);
    snprintf(errors, sizeof(errors), "%s" DIR_SEPARATOR "lsp-%d-err.txt", server_temp, id);
    *out = NULL;
    *err = NULL;
    if (!write_whole(input, text)) return;

    char command[6000];
#ifdef _WIN32
    /* cmd.exe drops the outer quotes, so the whole line gets one more pair */
    snprintf(command, sizeof(command), "\"\"%s\" info \"%s\" --stdin < \"%s\" > \"%s\" 2> \"%s\"\"",
             server_jabu, path, input, output, errors);
#else
    char a[2400], b[2400], c[2400], d[2400], e[2400];
    snprintf(command, sizeof(command), "%s info %s --stdin < %s > %s 2> %s",
             quoted(server_jabu, a, sizeof(a)), quoted(path, b, sizeof(b)), quoted(input, c, sizeof(c)),
             quoted(output, d, sizeof(d)), quoted(errors, e, sizeof(e)));
#endif
    if (system(command) == -1) return;
    *out = read_whole(output);
    *err = read_whole(errors);
    remove(input);
    remove(output);
    remove(errors);
}

static int same_path(const char *a, const char *b) {
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        char x = *a == '\\' ? '/' : *a;
        char y = *b == '\\' ? '/' : *b;
#ifdef _WIN32
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
#endif
        if (x != y) return 0;
    }
    return *a == *b;
}

/* "path:12: error: message": the errors and warnings of this file become diagnostics.
   An error in a file it imports shows on the first line, with the file's name. */
static void publish(Document *document, const char *errors) {
    Text out = { 0 };
    add(&out, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":");
    add_string(&out, document->uri);
    add(&out, ",\"diagnostics\":[");
    int first = 1;
    const char *p = errors;
    while (p != NULL && *p != '\0') {
        const char *end = strchr(p, '\n');
        size_t size = end != NULL ? (size_t)(end - p) : strlen(p);
        char *row = malloc(size + 1);
        if (row == NULL) break;
        memcpy(row, p, size);
        row[size] = '\0';
        if (size > 0 && row[size - 1] == '\r') row[size - 1] = '\0';
        p = end != NULL ? end + 1 : NULL;

        /* the path can have ':' (C:\...), so look for ":<digits>: error: " */
        char *kind = strstr(row, ": error: ");
        int warning = 0;
        if (kind == NULL) {
            kind = strstr(row, ": warning: ");
            warning = 1;
        }
        if (kind == NULL) {
            free(row);
            continue;
        }
        char *digits = kind;
        while (digits > row && digits[-1] >= '0' && digits[-1] <= '9') digits--;
        if (digits == kind || digits == row || digits[-1] != ':') {
            free(row);
            continue;
        }
        int line = atoi(digits) - 1;
        digits[-1] = '\0';
        const char *file = row;
        const char *message = kind + (warning ? 11 : 9);

        if (!first) add(&out, ",");
        first = 0;
        add(&out, "{\"range\":");
        if (same_path(file, document->path)) {
            underline(&out, document->text, line < 0 ? 0 : line, message);
            add(&out, ",\"message\":");
            add_string(&out, message);
        } else {
            add_range(&out, 0, 0, 1);
            Text text = { 0 };
            add(&text, file);
            add(&text, ":");
            add_number(&text, line + 1);
            add(&text, ": ");
            add(&text, message);
            add(&out, ",\"message\":");
            add_string(&out, text.data);
            free(text.data);
        }
        add(&out, ",\"severity\":");
        add(&out, warning ? "2" : "1");
        add(&out, ",\"source\":\"jabu\"}");
        free(row);
    }
    add(&out, "]}}");
    send(&out);
    free(out.data);
}

static void check(Document *document) {
    char *out;
    char *err;
    run_info(document->path, document->text, &out, &err);
    if (out == NULL || err == NULL) {
        free(out);
        free(err);
        return;
    }
    /* a file with errors may not get every type: keep the last good ones */
    if (out[0] != '\0' || document->types == NULL) {
        free(document->types);
        document->types = out;
    } else {
        free(out);
    }
    publish(document, err);
    free(err);
}

/* Hover: the name under the cursor, from the lines of "jabu info". */
/* Format Document: the whole text again, as jabu fmt writes it. */
static void format_document(const Json *id, const Json *params) {
    Json *doc = json_get(params, "textDocument");
    const char *uri = doc != NULL ? json_string(doc, "uri") : NULL;
    Document *document = uri != NULL ? find_document(uri) : NULL;
    const char *error = NULL;
    char *formatted = document != NULL ? format_source(document->text, &error) : NULL;
    if (formatted == NULL || strcmp(formatted, document->text) == 0) {
        free(formatted);
        reply(id, "[]");
        return;
    }
    int lines = 1;
    for (const char *p = document->text; *p != '\0'; p++) lines += *p == '\n';
    Text result = { 0 };
    char range[160];
    snprintf(range, sizeof(range), "[{\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":%d,\"character\":0}},\"newText\":", lines);
    add(&result, range);
    add_string(&result, formatted);
    add(&result, "}]");
    reply(id, result.data);
    free(result.data);
    free(formatted);
}

static void hover(const Json *id, const Json *params) {
    Json *doc = json_get(params, "textDocument");
    Json *position = json_get(params, "position");
    const char *uri = doc != NULL ? json_string(doc, "uri") : NULL;
    Json *line_value = position != NULL ? json_get(position, "line") : NULL;
    Json *char_value = position != NULL ? json_get(position, "character") : NULL;
    Document *document = uri != NULL ? find_document(uri) : NULL;
    if (document == NULL || document->types == NULL || line_value == NULL || char_value == NULL) {
        reply(id, "null");
        return;
    }
    int line = atoi(line_value->text);
    int character = atoi(char_value->text);
    const char *start = line_start(document->text, line);
    if (start == NULL) {
        reply(id, "null");
        return;
    }
    int byte = units_to_bytes(start, character);

    const char *p = document->types;
    while (*p != '\0') {
        const char *end = strchr(p, '\n');
        size_t size = end != NULL ? (size_t)(end - p) : strlen(p);
        char *row = malloc(size + 1);
        if (row == NULL) break;
        memcpy(row, p, size);
        row[size] = '\0';
        p = end != NULL ? end + 1 : p + size;

        char problem[64];
        Json *item = row[0] == '{' ? json_parse(row, problem, sizeof(problem)) : NULL;
        free(row);
        if (item == NULL) continue;
        Json *l = json_get(item, "line");
        Json *c = json_get(item, "col");
        Json *n = json_get(item, "length");
        const char *what = json_string(item, "text");
        if (l != NULL && c != NULL && n != NULL && what != NULL && atoi(l->text) - 1 == line) {
            int from = atoi(c->text);
            int to = from + atoi(n->text);
            if (byte >= from && byte <= to) {
                Text result = { 0 };
                add(&result, "{\"contents\":{\"kind\":\"markdown\",\"value\":");
                Text markdown = { 0 };
                add(&markdown, "```jabu\n");
                add(&markdown, what);
                add(&markdown, "\n```");
                add_string(&result, markdown.data);
                free(markdown.data);
                add(&result, "},\"range\":");
                add_range(&result, line, bytes_to_units(start, from), bytes_to_units(start, to));
                add(&result, "}");
                reply(id, result.data);
                free(result.data);
                json_free(item);
                return;
            }
        }
        json_free(item);
    }
    reply(id, "null");
}

static void open_or_change(const Json *params, int opened) {
    Json *doc = json_get(params, "textDocument");
    const char *uri = doc != NULL ? json_string(doc, "uri") : NULL;
    if (uri == NULL) return;
    const char *text = NULL;
    if (opened) {
        text = json_string(doc, "text");
    } else {
        /* full sync: the last change has the whole text */
        Json *changes = json_get(params, "contentChanges");
        if (changes != NULL && changes->kind == JSON_ARRAY && changes->count > 0) {
            text = json_string(changes->items[changes->count - 1], "text");
        }
    }
    if (text == NULL) return;

    Document *document = find_document(uri);
    if (document == NULL) {
        char *path = uri_to_path(uri);
        if (path == NULL || document_count == MAX_DOCUMENTS) {
            free(path);
            return;
        }
        document = &documents[document_count++];
        memset(document, 0, sizeof(*document));
        document->uri = malloc(strlen(uri) + 1);
        if (document->uri != NULL) strcpy(document->uri, uri);
        document->path = path;
    }
    free(document->text);
    document->text = malloc(strlen(text) + 1);
    if (document->text == NULL || document->uri == NULL) return;
    strcpy(document->text, text);
    check(document);
}

int lsp_main(const char *jabu, const char *temp) {
    snprintf(server_jabu, sizeof(server_jabu), "%s", jabu);
    snprintf(server_temp, sizeof(server_temp), "%s", temp);
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    int shutting_down = 0;
    for (;;) {
        char *body = read_message();
        if (body == NULL) return shutting_down ? 0 : 1;
        char problem[128];
        Json *message = json_parse(body, problem, sizeof(problem));
        free(body);
        if (message == NULL) continue;

        const char *method = json_string(message, "method");
        Json *id = json_get(message, "id");
        Json *params = json_get(message, "params");
        if (method == NULL) {
            /* an answer from the editor: nothing was asked */
        } else if (strcmp(method, "initialize") == 0) {
            Text result = { 0 };
            add(&result, "{\"capabilities\":{\"textDocumentSync\":{\"openClose\":true,\"change\":1,\"save\":true},"
                         "\"hoverProvider\":true,\"documentFormattingProvider\":true},\"serverInfo\":{\"name\":\"jabu\",\"version\":");
            add_string(&result, JABU_VERSION);
            add(&result, "}}");
            reply(id, result.data);
            free(result.data);
        } else if (strcmp(method, "textDocument/didOpen") == 0 && params != NULL) {
            open_or_change(params, 1);
        } else if (strcmp(method, "textDocument/didChange") == 0 && params != NULL) {
            open_or_change(params, 0);
        } else if (strcmp(method, "textDocument/didSave") == 0 && params != NULL) {
            Json *doc = json_get(params, "textDocument");
            const char *uri = doc != NULL ? json_string(doc, "uri") : NULL;
            Document *document = uri != NULL ? find_document(uri) : NULL;
            if (document != NULL) check(document);
        } else if (strcmp(method, "textDocument/didClose") == 0 && params != NULL) {
            Json *doc = json_get(params, "textDocument");
            const char *uri = doc != NULL ? json_string(doc, "uri") : NULL;
            Document *document = uri != NULL ? find_document(uri) : NULL;
            if (document != NULL) {
                publish(document, "");
                close_document(uri);
            }
        } else if (strcmp(method, "textDocument/hover") == 0 && params != NULL) {
            hover(id, params);
        } else if (strcmp(method, "textDocument/formatting") == 0 && params != NULL) {
            format_document(id, params);
        } else if (strcmp(method, "shutdown") == 0) {
            shutting_down = 1;
            reply(id, "null");
        } else if (strcmp(method, "exit") == 0) {
            json_free(message);
            return shutting_down ? 0 : 1;
        } else if (id != NULL) {
            reply_error(id, -32601, "jabu lsp doesn't do this yet");
        }
        json_free(message);
    }
}
