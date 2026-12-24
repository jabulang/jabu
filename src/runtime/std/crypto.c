/* std/crypto: hashes, HMAC, base64, hex, secure random numbers, UUIDs and
   Ed25519 signatures, all written here in plain C: nothing to install. */
#ifndef JABU_RUNTIME
#include "../editor.h"
#include "../gc.c"
#include "../text.c"
#include "core.c"
#include "bytes.c"
#endif

#include <stdio.h>

JABU_STD_ERRORS(crypto)

typedef unsigned char jabu_u8;

/* Hex */

static const char *jabu_crypto_hex(const jabu_u8 *bytes, size_t size) {
    static const char digits[] = "0123456789abcdef";
    char *text = jabu_alloc(size * 2 + 1);
    for (size_t i = 0; i < size; i++) {
        text[2 * i] = digits[bytes[i] >> 4];
        text[2 * i + 1] = digits[bytes[i] & 15];
    }
    text[size * 2] = '\0';
    return text;
}

static int jabu_crypto_hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* "a1b2" into bytes; 0 if it is not hex of that many bytes. */
static int jabu_crypto_unhex(const char *text, jabu_u8 *out, size_t size) {
    if (strlen(text) != size * 2) return 0;
    for (size_t i = 0; i < size; i++) {
        int high = jabu_crypto_hex_digit(text[2 * i]);
        int low = jabu_crypto_hex_digit(text[2 * i + 1]);
        if (high < 0 || low < 0) return 0;
        out[i] = (jabu_u8)(high * 16 + low);
    }
    return 1;
}

/* SHA-256 */

typedef struct {
    uint32_t state[8];
    uint64_t length;
    jabu_u8 block[64];
    size_t used;
} JabuSha256;

