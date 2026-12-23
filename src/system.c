#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#ifdef __APPLE__
#include <limits.h>
#include <mach-o/dyld.h>
#endif
#include "system.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifndef S_ISDIR
#define S_ISDIR(mode) (((mode) & _S_IFMT) == _S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(mode) (((mode) & _S_IFMT) == _S_IFREG)
#endif

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#else
#include <dirent.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifdef _WIN32
int run_process(char *const args[]) {
    char *quoted[32];
    char buffers[32][1100];
    int count = 0;
    for (; args[count] != NULL && count < 31; count++) {
        if (strchr(args[count], ' ') != NULL) {
            snprintf(buffers[count], sizeof(buffers[count]), "\"%s\"", args[count]);
            quoted[count] = buffers[count];
        } else {
            quoted[count] = args[count];
        }
    }
    quoted[count] = NULL;

    intptr_t status = _spawnvp(_P_WAIT, args[0], (const char *const *)quoted);
    if (status == -1) {
        fprintf(stderr, "error: could not run %s\n", args[0]);
        return -1;
    }
    return (int)status;
}

/* Ctrl+C stops the program, and jabu waits for it to clean up after.
   A handler is used instead of ignoring Ctrl+C, because ignoring would pass on to the program. */
static BOOL WINAPI jabu_keep_going(DWORD signal) {
    (void)signal;
    return TRUE;
}

int run_program(char *const args[]) {
    SetConsoleCtrlHandler(jabu_keep_going, TRUE);
    int status = run_process(args);
    SetConsoleCtrlHandler(jabu_keep_going, FALSE);
    return status;
}
#else
int run_process(char *const args[]) {
    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "error: could not start %s\n", args[0]);
        return -1;
    }
    if (pid == 0) {
        execvp(args[0], args);
        fprintf(stderr, "error: could not run %s\n", args[0]);
        _exit(127);
    }

    int status;
    if (waitpid(pid, &status, 0) < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

static volatile pid_t jabu_child = 0;

/* docker stop, systemd and hosts like Discloud send SIGTERM only to jabu: pass it on to the program,
   so it can end by itself, and jabu still cleans up after. */
static void jabu_pass_on(int number) {
    if (jabu_child > 0) kill(jabu_child, number);
}

/* Like run_process, but Ctrl+C stops only the program: jabu waits and cleans up after it.
   SIGINT is ignored only in jabu, after the fork, so the program still gets it from the terminal.
   SIGTERM and SIGHUP are passed on to the program. */
int run_program(char *const args[]) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "error: could not start %s\n", args[0]);
        return -1;
    }
    if (pid == 0) {
        execvp(args[0], args);
        fprintf(stderr, "error: could not run %s\n", args[0]);
        _exit(127);
    }

    jabu_child = pid;
    struct sigaction ignore, pass_on, old_int, old_term, old_hup;
    memset(&ignore, 0, sizeof(ignore));
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    memset(&pass_on, 0, sizeof(pass_on));
    pass_on.sa_handler = jabu_pass_on;
    sigemptyset(&pass_on.sa_mask);
    sigaction(SIGINT, &ignore, &old_int);
    sigaction(SIGTERM, &pass_on, &old_term);
    sigaction(SIGHUP, &pass_on, &old_hup);

    int status;
    int waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);

    jabu_child = 0;
    sigaction(SIGINT, &old_int, NULL);
    sigaction(SIGTERM, &old_term, NULL);
    sigaction(SIGHUP, &old_hup, NULL);
    if (waited < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);   /* Ctrl+C gives 130, like the shell */
    return -1;
}
#endif

#ifdef _WIN32
#define dup _dup
#define dup2 _dup2
#define close _close
#define fileno _fileno
#endif

int run_process_to(char *const args[], const char *path) {
    FILE *file = fopen(path, "wb");
    if (file == NULL) return -1;
    fflush(stdout);
    fflush(stderr);
    int out = dup(1);
    int err = dup(2);
    dup2(fileno(file), 1);
    dup2(fileno(file), 2);
    int status = run_process(args);
    fflush(stderr);
    dup2(out, 1);
    dup2(err, 2);
    close(out);
    close(err);
    fclose(file);
    return status;
}

char *read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return NULL;

    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    if (size < 0) {
        fclose(file);
        return NULL;
    }

    char *text = malloc((size_t)size + 1);
    if (text != NULL) {
        size_t read = fread(text, 1, (size_t)size, file);
        text[read] = '\0';
    }

    fclose(file);
    return text;
}

int file_exists(const char *path) {
    struct stat info;
    return stat(path, &info) == 0 && S_ISREG(info.st_mode);
}

