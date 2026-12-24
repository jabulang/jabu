/* std/bytes: a growable block of bytes, for files and network protocols.
 * The Jabu value holds the address of a small header; the header points to the bytes.
 * The header is scanned by the collector, so the bytes stay alive while the value does. */
#ifndef JABU_RUNTIME
#include "../editor.h"
#include "../gc.c"
#include "../text.c"
#include "core.c"
#endif

JABU_STD_ERRORS(bytes)

typedef struct {
    unsigned char *data;
    int64_t length;
    int64_t capacity;
} JabuBytes;

static JabuBytes *jabu_bytes(int64_t id) { return (JabuBytes *)(intptr_t)id; }

static int64_t jabu_std__bytes__new_raw(int64_t capacity) {
    JabuBytes *b = (JabuBytes *)jabu_gc_alloc(sizeof(JabuBytes));
    b->capacity = capacity > 16 ? capacity : 16;
    b->data = (unsigned char *)jabu_alloc((size_t)b->capacity);
    b->length = 0;
    return (int64_t)(intptr_t)b;
}

/* Room for n more bytes. Grows by half again, so adding one byte at a time stays fast. */
static unsigned char *jabu_bytes_room(JabuBytes *b, int64_t n) {
    if (b->length + n > b->capacity) {
        int64_t capacity = b->capacity + b->capacity / 2;
        if (capacity < b->length + n) capacity = b->length + n;
        unsigned char *bigger = (unsigned char *)jabu_alloc((size_t)capacity);
        memcpy(bigger, b->data, (size_t)b->length);
        b->data = bigger;
        b->capacity = capacity;
    }
    unsigned char *at = b->data + b->length;
    b->length += n;
    return at;
}

/* Adds a number of size bytes (1, 2, 4 or 8), big endian (network order) or little endian. */
static void jabu_std__bytes__add_raw(int64_t id, int64_t value, int64_t size, bool little) {
    unsigned char *at = jabu_bytes_room(jabu_bytes(id), size);
    for (int64_t i = 0; i < size; i++) {
        int shift = (int)(8 * (little ? i : size - 1 - i));
        at[i] = (unsigned char)((uint64_t)value >> shift);
    }
}

static void jabu_std__bytes__add_text_raw(int64_t id, const char *text) {
    size_t n = strlen(text);
    memcpy(jabu_bytes_room(jabu_bytes(id), (int64_t)n), text, n);
}

static void jabu_std__bytes__add_bytes_raw(int64_t id, int64_t other, int64_t from, int64_t count) {
    JabuBytes *o = jabu_bytes(other);
    if (from < 0) from = 0;
    if (from > o->length) from = o->length;
    if (count < 0 || from + count > o->length) count = o->length - from;
    unsigned char *at = jabu_bytes_room(jabu_bytes(id), count);
    memcpy(at, jabu_bytes(other)->data + from, (size_t)count);
}

static int64_t jabu_std__bytes__length_raw(int64_t id) { return jabu_bytes(id)->length; }

/* A number read at a position; -1 marks a read past the end, checked on the Jabu side. */
static int64_t jabu_std__bytes__get_raw(int64_t id, int64_t at, int64_t size, bool little, bool sign) {
    JabuBytes *b = jabu_bytes(id);
    jabu_std_ok();
    if (at < 0 || at + size > b->length) {
        jabu_std_fail(jabu_concat_n(4, "position ", jabu_int_str(at), " is past the end: there are ", jabu_int_str(b->length)));
        return 0;
    }
    uint64_t v = 0;
    for (int64_t i = 0; i < size; i++) {
        int shift = (int)(8 * (little ? i : size - 1 - i));
        v |= (uint64_t)b->data[at + i] << shift;
    }
    if (sign && size < 8 && (v >> (8 * size - 1)) & 1) v |= ~(uint64_t)0 << (8 * size);
    return (int64_t)v;
}

static void jabu_std__bytes__set_raw(int64_t id, int64_t at, int64_t value) {
    JabuBytes *b = jabu_bytes(id);
    jabu_std_ok();
    if (at < 0 || at >= b->length) {
        jabu_std_fail(jabu_concat_n(4, "position ", jabu_int_str(at), " is past the end: there are ", jabu_int_str(b->length)));
        return;
    }
    b->data[at] = (unsigned char)value;
}