static const uint32_t jabu_sha256_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define JABU_ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define JABU_ROL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void jabu_sha256_block(JabuSha256 *h, const jabu_u8 *p) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = JABU_ROR32(w[i - 15], 7) ^ JABU_ROR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = JABU_ROR32(w[i - 2], 17) ^ JABU_ROR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h->state[0], b = h->state[1], c = h->state[2], d = h->state[3];
    uint32_t e = h->state[4], f = h->state[5], g = h->state[6], k = h->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = k + (JABU_ROR32(e, 6) ^ JABU_ROR32(e, 11) ^ JABU_ROR32(e, 25)) + ((e & f) ^ (~e & g)) + jabu_sha256_k[i] + w[i];
        uint32_t t2 = (JABU_ROR32(a, 2) ^ JABU_ROR32(a, 13) ^ JABU_ROR32(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h->state[0] += a; h->state[1] += b; h->state[2] += c; h->state[3] += d;
    h->state[4] += e; h->state[5] += f; h->state[6] += g; h->state[7] += k;
}

static void jabu_sha256_start(JabuSha256 *h) {
    static const uint32_t first[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy(h->state, first, sizeof(first));
    h->length = 0;
    h->used = 0;
}

static void jabu_sha256_add(JabuSha256 *h, const jabu_u8 *data, size_t size) {
    h->length += size;
    while (size > 0) {
        size_t take = 64 - h->used < size ? 64 - h->used : size;
        memcpy(h->block + h->used, data, take);
        h->used += take;
        data += take;
        size -= take;
        if (h->used == 64) {
            jabu_sha256_block(h, h->block);
            h->used = 0;
        }
    }
}

static void jabu_sha256_end(JabuSha256 *h, jabu_u8 out[32]) {
    uint64_t bits = h->length * 8;
    jabu_u8 pad = 0x80;
    jabu_sha256_add(h, &pad, 1);
    pad = 0;
    while (h->used != 56) jabu_sha256_add(h, &pad, 1);
    jabu_u8 size[8];
    for (int i = 0; i < 8; i++) size[i] = (jabu_u8)(bits >> (56 - 8 * i));
    jabu_sha256_add(h, size, 8);
    for (int i = 0; i < 8; i++) {
        out[4 * i] = (jabu_u8)(h->state[i] >> 24);
        out[4 * i + 1] = (jabu_u8)(h->state[i] >> 16);
        out[4 * i + 2] = (jabu_u8)(h->state[i] >> 8);
        out[4 * i + 3] = (jabu_u8)h->state[i];
    }
}

/* SHA-512 */

typedef struct {
    uint64_t state[8];
    uint64_t length;
    jabu_u8 block[128];
    size_t used;
} JabuSha512;

static const uint64_t jabu_sha512_k[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL,
    0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL, 0xd807aa98a3030242ULL, 0x12835b0145706fbeULL,
    0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL, 0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL,
    0xc19bf174cf692694ULL, 0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL, 0x983e5152ee66dfabULL,
    0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL,
    0x06ca6351e003826fULL, 0x142929670a0e6e70ULL, 0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL,
    0x53380d139d95b3dfULL, 0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL,
    0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL, 0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL,
    0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL,
    0x682e6ff3d6b2b8a3ULL, 0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL, 0xca273eceea26619cULL,
    0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL,
    0x113f9804bef90daeULL, 0x1b710b35131c471bULL, 0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL,
    0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL,
};

#define JABU_ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

static void jabu_sha512_block(JabuSha512 *h, const jabu_u8 *p) {
    uint64_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = 0;
        for (int j = 0; j < 8; j++) w[i] = w[i] << 8 | p[8 * i + j];
    }
    for (int i = 16; i < 80; i++) {
        uint64_t s0 = JABU_ROR64(w[i - 15], 1) ^ JABU_ROR64(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = JABU_ROR64(w[i - 2], 19) ^ JABU_ROR64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint64_t a = h->state[0], b = h->state[1], c = h->state[2], d = h->state[3];
    uint64_t e = h->state[4], f = h->state[5], g = h->state[6], k = h->state[7];
    for (int i = 0; i < 80; i++) {
        uint64_t t1 = k + (JABU_ROR64(e, 14) ^ JABU_ROR64(e, 18) ^ JABU_ROR64(e, 41)) + ((e & f) ^ (~e & g)) + jabu_sha512_k[i] + w[i];
        uint64_t t2 = (JABU_ROR64(a, 28) ^ JABU_ROR64(a, 34) ^ JABU_ROR64(a, 39)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h->state[0] += a; h->state[1] += b; h->state[2] += c; h->state[3] += d;
    h->state[4] += e; h->state[5] += f; h->state[6] += g; h->state[7] += k;
}

static void jabu_sha512_start(JabuSha512 *h) {
    static const uint64_t first[8] = {
        0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
        0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL,
    };
    memcpy(h->state, first, sizeof(first));
    h->length = 0;
    h->used = 0;
}

static void jabu_sha512_add(JabuSha512 *h, const jabu_u8 *data, size_t size) {
    h->length += size;
    while (size > 0) {
        size_t take = 128 - h->used < size ? 128 - h->used : size;
        memcpy(h->block + h->used, data, take);
        h->used += take;
        data += take;
        size -= take;
        if (h->used == 128) {
            jabu_sha512_block(h, h->block);
            h->used = 0;
        }
    }
}

static void jabu_sha512_end(JabuSha512 *h, jabu_u8 out[64]) {
    uint64_t bits = h->length * 8;
    jabu_u8 pad = 0x80;
    jabu_sha512_add(h, &pad, 1);
    pad = 0;
    while (h->used != 112) jabu_sha512_add(h, &pad, 1);
    jabu_u8 size[16] = { 0 };
    for (int i = 0; i < 8; i++) size[8 + i] = (jabu_u8)(bits >> (56 - 8 * i));
    jabu_sha512_add(h, size, 16);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) out[8 * i + j] = (jabu_u8)(h->state[i] >> (56 - 8 * j));
    }
}

/* SHA-1 and MD5: old and broken for security, but still asked for by APIs and checksums. */

typedef struct {
    uint32_t state[5];
    uint64_t length;
    jabu_u8 block[64];
    size_t used;
} JabuSha1;

static void jabu_sha1_block(JabuSha1 *h, const jabu_u8 *p) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    }
    for (int i = 16; i < 80; i++) w[i] = JABU_ROL32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h->state[0], b = h->state[1], c = h->state[2], d = h->state[3], e = h->state[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
        else { f = b ^ c ^ d; k = 0xca62c1d6; }
        uint32_t t = JABU_ROL32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = JABU_ROL32(b, 30); b = a; a = t;
    }
    h->state[0] += a; h->state[1] += b; h->state[2] += c; h->state[3] += d; h->state[4] += e;
}

static void jabu_sha1(const jabu_u8 *data, size_t size, jabu_u8 out[20]) {
    JabuSha1 h = { { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 }, 0, { 0 }, 0 };
    jabu_u8 tail[128] = { 0 };
    size_t whole = size - size % 64;
    for (size_t i = 0; i < whole; i += 64) jabu_sha1_block(&h, data + i);
    size_t rest = size - whole;
    memcpy(tail, data + whole, rest);
    tail[rest] = 0x80;
    size_t end = rest < 56 ? 64 : 128;
    uint64_t bits = (uint64_t)size * 8;
    for (int i = 0; i < 8; i++) tail[end - 1 - i] = (jabu_u8)(bits >> (8 * i));
    jabu_sha1_block(&h, tail);
    if (end == 128) jabu_sha1_block(&h, tail + 64);
    for (int i = 0; i < 5; i++) {
        out[4 * i] = (jabu_u8)(h.state[i] >> 24);
        out[4 * i + 1] = (jabu_u8)(h.state[i] >> 16);
        out[4 * i + 2] = (jabu_u8)(h.state[i] >> 8);
        out[4 * i + 3] = (jabu_u8)h.state[i];
    }
}

static void jabu_md5_block(uint32_t state[4], const jabu_u8 *p) {
    static const uint32_t k[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
    };
    static const int r[64] = {
        7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
        4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
    };
    uint32_t w[16];
    for (int i = 0; i < 16; i++) {
        w[i] = (uint32_t)p[4 * i] | (uint32_t)p[4 * i + 1] << 8 | (uint32_t)p[4 * i + 2] << 16 | (uint32_t)p[4 * i + 3] << 24;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f;
        int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) % 16; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) % 16; }
        else { f = c ^ (b | ~d); g = (7 * i) % 16; }
        uint32_t t = d;
        d = c;
        c = b;
        b = b + JABU_ROL32(a + f + k[i] + w[g], r[i]);
        a = t;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
}

