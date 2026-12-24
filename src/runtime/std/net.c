/* std/net: TCP and UDP. Clients, servers, TLS (OpenSSL on Linux and macOS), and waiting on many
 * connections at once. The bytes come and go in std/bytes blocks. */
#ifndef JABU_RUNTIME
#include "../editor.h"
#include "../gc.c"
#include "../text.c"
#include "core.c"
#include "bytes.c"
#endif

JABU_STD_ERRORS(net)

#define JABU_NET_MAX 1024
enum { JABU_NET_TCP = 1, JABU_NET_LISTEN = 2, JABU_NET_UDP = 3 };

#ifdef _WIN32
/* ---- Windows: ws2_32, loaded by name so programs build without extra libraries ---- */
typedef uintptr_t JabuNetSocket;
#define JABU_NET_BAD ((JabuNetSocket)~(uintptr_t)0)
typedef struct JabuNetInfo {
    int flags, family, socktype, protocol;
    size_t addrlen;
    char *canonname;
    void *addr;
    struct JabuNetInfo *next;
} JabuNetInfo;
typedef struct { unsigned int count; JabuNetSocket items[64]; } JabuNetSet;
typedef struct { long sec, usec; } JabuNetTime;
void *LoadLibraryA(const char *name);
typedef void (*JabuNetProc)(void);
JabuNetProc GetProcAddress(void *library, const char *name);
static struct {
    bool tried, ok;
    int (*startup)(unsigned short, void *);
    JabuNetSocket (*socket)(int, int, int);
    int (*connect)(JabuNetSocket, const void *, int);
    int (*bind)(JabuNetSocket, const void *, int);
    int (*listen)(JabuNetSocket, int);
    JabuNetSocket (*accept)(JabuNetSocket, void *, int *);
    int (*send)(JabuNetSocket, const char *, int, int);
    int (*recv)(JabuNetSocket, char *, int, int);
    int (*sendto)(JabuNetSocket, const char *, int, int, const void *, int);
    int (*recvfrom)(JabuNetSocket, char *, int, int, void *, int *);
    int (*close)(JabuNetSocket);
    int (*select)(int, JabuNetSet *, JabuNetSet *, JabuNetSet *, const JabuNetTime *);
    int (*getaddrinfo)(const char *, const char *, const JabuNetInfo *, JabuNetInfo **);
    void (*freeaddrinfo)(JabuNetInfo *);
    int (*setsockopt)(JabuNetSocket, int, int, const char *, int);
    int (*getsockopt)(JabuNetSocket, int, int, char *, int *);
    int (*ioctl)(JabuNetSocket, long, unsigned long *);
    const char *(*ntop)(int, const void *, char *, size_t);
    int (*last_error)(void);
} jabu_net_api;

static bool jabu_net_start(void) {
    if (jabu_net_api.tried) return jabu_net_api.ok;
    jabu_net_api.tried = true;
    void *library = LoadLibraryA("ws2_32.dll");
    if (library == NULL) return false;
#define JABU_NET(field, symbol) *(void **)(&jabu_net_api.field) = (void *)GetProcAddress(library, symbol); \
    if (jabu_net_api.field == NULL) return false
    JABU_NET(startup, "WSAStartup");
    JABU_NET(socket, "socket");
    JABU_NET(connect, "connect");
    JABU_NET(bind, "bind");
    JABU_NET(listen, "listen");
    JABU_NET(accept, "accept");
    JABU_NET(send, "send");
    JABU_NET(recv, "recv");
    JABU_NET(sendto, "sendto");
    JABU_NET(recvfrom, "recvfrom");
    JABU_NET(close, "closesocket");
    JABU_NET(select, "select");
    JABU_NET(getaddrinfo, "getaddrinfo");
    JABU_NET(freeaddrinfo, "freeaddrinfo");
    JABU_NET(setsockopt, "setsockopt");
    JABU_NET(getsockopt, "getsockopt");
    JABU_NET(ioctl, "ioctlsocket");
    JABU_NET(ntop, "inet_ntop");
    JABU_NET(last_error, "WSAGetLastError");
#undef JABU_NET
    char data[512];
    jabu_net_api.ok = jabu_net_api.startup(0x0202, data) == 0;
    return jabu_net_api.ok;
}
#define jabu_net_socket(a, b, c) jabu_net_api.socket(a, b, c)
#define jabu_net_close(s) jabu_net_api.close(s)
#define jabu_net_send(s, b, n) jabu_net_api.send(s, (const char *)(b), (int)(n), 0)
#define jabu_net_recv(s, b, n) jabu_net_api.recv(s, (char *)(b), (int)(n), 0)
#define JABU_NET_SOL 0xffff
#define JABU_NET_REUSE 4
#define JABU_NET_ERROR 0x1007
#define JABU_NET_INFO JabuNetInfo
#define JABU_NET_AI(info, field) ((info)->field)
#define ai_family family
#define ai_socktype socktype
#define ai_protocol protocol
#define ai_addr addr
#define ai_addrlen addrlen
#define ai_next next
#define ai_flags flags

static void jabu_net_blocking(JabuNetSocket s, bool on) {
    unsigned long value = on ? 0 : 1;
    jabu_net_api.ioctl(s, (long)0x8004667e, &value);   /* FIONBIO */
}

