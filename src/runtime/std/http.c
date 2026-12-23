/* std/http: TCP sockets for the server, and curl for requests to other servers.
 * The HTTP itself (reading requests, routes, responses) is written in Jabu, in std/http.jabu. */
#ifndef JABU_RUNTIME
#include "../editor.h"
#include "../gc.c"
#include "../text.c"
#include "core.c"
#endif


#ifndef _WIN32
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <ctype.h>
#include <time.h>

JABU_STD_ERRORS(http)

#define JABU_MAX_HEADER (64 * 1024)
#define JABU_MAX_BODY (10 * 1024 * 1024)

typedef struct {
    uint16_t family;
    uint16_t port;
    uint32_t address;
    uint8_t zero[8];
} JabuAddress;

static uint16_t jabu_port_order(uint16_t port) {
    return (uint16_t)((port >> 8) | (port << 8));
}

#ifdef _WIN32
/* Windows sockets, loaded when the server starts, so programs need no extra library to build. */
typedef uintptr_t JabuSocket;
#define JABU_BAD_SOCKET ((JabuSocket)~(uintptr_t)0)
void *LoadLibraryA(const char *name);
typedef void (*JabuProc)(void);
JabuProc GetProcAddress(void *library, const char *name);
static int (*jabu_wsa_startup)(unsigned short, void *);
static JabuSocket (*jabu_socket)(int, int, int);
static int (*jabu_setsockopt)(JabuSocket, int, int, const char *, int);
static int (*jabu_bind)(JabuSocket, const void *, int);
static int (*jabu_listen)(JabuSocket, int);
static JabuSocket (*jabu_accept)(JabuSocket, void *, int *);
static int (*jabu_recv)(JabuSocket, char *, int, int);
static int (*jabu_send)(JabuSocket, const char *, int, int);
static int (*jabu_closesocket)(JabuSocket);

static bool jabu_load_sockets(void) {
    if (jabu_socket != NULL) return true;
    void *library = LoadLibraryA("ws2_32.dll");
    if (library == NULL) return false;
    jabu_wsa_startup = (int (*)(unsigned short, void *))GetProcAddress(library, "WSAStartup");
    jabu_socket = (JabuSocket (*)(int, int, int))GetProcAddress(library, "socket");
    jabu_setsockopt = (int (*)(JabuSocket, int, int, const char *, int))GetProcAddress(library, "setsockopt");
    jabu_bind = (int (*)(JabuSocket, const void *, int))GetProcAddress(library, "bind");
    jabu_listen = (int (*)(JabuSocket, int))GetProcAddress(library, "listen");
    jabu_accept = (JabuSocket (*)(JabuSocket, void *, int *))GetProcAddress(library, "accept");
    jabu_recv = (int (*)(JabuSocket, char *, int, int))GetProcAddress(library, "recv");
    jabu_send = (int (*)(JabuSocket, const char *, int, int))GetProcAddress(library, "send");
    jabu_closesocket = (int (*)(JabuSocket))GetProcAddress(library, "closesocket");
    if (jabu_wsa_startup == NULL || jabu_socket == NULL || jabu_closesocket == NULL) return false;
    char data[512];
    return jabu_wsa_startup(0x0202, data) == 0;
}
#define JABU_SOL_SOCKET 0xffff
#define JABU_SO_REUSEADDR 4
#define JABU_SO_RCVTIMEO 0x1006
#define JABU_SEND_FLAGS 0
#else
typedef int JabuSocket;
#define JABU_BAD_SOCKET (-1)
#include <signal.h>
/* macOS has no MSG_NOSIGNAL: ignore SIGPIPE so a client that leaves doesn't kill the server */
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
static bool jabu_load_sockets(void) { signal(SIGPIPE, SIG_IGN); return true; }
#else
static bool jabu_load_sockets(void) { return true; }
#endif
#define jabu_socket socket
#define jabu_setsockopt setsockopt
#define jabu_bind(s, a, l) bind(s, (const struct sockaddr *)(a), (socklen_t)(l))
#define jabu_listen listen
#define jabu_accept(s, a, l) accept(s, (struct sockaddr *)(a), (socklen_t *)(l))
#define jabu_recv(s, b, n, f) (int)recv(s, b, (size_t)(n), f)
#define jabu_send(s, b, n, f) (int)send(s, b, (size_t)(n), f)
#define jabu_closesocket close
#define JABU_SOL_SOCKET SOL_SOCKET
#define JABU_SO_REUSEADDR SO_REUSEADDR
#define JABU_SO_RCVTIMEO SO_RCVTIMEO
#define JABU_SEND_FLAGS MSG_NOSIGNAL
#endif

