#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#define jabu_pid() _getpid()
#else
#include <unistd.h>
#define jabu_pid() getpid()
#endif

#include "arena.h"
#include "codegen.h"
#include "fmt.h"
#include "lexer.h"
#include "lsp.h"
#include "module.h"
#include "json.h"
#include "package.h"
#include "system.h"
#include "parser.h"

#ifndef JABU_VERSION
#define JABU_VERSION "dev"
#endif

static void print_tokens(const char *source) {
    Lexer lexer;
    lexer_init(&lexer, source);

    Token token;
    do {
        token = lexer_next(&lexer);
        printf("%3d  %-14s %.*s\n", token.line, token_kind_name(token.kind), token.length, token.start);
    } while (token.kind != TOKEN_EOF);
}

static int find_tcc(char *out, size_t size) {
    char folder[512];
    if (own_folder(folder, sizeof(folder))) {
        snprintf(out, size, "%s" DIR_SEPARATOR "tcc" DIR_SEPARATOR "tcc" EXE_SUFFIX, folder);
        if (file_exists(out)) return 1;
    }
    return find_in_path("tcc", out, size);
}

/* 1 when the program is going to production (JABU_ENV=production), where it
   should be as fast as it can, even if it takes a bit longer to compile. */
static int production(void) {
    const char *mode = getenv("JABU_ENV");
    return mode != NULL && strcmp(mode, "production") == 0;
}

/* tcc compiles in milliseconds but makes slower programs; gcc and clang take
   a few hundred milliseconds and make fast ones. So "jabu run" while you work
   uses tcc when there is one, and "jabu build" and production use gcc. */
static int choose_compiler(char *out, size_t size, int quick) {
    const char *chosen = getenv("JABU_CC");
    if (chosen != NULL && chosen[0] != '\0') {
        snprintf(out, size, "%s", chosen);
        return 1;
    }

    if (quick && find_tcc(out, size)) return 1;
    if (find_in_path("gcc", out, size)) return 1;
    if (find_in_path("cc", out, size)) return 1;
    if (find_in_path("clang", out, size)) return 1;   /* Termux installs clang */
    return find_tcc(out, size);
}

static void program_name(const char *path, char *name, size_t size) {
    const char *base = path;
    for (const char *p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }

    size_t length = strlen(base);
    const char *dot = strrchr(base, '.');
    if (dot != NULL && strcmp(dot, ".jabu") == 0) {
        length = (size_t)(dot - base);
    }
    if (length >= size) length = size - 1;
    memcpy(name, base, length);
    name[length] = '\0';
}

/* "jabu run ." or "jabu run": the "main" of the folder's jabu.json, or its main.jabu. */
static int project_file(const char *folder, char *out, size_t size) {
    int here = strcmp(folder, ".") == 0 || strcmp(folder, "./") == 0;
    char manifest[1100];
    if (here) snprintf(manifest, sizeof(manifest), "jabu.json");
    else snprintf(manifest, sizeof(manifest), "%s" DIR_SEPARATOR "jabu.json", folder);

    const char *main_name = "main.jabu";
    Json *project = NULL;
    char *text = read_file(manifest);
    int has_manifest = text != NULL;
    if (text != NULL) {
        char problem[100];
        project = json_parse(text, problem, sizeof(problem));
        free(text);
        if (project == NULL) {
            fprintf(stderr, "error: %s is not valid JSON: %s\n", manifest, problem);
            return 0;
        }
        const char *named = json_string(project, "main");
        if (named != NULL && named[0] != '\0') main_name = named;
    }

    if (here) snprintf(out, size, "%s", main_name);
    else snprintf(out, size, "%s" DIR_SEPARATOR "%s", folder, main_name);
    json_free(project);

    if (!file_exists(out)) {
        if (!has_manifest) {
            fprintf(stderr, "error: no jabu.json or main.jabu in %s. Create a project with 'jabu init', or name the file: jabu run app.jabu\n",
                    here ? "this folder" : folder);
        } else {
            fprintf(stderr, "error: %s was not found (it is the \"main\" in %s)\n", out, manifest);
        }
        return 0;
    }
    return 1;
}