int folder_exists(const char *path) {
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

static int make_folder(const char *path) {
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

int make_folders(const char *path) {
    char buffer[1024];
    size_t length = strlen(path);
    if (length == 0 || length >= sizeof(buffer)) return 0;
    memcpy(buffer, path, length + 1);

    for (size_t i = 1; i < length; i++) {
        if (buffer[i] != '/' && buffer[i] != '\\') continue;
        if (buffer[i - 1] == ':') continue; /* C:\ */
        char saved = buffer[i];
        buffer[i] = '\0';
        if (make_folder(buffer) != 0 && errno != EEXIST) {
            buffer[i] = saved;
            return 0;
        }
        buffer[i] = saved;
    }
    if (make_folder(buffer) != 0 && errno != EEXIST) return 0;
    return folder_exists(path);
}

#ifdef _WIN32
int remove_tree(const char *path) {
    char pattern[1100];
    snprintf(pattern, sizeof(pattern), "%s\\*", path);
    WIN32_FIND_DATAA entry;
    HANDLE find = FindFirstFileA(pattern, &entry);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(entry.cFileName, ".") == 0 || strcmp(entry.cFileName, "..") == 0) continue;
            char child[1100];
            snprintf(child, sizeof(child), "%s\\%s", path, entry.cFileName);
            if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                remove_tree(child);
            } else {
                SetFileAttributesA(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileA(child);
            }
        } while (FindNextFileA(find, &entry));
        FindClose(find);
    }
    return RemoveDirectoryA(path) ? 1 : !folder_exists(path);
}
#else
int remove_tree(const char *path) {
    DIR *folder = opendir(path);
    if (folder != NULL) {
        struct dirent *entry;
        while ((entry = readdir(folder)) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
            char child[1100];
            snprintf(child, sizeof(child), "%s/%s", path, entry->d_name);
            struct stat info;
            if (lstat(child, &info) == 0 && S_ISDIR(info.st_mode)) {
                remove_tree(child);
            } else {
                unlink(child);
            }
        }
        closedir(folder);
    }
    return rmdir(path) == 0 || !folder_exists(path);
}
#endif

#ifdef _WIN32
void list_folder(const char *path, void (*each)(const char *name, void *data), void *data) {
    char pattern[1100];
    snprintf(pattern, sizeof(pattern), "%s\\*", path);
    WIN32_FIND_DATAA entry;
    HANDLE find = FindFirstFileA(pattern, &entry);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (strcmp(entry.cFileName, ".") != 0 && strcmp(entry.cFileName, "..") != 0) each(entry.cFileName, data);
    } while (FindNextFileA(find, &entry));
    FindClose(find);
}
#else
void list_folder(const char *path, void (*each)(const char *name, void *data), void *data) {
    DIR *folder = opendir(path);
    if (folder == NULL) return;
    struct dirent *entry;
    while ((entry = readdir(folder)) != NULL) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) each(entry->d_name, data);
    }
    closedir(folder);
}
#endif

int find_in_path(const char *name, char *out, size_t size) {
    const char *path = getenv("PATH");
    if (path == NULL) return 0;

    while (*path != '\0') {
        const char *end = strchr(path, PATH_SEPARATOR);
        size_t length = end != NULL ? (size_t)(end - path) : strlen(path);
        if (length > 0 && length < 400) {
            snprintf(out, size, "%.*s" DIR_SEPARATOR "%s" EXE_SUFFIX, (int)length, path, name);
            if (file_exists(out)) return 1;
        }
        if (end == NULL) break;
        path = end + 1;
    }
    return 0;
}

int own_folder(char *out, size_t size) {
#ifdef _WIN32
    DWORD length = GetModuleFileNameA(NULL, out, (DWORD)size);
    if (length == 0 || length >= size) return 0;
#elif defined(__APPLE__)
    char raw[4096];
    uint32_t raw_size = sizeof(raw);
    if (_NSGetExecutablePath(raw, &raw_size) != 0) return 0;
    char resolved[PATH_MAX];
    if (realpath(raw, resolved) == NULL || strlen(resolved) >= size) return 0;
    strcpy(out, resolved);
#else
    ssize_t length = readlink("/proc/self/exe", out, size - 1);
    if (length <= 0) return 0;
    out[length] = '\0';
#endif
    char *last = NULL;
    for (char *p = out; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') last = p;
    }
    if (last == NULL) return 0;
    *last = '\0';
    return 1;
}

int find_tool(const char *name, char *out, size_t size) {
#ifdef _WIN32
    const char *root = getenv("SystemRoot");
    if (root != NULL) {
        snprintf(out, size, "%s\\System32\\%s.exe", root, name);
        if (file_exists(out)) return 1;
    }
#endif
    return find_in_path(name, out, size);
}

const char *home_folder(void) {
#ifdef _WIN32
    const char *home = getenv("USERPROFILE");
#else
    const char *home = getenv("HOME");
#endif
    return home != NULL && home[0] != '\0' ? home : NULL;
}

double now_seconds(void) {
#ifdef _WIN32
    return (double)GetTickCount64() / 1000.0;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
#endif
}

void format_time(double seconds, char *out, size_t size) {
    if (seconds < 1.0) {
        snprintf(out, size, "%d ms", (int)(seconds * 1000.0 + 0.5));
    } else {
        snprintf(out, size, "%.1f s", seconds);
    }
}