static void jabu_md5(const jabu_u8 *data, size_t size, jabu_u8 out[16]) {
    uint32_t state[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
    jabu_u8 tail[128] = { 0 };
    size_t whole = size - size % 64;
    for (size_t i = 0; i < whole; i += 64) jabu_md5_block(state, data + i);
    size_t rest = size - whole;
    memcpy(tail, data + whole, rest);
    tail[rest] = 0x80;
    size_t end = rest < 56 ? 64 : 128;
    uint64_t bits = (uint64_t)size * 8;
    for (int i = 0; i < 8; i++) tail[end - 8 + i] = (jabu_u8)(bits >> (8 * i));
    jabu_md5_block(state, tail);
    if (end == 128) jabu_md5_block(state, tail + 64);
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) out[4 * i + j] = (jabu_u8)(state[i] >> (8 * j));
    }
}

/* One function for every hash: kind 1 = sha256, 2 = sha512, 3 = sha1, 4 = md5. Gives the size. */
static size_t jabu_crypto_digest(int kind, const jabu_u8 *data, size_t size, jabu_u8 out[64]) {
    if (kind == 1) {
        JabuSha256 h;
        jabu_sha256_start(&h);
        jabu_sha256_add(&h, data, size);
        jabu_sha256_end(&h, out);
        return 32;
    }
    if (kind == 2) {
        JabuSha512 h;
        jabu_sha512_start(&h);
        jabu_sha512_add(&h, data, size);
        jabu_sha512_end(&h, out);
        return 64;
    }
    if (kind == 3) {
        jabu_sha1(data, size, out);
        return 20;
    }
    jabu_md5(data, size, out);
    return 16;
}

static const char *jabu_std__crypto__hash(int64_t kind, const char *text) {
    jabu_u8 out[64];
    size_t size = jabu_crypto_digest((int)kind, (const jabu_u8 *)text, strlen(text), out);
    return jabu_crypto_hex(out, size);
}

/* HMAC (RFC 2104): a hash that only who knows the key can make. */
/* HMAC over bytes of any kind (zero bytes too). Gives the size of the result in out. */
static size_t jabu_crypto_hmac(int kind, const jabu_u8 *key, size_t key_size, const jabu_u8 *text, size_t text_size, jabu_u8 out[64]) {
    size_t block = kind == 2 ? 128 : 64;
    jabu_u8 key_block[128] = { 0 };
    if (key_size > block) {
        jabu_crypto_digest(kind, key, key_size, key_block);
    } else {
        memcpy(key_block, key, key_size);
    }
    jabu_u8 *inner = malloc(block + text_size);
    if (inner == NULL) return 0;
    for (size_t i = 0; i < block; i++) inner[i] = key_block[i] ^ 0x36;
    memcpy(inner + block, text, text_size);
    jabu_u8 inner_hash[64];
    size_t hash_size = jabu_crypto_digest(kind, inner, block + text_size, inner_hash);
    free(inner);

    jabu_u8 outer[128 + 64];
    for (size_t i = 0; i < block; i++) outer[i] = key_block[i] ^ 0x5c;
    memcpy(outer + block, inner_hash, hash_size);
    jabu_crypto_digest(kind, outer, block + hash_size, out);
    return hash_size;
}