/* The hidden folder where "jabu run" compiles: ~/.jabu/cache, or the temp folder. */
static int cache_folder(char *out, size_t size) {
    const char *home = home_folder();
    if (home != NULL) {
        snprintf(out, size, "%s" DIR_SEPARATOR ".jabu" DIR_SEPARATOR "cache", home);
        if (make_folders(out)) return 1;
    }
#ifdef _WIN32
    const char *temp = getenv("TEMP");
#else
    const char *temp = getenv("TMPDIR");
    if (temp == NULL || temp[0] == '\0') temp = "/tmp";
#endif
    if (temp == NULL) return 0;
    snprintf(out, size, "%s", temp);
    return 1;
}

/* jabu build: the program goes to build/, next to the code.
   jabu run: to the cache, with a name of its own so two programs running at once don't mix,
   and nothing is left in the project. The C file is only a step and is always removed;
   "jabu c app.jabu" shows it when you want to see it. */
static int build(const Program *program, const char *path, int for_run, char *binary, size_t size) {
    char name[200];
    program_name(path, name, sizeof(name));

    char c_path[1300];
    if (for_run) {
        char folder[1024];
        if (!cache_folder(folder, sizeof(folder))) {
            fprintf(stderr, "error: could not create a folder to compile in\n");
            return 0;
        }
        snprintf(c_path, sizeof(c_path), "%s" DIR_SEPARATOR "%s-%d.c", folder, name, (int)jabu_pid());
        snprintf(binary, size, "%s" DIR_SEPARATOR "%s-%d" EXE_SUFFIX, folder, name, (int)jabu_pid());
    } else {
        if (!make_folders("build")) {
            fprintf(stderr, "error: could not create the build folder\n");
            return 0;
        }
        snprintf(c_path, sizeof(c_path), "build" DIR_SEPARATOR "%s-%d.c", name, (int)jabu_pid());
        snprintf(binary, size, "build" DIR_SEPARATOR "%s" EXE_SUFFIX, name);
    }

    FILE *out = fopen(c_path, "w");
    if (out == NULL) {
        fprintf(stderr, "error: could not write %s\n", c_path);
        return 0;
    }
    int ok = codegen_c(program, path, out);
    fclose(out);
    if (!ok) {
        remove(c_path);
        return 0;
    }

    char compiler[1024];
    if (!choose_compiler(compiler, sizeof(compiler), for_run && !production())) {
#ifdef _WIN32
        fprintf(stderr, "error: no C compiler found. Keep the 'tcc' folder next to jabu.exe, or install gcc\n");
#elif defined(__APPLE__)
        fprintf(stderr, "error: no C compiler found. Install one with 'xcode-select --install'\n");
#else
        fprintf(stderr, "error: no C compiler found. Install one with 'sudo apt install build-essential'\n");
#endif
        return 0;
    }

#ifdef _WIN32
    char *const cc[] = {
        compiler, "-std=c11", "-O2", "-w", "-o", binary, c_path, NULL
    };
#else
    /* -ldl: std/ws loads OpenSSL with dlopen, which older Linux keeps in libdl */
    char *const cc[] = {
        compiler, "-std=c11", "-O2", "-w", "-o", binary, c_path, "-ldl", NULL
    };
#endif
    int compiled = run_process(cc) == 0;
    remove(c_path);
    if (!compiled) {
        fprintf(stderr, "error: the C compiler failed (%s)\n", compiler);
        return 0;
    }
    return 1;
}

/* ---- jabu test ---- */

typedef struct {
    char **paths;
    int count;
    int capacity;
    const char *folder;
    const char *suffix;   /* "_test.jabu" for jabu test, ".jabu" for jabu fmt */
} TestFiles;

static int ends_with(const char *text, const char *end) {
    size_t a = strlen(text), b = strlen(end);
    return a >= b && strcmp(text + a - b, end) == 0;
}