static int64_t jabu_std__http__listen_raw(int64_t port) {
    jabu_std_ok();
    if (!jabu_load_sockets()) {
        jabu_std_fail("could not start the network");
        return -1;
    }
    JabuSocket server = jabu_socket(2, 1, 6);
    if (server == JABU_BAD_SOCKET) {
        jabu_std_fail("could not create a socket");
        return -1;
    }
    int yes = 1;
    jabu_setsockopt(server, JABU_SOL_SOCKET, JABU_SO_REUSEADDR, (const char *)&yes, sizeof(yes));
    JabuAddress address;
    memset(&address, 0, sizeof(address));
    address.family = 2;
    address.port = jabu_port_order((uint16_t)port);
    if (jabu_bind(server, &address, sizeof(address)) != 0 || jabu_listen(server, 64) != 0) {
        jabu_closesocket(server);
        jabu_std_fail(jabu_concat_n(3, "could not use port ", jabu_int_str(port), " (is something else using it?)"));
        return -1;
    }
    return (int64_t)server;
}

static char jabu_last_ip[16] = "";

/* The address of the last client accepted, like "203.0.113.7". */
static const char *jabu_std__http__last_ip_raw(void) {
    return jabu_concat("", jabu_last_ip);
}

/* http.limit: how many requests each key made in the current window of seconds. A fixed table:
   when it is full, a new key takes the place of the one whose window is oldest. */
#define JABU_LIMIT_SLOTS 4096
typedef struct {
    char key[96];
    int64_t window;
    int64_t count;
} JabuLimit;
static JabuLimit jabu_limits[JABU_LIMIT_SLOTS];

static uint64_t jabu_limit_hash(const char *key) {
    uint64_t hash = 1469598103934665603ULL;
    for (const char *p = key; *p != '\0'; p++) hash = (hash ^ (unsigned char)*p) * 1099511628211ULL;
    return hash;
}

/* true when this request goes over max in the window */
static bool jabu_std__http__limit_hit_raw(const char *key, int64_t max, int64_t seconds) {
    if (seconds < 1) seconds = 1;
    int64_t window = (int64_t)time(NULL) / seconds;
    uint64_t start = jabu_limit_hash(key) % JABU_LIMIT_SLOTS;
    JabuLimit *slot = NULL;
    JabuLimit *oldest = &jabu_limits[start];
    for (int i = 0; i < 8; i++) {
        JabuLimit *candidate = &jabu_limits[(start + (uint64_t)i) % JABU_LIMIT_SLOTS];
        if (strncmp(candidate->key, key, sizeof(candidate->key)) == 0) {
            slot = candidate;
            break;
        }
        if (candidate->key[0] == '\0' || candidate->window < oldest->window) oldest = candidate;
    }
    if (slot == NULL) {
        slot = oldest;
        snprintf(slot->key, sizeof(slot->key), "%s", key);
        slot->window = window;
        slot->count = 0;
    }
    if (slot->window != window) {
        slot->window = window;
        slot->count = 0;
    }
    slot->count++;
    return slot->count > max;
}