static const char *jabu_std__crypto__hmac(int64_t kind, const char *key, const char *text) {
    jabu_u8 out[64];
    size_t size = jabu_crypto_hmac((int)kind, (const jabu_u8 *)key, strlen(key), (const jabu_u8 *)text, strlen(text), out);
    if (size == 0) return "";
    return jabu_crypto_hex(out, size);
}

static void jabu_crypto_fill(jabu_u8 *out, size_t size);

/* The same over jabu/bytes, for protocols that need the raw result (SCRAM, JWT, signatures). */
static int64_t jabu_crypto_bytes_of(const jabu_u8 *data, size_t size) {
    int64_t id = jabu_std__bytes__new_raw((int64_t)size);
    memcpy(jabu_bytes_room(jabu_bytes(id), (int64_t)size), data, size);
    return id;
}

static int64_t jabu_std__crypto__hash_bytes_raw(int64_t kind, int64_t data) {
    JabuBytes *b = jabu_bytes(data);
    jabu_u8 out[64];
    size_t size = jabu_crypto_digest((int)kind, b->data, (size_t)b->length, out);
    return jabu_crypto_bytes_of(out, size);
}

static int64_t jabu_std__crypto__hmac_bytes_raw(int64_t kind, int64_t key, int64_t data) {
    JabuBytes *k = jabu_bytes(key), *d = jabu_bytes(data);
    jabu_u8 out[64];
    size_t size = jabu_crypto_hmac((int)kind, k->data, (size_t)k->length, d->data, (size_t)d->length, out);
    return jabu_crypto_bytes_of(out, size);
}

/* PBKDF2 (RFC 8018) with HMAC: the slow key from a password that SCRAM logins use.
 * Done in C because it is thousands of HMACs in a row. */
static int64_t jabu_std__crypto__pbkdf2_raw(int64_t kind, int64_t password, int64_t salt, int64_t iterations, int64_t length) {
    jabu_std_ok();
    JabuBytes *p = jabu_bytes(password), *s = jabu_bytes(salt);
    if (iterations < 1 || length < 1 || length > 1024) {
        jabu_std_fail("pbkdf2 needs at least 1 iteration and a length from 1 to 1024");
        return jabu_std__bytes__new_raw(1);
    }
    int64_t id = jabu_std__bytes__new_raw(length);
    jabu_u8 *salted = malloc((size_t)s->length + 4);
    if (salted == NULL) return id;
    memcpy(salted, s->data, (size_t)s->length);
    for (uint32_t block = 1; jabu_bytes(id)->length < length; block++) {
        salted[s->length] = (jabu_u8)(block >> 24);
        salted[s->length + 1] = (jabu_u8)(block >> 16);
        salted[s->length + 2] = (jabu_u8)(block >> 8);
        salted[s->length + 3] = (jabu_u8)block;
        jabu_u8 u[64], t[64];
        size_t size = jabu_crypto_hmac((int)kind, p->data, (size_t)p->length, salted, (size_t)s->length + 4, u);
        memcpy(t, u, size);
        for (int64_t i = 1; i < iterations; i++) {
            jabu_crypto_hmac((int)kind, p->data, (size_t)p->length, u, size, u);
            for (size_t k = 0; k < size; k++) t[k] ^= u[k];
        }
        int64_t take = length - jabu_bytes(id)->length;
        if (take > (int64_t)size) take = (int64_t)size;
        memcpy(jabu_bytes_room(jabu_bytes(id), take), t, (size_t)take);
    }
    free(salted);
    return id;
}

static int64_t jabu_std__crypto__random_bytes_raw(int64_t count) {
    if (count < 0) count = 0;
    jabu_u8 *data = malloc((size_t)count + 1);
    if (data == NULL) return jabu_std__bytes__new_raw(1);
    jabu_crypto_fill(data, (size_t)count);
    int64_t id = jabu_crypto_bytes_of(data, (size_t)count);
    free(data);
    return id;
}

/* Base64 (RFC 4648); url = 1 uses - and _ and leaves out the = at the end. */