static void find_tests_in(const char *folder, TestFiles *files);

static void collect_test(const char *name, void *data) {
    TestFiles *files = data;
    if (name[0] == '.' || strcmp(name, "jabu_modules") == 0 || strcmp(name, "build") == 0 ||
        strcmp(name, "node_modules") == 0) {
        return;
    }
    char path[1200];
    if (strcmp(files->folder, ".") == 0) snprintf(path, sizeof(path), "%s", name);
    else snprintf(path, sizeof(path), "%s" DIR_SEPARATOR "%s", files->folder, name);
    if (folder_exists(path)) {
        const char *before = files->folder;
        find_tests_in(path, files);
        files->folder = before;
        return;
    }
    if (!ends_with(name, files->suffix)) return;
    if (files->count == files->capacity) {
        int capacity = files->capacity == 0 ? 16 : files->capacity * 2;
        char **grown = realloc(files->paths, sizeof(char *) * (size_t)capacity);
        if (grown == NULL) return;
        files->paths = grown;
        files->capacity = capacity;
    }
    size_t size = strlen(path) + 1;
    files->paths[files->count] = malloc(size);
    if (files->paths[files->count] != NULL) memcpy(files->paths[files->count++], path, size);
}

static void find_tests_in(const char *folder, TestFiles *files) {
    char copy[1200];
    snprintf(copy, sizeof(copy), "%s", folder);
    files->folder = copy;
    list_folder(copy, collect_test, files);
}