/* 1 when the socket can be read (or written, with write true) before timeout ms; 0 when not; -1 on error. */
static int jabu_net_ready(JabuNetSocket s, bool write, int64_t timeout) {
    JabuNetSet set = { 1, { s } }, problems = { 1, { s } };
    JabuNetTime time = { (long)(timeout / 1000), (long)(timeout % 1000) * 1000 };
    int n = jabu_net_api.select(0, write ? NULL : &set, write ? &set : NULL, &problems, timeout < 0 ? NULL : &time);
    if (n < 0) return -1;
    if (write && problems.count > 0) return -1;
    return n > 0 ? 1 : 0;
}

/* ---- TLS with Schannel, the one that comes with Windows: no OpenSSL to install ---- */
typedef struct { uintptr_t lower, upper; } JabuSecHandle;
typedef struct { unsigned long size, type; void *data; } JabuSecBuffer;
typedef struct { unsigned long version, count; JabuSecBuffer *buffers; } JabuSecBufferDesc;
typedef struct { unsigned long header, trailer, maximum, buffers, block; } JabuSecSizes;
typedef struct {
    unsigned long version, creds;
    void *cred_list, *root_store;
    unsigned long mappers;
    void *mapper_list;
    unsigned long algs;
    void *alg_list;
    unsigned long protocols, minimum, maximum, lifespan, flags, format;
} JabuSchannelCred;
typedef void *JabuSecProc;
typedef struct {
    unsigned long version;
    JabuSecProc enumerate, query_credentials;
    long (*acquire)(char *, char *, unsigned long, void *, void *, void *, void *, JabuSecHandle *, long long *);
    long (*free_credentials)(JabuSecHandle *);
    void *reserved2;
    long (*initialize)(JabuSecHandle *, JabuSecHandle *, char *, unsigned long, unsigned long, unsigned long,
                       JabuSecBufferDesc *, unsigned long, JabuSecHandle *, JabuSecBufferDesc *, unsigned long *, long long *);
    JabuSecProc accept, complete;
    long (*delete_context)(JabuSecHandle *);
    JabuSecProc apply_control;
    long (*query_attributes)(JabuSecHandle *, unsigned long, void *);
    JabuSecProc impersonate, revert, make_signature, verify_signature;
    long (*free_buffer)(void *);
    JabuSecProc query_package;
    void *reserved3, *reserved4;
    JabuSecProc export_context, import_context, add_credentials;
    void *reserved8;
    JabuSecProc query_token;
    long (*encrypt)(JabuSecHandle *, unsigned long, JabuSecBufferDesc *, unsigned long);
    long (*decrypt)(JabuSecHandle *, JabuSecBufferDesc *, unsigned long, unsigned long *);
} JabuSecTable;

#define JABU_SEC_OK 0
#define JABU_SEC_CONTINUE 0x00090312L
#define JABU_SEC_INCOMPLETE_CREDENTIALS 0x00090320L
#define JABU_SEC_CLOSED 0x00090317L
#define JABU_SEC_INCOMPLETE ((long)0x80090318L)
#define JABU_BUFFER_EMPTY 0
#define JABU_BUFFER_DATA 1
#define JABU_BUFFER_TOKEN 2
#define JABU_BUFFER_EXTRA 5
#define JABU_BUFFER_TRAILER 6
#define JABU_BUFFER_HEADER 7

static JabuSecTable *jabu_net_sspi;

static bool jabu_net_tls_load(void) {
    static bool tried = false;
    if (tried) return jabu_net_sspi != NULL;
    tried = true;
    void *library = LoadLibraryA("secur32.dll");
    if (library == NULL) return false;
    JabuSecTable *(*table)(void) = (JabuSecTable *(*)(void))GetProcAddress(library, "InitSecurityInterfaceA");
    if (table == NULL) return false;
    jabu_net_sspi = table();
    return jabu_net_sspi != NULL;
}
static const char *jabu_net_no_tls(void) { return "could not load Schannel (secur32.dll) for TLS"; }

/* What one encrypted connection keeps: the handles, the bytes received and not yet decrypted,
 * and the decrypted bytes not yet read. */
typedef struct {
    JabuSecHandle credentials, context;
    JabuSecSizes sizes;
    unsigned char *in;
    size_t in_length, in_capacity;
    unsigned char *plain;
    size_t plain_length, plain_at;
    bool closed;
} JabuWinTls;

static bool jabu_win_room(JabuWinTls *t, size_t more) {
    if (t->in_length + more <= t->in_capacity) return true;
    size_t capacity = t->in_capacity ? t->in_capacity * 2 : 32768;
    while (capacity < t->in_length + more) capacity *= 2;
    unsigned char *bigger = realloc(t->in, capacity);
    if (bigger == NULL) return false;
    t->in = bigger;
    t->in_capacity = capacity;
    return true;
}

/* Receives more encrypted bytes, waiting up to timeout ms. 1 got some, 0 closed, -1 timeout or error. */
static int jabu_win_receive(JabuNetSocket s, JabuWinTls *t, int64_t timeout) {
    if (!jabu_win_room(t, 16384)) return -1;
    int ready = jabu_net_ready(s, false, timeout);
    if (ready <= 0) return -1;
    int got = jabu_net_recv(s, t->in + t->in_length, 16384);
    if (got <= 0) return 0;
    t->in_length += (size_t)got;
    return 1;
}

static bool jabu_win_send_all(JabuNetSocket s, const unsigned char *data, size_t size) {
    while (size > 0) {
        int sent = jabu_net_send(s, data, size > 0x40000000 ? 0x40000000 : size);
        if (sent <= 0) return false;
        data += sent;
        size -= (size_t)sent;
    }
    return true;
}