static int64_t jabu_std__http__accept_raw(int64_t server) {
    jabu_std_ok();
    /* A server waits here, so what it printed shows up now (Docker and Discloud logs). */
    fflush(stdout);
    JabuAddress peer;
    memset(&peer, 0, sizeof(peer));
    int peer_size = (int)sizeof(peer);
    JabuSocket client = jabu_accept((JabuSocket)server, &peer, &peer_size);
    if (client == JABU_BAD_SOCKET) {
        jabu_std_fail("could not accept a connection");
        return -1;
    }
    /* req.ip: the address is in network order, so its first byte is the first number */
    const uint8_t *ip = (const uint8_t *)&peer.address;
    snprintf(jabu_last_ip, sizeof(jabu_last_ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
#ifdef _WIN32
    unsigned long timeout = 15000;
    jabu_setsockopt(client, JABU_SOL_SOCKET, JABU_SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
#else
    struct timeval timeout = { 15, 0 };
    jabu_setsockopt(client, JABU_SOL_SOCKET, JABU_SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
#endif
    return (int64_t)client;
}

static const char *jabu_find_header_end(const char *data, size_t length) {
    for (size_t i = 0; i + 3 < length; i++) {
        if (data[i] == '\r' && data[i + 1] == '\n' && data[i + 2] == '\r' && data[i + 3] == '\n') return data + i + 4;
    }
    return NULL;
}

static size_t jabu_content_length(const char *headers, size_t length) {
    for (size_t i = 0; i + 16 < length; i++) {
        if (headers[i] != '\n') continue;
        const char *name = "content-length:";
        size_t j = 0;
        while (name[j] != '\0' && (char)tolower((unsigned char)headers[i + 1 + j]) == name[j]) j++;
        if (name[j] == '\0') return (size_t)strtoull(headers + i + 1 + j, NULL, 10);
    }
    return 0;
}

/* The whole request: the lines, an empty line and the body. */
static const char *jabu_std__http__read_raw(int64_t client) {
    jabu_std_ok();
    size_t capacity = 8192;
    size_t length = 0;
    char *data = jabu_alloc(capacity);
    const char *body = NULL;
    size_t wanted = 0;
    for (;;) {
        if (body != NULL && length >= (size_t)(body - data) + wanted) break;
        if (length + 4096 + 1 > capacity) {
            size_t offset = body != NULL ? (size_t)(body - data) : 0;
            capacity *= 2;
            data = jabu_gc_realloc(data, capacity);
            if (body != NULL) body = data + offset;
        }
        int read = jabu_recv((JabuSocket)client, data + length, 4096, 0);
        if (read <= 0) break;
        length += (size_t)read;
        if (body == NULL) {
            body = jabu_find_header_end(data, length);
            if (body == NULL && length > JABU_MAX_HEADER) {
                jabu_std_fail("request headers too big");
                return "";
            }
            if (body != NULL) {
                wanted = jabu_content_length(data, (size_t)(body - data));
                if (wanted > JABU_MAX_BODY) {
                    jabu_std_fail("request body too big");
                    return "";
                }
            }
        }
    }
    if (body == NULL) {
        jabu_std_fail("incomplete request");
        return "";
    }
    data[length] = '\0';
    return data;
}

static void jabu_std__http__write_raw(int64_t client, const char *data) {
    jabu_std_ok();
    size_t length = strlen(data);
    size_t sent = 0;
    while (sent < length) {
        size_t chunk = length - sent > 1 << 20 ? 1 << 20 : length - sent;
        int wrote = jabu_send((JabuSocket)client, data + sent, (int)chunk, JABU_SEND_FLAGS);
        if (wrote <= 0) {
            jabu_std_fail("the connection was closed");
            return;
        }
        sent += (size_t)wrote;
    }
}

/* The size of a file, or -1 if it can't be read (or is a folder). */
static int64_t jabu_std__http__file_size_raw(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return -1;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return -1;
    }
    long size = ftell(file);
    /* a folder opens on some systems, but can't be read */
    char probe;
    fseek(file, 0, SEEK_SET);
    if (size > 0 && fread(&probe, 1, 1, file) != 1) size = -1;
    fclose(file);
    return size < 0 ? -1 : (int64_t)size;
}

/* Sends the bytes of a file as they are: images and anything else a str can't hold. */
static void jabu_std__http__send_file_raw(int64_t client, const char *path) {
    jabu_std_ok();
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        jabu_std_fail("could not open the file");
        return;
    }
    char buffer[65536];
    size_t got;
    while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        size_t sent = 0;
        while (sent < got) {
            int wrote = jabu_send((JabuSocket)client, buffer + sent, (int)(got - sent), JABU_SEND_FLAGS);
            if (wrote <= 0) {
                fclose(file);
                jabu_std_fail("the connection was closed");
                return;
            }
            sent += (size_t)wrote;
        }
    }
    fclose(file);
}

static void jabu_std__http__close_raw(int64_t client) {
    jabu_closesocket((JabuSocket)client);
}

static int64_t jabu_std__http__byte_length(const char *text) {
    return (int64_t)strlen(text);
}

static int jabu_hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* "a%20b+c" is "a b c". */
static const char *jabu_std__http__url_decode(const char *text) {
    char *result = jabu_alloc(strlen(text) + 1);
    char *out = result;
    for (const char *p = text; *p != '\0'; p++) {
        if (*p == '+') {
            *out++ = ' ';
        } else if (*p == '%' && jabu_hex_value(p[1]) >= 0 && jabu_hex_value(p[2]) >= 0) {
            *out++ = (char)(jabu_hex_value(p[1]) * 16 + jabu_hex_value(p[2]));
            p += 2;
        } else {
            *out++ = *p;
        }
    }
    *out = '\0';
    return result;
}

static const char *jabu_std__http__url_encode(const char *text) {
    char *result = jabu_alloc(strlen(text) * 3 + 1);
    char *out = result;
    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            *out++ = (char)*p;
        } else {
            out += sprintf(out, "%%%02X", *p);
        }
    }
    *out = '\0';
    return result;
}

/* Requests to other servers go through curl, which comes with Windows 10+ and Linux and does HTTPS. */
#ifdef _WIN32
#ifdef __TINYC__
intptr_t _spawnvp(int mode, const char *command, const char *const *args);
int _getpid(void);
#else
#include <process.h>
#endif
#define jabu_getpid _getpid
#else
#define jabu_getpid getpid
#endif

