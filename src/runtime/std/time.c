/* std/time: the clock. */
#ifndef JABU_RUNTIME
#include "../editor.h"
#include "../gc.c"
#include "../text.c"
#include "core.c"
#endif


#include <time.h>

#ifdef _WIN32
typedef struct { unsigned long low; unsigned long high; } JabuFileTime;
void GetSystemTimeAsFileTime(JabuFileTime *time);
void Sleep(unsigned long milliseconds);
unsigned long GetTickCount(void);
void *LoadLibraryA(const char *name);
typedef void (*JabuTimeProc)(void);
JabuTimeProc GetProcAddress(void *library, const char *name);
#endif

static int64_t jabu_std__time__now(void) {
#ifdef _WIN32
    JabuFileTime now;
    GetSystemTimeAsFileTime(&now);
    uint64_t ticks = ((uint64_t)now.high << 32) | now.low;   /* 100 ns since 1601 */
    return (int64_t)(ticks / 10000 - 11644473600000ULL);
#else
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

/* Milliseconds from a clock that only goes forward: it doesn't jump when
   someone changes the system time, so it's the one for measuring. */
static int64_t jabu_std__time__clock(void) {
#ifdef _WIN32
    /* GetTickCount64 is looked up when the program runs: the tcc that comes with Jabu on
       Windows doesn't know it, and calling it by name fails with "undefined symbol" */
    static unsigned long long (*tick64)(void) = NULL;
    static int looked = 0;
    if (!looked) {
        looked = 1;
        void *kernel = LoadLibraryA("kernel32.dll");
        if (kernel != NULL) tick64 = (unsigned long long (*)(void))GetProcAddress(kernel, "GetTickCount64");
    }
    if (tick64 != NULL) return (int64_t)tick64();
    return (int64_t)GetTickCount();
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

static void jabu_std__time__sleep(int64_t milliseconds) {
    fflush(stdout);   /* what was printed shows up while the program waits (bot and server logs) */
    if (milliseconds <= 0) return;
#ifdef _WIN32
    Sleep((unsigned long)milliseconds);
#else
    struct timespec wait = { (time_t)(milliseconds / 1000), (long)(milliseconds % 1000) * 1000000 };
    nanosleep(&wait, NULL);
#endif
}

/* "2026-12-21 13:45:10" in UTC. */
static const char *jabu_std__time__format_utc(int64_t milliseconds) {
    time_t seconds = (time_t)(milliseconds / 1000);
    struct tm *parts = gmtime(&seconds);
    char *text = jabu_alloc(32);
    if (parts == NULL || strftime(text, 32, "%Y-%m-%d %H:%M:%S", parts) == 0) return "";
    return text;
}

/* Snowflake IDs, like Discord's: milliseconds since 2015-01-01 in the top 42 bits,
   then 5 bits of worker, 5 of process and 12 of a counter, so up to 4096 per millisecond. */
#define JABU_SNOWFLAKE_EPOCH 1420070400000LL

#ifdef _WIN32
int _getpid(void);
#define jabu_time_pid() _getpid()
#else
#include <unistd.h>
#define jabu_time_pid() getpid()
#endif

static const char *jabu_std__time__snowflake_raw(void) {
    static int64_t last = -1;
    static int64_t counter = 0;
    int64_t now = jabu_std__time__clock();   /* only goes forward, so IDs never go back */
    static int64_t offset = 0;
    if (last < 0) offset = jabu_std__time__now() - now;
    now += offset;
    if (now <= last) {
        now = last;
        counter = (counter + 1) & 4095;
        if (counter == 0) now = last + 1;   /* 4096 in one millisecond: borrow the next one */
    } else {
        counter = 0;
    }
    last = now;
    uint64_t process = (uint64_t)jabu_time_pid() & 31;
    uint64_t id = ((uint64_t)(now - JABU_SNOWFLAKE_EPOCH) << 22) | (process << 12) | (uint64_t)counter;
    char *text = jabu_alloc(24);
    snprintf(text, 24, "%llu", (unsigned long long)id);
    return text;
}

/* When a snowflake was made, in milliseconds since 1970. -1 if it isn't one. */
static int64_t jabu_std__time__snowflake_time_raw(const char *id) {
    if (id[0] == '\0' || strlen(id) > 20) return -1;
    uint64_t value = 0;
    for (const char *p = id; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') return -1;
        uint64_t digit = (uint64_t)(*p - '0');
        if (value > (UINT64_MAX - digit) / 10) return -1;
        value = value * 10 + digit;
    }
    return (int64_t)(value >> 22) + JABU_SNOWFLAKE_EPOCH;
}