static void jabu_win_tls_free(JabuWinTls *t) {
    if (t == NULL) return;
    jabu_net_sspi->delete_context(&t->context);
    jabu_net_sspi->free_credentials(&t->credentials);
    free(t->in);
    free(t->plain);
    free(t);
}

static JabuWinTls *jabu_win_handshake(JabuNetSocket s, const char *host, bool verify, const char **problem) {
    JabuWinTls *t = calloc(1, sizeof(JabuWinTls));
    if (t == NULL) return NULL;
    JabuSchannelCred cred;
    memset(&cred, 0, sizeof(cred));
    cred.version = 4;
    /* verify: Windows checks the chain and the name; otherwise only encrypts */
    cred.flags = 0x10 | (verify ? 0x20 : (0x8 | 0x4));
    long long expiry;
    char package[] = "Microsoft Unified Security Protocol Provider";
    if (jabu_net_sspi->acquire(NULL, package, 2, NULL, &cred, NULL, NULL, &t->credentials, &expiry) != JABU_SEC_OK) {
        free(t);
        *problem = "Windows refused to start TLS";
        return NULL;
    }
    unsigned long wanted = 0x4 | 0x8 | 0x10 | 0x100 | 0x8000 | 0x4000;
    unsigned long got;
    char *name = (char *)host;
    bool first = true;
    for (;;) {
        JabuSecBuffer in_buffers[2] = { { (unsigned long)t->in_length, JABU_BUFFER_TOKEN, t->in }, { 0, JABU_BUFFER_EMPTY, NULL } };
        JabuSecBufferDesc in_desc = { 0, 2, in_buffers };
        JabuSecBuffer out_buffers[1] = { { 0, JABU_BUFFER_TOKEN, NULL } };
        JabuSecBufferDesc out_desc = { 0, 1, out_buffers };
        long status = jabu_net_sspi->initialize(&t->credentials, first ? NULL : &t->context, name, wanted, 0, 0,
                                                first ? NULL : &in_desc, 0, &t->context, &out_desc, &got, &expiry);
        first = false;
        if (out_buffers[0].data != NULL && out_buffers[0].size > 0) {
            bool sent = jabu_win_send_all(s, out_buffers[0].data, out_buffers[0].size);
            jabu_net_sspi->free_buffer(out_buffers[0].data);
            if (!sent) {
                *problem = "the connection broke during the TLS handshake";
                break;
            }
        }
        if (status == JABU_SEC_INCOMPLETE) {
            if (jabu_win_receive(s, t, 15000) <= 0) {
                *problem = "the server stopped answering during the TLS handshake";
                break;
            }
            continue;
        }
        if (status == JABU_SEC_OK || status == JABU_SEC_CONTINUE || status == JABU_SEC_INCOMPLETE_CREDENTIALS) {
            /* what came after the handshake message stays for the next step (or for the data) */
            if (in_buffers[1].type == JABU_BUFFER_EXTRA && in_buffers[1].size > 0 && t->in_length > 0) {
                memmove(t->in, t->in + t->in_length - in_buffers[1].size, in_buffers[1].size);
                t->in_length = in_buffers[1].size;
            } else if (status != JABU_SEC_INCOMPLETE_CREDENTIALS) {
                t->in_length = 0;
            }
            if (status == JABU_SEC_OK) {
                jabu_net_sspi->query_attributes(&t->context, 4, &t->sizes);
                return t;
            }
            if (status == JABU_SEC_CONTINUE && t->in_length == 0 && jabu_win_receive(s, t, 15000) <= 0) {
                *problem = "the server stopped answering during the TLS handshake";
                break;
            }
            continue;
        }
        unsigned long code = (unsigned long)status;
        *problem = code == 0x80090325UL || code == 0x80090322UL || code == 0x80090328UL || code == 0x800B0109UL ||
                           code == 0x80090327UL || code == 0x800B010FUL
                       ? "certificate"
                       : "could not open a secure connection";
        break;
    }
    jabu_win_tls_free(t);
    return NULL;
}

/* Decrypts what arrived until there are plain bytes, waiting up to timeout ms. */
static int jabu_win_fill(JabuNetSocket s, JabuWinTls *t, int64_t timeout) {
    while (t->plain_at >= t->plain_length) {
        if (t->closed) return 0;
        if (t->in_length == 0) {
            int got = jabu_win_receive(s, t, timeout);
            if (got <= 0) return got;
        }
        JabuSecBuffer buffers[4] = { { (unsigned long)t->in_length, JABU_BUFFER_DATA, t->in }, { 0, 0, NULL }, { 0, 0, NULL }, { 0, 0, NULL } };
        JabuSecBufferDesc desc = { 0, 4, buffers };
        long status = jabu_net_sspi->decrypt(&t->context, &desc, 0, NULL);
        if (status == JABU_SEC_INCOMPLETE) {
            int got = jabu_win_receive(s, t, timeout);
            if (got <= 0) return got;
            continue;
        }
        if (status == JABU_SEC_CLOSED) {
            t->closed = true;
            return 0;
        }
        if (status != JABU_SEC_OK) return 0;
        JabuSecBuffer *data = NULL, *extra = NULL;
        for (int i = 1; i < 4; i++) {
            if (buffers[i].type == JABU_BUFFER_DATA) data = &buffers[i];
            if (buffers[i].type == JABU_BUFFER_EXTRA) extra = &buffers[i];
        }
        if (data != NULL && data->size > 0) {
            free(t->plain);
            t->plain = malloc(data->size);
            if (t->plain == NULL) return 0;
            memcpy(t->plain, data->data, data->size);
            t->plain_length = data->size;
            t->plain_at = 0;
        }
        if (extra != NULL && extra->size > 0) {
            memmove(t->in, t->in + t->in_length - extra->size, extra->size);
            t->in_length = extra->size;
        } else {
            t->in_length = 0;
        }
    }
    return 1;
}