static int by_path(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* jabu test: every file that ends in _test.jabu (or the one given), each one built and run
   on its own. The test "..." { } blocks of the file run in order. */
static int run_tests(const char *target) {
    TestFiles files = { NULL, 0, 0, ".", "_test.jabu" };
    if (target != NULL && file_exists(target) && !folder_exists(target)) {
        files.paths = malloc(sizeof(char *));
        if (files.paths == NULL) return 1;
        files.paths[0] = malloc(strlen(target) + 1);
        if (files.paths[0] == NULL) return 1;
        strcpy(files.paths[0], target);
        files.count = 1;
    } else {
        find_tests_in(target != NULL ? target : ".", &files);
    }
    if (files.count == 0) {
        fprintf(stderr, "no tests found: write them in files that end in _test.jabu, like soma_test.jabu\n");
        free(files.paths);
        return 1;
    }
    qsort(files.paths, (size_t)files.count, sizeof(char *), by_path);

    double start = now_seconds();
    int failed_files = 0;
    codegen_test_mode(1);
    for (int i = 0; i < files.count; i++) {
        const char *path = files.paths[i];
        printf("%s\n", path);
        fflush(stdout);
        Arena arena;
        arena_init(&arena);
        Program program;
        int ok = 0;
        char binary[1400];
        if (load_program(path, &arena, &program) && build(&program, path, 1, binary, sizeof(binary))) {
            arena_free(&arena);
            free_modules();
            char *args[] = { binary, NULL };
            int code = run_program(args);
            remove(binary);
            ok = code == 0;
        } else {
            arena_free(&arena);
            free_modules();
        }
        if (!ok) failed_files++;
        free(files.paths[i]);
    }
    codegen_test_mode(0);
    char took[32];
    format_time(now_seconds() - start, took, sizeof(took));
    if (failed_files == 0) {
        printf("\nall tests passed in %d file%s (%s)\n", files.count, files.count == 1 ? "" : "s", took);
    } else {
        printf("\n%d of %d file%s with failures (%s)\n", failed_files, files.count, files.count == 1 ? "" : "s", took);
    }
    free(files.paths);
    return failed_files == 0 ? 0 : 1;
}

/* jabu fmt: writes each .jabu file (the one given, or all of the project) with the spacing
   and indentation of the docs. With --check it changes nothing and fails if a file would change. */
static char *read_stdin(void);

static int run_fmt(int argc, char **argv) {
    int check = 0;
    int from_stdin = 0;
    const char *target = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--check") == 0) check = 1;
        else if (strcmp(argv[i], "--stdin") == 0) from_stdin = 1;
        else target = argv[i];
    }
    if (from_stdin) {
        /* for editors: the text on standard input, formatted on standard output */
        char *source = read_stdin();
        if (source == NULL) return 1;
        const char *error = NULL;
        char *formatted = format_source(source, &error);
        free(source);
        if (formatted == NULL) {
            fprintf(stderr, "error: %s\n", error);
            return 1;
        }
        fwrite(formatted, 1, strlen(formatted), stdout);
        free(formatted);
        return 0;
    }
    TestFiles files = { NULL, 0, 0, ".", ".jabu" };
    if (target != NULL && file_exists(target) && !folder_exists(target)) {
        files.paths = malloc(sizeof(char *));
        if (files.paths == NULL) return 1;
        files.paths[0] = malloc(strlen(target) + 1);
        if (files.paths[0] == NULL) return 1;
        strcpy(files.paths[0], target);
        files.count = 1;
    } else if (target != NULL && !folder_exists(target)) {
        fprintf(stderr, "error: there is no file or folder %s\n", target);
        return 1;
    } else {
        find_tests_in(target != NULL ? target : ".", &files);
    }
    qsort(files.paths, (size_t)files.count, sizeof(char *), by_path);

    int changed = 0, failed = 0;
    for (int i = 0; i < files.count; i++) {
        const char *path = files.paths[i];
        char *source = read_file(path);
        if (source == NULL) {
            fprintf(stderr, "error: could not read %s\n", path);
            failed++;
            free(files.paths[i]);
            continue;
        }
        const char *error = NULL;
        char *formatted = format_source(source, &error);
        if (formatted == NULL) {
            fprintf(stderr, "%s: %s\n", path, error);
            failed++;
        } else if (strcmp(formatted, source) != 0) {
            changed++;
            if (check) {
                printf("%s would change\n", path);
            } else {
                FILE *file = fopen(path, "wb");
                if (file == NULL || fwrite(formatted, 1, strlen(formatted), file) != strlen(formatted)) {
                    fprintf(stderr, "error: could not write %s\n", path);
                    failed++;
                } else {
                    printf("formatted %s\n", path);
                }
                if (file != NULL) fclose(file);
            }
        }
        free(formatted);
        free(source);
        free(files.paths[i]);
    }
    free(files.paths);
    if (changed == 0 && failed == 0) printf("%d file%s already formatted\n", files.count, files.count == 1 ? "" : "s");
    if (failed > 0) return 1;
    return check && changed > 0 ? 1 : 0;
}

#define INSTALL_SH "https://jabu.vinipires.dev/install.sh"
#define INSTALL_PS1 "https://jabu.vinipires.dev/install.ps1"

static void print_install_command(void) {
#ifdef _WIN32
    fprintf(stderr, "  irm " INSTALL_PS1 " | iex\n");
#else
    fprintf(stderr, "  curl -fsSL " INSTALL_SH " | sh\n");
#endif
}

static char *last_separator(char *path) {
    char *last = NULL;
    for (char *p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') last = p;
    }
    return last;
}

static int set_variable(const char *name, const char *value) {
#ifdef _WIN32
    return _putenv_s(name, value) == 0;
#else
    return setenv(name, value, 1) == 0;
#endif
}