static const char *jabu_std__crypto__base64_encode(const char *text, bool url) {
    const char *table = url ? "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"
                            : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const jabu_u8 *p = (const jabu_u8 *)text;
    size_t size = strlen(text);
    char *out = jabu_alloc((size + 2) / 3 * 4 + 1);
    size_t n = 0;
    for (size_t i = 0; i < size; i += 3) {
        uint32_t v = (uint32_t)p[i] << 16;
        if (i + 1 < size) v |= (uint32_t)p[i + 1] << 8;
        if (i + 2 < size) v |= p[i + 2];
        out[n++] = table[(v >> 18) & 63];
        out[n++] = table[(v >> 12) & 63];
        if (i + 1 < size) out[n++] = table[(v >> 6) & 63];
        else if (!url) out[n++] = '=';
        if (i + 2 < size) out[n++] = table[v & 63];
        else if (!url) out[n++] = '=';
    }
    out[n] = '\0';
    return out;
}

static int jabu_base64_value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

/* Reads both kinds of base64, with or without the = at the end. */
static const char *jabu_std__crypto__base64_decode(const char *text) {
    jabu_std_ok();
    size_t size = strlen(text);
    char *out = jabu_alloc(size / 4 * 3 + 4);
    size_t n = 0;
    uint32_t bits = 0;
    int count = 0;
    for (size_t i = 0; i < size; i++) {
        char c = text[i];
        if (c == '=') break;
        if (c == '\n' || c == '\r' || c == ' ') continue;
        int v = jabu_base64_value(c);
        if (v < 0) {
            jabu_std_fail(jabu_concat("this is not base64: it has a '", jabu_concat((char[]){ c, '\0' }, "'")));
            return "";
        }
        bits = bits << 6 | (uint32_t)v;
        count++;
        if (count == 4) {
            out[n++] = (char)(bits >> 16);
            out[n++] = (char)(bits >> 8);
            out[n++] = (char)bits;
            bits = 0;
            count = 0;
        }
    }
    if (count == 1) {
        jabu_std_fail("this is not base64: it ends in the middle of a letter");
        return "";
    }
    if (count == 2) out[n++] = (char)(bits >> 4);
    if (count == 3) {
        out[n++] = (char)(bits >> 10);
        out[n++] = (char)(bits >> 2);
    }
    out[n] = '\0';
    if (strlen(out) != n) {
        jabu_std_fail("the decoded bytes are not text (they have a zero byte), so they can't be a str");
        return "";
    }
    return out;
}

static const char *jabu_std__crypto__hex_encode(const char *text) {
    return jabu_crypto_hex((const jabu_u8 *)text, strlen(text));
}

static const char *jabu_std__crypto__hex_decode(const char *text) {
    jabu_std_ok();
    size_t size = strlen(text);
    if (size % 2 != 0) {
        jabu_std_fail("this is not hex: it has an odd number of digits");
        return "";
    }
    char *out = jabu_alloc(size / 2 + 1);
    if (!jabu_crypto_unhex(text, (jabu_u8 *)out, size / 2)) {
        jabu_std_fail("this is not hex: use only 0-9 and a-f");
        return "";
    }
    out[size / 2] = '\0';
    if (strlen(out) != size / 2) {
        jabu_std_fail("the decoded bytes are not text (they have a zero byte), so they can't be a str");
        return "";
    }
    return out;
}

/* Comparing secrets: always looks at every letter, so the time it takes says nothing. */
static bool jabu_std__crypto__equal_raw(const char *a, const char *b) {
    size_t a_size = strlen(a);
    size_t b_size = strlen(b);
    unsigned char diff = (unsigned char)(a_size != b_size);
    size_t size = a_size > b_size ? a_size : b_size;
    for (size_t i = 0; i < size; i++) {
        unsigned char x = i < a_size ? (unsigned char)a[i] : 0;
        unsigned char y = i < b_size ? (unsigned char)b[i] : 0;
        diff |= (unsigned char)(x ^ y);
    }
    return diff == 0;
}

/* Secure random bytes, from the system */

#ifdef _WIN32
void *LoadLibraryA(const char *name);
typedef void (*JabuWinProc)(void);
JabuWinProc GetProcAddress(void *library, const char *name);

static int jabu_crypto_random(jabu_u8 *out, size_t size) {
    static unsigned char (*generate)(void *, unsigned long) = NULL;
    if (generate == NULL) {
        void *library = LoadLibraryA("advapi32.dll");
        if (library != NULL) generate = (unsigned char (*)(void *, unsigned long))GetProcAddress(library, "SystemFunction036");
    }
    return generate != NULL && generate(out, (unsigned long)size);
}
#else
static int jabu_crypto_random(jabu_u8 *out, size_t size) {
    FILE *source = fopen("/dev/urandom", "rb");
    if (source == NULL) return 0;
    size_t got = fread(out, 1, size, source);
    fclose(source);
    return got == size;
}
#endif