static int jabu_win_tls_read(JabuNetSocket s, JabuWinTls *t, unsigned char *out, int64_t max, int64_t timeout) {
    int filled = jabu_win_fill(s, t, timeout);
    if (filled < 0) return -2;
    if (filled == 0) return 0;
    size_t take = t->plain_length - t->plain_at;
    if ((int64_t)take > max) take = (size_t)max;
    memcpy(out, t->plain + t->plain_at, take);
    t->plain_at += take;
    return (int)take;
}

static int jabu_win_tls_write(JabuNetSocket s, JabuWinTls *t, const unsigned char *data, int size) {
    int done = 0;
    unsigned char *packet = malloc(t->sizes.header + t->sizes.maximum + t->sizes.trailer);
    if (packet == NULL) return -1;
    while (done < size) {
        unsigned long chunk = (unsigned long)(size - done);
        if (chunk > t->sizes.maximum) chunk = t->sizes.maximum;
        memcpy(packet + t->sizes.header, data + done, chunk);
        JabuSecBuffer buffers[4] = { { t->sizes.header, JABU_BUFFER_HEADER, packet },
                                     { chunk, JABU_BUFFER_DATA, packet + t->sizes.header },
                                     { t->sizes.trailer, JABU_BUFFER_TRAILER, packet + t->sizes.header + chunk },
                                     { 0, JABU_BUFFER_EMPTY, NULL } };
        JabuSecBufferDesc desc = { 0, 4, buffers };
        if (jabu_net_sspi->encrypt(&t->context, 0, &desc, 0) != JABU_SEC_OK ||
            !jabu_win_send_all(s, packet, buffers[0].size + buffers[1].size + buffers[2].size)) {
            free(packet);
            return -1;
        }
        done += (int)chunk;
    }
    free(packet);
    return done;
}

static bool jabu_win_tls_pending(JabuWinTls *t) {
    return t->plain_at < t->plain_length || t->in_length > 0;
}
#else
/* ---- Linux, macOS and Termux ---- */
#include <arpa/inet.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int JabuNetSocket;
#define JABU_NET_BAD (-1)
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static bool jabu_net_start(void) {
    static bool started = false;
    if (!started) {
        signal(SIGPIPE, SIG_IGN);   /* a peer that leaves gives an error, it doesn't end the program */
        started = true;
    }
    return true;
}
#define jabu_net_socket(a, b, c) socket(a, b, c)
#define jabu_net_close(s) close(s)
#define jabu_net_send(s, b, n) (int)send(s, b, (size_t)(n), MSG_NOSIGNAL)
#define jabu_net_recv(s, b, n) (int)recv(s, b, (size_t)(n), 0)
#define JABU_NET_SOL SOL_SOCKET
#define JABU_NET_REUSE SO_REUSEADDR
#define JABU_NET_ERROR SO_ERROR
#define JABU_NET_INFO struct addrinfo

static void jabu_net_blocking(JabuNetSocket s, bool on) {
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK));
}

static int jabu_net_ready(JabuNetSocket s, bool write, int64_t timeout) {
    struct pollfd p = { s, (short)(write ? POLLOUT : POLLIN), 0 };
    int n = poll(&p, 1, timeout < 0 ? -1 : (int)timeout);
    if (n < 0) return -1;
    if (n > 0 && write && (p.revents & (POLLERR | POLLHUP))) return -1;
    return n > 0 ? 1 : 0;
}

/* OpenSSL, found by name, so programs that don't use TLS need nothing installed. */
static struct {
    bool tried, ok;
    void *context;
    int (*init)(uint64_t, const void *);
    const void *(*method)(void);
    void *(*context_new)(const void *);
    int (*default_paths)(void *);
    void (*set_verify)(void *, int, void *);
    void (*ssl_verify)(void *, int, void *);
    void *(*ssl_new)(void *);
    int (*set_fd)(void *, int);
    long (*control)(void *, int, long, void *);
    int (*set_host)(void *, const char *);
    int (*connect)(void *);
    int (*read)(void *, void *, int);
    int (*write)(void *, const void *, int);
    int (*pending)(const void *);
    int (*shutdown)(void *);
    void (*free)(void *);
    long (*verify_result)(const void *);
} jabu_net_tls;