/* Updates Jabu by running the installer again over the folder it was installed in. */
static int update(void) {
    char folder[512];
    if (!own_folder(folder, sizeof(folder))) {
        fprintf(stderr, "error: could not find where Jabu is installed\n");
        return 1;
    }

    /* The installer puts jabu in <install>/bin, and <install> is ~/.jabu unless JABU_INSTALL says otherwise. */
    char *bin = last_separator(folder);
    int installed = bin != NULL && strcmp(bin + 1, "bin") == 0;
    if (installed) {
        *bin = '\0';
        char *name = last_separator(folder);
        installed = getenv("JABU_INSTALL") != NULL || (name != NULL && strcmp(name + 1, ".jabu") == 0);
    }
    if (!installed) {
        fprintf(stderr, "error: this Jabu was not installed with the installer, so it can't update itself\n\n");
        fprintf(stderr, "Install it with:\n");
        print_install_command();
        return 1;
    }

    if (!set_variable("JABU_INSTALL", folder) || !set_variable("JABU_CURRENT", JABU_VERSION)) {
        fprintf(stderr, "error: could not prepare the update\n");
        return 1;
    }

#ifdef _WIN32
    char *const args[] = { "powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command",
                           "irm " INSTALL_PS1 " | iex", NULL };
#else
    char *const args[] = { "sh", "-c",
                           "command -v curl >/dev/null 2>&1 || { echo 'error: curl is needed to update Jabu' >&2; exit 1; }; "
                           "script=$(curl -fsSL " INSTALL_SH ") || { echo 'error: could not download the installer' >&2; exit 1; }; "
                           "printf '%s\\n' \"$script\" | sh",
                           NULL };
#endif
    int status = run_process(args);
    if (status != 0) {
        fprintf(stderr, "error: the update failed\n");
        return 1;
    }
    return 0;
}

static int parse_version(const char *text, int parts[3]) {
    if (text[0] == 'v') text++;
    return sscanf(text, "%d.%d.%d", &parts[0], &parts[1], &parts[2]) == 3;
}

/* Asks GitHub for the latest release, for at most 3 seconds. Says nothing when offline.
   It reads where github.com/<repo>/releases/latest redirects to (.../releases/tag/v1.2.3)
   instead of calling the GitHub API, which allows only 60 requests an hour per IP. */
static void check_new_version(void) {
    int current[3];
    if (!parse_version(JABU_VERSION, current)) return;
    const char *home = home_folder();
    char curl[600];
    if (home == NULL || !find_tool("curl", curl, sizeof(curl))) return;

    char folder[1024];
    char file[1100];
    snprintf(folder, sizeof(folder), "%s" DIR_SEPARATOR ".jabu", home);
    if (!make_folders(folder)) return;
    snprintf(file, sizeof(file), "%s" DIR_SEPARATOR "latest-release.txt", folder);

    char *const args[] = { curl, "-fsI", "--max-time", "3", "-H", "User-Agent: jabu", "-o", file,
                           "https://github.com/jabulang/jabu/releases/latest", NULL };
    if (run_process(args) != 0) {
        remove(file);
        return;
    }
    char *text = read_file(file);
    remove(file);
    if (text == NULL) return;
    const char *tag = strstr(text, "/releases/tag/");
    int latest[3];
    if (tag != NULL && parse_version(tag + strlen("/releases/tag/"), latest)) {
        int newer = latest[0] != current[0] ? latest[0] > current[0]
                  : latest[1] != current[1] ? latest[1] > current[1]
                  : latest[2] > current[2];
        if (newer) {
            printf("\nA new version is out: %d.%d.%d\nUpdate with: jabu update\n", latest[0], latest[1], latest[2]);
        } else {
            printf("You have the latest version\n");
        }
    }
    free(text);
}

static void usage(void) {
    fprintf(stderr,
        "usage: jabu <command> [file]\n"
        "\n"
        "commands:\n"
        "  run [file]        build and run the program (no file: the project in jabu.json)\n"
        "  build [file]      build the program into build/\n"
        "  check [file]      look for errors without building\n"
        "  info file         what each name in the file is, for editors (add --stdin to read the text)\n"
        "  lsp               language server for editors (Neovim, Zed, Helix...)\n"
        "  test [file]       run the test \"...\" { } blocks of the _test.jabu files\n"
        "  fmt [file]        format the code (--check: only say which files would change)\n"
        "  <script>          a script of jabu.json: jabu start, jabu run start:prod\n"
        "  init              create jabu.json and main.jabu here\n"
        "  init <template> [folder]  a project from a template: jabu init jup:bot meu-bot\n"
        "  install [name]    install packages (all of jabu.json, or the ones named)\n"
        "  remove <name>     remove a package\n"
        "  update            update Jabu to the latest version\n"
        "  version           show the Jabu version\n"
        "\n"
        "  c, ast, tokens    show the generated C, the syntax tree or the tokens of a file\n");
}