static void jabu_crypto_fill(jabu_u8 *out, size_t size) {
    if (!jabu_crypto_random(out, size)) jabu_panic("crypto: the system gave no random numbers");
}

static const char *jabu_std__crypto__random_hex_raw(int64_t bytes) {
    if (bytes < 1 || bytes > 1024 * 1024) jabu_panic("crypto.random_hex takes from 1 to 1048576 bytes");
    jabu_u8 *buffer = malloc((size_t)bytes);
    if (buffer == NULL) jabu_panic("out of memory");
    jabu_crypto_fill(buffer, (size_t)bytes);
    const char *text = jabu_crypto_hex(buffer, (size_t)bytes);
    free(buffer);
    return text;
}

/* A number from low to high, both included, with no lean to any of them. */
static int64_t jabu_std__crypto__random_int_raw(int64_t low, int64_t high) {
    if (low > high) jabu_panic("crypto.random_int: the first number must not be bigger than the second");
    uint64_t range = (uint64_t)high - (uint64_t)low + 1;
    uint64_t value;
    if (range == 0) {   /* every int */
        jabu_crypto_fill((jabu_u8 *)&value, sizeof(value));
        return (int64_t)value;
    }
    uint64_t limit = UINT64_MAX - UINT64_MAX % range;
    do {
        jabu_crypto_fill((jabu_u8 *)&value, sizeof(value));
    } while (value >= limit);
    return (int64_t)((uint64_t)low + value % range);
}

/* UUID version 4: "1b4e28ba-2fa1-41d2-883f-0016d3cca427" */
static const char *jabu_std__crypto__uuid_raw(void) {
    jabu_u8 b[16];
    jabu_crypto_fill(b, sizeof(b));
    b[6] = (jabu_u8)((b[6] & 0x0f) | 0x40);
    b[8] = (jabu_u8)((b[8] & 0x3f) | 0x80);
    const char *hex = jabu_crypto_hex(b, 16);
    char *text = jabu_alloc(37);
    snprintf(text, 37, "%.8s-%.4s-%.4s-%.4s-%.12s", hex, hex + 8, hex + 12, hex + 16, hex + 20);
    return text;
}

/* Ed25519 signatures (RFC 8032), as Discord signs its interactions.
   The math follows TweetNaCl (public domain): numbers mod 2^255 - 19 in 16 pieces of 16 bits. */

typedef int64_t JabuGf[16];

static const JabuGf jabu_gf0 = { 0 };
static const JabuGf jabu_gf1 = { 1 };
static const JabuGf jabu_ed_d = { 0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                                  0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203 };
static const JabuGf jabu_ed_d2 = { 0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                                   0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406 };
static const JabuGf jabu_ed_x = { 0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                                  0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169 };
static const JabuGf jabu_ed_y = { 0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                                  0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666 };
static const JabuGf jabu_ed_i = { 0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                                  0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83 };

static void jabu_gf_set(JabuGf r, const JabuGf a) {
    for (int i = 0; i < 16; i++) r[i] = a[i];
}

static void jabu_gf_carry(JabuGf o) {
    for (int i = 0; i < 16; i++) {
        o[i] += 65536;
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c * 65536;
    }
}