static bool jabu_net_tls_load(void) {
    if (jabu_net_tls.tried) return jabu_net_tls.ok;
    jabu_net_tls.tried = true;
    const char *names[] = { "libssl.so.3", "libssl.so", "libssl.so.1.1",
                            "/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib",
                            "/usr/local/opt/openssl@3/lib/libssl.3.dylib",
                            "/opt/local/lib/libssl.3.dylib", NULL };
    void *library = NULL;
    for (int i = 0; names[i] != NULL && library == NULL; i++) library = dlopen(names[i], RTLD_NOW);
    if (library == NULL) {
        const char *prefix = getenv("PREFIX");
        if (prefix != NULL) library = dlopen(jabu_concat(prefix, "/lib/libssl.so.3"), RTLD_NOW);
    }
    if (library == NULL) return false;
#define JABU_TLS(field, symbol) *(void **)(&jabu_net_tls.field) = dlsym(library, symbol); if (jabu_net_tls.field == NULL) return false
    JABU_TLS(init, "OPENSSL_init_ssl");
    JABU_TLS(method, "TLS_client_method");
    JABU_TLS(context_new, "SSL_CTX_new");
    JABU_TLS(default_paths, "SSL_CTX_set_default_verify_paths");
    JABU_TLS(set_verify, "SSL_CTX_set_verify");
    JABU_TLS(ssl_verify, "SSL_set_verify");
    JABU_TLS(ssl_new, "SSL_new");
    JABU_TLS(set_fd, "SSL_set_fd");
    JABU_TLS(control, "SSL_ctrl");
    JABU_TLS(set_host, "SSL_set1_host");
    JABU_TLS(connect, "SSL_connect");
    JABU_TLS(read, "SSL_read");
    JABU_TLS(write, "SSL_write");
    JABU_TLS(pending, "SSL_pending");
    JABU_TLS(shutdown, "SSL_shutdown");
    JABU_TLS(free, "SSL_free");
    JABU_TLS(verify_result, "SSL_get_verify_result");
#undef JABU_TLS
    jabu_net_tls.init(0, NULL);
    jabu_net_tls.context = jabu_net_tls.context_new(jabu_net_tls.method());
    if (jabu_net_tls.context == NULL) return false;
    jabu_net_tls.default_paths(jabu_net_tls.context);
    jabu_net_tls.set_verify(jabu_net_tls.context, 1, NULL);   /* the certificate is always checked */
    jabu_net_tls.ok = true;
    return true;
}
static const char *jabu_net_no_tls(void) {
#ifdef __APPLE__
    return "TLS needs OpenSSL, which was not found. Install it with: brew install openssl@3";
#else
    return "TLS needs OpenSSL, which was not found. Install it with: sudo apt install libssl3 (on Termux: pkg install openssl)";
#endif
}
#endif

typedef struct {
    int kind;
    JabuNetSocket socket;
    void *ssl;
    char peer[80];
} JabuNetConn;
static JabuNetConn jabu_net_list[JABU_NET_MAX];
static char jabu_net_from_host[80];
static int64_t jabu_net_from_port;

static JabuNetConn *jabu_net_new(int kind, JabuNetSocket s, int64_t *id) {
    for (int i = 0; i < JABU_NET_MAX; i++) {
        if (jabu_net_list[i].kind == 0) {
            memset(&jabu_net_list[i], 0, sizeof(JabuNetConn));
            jabu_net_list[i].kind = kind;
            jabu_net_list[i].socket = s;
            *id = i + 1;
            return &jabu_net_list[i];
        }
    }
    jabu_net_close(s);
    jabu_std_fail("too many connections open at once (1024)");
    return NULL;
}

static JabuNetConn *jabu_net_get(int64_t id) {
    if (id < 1 || id > JABU_NET_MAX || jabu_net_list[id - 1].kind == 0) {
        jabu_std_fail("this connection is closed");
        return NULL;
    }
    return &jabu_net_list[id - 1];
}

/* "1.2.3.4:5678" or "[::1]:5678" from an address. */
static void jabu_net_name(const void *address, char *out, size_t room) {
    const unsigned char *a = address;
    int family = a[0] | (a[1] << 8);
#ifndef _WIN32
    family = ((const struct sockaddr *)address)->sa_family;
#endif
    int port = (a[2] << 8) | a[3];
    char ip[64] = "?";
#ifdef _WIN32
    if (family == 2) jabu_net_api.ntop(2, a + 4, ip, sizeof(ip));
    else if (family == 23) jabu_net_api.ntop(23, a + 8, ip, sizeof(ip));
    snprintf(out, room, family == 23 ? "[%s]:%d" : "%s:%d", ip, port);
#else
    if (family == AF_INET) inet_ntop(AF_INET, &((const struct sockaddr_in *)address)->sin_addr, ip, sizeof(ip));
    else if (family == AF_INET6) inet_ntop(AF_INET6, &((const struct sockaddr_in6 *)address)->sin6_addr, ip, sizeof(ip));
    snprintf(out, room, family == AF_INET6 ? "[%s]:%d" : "%s:%d", ip, port);
#endif
}

static JABU_NET_INFO *jabu_net_find(const char *host, int64_t port, int type, bool passive) {
    char service[16];
    snprintf(service, sizeof(service), "%d", (int)port);
    JABU_NET_INFO hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = type;
    hints.ai_flags = passive ? 1 : 0;   /* AI_PASSIVE */
    if (passive && host[0] == '\0') hints.ai_family = 2;   /* every IPv4 address; "::" for IPv6 */
#ifdef _WIN32
    JabuNetInfo *found = NULL;
    int failure = jabu_net_api.getaddrinfo(host[0] ? host : NULL, service, &hints, &found);
#else
    JABU_NET_INFO *found = NULL;
    int failure = getaddrinfo(host[0] ? host : NULL, service, &hints, &found);
#endif
    if (failure != 0 || found == NULL) {
        jabu_std_fail(jabu_concat_n(3, "could not find '", host, "' (is the name right? is there internet?)"));
        return NULL;
    }
    return found;
}