/* The bytes as text. A zero byte would end the text early, so it is refused. */
static const char *jabu_std__bytes__text_raw(int64_t id, int64_t from, int64_t count) {
    JabuBytes *b = jabu_bytes(id);
    jabu_std_ok();
    if (from < 0) from = 0;
    if (from > b->length) from = b->length;
    if (count < 0 || from + count > b->length) count = b->length - from;
    if (memchr(b->data + from, 0, (size_t)count) != NULL) {
        jabu_std_fail("these bytes have a zero byte, which a text can't hold: read them as numbers");
        return "";
    }
    char *text = jabu_alloc((size_t)count + 1);
    memcpy(text, b->data + from, (size_t)count);
    text[count] = '\0';
    return text;
}

/* Where a sequence starts, from a position, or -1. */
static int64_t jabu_std__bytes__find_raw(int64_t id, int64_t other, int64_t from) {
    JabuBytes *b = jabu_bytes(id), *o = jabu_bytes(other);
    if (from < 0) from = 0;
    if (o->length == 0) return from <= b->length ? from : -1;
    for (int64_t i = from; i + o->length <= b->length; i++) {
        if (b->data[i] == o->data[0] && memcmp(b->data + i, o->data, (size_t)o->length) == 0) return i;
    }
    return -1;
}

/* Takes the first count bytes out, keeping the rest: for a buffer that keeps receiving. */
static void jabu_std__bytes__drop_raw(int64_t id, int64_t count) {
    JabuBytes *b = jabu_bytes(id);
    if (count <= 0) return;
    if (count >= b->length) { b->length = 0; return; }
    memmove(b->data, b->data + count, (size_t)(b->length - count));
    b->length -= count;
}

static void jabu_std__bytes__clear_raw(int64_t id) { jabu_bytes(id)->length = 0; }

static bool jabu_std__bytes__equal_raw(int64_t a, int64_t b) {
    JabuBytes *x = jabu_bytes(a), *y = jabu_bytes(b);
    return x->length == y->length && memcmp(x->data, y->data, (size_t)x->length) == 0;
}

static const char *jabu_std__bytes__hex_raw(int64_t id) {
    JabuBytes *b = jabu_bytes(id);
    static const char digits[] = "0123456789abcdef";
    char *text = jabu_alloc((size_t)b->length * 2 + 1);
    for (int64_t i = 0; i < b->length; i++) {
        text[i * 2] = digits[b->data[i] >> 4];
        text[i * 2 + 1] = digits[b->data[i] & 15];
    }
    text[b->length * 2] = '\0';
    return text;
}

static const char *jabu_std__bytes__base64_raw(int64_t id) {
    JabuBytes *b = jabu_bytes(id);
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *text = jabu_alloc((size_t)(b->length + 2) / 3 * 4 + 1);
    int64_t n = 0;
    for (int64_t i = 0; i < b->length; i += 3) {
        uint32_t v = (uint32_t)b->data[i] << 16;
        if (i + 1 < b->length) v |= (uint32_t)b->data[i + 1] << 8;
        if (i + 2 < b->length) v |= b->data[i + 2];
        text[n++] = table[(v >> 18) & 63];
        text[n++] = table[(v >> 12) & 63];
        text[n++] = i + 1 < b->length ? table[(v >> 6) & 63] : '=';
        text[n++] = i + 2 < b->length ? table[v & 63] : '=';
    }
    text[n] = '\0';
    return text;
}

static int64_t jabu_std__bytes__from_base64_raw(const char *text) {
    jabu_std_ok();
    int64_t id = jabu_std__bytes__new_raw((int64_t)strlen(text) / 4 * 3 + 3);
    uint32_t v = 0;
    int bits = 0;
    for (const char *p = text; *p != '\0'; p++) {
        int c = *p;
        int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
              : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
        if (c == '=' || c == '\n' || c == '\r' || c == ' ') continue;
        if (d < 0) {
            jabu_std_fail("this is not base64");
            return id;
        }
        v = (v << 6) | (uint32_t)d;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            *jabu_bytes_room(jabu_bytes(id), 1) = (unsigned char)(v >> bits);
        }
    }
    return id;
}

/* New bytes, each one a ^ b, as long as the shorter of the two. */
static int64_t jabu_std__bytes__xor_raw(int64_t a, int64_t b) {
    JabuBytes *x = jabu_bytes(a), *y = jabu_bytes(b);
    int64_t n = x->length < y->length ? x->length : y->length;
    int64_t id = jabu_std__bytes__new_raw(n);
    unsigned char *out = jabu_bytes_room(jabu_bytes(id), n);
    for (int64_t i = 0; i < n; i++) out[i] = x->data[i] ^ y->data[i];
    return id;
}