/* Everything on standard input: the text the editor has open, saved or not. */
static char *read_stdin(void) {
    size_t size = 0, capacity = 1 << 16;
    char *text = malloc(capacity);
    if (text == NULL) return NULL;
    size_t got;
    while ((got = fread(text + size, 1, capacity - size - 1, stdin)) > 0) {
        size += got;
        if (capacity - size < 1024) {
            capacity *= 2;
            char *bigger = realloc(text, capacity);
            if (bigger == NULL) {
                free(text);
                return NULL;
            }
            text = bigger;
        }
    }
    text[size] = '\0';
    return text;
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
#endif
    /* --stdin: the main file's text comes from standard input (used by the VS Code extension).
       The path still says where the file is, for its imports and the messages. */
    int formatting = argc >= 2 && strcmp(argv[1], "fmt") == 0;   /* jabu fmt --stdin reads it itself */
    for (int i = 1; i < argc && !formatting; i++) {
        if (strcmp(argv[i], "--stdin") == 0) {
            char *text = read_stdin();
            if (text == NULL) {
                fprintf(stderr, "error: could not read standard input\n");
                return 1;
            }
            module_main_source(text);
            for (int j = i; j < argc - 1; j++) argv[j] = argv[j + 1];
            argc--;
            break;
        }
    }
    if (argc >= 2 && strcmp(argv[1], "install") == 0) return command_install(argc - 2, argv + 2);
    if (argc == 2 && strcmp(argv[1], "init") == 0) return command_init();
    if ((argc == 3 || argc == 4) && strcmp(argv[1], "init") == 0) {
        return command_init_template(argv[2], argc == 4 ? argv[3] : NULL);
    }
    if (argc >= 3 && strcmp(argv[1], "remove") == 0) return command_remove(argc - 2, argv + 2);

    if (argc == 2 && (strcmp(argv[1], "version") == 0 || strcmp(argv[1], "--version") == 0)) {
        printf("jabu %s\n", JABU_VERSION);
        fflush(stdout);
        check_new_version();
        return 0;
    }

    if (argc == 2 && strcmp(argv[1], "update") == 0) {
        return update();
    }

    if (argc == 2 && strcmp(argv[1], "lsp") == 0) {
        char folder[1024];
        char self[1100];
        char temp[1100];
        if (!own_folder(folder, sizeof(folder)) || !cache_folder(temp, sizeof(temp))) {
            fprintf(stderr, "error: jabu lsp could not find its own folder\n");
            return 1;
        }
        snprintf(self, sizeof(self), "%s" DIR_SEPARATOR "jabu" EXE_SUFFIX, folder);
        return lsp_main(self, temp);
    }

    /* The scripts of jabu.json: "jabu start", or "jabu run start:prod" */
    if (argc >= 2) {
        static const char *commands[] = { "run", "build", "check", "info", "c", "ast", "tokens", "init",
                                          "install", "remove", "version", "update", "lsp", NULL };
        int known = 0;
        for (int i = 0; commands[i] != NULL; i++) {
            if (strcmp(argv[1], commands[i]) == 0) known = 1;
        }
        const char *script = NULL;
        int first_extra = 0;
        if (!known && argv[1][0] != '-') {
            script = argv[1];
            first_extra = 2;
        } else if (argc >= 3 && strcmp(argv[1], "run") == 0 && argv[2][0] != '-' &&
                   !file_exists(argv[2]) && !folder_exists(argv[2])) {
            script = argv[2];
            first_extra = 3;
        }
        if (script != NULL) {
            char folder[1024];
            char self[1100];
            if (!own_folder(folder, sizeof(folder))) snprintf(folder, sizeof(folder), ".");
            snprintf(self, sizeof(self), "%s" DIR_SEPARATOR "jabu" EXE_SUFFIX, folder);
            int found = 0;
            int status = package_script(self, script, argc - first_extra, argv + first_extra, &found);
            if (found) return status;
            /* jabu test and jabu fmt, when jabu.json has no script with that name */
            if (strcmp(script, "test") == 0 && first_extra == 2) return run_tests(argc >= 3 ? argv[2] : NULL);
            if (strcmp(script, "fmt") == 0 && first_extra == 2) return run_fmt(argc - 2, argv + 2);
            char names[1024];
            if (package_script_names(names, sizeof(names)) > 0) {
                fprintf(stderr, "error: there is no %s '%s'. The scripts of jabu.json are: %s\n",
                        known ? "file or script called" : "command or script called", script, names);
                return 1;
            }
        }
    }

    /* "jabu run" and "jabu build" without a file mean the project of this folder */
    int no_file = argc == 2 && (strcmp(argv[1], "run") == 0 || strcmp(argv[1], "build") == 0 || strcmp(argv[1], "check") == 0);
    if (argc < 3 && !no_file) {
        usage();
        return 1;
    }

    const char *command = argv[1];
    const char *path = no_file ? "." : argv[2];
    char project_main[1100];
    if (folder_exists(path)) {
        if (!project_file(path, project_main, sizeof(project_main))) return 1;
        path = project_main;
    }

    if (strcmp(command, "run") != 0 && strcmp(command, "build") != 0 && strcmp(command, "c") != 0 &&
        strcmp(command, "ast") != 0 && strcmp(command, "tokens") != 0 && strcmp(command, "check") != 0 &&
        strcmp(command, "info") != 0) {
        fprintf(stderr, "error: unknown command '%s'\n\n", command);
        usage();
        return 1;
    }

    if (strcmp(command, "tokens") == 0) {
        char *source = read_file(path);
        if (source == NULL) {
            fprintf(stderr, "error: could not read %s\n", path);
            return 1;
        }
        print_tokens(source);
        free(source);
        return 0;
    }

    double start = now_seconds();
    Arena arena;
    arena_init(&arena);
    Program program;
    int status = 1;

    if (load_program(path, &arena, &program)) {
        char took[32];
        if (strcmp(command, "info") == 0) {
            /* for the editor: errors on stderr, and on stdout what each name is */
            codegen_info(module_main_text(), stdout);
            status = codegen_c(&program, path, NULL) ? 0 : 1;
            codegen_info_flush();
        } else if (strcmp(command, "check") == 0) {
            status = codegen_c(&program, path, NULL) ? 0 : 1;
            format_time(now_seconds() - start, took, sizeof(took));
            if (status == 0) fprintf(stderr, "No errors in %s (%s)\n", path, took);
        } else if (strcmp(command, "ast") == 0) {
            ast_print(&program);
            status = 0;
        } else if (strcmp(command, "c") == 0) {
            status = codegen_c(&program, path, stdout) ? 0 : 1;
        } else {
            char binary[1400];
            int for_run = strcmp(command, "run") == 0;
            if (build(&program, path, for_run, binary, sizeof(binary))) {
                status = 0;
                if (strcmp(command, "build") == 0) {
                    format_time(now_seconds() - start, took, sizeof(took));
                    fprintf(stderr, "Built %s in %s\n", binary, took);
                }
                if (strcmp(command, "run") == 0) {
                    arena_free(&arena);
                    free_modules();
                    /* jabu run app.jabu a b: the program gets a and b in env.args() */
                    char *args[32];
                    int count = 0;
                    args[count++] = binary;
                    for (int i = no_file ? 2 : 3; i < argc && count < 31; i++) args[count++] = argv[i];
                    args[count] = NULL;
                    int code = run_program(args);
                    remove(binary);
                    return code < 0 ? 1 : code;
                }
            }
        }
    }

    arena_free(&arena);
    free_modules();
    return status;
}