static void jabu_net_free_found(JABU_NET_INFO *found) {
#ifdef _WIN32
    jabu_net_api.freeaddrinfo(found);
#else
    freeaddrinfo(found);
#endif
}

/* TLS over a connection that is already open: right away, or after a protocol asked for it
 * (PostgreSQL, MySQL and SMTP start in the clear and upgrade). */
static bool jabu_net_secure(JabuNetConn *c, const char *host, bool verify) {
    if (!jabu_net_tls_load()) {
        jabu_std_fail(jabu_net_no_tls());
        return false;
    }
#ifndef _WIN32
    c->ssl = jabu_net_tls.ssl_new(jabu_net_tls.context);
    jabu_net_tls.set_fd(c->ssl, c->socket);
    jabu_net_tls.control(c->ssl, 55, 0, (void *)host);   /* SNI */
    if (verify) {
        jabu_net_tls.set_host(c->ssl, host);
    } else {
        /* encrypted, but whoever answers is accepted: only for servers with their own
           certificate, like a database on the same network */
        jabu_net_tls.ssl_verify(c->ssl, 0, NULL);
    }
    if (jabu_net_tls.connect(c->ssl) != 1) {
        long result = jabu_net_tls.verify_result(c->ssl);
        jabu_net_tls.free(c->ssl);
        c->ssl = NULL;
        jabu_std_fail(result != 0 ? jabu_concat_n(3, "the certificate of ", host, " is not valid")
                                  : jabu_concat("could not open a secure connection to ", host));
        return false;
    }
    return true;
#else
    const char *problem = "could not open a secure connection";
    c->ssl = jabu_win_handshake(c->socket, host, verify, &problem);
    if (c->ssl == NULL) {
        jabu_std_fail(strcmp(problem, "certificate") == 0 ? jabu_concat_n(3, "the certificate of ", host, " is not valid")
                                                          : jabu_concat_n(3, problem, " to ", host));
        return false;
    }
    return true;
#endif
}

static int64_t jabu_std__net__connect_raw(const char *host, int64_t port, int64_t timeout, bool tls, bool verify) {
    jabu_std_ok();
    if (!jabu_net_start()) {
        jabu_std_fail("could not start the network");
        return 0;
    }
    JABU_NET_INFO *found = jabu_net_find(host, port, 1, false);
    if (found == NULL) return 0;
    JabuNetSocket s = JABU_NET_BAD;
    const char *problem = "refused the connection (is the server on? is the port right?)";
    for (JABU_NET_INFO *at = found; at != NULL && s == JABU_NET_BAD; at = at->ai_next) {
        s = jabu_net_socket(at->ai_family, at->ai_socktype, at->ai_protocol);
        if (s == JABU_NET_BAD) continue;
        jabu_net_blocking(s, false);
#ifdef _WIN32
        jabu_net_api.connect(s, at->ai_addr, (int)at->ai_addrlen);
#else
        connect(s, at->ai_addr, at->ai_addrlen);
#endif
        int ready = jabu_net_ready(s, true, timeout);
        int failure = 0;
        int size = sizeof(failure);
#ifdef _WIN32
        jabu_net_api.getsockopt(s, JABU_NET_SOL, JABU_NET_ERROR, (char *)&failure, &size);
#else
        getsockopt(s, JABU_NET_SOL, JABU_NET_ERROR, &failure, (socklen_t *)&size);
#endif
        if (ready <= 0 || failure != 0) {
            if (ready == 0) problem = "did not answer in time";
            jabu_net_close(s);
            s = JABU_NET_BAD;
            continue;
        }
        jabu_net_blocking(s, true);
    }
    jabu_net_free_found(found);
    if (s == JABU_NET_BAD) {
        jabu_std_fail(jabu_concat_n(5, host, ":", jabu_int_str(port), " ", problem));
        return 0;
    }
#ifndef _WIN32
    int yes = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));   /* small messages go out at once */
#endif
    int64_t id;
    JabuNetConn *c = jabu_net_new(JABU_NET_TCP, s, &id);
    if (c == NULL) return 0;
    snprintf(c->peer, sizeof(c->peer), "%s:%d", host, (int)port);
    if (tls && !jabu_net_secure(c, host, verify)) {
        jabu_net_close(s);
        c->kind = 0;
        return 0;
    }
    return id;
}

static void jabu_std__net__start_tls_raw(int64_t id, const char *host, bool verify) {
    jabu_std_ok();
    JabuNetConn *c = jabu_net_get(id);
    if (c == NULL) return;
    if (c->ssl != NULL) return;
    jabu_net_secure(c, host, verify);
}

static bool jabu_std__net__is_tls_raw(int64_t id) {
    JabuNetConn *c = jabu_net_get(id);
    return c != NULL && c->ssl != NULL;
}

static void jabu_std__net__write_raw(int64_t id, int64_t data) {
    jabu_std_ok();
    JabuNetConn *c = jabu_net_get(id);
    if (c == NULL) return;
    JabuBytes *b = jabu_bytes(data);
    const unsigned char *at = b->data;
    int64_t left = b->length;
    while (left > 0) {
        int chunk = left > 0x40000000 ? 0x40000000 : (int)left;
#ifndef _WIN32
        int sent = c->ssl != NULL ? jabu_net_tls.write(c->ssl, at, chunk) : jabu_net_send(c->socket, at, chunk);
#else
        int sent = c->ssl != NULL ? jabu_win_tls_write(c->socket, c->ssl, at, chunk) : jabu_net_send(c->socket, at, chunk);
#endif
        if (sent <= 0) {
            jabu_std_fail("the connection was closed by the other side");
            return;
        }
        at += sent;
        left -= sent;
    }
}