static int jabu_run(const char **args) {
#ifdef _WIN32
    const char *quoted[64];
    int count = 0;
    for (; args[count] != NULL && count < 63; count++) {
        bool space = strpbrk(args[count], " \t\"") != NULL;
        if (!space) {
            quoted[count] = args[count];
            continue;
        }
        size_t length = strlen(args[count]);
        char *copy = jabu_alloc(length * 2 + 3);
        char *out = copy;
        *out++ = '"';
        for (const char *p = args[count]; *p != '\0'; p++) {
            if (*p == '"') *out++ = '\\';
            *out++ = *p;
        }
        *out++ = '"';
        *out = '\0';
        quoted[count] = copy;
    }
    quoted[count] = NULL;
    return (int)_spawnvp(0, args[0], quoted);
#else
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(args[0], (char *const *)args);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

static const char *jabu_temp_path(const char *what) {
    static int counter = 0;
#ifdef _WIN32
    const char *folder = getenv("TEMP");
    if (folder == NULL) folder = ".";
    const char *separator = "\\";
#else
    /* Termux (Android) has no /tmp and sets TMPDIR */
    const char *folder = getenv("TMPDIR");
    if (folder == NULL || folder[0] == '\0') folder = "/tmp";
    const char *separator = "/";
#endif
    char name[96];
    snprintf(name, sizeof(name), "jabu-%d-%d-%s", (int)jabu_getpid(), counter++, what);
    return jabu_concat_n(3, folder, separator, name);
}

static const char *jabu_read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return "";
    size_t capacity = 4096;
    size_t length = 0;
    char *text = jabu_alloc(capacity);
    size_t read;
    while ((read = fread(text + length, 1, capacity - length - 1, file)) > 0) {
        length += read;
        if (length + 1 >= capacity) {
            capacity *= 2;
            text = jabu_gc_realloc(text, capacity);
        }
    }
    fclose(file);
    text[length] = '\0';
    return text;
}

/* Writes a temporary file that only this user can read: headers carry tokens, bodies can carry
   passwords, and answers can carry both. On Windows the TEMP folder is already the user's own. */
static void jabu_write_private(const char *path, const char *data, size_t length) {
#ifdef _WIN32
    FILE *file = fopen(path, "wb");
#else
    remove(path);
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    FILE *file = fd >= 0 ? fdopen(fd, "wb") : NULL;
    if (file == NULL && fd >= 0) close(fd);
#endif
    if (file == NULL) return;
    if (length > 0) fwrite(data, 1, length, file);
    fclose(file);
}

/* Gives back "status\nbody". headers has one "Name: value" per line. */
static const char *jabu_std__http__fetch_raw(const char *method, const char *url, const char *headers, const char *body) {
    jabu_std_ok();
    const char *head_file = jabu_temp_path("head");
    const char *out_file = jabu_temp_path("out");
    const char *body_file = NULL;
    const char *args[64];
    int count = 0;
    args[count++] = "curl";
    args[count++] = "-s";
    args[count++] = "-L";
    args[count++] = "--max-time";
    args[count++] = "30";
    args[count++] = "-X";
    args[count++] = method;
    args[count++] = "-D";
    args[count++] = head_file;
    args[count++] = "-o";
    args[count++] = out_file;
    if (body[0] != '\0') {
        body_file = jabu_temp_path("body");
        jabu_write_private(body_file, body, strlen(body));
        args[count++] = "--data-binary";
        args[count++] = jabu_concat("@", body_file);
    }
    /* The headers go in a file (curl -H @file), not in the arguments: other users of the
       machine can read a program's arguments with ps, and headers carry API keys. */
    const char *header_file = NULL;
    if (headers[0] != '\0') {
        header_file = jabu_temp_path("headers");
        jabu_write_private(header_file, headers, strlen(headers));
        args[count++] = "-H";
        args[count++] = jabu_concat("@", header_file);
    }
    jabu_write_private(head_file, "", 0);
    jabu_write_private(out_file, "", 0);
    args[count++] = url;
    args[count] = NULL;

    int status = jabu_run(args);
    const char *head = jabu_read_file(head_file);
    const char *out = jabu_read_file(out_file);
    remove(head_file);
    remove(out_file);
    if (body_file != NULL) remove(body_file);
    if (header_file != NULL) remove(header_file);
    if (status != 0) {
        jabu_std_fail(status < 0 ? "could not run curl" : jabu_concat("could not reach ", url));
        return "";
    }

    /* The status of the last response (after redirects): "HTTP/1.1 200 OK" */
    const char *code = "0";
    for (const char *line = head; line != NULL && *line != '\0';) {
        if (strncmp(line, "HTTP/", 5) == 0) {
            const char *space = strchr(line, ' ');
            if (space != NULL) code = jabu_str_part(space + 1, 3);
        }
        line = strchr(line, '\n');
        if (line != NULL) line++;
    }
    return jabu_concat_n(3, code, "\n", out);
}
