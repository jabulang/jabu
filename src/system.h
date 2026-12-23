#ifndef JABU_SYSTEM_H
#define JABU_SYSTEM_H

#include <stddef.h>

#ifdef _WIN32
#define EXE_SUFFIX ".exe"
#define PATH_SEPARATOR ';'
#define DIR_SEPARATOR "\\"
#else
#define EXE_SUFFIX ""
#define PATH_SEPARATOR ':'
#define DIR_SEPARATOR "/"
#endif

/* Runs a program and waits for it. Returns its exit code, or -1 if it could not start. */
int run_process(char *const args[]);
/* The same, with what the program prints (and its errors) going to a file. */
int run_process_to(char *const args[], const char *path);
/* Runs the user's program: Ctrl+C stops it, but not jabu, which cleans up after. */
int run_program(char *const args[]);

char *read_file(const char *path);
int file_exists(const char *path);
int folder_exists(const char *path);

/* Creates a folder and the folders above it. Returns 1 when the folder exists at the end. */
int make_folders(const char *path);

/* Deletes a folder and everything inside it. */
int remove_tree(const char *path);

/* Calls each for every entry of a folder, except "." and "..". */
void list_folder(const char *path, void (*each)(const char *name, void *data), void *data);

int find_in_path(const char *name, char *out, size_t size);

/* A tool like curl or tar. On Windows, the one that comes with Windows first: the ones from
   Git for Windows read "C:\..." as a remote address. Returns 0 if it was not found. */
int find_tool(const char *name, char *out, size_t size);

/* The folder of the running jabu executable. */
int own_folder(char *out, size_t size);

/* The user's home folder, or NULL. */
const char *home_folder(void);

/* Seconds since some fixed moment, to measure how long things take. */
double now_seconds(void);

/* Prints a time like "320 ms" or "1.4 s". */
void format_time(double seconds, char *out, size_t size);

#endif