/* Reads what has arrived, up to max bytes, waiting at most timeout ms (-1: forever).
 * Gives how many were added to data; 0 means the other side closed. A timeout is an error. */
static int64_t jabu_std__net__read_raw(int64_t id, int64_t data, int64_t max, int64_t timeout) {
    jabu_std_ok();
    JabuNetConn *c = jabu_net_get(id);
    if (c == NULL) return 0;
    if (max <= 0) max = 65536;
    bool waiting = true;
#ifndef _WIN32
    if (c->ssl != NULL && jabu_net_tls.pending(c->ssl) > 0) waiting = false;
#else
    /* Schannel waits by itself, with the same timeout, while it decrypts */
    if (c->ssl != NULL) waiting = false;
#endif
    if (waiting) {
        int ready = jabu_net_ready(c->socket, false, timeout);
        if (ready == 0) {
            jabu_std_fail("timed out waiting for data");
            return 0;
        }
        if (ready < 0) {
            jabu_std_fail("the connection broke");
            return 0;
        }
    }
    JabuBytes *b = jabu_bytes(data);
    unsigned char *at = jabu_bytes_room(b, max);
#ifndef _WIN32
    int got = c->ssl != NULL ? jabu_net_tls.read(c->ssl, at, (int)max) : jabu_net_recv(c->socket, at, max);
#else
    int got = c->ssl != NULL ? jabu_win_tls_read(c->socket, c->ssl, at, max, timeout) : jabu_net_recv(c->socket, at, max);
    if (got == -2) {
        b->length -= max;
        jabu_std_fail("timed out waiting for data");
        return 0;
    }
#endif
    if (got < 0) got = 0;
    b->length -= max - got;
    return got;
}

static int64_t jabu_std__net__listen_raw(const char *host, int64_t port, bool udp) {
    jabu_std_ok();
    if (!jabu_net_start()) {
        jabu_std_fail("could not start the network");
        return 0;
    }
    JABU_NET_INFO *found = jabu_net_find(host, port, udp ? 2 : 1, true);
    if (found == NULL) return 0;
    JabuNetSocket s = jabu_net_socket(found->ai_family, found->ai_socktype, found->ai_protocol);
    if (s == JABU_NET_BAD) {
        jabu_net_free_found(found);
        jabu_std_fail("could not create a socket");
        return 0;
    }
    int yes = 1;
#ifdef _WIN32
    jabu_net_api.setsockopt(s, JABU_NET_SOL, JABU_NET_REUSE, (const char *)&yes, sizeof(yes));
    int bound = jabu_net_api.bind(s, found->ai_addr, (int)found->ai_addrlen);
    int listening = udp || bound != 0 ? 0 : jabu_net_api.listen(s, 128);
#else
    setsockopt(s, JABU_NET_SOL, JABU_NET_REUSE, &yes, sizeof(yes));
    int bound = bind(s, found->ai_addr, found->ai_addrlen);
    int listening = udp || bound != 0 ? 0 : listen(s, 128);
#endif
    jabu_net_free_found(found);
    if (bound != 0 || listening != 0) {
        jabu_net_close(s);
        jabu_std_fail(jabu_concat_n(3, "could not use port ", jabu_int_str(port), " (is something else using it?)"));
        return 0;
    }
    int64_t id;
    if (jabu_net_new(udp ? JABU_NET_UDP : JABU_NET_LISTEN, s, &id) == NULL) return 0;
    return id;
}

/* The next client, or 0 when none came within timeout ms. */
static int64_t jabu_std__net__accept_raw(int64_t id, int64_t timeout) {
    jabu_std_ok();
    JabuNetConn *c = jabu_net_get(id);
    if (c == NULL) return 0;
    int ready = jabu_net_ready(c->socket, false, timeout);
    if (ready <= 0) return 0;
    unsigned char address[128];
    int size = sizeof(address);
#ifdef _WIN32
    JabuNetSocket s = jabu_net_api.accept(c->socket, address, &size);
#else
    JabuNetSocket s = accept(c->socket, (struct sockaddr *)address, (socklen_t *)&size);
#endif
    if (s == JABU_NET_BAD) return 0;
#ifndef _WIN32
    int yes = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
#endif
    int64_t client;
    JabuNetConn *n = jabu_net_new(JABU_NET_TCP, s, &client);
    if (n == NULL) return 0;
    jabu_net_name(address, n->peer, sizeof(n->peer));
    return client;
}

static const char *jabu_std__net__peer_raw(int64_t id) {
    JabuNetConn *c = jabu_net_get(id);
    return c == NULL ? "" : jabu_concat(c->peer, "");
}