static void jabu_gf_select(JabuGf p, JabuGf q, int b) {
    int64_t c = ~((int64_t)b - 1);
    for (int i = 0; i < 16; i++) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

static void jabu_gf_pack(jabu_u8 *o, const JabuGf n) {
    JabuGf m, t;
    jabu_gf_set(t, n);
    jabu_gf_carry(t);
    jabu_gf_carry(t);
    jabu_gf_carry(t);
    for (int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = (int)((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        jabu_gf_select(t, m, 1 - b);
    }
    for (int i = 0; i < 16; i++) {
        o[2 * i] = (jabu_u8)(t[i] & 0xff);
        o[2 * i + 1] = (jabu_u8)(t[i] >> 8);
    }
}

static int jabu_gf_differ(const JabuGf a, const JabuGf b) {
    jabu_u8 c[32], d[32];
    jabu_gf_pack(c, a);
    jabu_gf_pack(d, b);
    unsigned diff = 0;
    for (int i = 0; i < 32; i++) diff |= (unsigned)(c[i] ^ d[i]);
    return diff != 0;
}

static int jabu_gf_parity(const JabuGf a) {
    jabu_u8 d[32];
    jabu_gf_pack(d, a);
    return d[0] & 1;
}

static void jabu_gf_unpack(JabuGf o, const jabu_u8 *n) {
    for (int i = 0; i < 16; i++) o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    o[15] &= 0x7fff;
}

static void jabu_gf_add(JabuGf o, const JabuGf a, const JabuGf b) {
    for (int i = 0; i < 16; i++) o[i] = a[i] + b[i];
}

static void jabu_gf_sub(JabuGf o, const JabuGf a, const JabuGf b) {
    for (int i = 0; i < 16; i++) o[i] = a[i] - b[i];
}

static void jabu_gf_mul(JabuGf o, const JabuGf a, const JabuGf b) {
    int64_t t[31] = { 0 };
    for (int i = 0; i < 16; i++) {
        for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
    }
    for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; i++) o[i] = t[i];
    jabu_gf_carry(o);
    jabu_gf_carry(o);
}

static void jabu_gf_square(JabuGf o, const JabuGf a) {
    jabu_gf_mul(o, a, a);
}

static void jabu_gf_inverse(JabuGf o, const JabuGf in) {
    JabuGf c;
    jabu_gf_set(c, in);
    for (int a = 253; a >= 0; a--) {
        jabu_gf_square(c, c);
        if (a != 2 && a != 4) jabu_gf_mul(c, c, in);
    }
    jabu_gf_set(o, c);
}

static void jabu_gf_pow2523(JabuGf o, const JabuGf in) {
    JabuGf c;
    jabu_gf_set(c, in);
    for (int a = 250; a >= 0; a--) {
        jabu_gf_square(c, c);
        if (a != 1) jabu_gf_mul(c, c, in);
    }
    jabu_gf_set(o, c);
}

static void jabu_ed_add(JabuGf p[4], JabuGf q[4]) {
    JabuGf a, b, c, d, t, e, f, g, h;
    jabu_gf_sub(a, p[1], p[0]);
    jabu_gf_sub(t, q[1], q[0]);
    jabu_gf_mul(a, a, t);
    jabu_gf_add(b, p[0], p[1]);
    jabu_gf_add(t, q[0], q[1]);
    jabu_gf_mul(b, b, t);
    jabu_gf_mul(c, p[3], q[3]);
    jabu_gf_mul(c, c, jabu_ed_d2);
    jabu_gf_mul(d, p[2], q[2]);
    jabu_gf_add(d, d, d);
    jabu_gf_sub(e, b, a);
    jabu_gf_sub(f, d, c);
    jabu_gf_add(g, d, c);
    jabu_gf_add(h, b, a);
    jabu_gf_mul(p[0], e, f);
    jabu_gf_mul(p[1], h, g);
    jabu_gf_mul(p[2], g, f);
    jabu_gf_mul(p[3], e, h);
}

static void jabu_ed_swap(JabuGf p[4], JabuGf q[4], int b) {
    for (int i = 0; i < 4; i++) jabu_gf_select(p[i], q[i], b);
}

static void jabu_ed_pack(jabu_u8 *r, JabuGf p[4]) {
    JabuGf tx, ty, zi;
    jabu_gf_inverse(zi, p[2]);
    jabu_gf_mul(tx, p[0], zi);
    jabu_gf_mul(ty, p[1], zi);
    jabu_gf_pack(r, ty);
    r[31] ^= (jabu_u8)(jabu_gf_parity(tx) << 7);
}

static void jabu_ed_scalarmult(JabuGf p[4], JabuGf q[4], const jabu_u8 *s) {
    jabu_gf_set(p[0], jabu_gf0);
    jabu_gf_set(p[1], jabu_gf1);
    jabu_gf_set(p[2], jabu_gf1);
    jabu_gf_set(p[3], jabu_gf0);
    for (int i = 255; i >= 0; --i) {
        int b = (s[i / 8] >> (i & 7)) & 1;
        jabu_ed_swap(p, q, b);
        jabu_ed_add(q, p);
        jabu_ed_add(p, p);
        jabu_ed_swap(p, q, b);
    }
}

static void jabu_ed_scalarbase(JabuGf p[4], const jabu_u8 *s) {
    JabuGf q[4];
    jabu_gf_set(q[0], jabu_ed_x);
    jabu_gf_set(q[1], jabu_ed_y);
    jabu_gf_set(q[2], jabu_gf1);
    jabu_gf_mul(q[3], jabu_ed_x, jabu_ed_y);
    jabu_ed_scalarmult(p, q, s);
}

static const int64_t jabu_ed_l[32] = { 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10 };

static void jabu_ed_mod_l(jabu_u8 *r, int64_t x[64]) {
    int64_t carry;
    int i, j;
    for (i = 63; i >= 32; --i) {
        carry = 0;
        for (j = i - 32; j < i - 12; ++j) {
            x[j] += carry - 16 * x[i] * jabu_ed_l[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry * 256;
        }
        x[j] += carry;
        x[i] = 0;
    }
    carry = 0;
    for (j = 0; j < 32; j++) {
        x[j] += carry - (x[31] >> 4) * jabu_ed_l[j];
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (j = 0; j < 32; j++) x[j] -= carry * jabu_ed_l[j];
    for (i = 0; i < 32; i++) {
        x[i + 1] += x[i] >> 8;
        r[i] = (jabu_u8)(x[i] & 255);
    }
}

static void jabu_ed_reduce(jabu_u8 *r) {
    int64_t x[64];
    for (int i = 0; i < 64; i++) x[i] = r[i];
    for (int i = 0; i < 64; i++) r[i] = 0;
    jabu_ed_mod_l(r, x);
}

/* The point of a public key, negated, as verifying needs it. 0 if the key is not a point. */
static int jabu_ed_unpack_negative(JabuGf r[4], const jabu_u8 p[32]) {
    JabuGf t, check, num, den, den2, den4, den6;
    jabu_gf_set(r[2], jabu_gf1);
    jabu_gf_unpack(r[1], p);
    jabu_gf_square(num, r[1]);
    jabu_gf_mul(den, num, jabu_ed_d);
    jabu_gf_sub(num, num, r[2]);
    jabu_gf_add(den, r[2], den);
    jabu_gf_square(den2, den);
    jabu_gf_square(den4, den2);
    jabu_gf_mul(den6, den4, den2);
    jabu_gf_mul(t, den6, num);
    jabu_gf_mul(t, t, den);
    jabu_gf_pow2523(t, t);
    jabu_gf_mul(t, t, num);
    jabu_gf_mul(t, t, den);
    jabu_gf_mul(t, t, den);
    jabu_gf_mul(r[0], t, den);
    jabu_gf_square(check, r[0]);
    jabu_gf_mul(check, check, den);
    if (jabu_gf_differ(check, num)) jabu_gf_mul(r[0], r[0], jabu_ed_i);
    jabu_gf_square(check, r[0]);
    jabu_gf_mul(check, check, den);
    if (jabu_gf_differ(check, num)) return 0;
    if (jabu_gf_parity(r[0]) == (p[31] >> 7)) jabu_gf_sub(r[0], jabu_gf0, r[0]);
    jabu_gf_mul(r[3], r[0], r[1]);
    return 1;
}

/* 1 if signature (64 bytes) is message signed by public_key (32 bytes). */
static int jabu_ed25519_verify(const jabu_u8 public_key[32], const jabu_u8 *message, size_t size, const jabu_u8 signature[64]) {
    if (signature[63] & 0xe0) return 0;   /* S must be smaller than the group order */
    JabuGf p[4], q[4];
    if (!jabu_ed_unpack_negative(q, public_key)) return 0;

    JabuSha512 h;
    jabu_u8 hash[64];
    jabu_sha512_start(&h);
    jabu_sha512_add(&h, signature, 32);
    jabu_sha512_add(&h, public_key, 32);
    jabu_sha512_add(&h, message, size);
    jabu_sha512_end(&h, hash);
    jabu_ed_reduce(hash);

    jabu_ed_scalarmult(p, q, hash);
    jabu_ed_scalarbase(q, signature + 32);
    jabu_ed_add(p, q);
    jabu_u8 t[32];
    jabu_ed_pack(t, p);
    unsigned diff = 0;
    for (int i = 0; i < 32; i++) diff |= (unsigned)(t[i] ^ signature[i]);
    return diff == 0;
}

static bool jabu_std__crypto__ed25519_verify_raw(const char *public_key, const char *message, const char *signature) {
    jabu_std_ok();
    jabu_u8 key[32];
    jabu_u8 sig[64];
    if (!jabu_crypto_unhex(public_key, key, 32)) {
        jabu_std_fail("the public key must be 64 hex digits (32 bytes)");
        return false;
    }
    if (!jabu_crypto_unhex(signature, sig, 64)) {
        /* a broken signature is just not valid: whoever sent it may be lying */
        return false;
    }
    return jabu_ed25519_verify(key, (const jabu_u8 *)message, strlen(message), sig);
}