static void jabu_std__net__send_to_raw(int64_t id, const char *host, int64_t port, int64_t data) {
    jabu_std_ok();
    JabuNetConn *c = jabu_net_get(id);
    if (c == NULL) return;
    JABU_NET_INFO *found = jabu_net_find(host, port, 2, false);
    if (found == NULL) return;
    JabuBytes *b = jabu_bytes(data);
    JABU_NET_INFO *at = found;
#ifndef _WIN32
    /* the address must be of the same family as the socket */
    struct sockaddr_storage mine;
    socklen_t mine_size = sizeof(mine);
    getsockname(c->socket, (struct sockaddr *)&mine, &mine_size);
    for (JABU_NET_INFO *f = found; f != NULL; f = f->ai_next) {
        if (f->ai_family == mine.ss_family) { at = f; break; }
    }
    long sent = sendto(c->socket, b->data, (size_t)b->length, MSG_NOSIGNAL, at->ai_addr, at->ai_addrlen);
#else
    long sent = jabu_net_api.sendto(c->socket, (const char *)b->data, (int)b->length, 0, at->ai_addr, (int)at->ai_addrlen);
#endif
    jabu_net_free_found(found);
    if (sent < 0) jabu_std_fail(jabu_concat_n(3, "could not send to ", host, jabu_std_reason()));
}

/* One packet, added to data. Gives its size; the sender is in from_host_raw and from_port_raw. */
static int64_t jabu_std__net__receive_from_raw(int64_t id, int64_t data, int64_t timeout) {
    jabu_std_ok();
    JabuNetConn *c = jabu_net_get(id);
    if (c == NULL) return 0;
    int ready = jabu_net_ready(c->socket, false, timeout);
    if (ready <= 0) {
        jabu_std_fail(ready == 0 ? "timed out waiting for a packet" : "the socket broke");
        return 0;
    }
    JabuBytes *b = jabu_bytes(data);
    unsigned char *at = jabu_bytes_room(b, 65536);
    unsigned char address[128];
    int size = sizeof(address);
#ifdef _WIN32
    int got = jabu_net_api.recvfrom(c->socket, (char *)at, 65536, 0, address, &size);
#else
    int got = (int)recvfrom(c->socket, at, 65536, 0, (struct sockaddr *)address, (socklen_t *)&size);
#endif
    if (got < 0) got = 0;
    b->length -= 65536 - got;
    char name[80];
    jabu_net_name(address, name, sizeof(name));
    char *colon = strrchr(name, ':');
    jabu_net_from_port = colon != NULL ? atoi(colon + 1) : 0;
    if (colon != NULL) *colon = '\0';
    char *host = name;
    if (host[0] == '[') {
        host++;
        host[strlen(host) - 1] = '\0';
    }
    snprintf(jabu_net_from_host, sizeof(jabu_net_from_host), "%s", host);
    return got;
}
static const char *jabu_std__net__from_host_raw(void) { return jabu_concat(jabu_net_from_host, ""); }
static int64_t jabu_std__net__from_port_raw(void) { return jabu_net_from_port; }

/* Which of these connections has something to read (or a client waiting, for a server):
 * the position in the list, or -1 when none did within timeout ms. */
static int64_t jabu_std__net__wait_raw(int64_t block, int64_t count, int64_t timeout) {
    jabu_std_ok();
    const int64_t *ids = (const int64_t *)(intptr_t)block;
    for (int64_t i = 0; i < count; i++) {
        JabuNetConn *c = jabu_net_get(ids[i]);
        if (c == NULL) return -1;
#ifndef _WIN32
        if (c->ssl != NULL && jabu_net_tls.pending(c->ssl) > 0) return i;
#else
        if (c->ssl != NULL && jabu_win_tls_pending(c->ssl)) return i;
#endif
    }
#ifdef _WIN32
    if (count > 64) {
        jabu_std_fail("on Windows, wait takes at most 64 connections at a time");
        return -1;
    }
    JabuNetSet set = { 0, { 0 } };
    for (int64_t i = 0; i < count; i++) set.items[set.count++] = jabu_net_list[ids[i] - 1].socket;
    JabuNetTime time = { (long)(timeout / 1000), (long)(timeout % 1000) * 1000 };
    int n = jabu_net_api.select(0, &set, NULL, NULL, timeout < 0 ? NULL : &time);
    if (n <= 0) return -1;
    for (int64_t i = 0; i < count; i++) {
        for (unsigned int k = 0; k < set.count; k++) {
            if (set.items[k] == jabu_net_list[ids[i] - 1].socket) return i;
        }
    }
    return -1;
#else
    struct pollfd fds[JABU_NET_MAX];
    if (count > JABU_NET_MAX) count = JABU_NET_MAX;
    for (int64_t i = 0; i < count; i++) {
        fds[i].fd = jabu_net_list[ids[i] - 1].socket;
        fds[i].events = POLLIN;
        fds[i].revents = 0;
    }
    int n = poll(fds, (nfds_t)count, timeout < 0 ? -1 : (int)timeout);
    if (n <= 0) return -1;
    for (int64_t i = 0; i < count; i++) {
        if (fds[i].revents != 0) return i;
    }
    return -1;
#endif
}

static int64_t jabu_std__net__ids_raw(int64_t count) { return (int64_t)(intptr_t)jabu_alloc((size_t)(count > 0 ? count : 1) * 8); }
static void jabu_std__net__id_set_raw(int64_t block, int64_t at, int64_t value) { ((int64_t *)(intptr_t)block)[at] = value; }

static void jabu_std__net__close_raw(int64_t id) {
    if (id < 1 || id > JABU_NET_MAX || jabu_net_list[id - 1].kind == 0) return;
    JabuNetConn *c = &jabu_net_list[id - 1];
#ifndef _WIN32
    if (c->ssl != NULL) {
        jabu_net_tls.shutdown(c->ssl);
        jabu_net_tls.free(c->ssl);
    }
#else
    if (c->ssl != NULL) jabu_win_tls_free(c->ssl);
#endif
    jabu_net_close(c->socket);
    c->kind = 0;
}
