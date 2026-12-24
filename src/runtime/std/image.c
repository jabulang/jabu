/* std/image: opens PNG, JPG, BMP, GIF, TGA and PNM, gives the pixels, resizes and saves.
 *
 * Decoding and encoding come from stb_image and stb_image_write by Sean Barrett (public domain,
 * in vendor/). tools/embed_runtime.py pastes them in here, so only programs that import
 * jabu/image carry them.
 *
 * The pixels of an image are one block of RGBA bytes from the garbage collector. Jabu keeps its
 * address in the Image struct as an int, and the collector is conservative, so that int keeps
 * the block alive for as long as the struct is around. */
#ifndef JABU_RUNTIME
#include "../editor.h"
#include "../gc.c"
#include "../text.c"
#include "core.c"
#endif

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_PSD
#define STBI_NO_PIC
#define STBI_ASSERT(x) ((void)0)
#include "vendor/stb_image.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#define STBIW_ASSERT(x) ((void)0)
#include "vendor/stb_image_write.h"

JABU_STD_ERRORS(image)

/* Sizes of the last image opened, read right after load_raw. */
static int64_t jabu_std_image_width = 0;
static int64_t jabu_std_image_height = 0;

static unsigned char *jabu_std_image_bytes(int64_t data) {
    return (unsigned char *)(intptr_t)data;
}

/* A fresh block of width x height RGBA pixels, all of one color. */
static int64_t jabu_std__image__new_raw(int64_t width, int64_t height, int64_t rgba) {
    jabu_std_ok();
    if (width <= 0 || height <= 0 || width > 65535 || height > 65535) {
        jabu_std_fail("the image must be between 1 and 65535 pixels on each side");
        return 0;
    }
    size_t count = (size_t)width * (size_t)height;
    unsigned char *pixels = (unsigned char *)jabu_alloc(count * 4);
    unsigned char color[4] = { (unsigned char)(rgba >> 24), (unsigned char)(rgba >> 16),
                               (unsigned char)(rgba >> 8), (unsigned char)rgba };
    for (size_t i = 0; i < count; i++) memcpy(pixels + i * 4, color, 4);
    return (int64_t)(intptr_t)pixels;
}

static unsigned char *jabu_img_read_file(const char *path, size_t *length);
static int64_t jabu_img_decode(const unsigned char *bytes, size_t length, const char *name);
static int64_t jabu_std__image__load_raw(const char *path) {
    jabu_std_ok();
    size_t length = 0;
    unsigned char *bytes = jabu_img_read_file(path, &length);
    if (bytes == NULL) return 0;
    int64_t pixels = jabu_img_decode(bytes, length, path);
    free(bytes);
    return pixels;
}

static int64_t jabu_std__image__width_raw(void) { return jabu_std_image_width; }
static int64_t jabu_std__image__height_raw(void) { return jabu_std_image_height; }

/* One pixel as 0xRRGGBBAA. */
static int64_t jabu_std__image__get_raw(int64_t data, int64_t width, int64_t x, int64_t y) {
    const unsigned char *p = jabu_std_image_bytes(data) + ((size_t)y * (size_t)width + (size_t)x) * 4;
    return ((int64_t)p[0] << 24) | ((int64_t)p[1] << 16) | ((int64_t)p[2] << 8) | (int64_t)p[3];
}

static void jabu_std__image__set_raw(int64_t data, int64_t width, int64_t x, int64_t y, int64_t rgba) {
    unsigned char *p = jabu_std_image_bytes(data) + ((size_t)y * (size_t)width + (size_t)x) * 4;
    p[0] = (unsigned char)(rgba >> 24);
    p[1] = (unsigned char)(rgba >> 16);
    p[2] = (unsigned char)(rgba >> 8);
    p[3] = (unsigned char)rgba;
}

static int64_t jabu_std__image__copy_raw(int64_t data, int64_t width, int64_t height) {
    size_t size = (size_t)width * (size_t)height * 4;
    unsigned char *copy = (unsigned char *)jabu_alloc(size);
    memcpy(copy, jabu_std_image_bytes(data), size);
    return (int64_t)(intptr_t)copy;
}

/* Resizes by averaging every source pixel that falls in each new pixel (a box filter): good for
 * making things smaller, which is what thumbnails and palettes need. Growing repeats pixels. */
static int64_t jabu_std__image__resize_raw(int64_t data, int64_t width, int64_t height, int64_t to_width, int64_t to_height) {
    jabu_std_ok();
    if (to_width <= 0 || to_height <= 0 || to_width > 65535 || to_height > 65535) {
        jabu_std_fail("the new size must be between 1 and 65535 pixels on each side");
        return 0;
    }
    const unsigned char *src = jabu_std_image_bytes(data);
    unsigned char *out = (unsigned char *)jabu_alloc((size_t)to_width * (size_t)to_height * 4);
    for (int64_t y = 0; y < to_height; y++) {
        int64_t y0 = y * height / to_height;
        int64_t y1 = (y + 1) * height / to_height;
        if (y1 <= y0) y1 = y0 + 1;
        for (int64_t x = 0; x < to_width; x++) {
            int64_t x0 = x * width / to_width;
            int64_t x1 = (x + 1) * width / to_width;
            if (x1 <= x0) x1 = x0 + 1;
            uint64_t sum[4] = { 0, 0, 0, 0 };
            for (int64_t sy = y0; sy < y1; sy++) {
                const unsigned char *row = src + ((size_t)sy * (size_t)width + (size_t)x0) * 4;
                for (int64_t sx = x0; sx < x1; sx++, row += 4) {
                    sum[0] += row[0];
                    sum[1] += row[1];
                    sum[2] += row[2];
                    sum[3] += row[3];
                }
            }
            uint64_t n = (uint64_t)((y1 - y0) * (x1 - x0));
            unsigned char *p = out + ((size_t)y * (size_t)to_width + (size_t)x) * 4;
            for (int c = 0; c < 4; c++) p[c] = (unsigned char)((sum[c] + n / 2) / n);
        }
    }
    return (int64_t)(intptr_t)out;
}

/* The part of the image from (x, y), width x height. The caller keeps it inside the image. */
static int64_t jabu_std__image__crop_raw(int64_t data, int64_t width, int64_t x, int64_t y, int64_t to_width, int64_t to_height) {
    const unsigned char *src = jabu_std_image_bytes(data);
    unsigned char *out = (unsigned char *)jabu_alloc((size_t)to_width * (size_t)to_height * 4);
    for (int64_t row = 0; row < to_height; row++) {
        memcpy(out + (size_t)row * (size_t)to_width * 4,
               src + ((size_t)(y + row) * (size_t)width + (size_t)x) * 4, (size_t)to_width * 4);
    }
    return (int64_t)(intptr_t)out;
}

static void jabu_std_image_to_file(void *context, void *data, int size) {
    FILE *file = context;
    if (fwrite(data, 1, (size_t)size, file) != (size_t)size) jabu_std_fail("could not write the whole image");
}

static bool jabu_std_image_ends_with(const char *text, const char *end) {
    size_t a = strlen(text), b = strlen(end);
    if (b > a) return false;
    for (size_t i = 0; i < b; i++) {
        char c = text[a - b + i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != end[i]) return false;
    }
    return true;
}

/* Saves as PNG, JPG (quality 1 to 100) or BMP, by the end of the name. */
static void jabu_std__image__save_raw(int64_t data, int64_t width, int64_t height, const char *path, int64_t quality) {
    jabu_std_ok();
    int kind = jabu_std_image_ends_with(path, ".png") ? 1
             : jabu_std_image_ends_with(path, ".jpg") || jabu_std_image_ends_with(path, ".jpeg") ? 2
             : jabu_std_image_ends_with(path, ".bmp") ? 3 : 0;
    if (kind == 0) {
        jabu_std_fail(jabu_concat_n(3, "can't save ", path, ": the name must end in .png, .jpg or .bmp"));
        return;
    }
    errno = 0;
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        jabu_std_fail(jabu_concat_n(3, "could not write ", path, jabu_std_reason()));
        return;
    }
    const unsigned char *pixels = jabu_std_image_bytes(data);
    int ok = kind == 1 ? stbi_write_png_to_func(jabu_std_image_to_file, file, (int)width, (int)height, 4, pixels, (int)width * 4)
           : kind == 2 ? stbi_write_jpg_to_func(jabu_std_image_to_file, file, (int)width, (int)height, 4, pixels, (int)(quality < 1 ? 1 : quality > 100 ? 100 : quality))
           : stbi_write_bmp_to_func(jabu_std_image_to_file, file, (int)width, (int)height, 4, pixels);
    if (fclose(file) != 0 || !ok) {
        if (!jabu_std_failed) jabu_std_fail(jabu_concat("could not write ", path));
    }
}

/* ---- 1.14: turning, mixing, filters, metadata, bytes and smaller PNGs ----
 * Every filter works on the pixels it was given (no second image), with at most one row or one
 * temporary copy on the side, freed at the end. No libm: the few sines and powers are below. */

static int64_t jabu_std_image_x = 0, jabu_std_image_y = 0;
static int64_t jabu_std_image_orientation = 1;
static int64_t jabu_std__image__x_raw(void) { return jabu_std_image_x; }
static int64_t jabu_std__image__y_raw(void) { return jabu_std_image_y; }
static int64_t jabu_std__image__orientation_raw(void) { return jabu_std_image_orientation; }

#define JABU_PI 3.14159265358979323846
static double jabu_img_sin(double x) {
    x -= (double)(int64_t)(x / (2 * JABU_PI)) * 2 * JABU_PI;
    if (x > JABU_PI) x -= 2 * JABU_PI;
    if (x < -JABU_PI) x += 2 * JABU_PI;
    if (x > JABU_PI / 2) x = JABU_PI - x;
    else if (x < -JABU_PI / 2) x = -JABU_PI - x;
    double s = x * x;
    return x * (1 - s / 6 * (1 - s / 20 * (1 - s / 42 * (1 - s / 72 * (1 - s / 110)))));
}
static double jabu_img_cos(double x) { return jabu_img_sin(x + JABU_PI / 2); }
static double jabu_img_pow(double base, double power) {
    if (base <= 0) return 0;
    int k = 0;
    while (base >= 2) { base /= 2; k++; }
    while (base < 1) { base *= 2; k--; }
    double y = (base - 1) / (base + 1), y2 = y * y, term = y, ln = 0;
    for (int i = 1; i < 20; i += 2) { ln += term / i; term *= y2; }
    double z = (2 * ln + k * 0.69314718055994530942) * power;
    int n = (int)(z / 0.69314718055994530942);
    double r = z - n * 0.69314718055994530942, e = 1, t = 1;
    for (int i = 1; i < 16; i++) { t *= r / i; e += t; }
    for (; n > 0; n--) e *= 2;
    for (; n < 0; n++) e /= 2;
    return e;
}
static unsigned char jabu_img_byte(double v) { return v <= 0 ? 0 : v >= 255 ? 255 : (unsigned char)(v + 0.5); }
static unsigned char jabu_img_clamp(int64_t v) { return v < 0 ? 0 : v > 255 ? 255 : (unsigned char)v; }

/* The smallest box around everything that is not the color of the top left corner. */
static void jabu_std__image__trim_raw(int64_t data, int64_t width, int64_t height, int64_t tolerance) {
    const unsigned char *p = jabu_std_image_bytes(data);
    int64_t left = width, top = height, right = -1, bottom = -1;
    for (int64_t y = 0; y < height; y++) {
        for (int64_t x = 0; x < width; x++) {
            const unsigned char *q = p + (y * width + x) * 4;
            int far = 0;
            for (int c = 0; c < 4; c++) if (abs(q[c] - p[c]) > tolerance) far = 1;
            if (!far) continue;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
    }
    if (right < 0) { left = top = 0; right = width - 1; bottom = height - 1; }
    jabu_std_image_x = left;
    jabu_std_image_y = top;
    jabu_std_image_width = right - left + 1;
    jabu_std_image_height = bottom - top + 1;
}

/* Mirrors in place: sideways (flop) or upside down (flip). */
static void jabu_std__image__mirror_raw(int64_t data, int64_t width, int64_t height, bool sideways) {
    uint32_t *p = (uint32_t *)jabu_std_image_bytes(data);
    if (sideways) {
        for (int64_t y = 0; y < height; y++)
            for (int64_t a = y * width, b = a + width - 1; a < b; a++, b--) { uint32_t t = p[a]; p[a] = p[b]; p[b] = t; }
        return;
    }
    for (int64_t a = 0, b = height - 1; a < b; a++, b--)
        for (int64_t x = 0; x < width; x++) { uint32_t t = p[a * width + x]; p[a * width + x] = p[b * width + x]; p[b * width + x] = t; }
}

/* Turns by any angle, clockwise. 90, 180 and 270 move pixels exactly; any other angle reads the
 * four nearest pixels and the corners that open up get the background. */
static int64_t jabu_std__image__rotate_raw(int64_t data, int64_t width, int64_t height, int64_t degrees, int64_t background) {
    degrees %= 360;
    if (degrees < 0) degrees += 360;
    const uint32_t *src = (const uint32_t *)jabu_std_image_bytes(data);
    if (degrees % 90 == 0) {
        int64_t w = degrees % 180 ? height : width, h = degrees % 180 ? width : height;
        uint32_t *out = (uint32_t *)jabu_alloc((size_t)w * (size_t)h * 4);
        for (int64_t y = 0; y < height; y++) {
            for (int64_t x = 0; x < width; x++) {
                int64_t nx = degrees == 0 ? x : degrees == 90 ? height - 1 - y : degrees == 180 ? width - 1 - x : y;
                int64_t ny = degrees == 0 ? y : degrees == 90 ? x : degrees == 180 ? height - 1 - y : width - 1 - x;
                out[ny * w + nx] = src[y * width + x];
            }
        }
        jabu_std_image_width = w;
        jabu_std_image_height = h;
        return (int64_t)(intptr_t)out;
    }
    double angle = degrees * JABU_PI / 180, s = jabu_img_sin(angle), c = jabu_img_cos(angle);
    double fw = width * (c < 0 ? -c : c) + height * (s < 0 ? -s : s);
    double fh = width * (s < 0 ? -s : s) + height * (c < 0 ? -c : c);
    int64_t w = (int64_t)(fw + 0.5), h = (int64_t)(fh + 0.5);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    unsigned char *out = (unsigned char *)jabu_alloc((size_t)w * (size_t)h * 4);
    unsigned char bg[4] = { (unsigned char)(background >> 24), (unsigned char)(background >> 16),
                            (unsigned char)(background >> 8), (unsigned char)background };
    const unsigned char *bytes = (const unsigned char *)src;
    for (int64_t y = 0; y < h; y++) {
        for (int64_t x = 0; x < w; x++) {
            double dx = x + 0.5 - w / 2.0, dy = y + 0.5 - h / 2.0;
            double sx = dx * c + dy * s + width / 2.0 - 0.5, sy = -dx * s + dy * c + height / 2.0 - 0.5;
            int64_t x0 = (int64_t)(sx < 0 ? sx - 1 : sx), y0 = (int64_t)(sy < 0 ? sy - 1 : sy);
            double fx = sx - x0, fy = sy - y0, sum[4] = { 0, 0, 0, 0 };
            for (int k = 0; k < 4; k++) {
                int64_t px = x0 + (k & 1), py = y0 + (k >> 1);
                double weight = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy);
                const unsigned char *q = px < 0 || py < 0 || px >= width || py >= height ? bg : bytes + (py * width + px) * 4;
                for (int ch = 0; ch < 4; ch++) sum[ch] += q[ch] * weight;
            }
            for (int ch = 0; ch < 4; ch++) out[(y * w + x) * 4 + ch] = jabu_img_byte(sum[ch]);
        }
    }
    jabu_std_image_width = w;
    jabu_std_image_height = h;
    return (int64_t)(intptr_t)out;
}

/* Draws another image over this one at (x, y), respecting its transparency.
 * mode: 0 normal, 1 multiply (darkens), 2 screen (lightens), 3 copy as it is. */
static void jabu_std__image__paste_raw(int64_t data, int64_t width, int64_t height, int64_t other, int64_t other_width,
                                       int64_t other_height, int64_t at_x, int64_t at_y, int64_t mode) {
    unsigned char *dst = jabu_std_image_bytes(data);
    const unsigned char *src = jabu_std_image_bytes(other);
    for (int64_t y = 0; y < other_height; y++) {
        int64_t ty = at_y + y;
        if (ty < 0 || ty >= height) continue;
        for (int64_t x = 0; x < other_width; x++) {
            int64_t tx = at_x + x;
            if (tx < 0 || tx >= width) continue;
            const unsigned char *s = src + (y * other_width + x) * 4;
            unsigned char *d = dst + (ty * width + tx) * 4;
            if (mode == 3) { memcpy(d, s, 4); continue; }
            int sa = s[3], da = d[3];
            if (sa == 0) continue;
            for (int c = 0; c < 3; c++) {
                int color = mode == 1 ? s[c] * d[c] / 255 : mode == 2 ? 255 - (255 - s[c]) * (255 - d[c]) / 255 : s[c];
                if (da == 0) color = s[c];
                d[c] = (unsigned char)((color * sa + d[c] * (255 - sa) + 127) / 255);
            }
            d[3] = (unsigned char)(sa + (da * (255 - sa) + 127) / 255);
        }
    }
}

/* Puts the image on a solid color, so nothing stays transparent. */
static void jabu_std__image__flatten_raw(int64_t data, int64_t width, int64_t height, int64_t rgba) {
    unsigned char *p = jabu_std_image_bytes(data);
    int bg[3] = { (int)((rgba >> 24) & 255), (int)((rgba >> 16) & 255), (int)((rgba >> 8) & 255) };
    for (size_t i = 0, n = (size_t)width * (size_t)height; i < n; i++, p += 4) {
        for (int c = 0; c < 3; c++) p[c] = (unsigned char)((p[c] * p[3] + bg[c] * (255 - p[3]) + 127) / 255);
        p[3] = 255;
    }
}

/* Color changes, all in place. kind: 0 gamma, 1 brightness, 2 saturation, 3 hue, 4 negate,
 * 5 normalize, 6 tint, 7 grayscale, 8 one channel (amount 0 to 3). amount is in percent for gamma,
 * brightness and saturation and in degrees for hue. */
static void jabu_std__image__tone_raw(int64_t data, int64_t width, int64_t height, int64_t kind, int64_t amount, int64_t rgba) {
    unsigned char *p = jabu_std_image_bytes(data);
    size_t n = (size_t)width * (size_t)height;
    unsigned char table[256];
    for (int i = 0; i < 256; i++) table[i] = (unsigned char)i;
    if (kind == 0 && amount > 0) {
        for (int i = 0; i < 256; i++) table[i] = jabu_img_byte(255 * jabu_img_pow(i / 255.0, 100.0 / amount));
    } else if (kind == 1) {
        for (int i = 0; i < 256; i++) table[i] = jabu_img_clamp(i * amount / 100);
    } else if (kind == 4) {
        for (int i = 0; i < 256; i++) table[i] = (unsigned char)(255 - i);
    } else if (kind == 5) {
        size_t count[256] = { 0 };
        for (size_t i = 0; i < n; i++) count[(p[i * 4] * 77 + p[i * 4 + 1] * 150 + p[i * 4 + 2] * 29) >> 8]++;
        size_t skip = n / 200, seen = 0;
        int low = 0, high = 255;
        while (low < 255 && seen + count[low] <= skip) seen += count[low++];
        seen = 0;
        while (high > 0 && seen + count[high] <= skip) seen += count[high--];
        if (high > low)
            for (int i = 0; i < 256; i++) table[i] = jabu_img_clamp((int64_t)(i - low) * 255 / (high - low));
    }
    if (kind <= 1 || kind == 4 || kind == 5) {
        for (size_t i = 0; i < n; i++, p += 4) { p[0] = table[p[0]]; p[1] = table[p[1]]; p[2] = table[p[2]]; }
        return;
    }
    double m[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    if (kind == 3) {
        /* turning the hue around the gray axis */
        double c = jabu_img_cos(amount * JABU_PI / 180), s = jabu_img_sin(amount * JABU_PI / 180);
        double k = 1 / 3.0, r = 0.57735026918962576;
        m[0] = c + (1 - c) * k;          m[1] = k * (1 - c) - r * s;  m[2] = k * (1 - c) + r * s;
        m[3] = k * (1 - c) + r * s;      m[4] = c + k * (1 - c);      m[5] = k * (1 - c) - r * s;
        m[6] = k * (1 - c) - r * s;      m[7] = k * (1 - c) + r * s;  m[8] = c + k * (1 - c);
    }
    int tint[3] = { (int)((rgba >> 24) & 255), (int)((rgba >> 16) & 255), (int)((rgba >> 8) & 255) };
    for (size_t i = 0; i < n; i++, p += 4) {
        int gray = (p[0] * 77 + p[1] * 150 + p[2] * 29 + 128) >> 8;
        if (kind == 2) {
            for (int c = 0; c < 3; c++) p[c] = jabu_img_clamp(gray + (int64_t)(p[c] - gray) * amount / 100);
        } else if (kind == 3) {
            double r = p[0], g = p[1], b = p[2];
            p[0] = jabu_img_byte(m[0] * r + m[1] * g + m[2] * b);
            p[1] = jabu_img_byte(m[3] * r + m[4] * g + m[5] * b);
            p[2] = jabu_img_byte(m[6] * r + m[7] * g + m[8] * b);
        } else if (kind == 6) {
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)(gray * tint[c] / 255);
        } else if (kind == 7) {
            p[0] = p[1] = p[2] = (unsigned char)gray;
        } else if (kind == 8) {
            unsigned char v = p[amount & 3];
            p[0] = p[1] = p[2] = v;
            p[3] = 255;
        }
    }
}

/* One pass of a box blur along rows (step 1) or columns (step width), with a running sum, so the
 * cost is the same for any radius. line holds one row or column. */
static void jabu_img_box(unsigned char *p, int64_t count, int64_t length, int64_t step, int64_t next, int64_t radius, unsigned char *line) {
    for (int64_t k = 0; k < count; k++) {
        unsigned char *start = p + k * next * 4;
        for (int64_t i = 0; i < length; i++) memcpy(line + i * 4, start + i * step * 4, 4);
        int64_t sum[4] = { 0, 0, 0, 0 }, size = radius * 2 + 1;
        for (int64_t i = -radius; i <= radius; i++) {
            int64_t at = i < 0 ? 0 : i >= length ? length - 1 : i;
            for (int c = 0; c < 4; c++) sum[c] += line[at * 4 + c];
        }
        for (int64_t i = 0; i < length; i++) {
            for (int c = 0; c < 4; c++) start[i * step * 4 + c] = (unsigned char)((sum[c] + size / 2) / size);
            int64_t out = i - radius < 0 ? 0 : i - radius, in = i + radius + 1 >= length ? length - 1 : i + radius + 1;
            for (int c = 0; c < 4; c++) sum[c] += line[in * 4 + c] - line[out * 4 + c];
        }
    }
}

static unsigned char *jabu_img_scratch(size_t size) {
    unsigned char *memory = malloc(size ? size : 1);
    if (memory == NULL) jabu_std_fail("not enough memory for this filter");
    return memory;
}

/* Three box blurs in a row look like a gaussian blur. */
static void jabu_std__image__blur_raw(int64_t data, int64_t width, int64_t height, int64_t radius) {
    jabu_std_ok();
    if (radius <= 0) return;
    unsigned char *p = jabu_std_image_bytes(data);
    unsigned char *line = jabu_img_scratch((size_t)(width > height ? width : height) * 4);
    if (line == NULL) return;
    int64_t r = radius / 3 > 0 ? radius / 3 : 1;
    for (int pass = 0; pass < 3; pass++) {
        jabu_img_box(p, height, width, 1, width, r, line);
        jabu_img_box(p, width, height, width, 1, r, line);
    }
    free(line);
}

/* kind 0 sharpen (amount in percent), 1 median, 2 dilate, 3 erode (amount is the radius),
 * 4 convolve (kernel is a square of ints, divided by divisor). The result goes into a copy
 * first and then back over the image. */
static void jabu_std__image__filter_raw(int64_t data, int64_t width, int64_t height, int64_t kind, int64_t amount, int64_t kernel, int64_t side, int64_t divisor) {
    jabu_std_ok();
    unsigned char *p = jabu_std_image_bytes(data);
    size_t size = (size_t)width * (size_t)height * 4;
    unsigned char *src = jabu_img_scratch(size);
    if (src == NULL) return;
    memcpy(src, p, size);
    int64_t r = kind == 0 ? 1 : kind == 4 ? side / 2 : amount < 1 ? 1 : amount > 10 ? 10 : amount;
    if (kind == 1 && r > 3) r = 3;
    const int64_t *weights = (const int64_t *)(intptr_t)kernel;
    for (int64_t y = 0; y < height; y++) {
        for (int64_t x = 0; x < width; x++) {
            unsigned char *out = p + (y * width + x) * 4;
            int64_t sum[4] = { 0, 0, 0, 0 }, n = 0;
            unsigned char values[3][49];
            int best[4] = { kind == 2 ? 0 : 255, kind == 2 ? 0 : 255, kind == 2 ? 0 : 255, kind == 2 ? 0 : 255 };
            for (int64_t dy = -r; dy <= r; dy++) {
                int64_t sy = y + dy < 0 ? 0 : y + dy >= height ? height - 1 : y + dy;
                for (int64_t dx = -r; dx <= r; dx++, n++) {
                    int64_t sx = x + dx < 0 ? 0 : x + dx >= width ? width - 1 : x + dx;
                    const unsigned char *q = src + (sy * width + sx) * 4;
                    for (int c = 0; c < 4; c++) {
                        if (kind == 0) sum[c] += q[c];
                        else if (kind == 1 && c < 3) values[c][n] = q[c];
                        else if (kind == 2) { if (q[c] > best[c]) best[c] = q[c]; }
                        else if (kind == 3) { if (q[c] < best[c]) best[c] = q[c]; }
                        else if (kind == 4 && c < 3) sum[c] += q[c] * weights[n];
                    }
                }
            }
            const unsigned char *here = src + (y * width + x) * 4;
            for (int c = 0; c < 4; c++) {
                if (kind == 0) out[c] = jabu_img_clamp(here[c] + (here[c] - (sum[c] + n / 2) / n) * amount / 100);
                else if (kind == 1 && c < 3) {
                    for (int64_t i = 1; i < n; i++) {
                        unsigned char v = values[c][i];
                        int64_t j = i;
                        for (; j > 0 && values[c][j - 1] > v; j--) values[c][j] = values[c][j - 1];
                        values[c][j] = v;
                    }
                    out[c] = values[c][n / 2];
                } else if (kind == 2 || kind == 3) out[c] = (unsigned char)best[c];
                else if (kind == 4 && c < 3) out[c] = jabu_img_clamp(sum[c] / divisor);
            }
            if (kind == 0) out[3] = here[3];
        }
    }
    free(src);
}

/* A block of ints for the kernel of convolve. */
static int64_t jabu_std__image__ints_raw(int64_t count) { return (int64_t)(intptr_t)jabu_alloc((size_t)(count > 0 ? count : 1) * 8); }
static void jabu_std__image__int_set_raw(int64_t block, int64_t at, int64_t value) { ((int64_t *)(intptr_t)block)[at] = value; }

/* Lanczos (3 lobes): sharper than the box when shrinking, and smooth when growing. Done as two
 * passes, along the rows and then the columns, with one image in between. */
static double jabu_img_lanczos(double x) {
    if (x < 0) x = -x;
    if (x < 1e-8) return 1;
    if (x >= 3) return 0;
    return 3 * jabu_img_sin(JABU_PI * x) * jabu_img_sin(JABU_PI * x / 3) / (JABU_PI * JABU_PI * x * x);
}

static void jabu_img_lanczos_pass(const unsigned char *src, unsigned char *dst, int64_t from, int64_t to, int64_t count,
                                  int64_t src_step, int64_t src_next, int64_t dst_step, int64_t dst_next) {
    double scale = (double)from / to, support = 3 * (scale > 1 ? scale : 1), stretch = scale > 1 ? scale : 1;
    double *weight = malloc(sizeof(double) * (size_t)(2 * support + 3));
    if (weight == NULL) { jabu_std_fail("not enough memory for this filter"); return; }
    for (int64_t i = 0; i < to; i++) {
        double center = (i + 0.5) * scale - 0.5, total = 0;
        int64_t first = (int64_t)(center - support), last = (int64_t)(center + support) + 1;
        for (int64_t j = first; j <= last; j++) total += weight[j - first] = jabu_img_lanczos((j - center) / stretch);
        for (int64_t j = first; j <= last; j++) weight[j - first] /= total;
        for (int64_t k = 0; k < count; k++) {
            double sum[4] = { 0, 0, 0, 0 };
            for (int64_t j = first; j <= last; j++) {
                int64_t at = j < 0 ? 0 : j >= from ? from - 1 : j;
                const unsigned char *q = src + (k * src_next + at * src_step) * 4;
                double w = weight[j - first];
                sum[0] += q[0] * w; sum[1] += q[1] * w; sum[2] += q[2] * w; sum[3] += q[3] * w;
            }
            unsigned char *out = dst + (k * dst_next + i * dst_step) * 4;
            for (int c = 0; c < 4; c++) out[c] = jabu_img_byte(sum[c]);
        }
    }
    free(weight);
}

static int64_t jabu_std__image__lanczos_raw(int64_t data, int64_t width, int64_t height, int64_t to_width, int64_t to_height) {
    jabu_std_ok();
    if (to_width <= 0 || to_height <= 0 || to_width > 65535 || to_height > 65535) {
        jabu_std_fail("the new size must be between 1 and 65535 pixels on each side");
        return 0;
    }
    unsigned char *middle = jabu_img_scratch((size_t)to_width * (size_t)height * 4);
    if (middle == NULL) return 0;
    unsigned char *out = (unsigned char *)jabu_alloc((size_t)to_width * (size_t)to_height * 4);
    jabu_img_lanczos_pass(jabu_std_image_bytes(data), middle, width, to_width, height, 1, width, 1, to_width);
    jabu_img_lanczos_pass(middle, out, height, to_height, to_width, to_width, 1, to_width, 1);
    free(middle);
    return (int64_t)(intptr_t)out;
}

/* ---- metadata: format, size and EXIF (date, camera, orientation, GPS) ---- */

typedef struct {
    char format[8];
    int alpha;
    int orientation;
    char date[24];
    char camera[96];
    char gps[48];
} JabuImageInfo;
static JabuImageInfo jabu_std_image_info;

static const char *jabu_img_format(const unsigned char *b, size_t n) {
    if (n >= 8 && memcmp(b, "\x89PNG", 4) == 0) return "png";
    if (n >= 3 && b[0] == 0xFF && b[1] == 0xD8) return "jpg";
    if (n >= 6 && memcmp(b, "GIF8", 4) == 0) return "gif";
    if (n >= 2 && b[0] == 'B' && b[1] == 'M') return "bmp";
    if (n >= 2 && b[0] == 'P' && b[1] >= '1' && b[1] <= '7') return "pnm";
    return "tga";
}

typedef struct { const unsigned char *b; size_t n; int little; } JabuTiff;
static uint32_t jabu_tiff_get(JabuTiff *t, size_t at, int size) {
    if (at + (size_t)size > t->n) return 0;
    uint32_t v = 0;
    for (int i = 0; i < size; i++) v |= (uint32_t)t->b[at + i] << (8 * (t->little ? i : size - 1 - i));
    return v;
}

/* The value of one entry of a TIFF folder: where its bytes start, or 0. */
static size_t jabu_tiff_find(JabuTiff *t, size_t folder, int tag, uint32_t *count) {
    int entries = (int)jabu_tiff_get(t, folder, 2);
    for (int i = 0; i < entries && i < 512; i++) {
        size_t e = folder + 2 + (size_t)i * 12;
        if ((int)jabu_tiff_get(t, e, 2) != tag) continue;
        int type = (int)jabu_tiff_get(t, e + 2, 2);
        *count = jabu_tiff_get(t, e + 4, 4);
        size_t unit = type == 3 ? 2 : type == 4 ? 4 : type == 5 ? 8 : 1;
        return unit * *count <= 4 ? e + 8 : jabu_tiff_get(t, e + 8, 4);
    }
    return 0;
}

static void jabu_tiff_text(JabuTiff *t, size_t folder, int tag, char *out, size_t room) {
    uint32_t count = 0;
    size_t at = jabu_tiff_find(t, folder, tag, &count);
    if (at == 0 || out[0]) return;
    size_t i = 0;
    for (; i < count && i + 1 < room && at + i < t->n && t->b[at + i]; i++) out[i] = (char)t->b[at + i];
    while (i > 0 && out[i - 1] == ' ') i--;
    out[i] = 0;
}

static double jabu_tiff_degrees(JabuTiff *t, size_t at) {
    double v = 0, unit = 1;
    for (int i = 0; i < 3; i++, unit *= 60) {
        uint32_t top = jabu_tiff_get(t, at + i * 8, 4), bottom = jabu_tiff_get(t, at + i * 8 + 4, 4);
        if (bottom) v += (double)top / bottom / unit;
    }
    return v;
}

static void jabu_img_exif(const unsigned char *b, size_t n, JabuImageInfo *info) {
    if (n < 8 || (b[0] != 'I' && b[0] != 'M')) return;
    JabuTiff t = { b, n, b[0] == 'I' };
    size_t main = jabu_tiff_get(&t, 4, 4);
    uint32_t count = 0;
    size_t at = jabu_tiff_find(&t, main, 0x0112, &count);
    if (at) info->orientation = (int)jabu_tiff_get(&t, at, 2);
    char make[48] = "", model[48] = "";
    jabu_tiff_text(&t, main, 0x010F, make, sizeof make);
    jabu_tiff_text(&t, main, 0x0110, model, sizeof model);
    if (strncmp(model, make, strlen(make)) == 0 || !make[0]) snprintf(info->camera, sizeof info->camera, "%s", model);
    else snprintf(info->camera, sizeof info->camera, "%s %s", make, model);
    at = jabu_tiff_find(&t, main, 0x8769, &count);
    if (at) jabu_tiff_text(&t, jabu_tiff_get(&t, at, 4), 0x9003, info->date, sizeof info->date);
    jabu_tiff_text(&t, main, 0x0132, info->date, sizeof info->date);
    at = jabu_tiff_find(&t, main, 0x8825, &count);
    if (at) {
        size_t gps = jabu_tiff_get(&t, at, 4);
        size_t ns = jabu_tiff_find(&t, gps, 1, &count), lat = jabu_tiff_find(&t, gps, 2, &count);
        size_t ew = jabu_tiff_find(&t, gps, 3, &count), lon = jabu_tiff_find(&t, gps, 4, &count);
        if (lat && lon) {
            double a = jabu_tiff_degrees(&t, lat), o = jabu_tiff_degrees(&t, lon);
            if (ns && ns < n && b[ns] == 'S') a = -a;
            if (ew && ew < n && b[ew] == 'W') o = -o;
            snprintf(info->gps, sizeof info->gps, "%.6f, %.6f", a, o);
        }
    }
}

/* Reads what the file says about itself, without decoding the pixels. */
static void jabu_img_read_info(const unsigned char *b, size_t n, JabuImageInfo *info) {
    memset(info, 0, sizeof *info);
    info->orientation = 1;
    snprintf(info->format, sizeof info->format, "%s", jabu_img_format(b, n));
    if (n > 3 && b[0] == 0xFF && b[1] == 0xD8) {
        for (size_t at = 2; at + 4 <= n && b[at] == 0xFF;) {
            int marker = b[at + 1];
            size_t length = ((size_t)b[at + 2] << 8) | b[at + 3];
            if (marker == 0xDA || marker == 0xD9) break;
            if (marker == 0xE1 && length > 8 && at + 2 + length <= n && memcmp(b + at + 4, "Exif\0\0", 6) == 0) {
                jabu_img_exif(b + at + 10, length - 8, info);
                break;
            }
            at += 2 + length;
        }
    } else if (n > 8 && memcmp(b, "\x89PNG", 4) == 0) {
        for (size_t at = 8; at + 12 <= n;) {
            size_t length = ((size_t)b[at] << 24) | ((size_t)b[at + 1] << 16) | ((size_t)b[at + 2] << 8) | b[at + 3];
            if (at + 12 + length > n) break;
            if (memcmp(b + at + 4, "eXIf", 4) == 0) jabu_img_exif(b + at + 8, length, info);
            if (memcmp(b + at + 4, "tRNS", 4) == 0) info->alpha = 1;
            at += 12 + length;
        }
    }
    int width = 0, height = 0, channels = 0;
    if (stbi_info_from_memory(b, (int)n, &width, &height, &channels)) {
        jabu_std_image_width = width;
        jabu_std_image_height = height;
        if (channels == 2 || channels == 4) info->alpha = 1;
    } else {
        jabu_std_image_width = jabu_std_image_height = 0;
    }
}

static unsigned char *jabu_img_read_file(const char *path, size_t *length) {
    errno = 0;
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        jabu_std_fail(jabu_concat_n(3, "could not open ", path, jabu_std_reason()));
        return NULL;
    }
    size_t capacity = 1 << 16;
    unsigned char *bytes = malloc(capacity);
    *length = 0;
    for (;;) {
        if (bytes == NULL) break;
        if (*length == capacity) {
            capacity *= 2;
            unsigned char *bigger = realloc(bytes, capacity);
            if (bigger == NULL) { free(bytes); bytes = NULL; break; }
            bytes = bigger;
        }
        size_t read = fread(bytes + *length, 1, capacity - *length, file);
        if (read == 0) break;
        *length += read;
    }
    fclose(file);
    if (bytes == NULL) jabu_std_fail(jabu_concat("not enough memory to open ", path));
    return bytes;
}

static int64_t jabu_std_image_file_size = 0;
static void jabu_std__image__info_raw(const char *path) {
    jabu_std_ok();
    size_t length = 0;
    unsigned char *bytes = jabu_img_read_file(path, &length);
    if (bytes == NULL) return;
    jabu_img_read_info(bytes, length, &jabu_std_image_info);
    free(bytes);
    jabu_std_image_file_size = (int64_t)length;
    if (jabu_std_image_width == 0) jabu_std_fail(jabu_concat(path, " is not an image Jabu can read"));
}
static int64_t jabu_std__image__file_size_raw(void) { return jabu_std_image_file_size; }
static const char *jabu_std__image__info_text_raw(int64_t which) {
    JabuImageInfo *i = &jabu_std_image_info;
    return jabu_concat(which == 0 ? i->format : which == 1 ? i->date : which == 2 ? i->camera : i->gps, "");
}
static bool jabu_std__image__info_alpha_raw(void) { return jabu_std_image_info.alpha != 0; }
static int64_t jabu_std__image__info_orientation_raw(void) { return jabu_std_image_info.orientation; }

/* Pixels from the bytes of a file in memory. */
static int64_t jabu_img_decode(const unsigned char *bytes, size_t length, const char *name) {
    JabuImageInfo info;
    jabu_img_read_info(bytes, length, &info);
    jabu_std_image_orientation = info.orientation >= 1 && info.orientation <= 8 ? info.orientation : 1;
    int width = 0, height = 0, channels = 0;
    unsigned char *decoded = stbi_load_from_memory(bytes, (int)length, &width, &height, &channels, 4);
    if (decoded == NULL) {
        const char *why = stbi_failure_reason();
        jabu_std_fail(jabu_concat_n(4, name, " is not an image Jabu can open (", why ? why : "unknown format", ")"));
        return 0;
    }
    size_t size = (size_t)width * (size_t)height * 4;
    unsigned char *pixels = (unsigned char *)jabu_alloc(size);
    memcpy(pixels, decoded, size);
    stbi_image_free(decoded);
    jabu_std_image_width = width;
    jabu_std_image_height = height;
    return (int64_t)(intptr_t)pixels;
}

static int64_t jabu_std__image__bytes_raw(int64_t size) { return (int64_t)(intptr_t)jabu_alloc(size > 0 ? (size_t)size : 1); }
static void jabu_std__image__byte_set_raw(int64_t block, int64_t at, int64_t value) { ((unsigned char *)(intptr_t)block)[at] = (unsigned char)value; }
static int64_t jabu_std__image__byte_raw(int64_t block, int64_t at) { return ((unsigned char *)(intptr_t)block)[at]; }
static int64_t jabu_std__image__decode_raw(int64_t block, int64_t size) {
    jabu_std_ok();
    return jabu_img_decode((const unsigned char *)(intptr_t)block, (size_t)size, "the bytes");
}

/* ---- PNG with a palette: up to 256 colors, one byte per pixel instead of four ---- */

typedef struct { unsigned char *data; size_t length, capacity; } JabuImgOut;
static void jabu_img_out_add(JabuImgOut *o, const void *bytes, size_t n) {
    if (o->data == NULL && o->capacity) return;
    if (o->length + n > o->capacity) {
        size_t capacity = o->capacity ? o->capacity : 4096;
        while (capacity < o->length + n) capacity *= 2;
        unsigned char *bigger = realloc(o->data, capacity);
        if (bigger == NULL) { free(o->data); o->data = NULL; o->capacity = 1; return; }
        o->data = bigger;
        o->capacity = capacity;
    }
    memcpy(o->data + o->length, bytes, n);
    o->length += n;
}
static void jabu_img_to_out(void *context, void *data, int size) { jabu_img_out_add(context, data, (size_t)size); }

static void jabu_img_chunk(JabuImgOut *o, const char *type, const unsigned char *data, size_t n) {
    unsigned char head[8] = { (unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8), (unsigned char)n };
    memcpy(head + 4, type, 4);
    jabu_img_out_add(o, head, 8);
    unsigned char *both = malloc(n + 4);
    if (both == NULL) { free(o->data); o->data = NULL; o->capacity = 1; return; }
    memcpy(both, type, 4);
    if (n) memcpy(both + 4, data, n);
    unsigned int crc = stbiw__crc32(both, (int)(n + 4));
    free(both);
    unsigned char tail[4] = { (unsigned char)(crc >> 24), (unsigned char)(crc >> 16), (unsigned char)(crc >> 8), (unsigned char)crc };
    jabu_img_out_add(o, data, n);
    jabu_img_out_add(o, tail, 4);
}

typedef struct { uint32_t key, count; uint64_t sum[4]; } JabuImgBin;
static int jabu_img_axis;
static int jabu_img_by_axis(const void *a, const void *b) {
    const JabuImgBin *x = a, *y = b;
    uint64_t u = x->sum[jabu_img_axis] / x->count, v = y->sum[jabu_img_axis] / y->count;
    return u < v ? -1 : u > v;
}

static void jabu_img_measure(const JabuImgBin *bin, size_t from, size_t to, uint64_t *score, int *axis) {
    uint64_t low[4] = { 255, 255, 255, 255 }, high[4] = { 0, 0, 0, 0 }, count = 0;
    for (size_t i = from; i < to; i++) {
        count += bin[i].count;
        for (int c = 0; c < 4; c++) {
            uint64_t v = bin[i].sum[c] / bin[i].count;
            if (v < low[c]) low[c] = v;
            if (v > high[c]) high[c] = v;
        }
    }
    *score = 0;
    *axis = 0;
    if (to - from < 2) return;
    for (int c = 0; c < 4; c++) {
        uint64_t s = (high[c] - low[c]) * (c == 3 ? 2 : 1) * (count + 1);
        if (s > *score) { *score = s; *axis = c; }
    }
}

/* Picks up to colors colors (median cut over a 5-5-5-3 bit histogram), or the exact colors when
 * the image has that few, and writes the PNG into out. */
static int jabu_img_palette_png(const unsigned char *p, int64_t width, int64_t height, int colors, JabuImgOut *out) {
    size_t n = (size_t)width * (size_t)height;
    unsigned char palette[256 * 4];
    int used = 0;
    unsigned char *index = malloc(n ? n : 1);
    if (index == NULL) return 0;
    /* exact: a small hash table of the colors, given up once there are too many */
    uint32_t keys[1024];
    int slots[1024];
    memset(slots, -1, sizeof slots);
    int exact = 1;
    for (size_t i = 0; i < n && exact; i++) {
        uint32_t c; memcpy(&c, p + i * 4, 4);
        uint32_t h = (c * 2654435761u) >> 22;
        while (slots[h] >= 0 && keys[h] != c) h = (h + 1) & 1023;
        if (slots[h] < 0) {
            if (used == colors) { exact = 0; break; }
            keys[h] = c;
            slots[h] = used;
            memcpy(palette + used * 4, &c, 4);
            used++;
        }
        index[i] = (unsigned char)slots[h];
    }
    if (!exact) {
        uint32_t *where = calloc(1 << 18, sizeof(uint32_t));
        if (where == NULL) { free(index); return 0; }
        size_t bins = 0;
        for (size_t i = 0; i < n; i++) {
            const unsigned char *q = p + i * 4;
            uint32_t key = ((uint32_t)(q[0] >> 3) << 13) | ((uint32_t)(q[1] >> 3) << 8) | ((uint32_t)(q[2] >> 3) << 3) | (q[3] >> 5);
            if (where[key] == 0) where[key] = (uint32_t)++bins;
        }
        JabuImgBin *bin = calloc(bins, sizeof(JabuImgBin));
        if (bin == NULL) { free(where); free(index); return 0; }
        for (size_t i = 0; i < n; i++) {
            const unsigned char *q = p + i * 4;
            uint32_t key = ((uint32_t)(q[0] >> 3) << 13) | ((uint32_t)(q[1] >> 3) << 8) | ((uint32_t)(q[2] >> 3) << 3) | (q[3] >> 5);
            JabuImgBin *b = &bin[where[key] - 1];
            b->key = key;
            b->count++;
            for (int c = 0; c < 4; c++) b->sum[c] += q[c];
        }
        /* boxes are runs of bin; each split takes the box with the widest spread times its pixels */
        size_t start[257] = { 0, bins };
        uint64_t score[256];
        int axis[256], boxes = 1;
        jabu_img_measure(bin, start[0], start[1], &score[0], &axis[0]);
        while (boxes < colors) {
            int pick = -1;
            for (int k = 0; k < boxes; k++) if (score[k] > 0 && (pick < 0 || score[k] > score[pick])) pick = k;
            if (pick < 0) break;
            jabu_img_axis = axis[pick];
            qsort(bin + start[pick], start[pick + 1] - start[pick], sizeof(JabuImgBin), jabu_img_by_axis);
            uint64_t total = 0, half = 0;
            for (size_t i = start[pick]; i < start[pick + 1]; i++) total += bin[i].count;
            size_t cut = start[pick];
            while (cut < start[pick + 1] - 1 && half + bin[cut].count <= total / 2) half += bin[cut++].count;
            if (cut == start[pick]) cut++;
            memmove(start + pick + 2, start + pick + 1, (size_t)(boxes - pick) * sizeof(size_t));
            memmove(score + pick + 2, score + pick + 1, (size_t)(boxes - pick - 1) * sizeof(uint64_t));
            memmove(axis + pick + 2, axis + pick + 1, (size_t)(boxes - pick - 1) * sizeof(int));
            start[pick + 1] = cut;
            boxes++;
            jabu_img_measure(bin, start[pick], start[pick + 1], &score[pick], &axis[pick]);
            jabu_img_measure(bin, start[pick + 1], start[pick + 2], &score[pick + 1], &axis[pick + 1]);
        }
        for (int k = 0; k < boxes; k++) {
            uint64_t sum[4] = { 0, 0, 0, 0 }, count = 0;
            for (size_t i = start[k]; i < start[k + 1]; i++) {
                for (int c = 0; c < 4; c++) sum[c] += bin[i].sum[c];
                count += bin[i].count;
                where[bin[i].key] = (uint32_t)k;
            }
            for (int c = 0; c < 4; c++) palette[k * 4 + c] = (unsigned char)((sum[c] + count / 2) / (count ? count : 1));
        }
        used = boxes;
        for (size_t i = 0; i < n; i++) {
            const unsigned char *q = p + i * 4;
            index[i] = (unsigned char)where[((uint32_t)(q[0] >> 3) << 13) | ((uint32_t)(q[1] >> 3) << 8) | ((uint32_t)(q[2] >> 3) << 3) | (q[3] >> 5)];
        }
        free(bin);
        free(where);
    }
    unsigned char *rows = malloc(n + (size_t)height);
    if (rows == NULL) { free(index); return 0; }
    for (int64_t y = 0; y < height; y++) {
        rows[y * (width + 1)] = 0;
        memcpy(rows + y * (width + 1) + 1, index + y * width, (size_t)width);
    }
    free(index);
    int zipped_length = 0;
    unsigned char *zipped = stbi_zlib_compress(rows, (int)(n + (size_t)height), &zipped_length, 9);
    free(rows);
    if (zipped == NULL) return 0;
    unsigned char header[13] = { (unsigned char)(width >> 24), (unsigned char)(width >> 16), (unsigned char)(width >> 8), (unsigned char)width,
                                 (unsigned char)(height >> 24), (unsigned char)(height >> 16), (unsigned char)(height >> 8), (unsigned char)height,
                                 8, 3, 0, 0, 0 };
    unsigned char rgb[256 * 3], alpha[256];
    int last_clear = 0;
    for (int k = 0; k < used; k++) {
        memcpy(rgb + k * 3, palette + k * 4, 3);
        alpha[k] = palette[k * 4 + 3];
        if (alpha[k] != 255) last_clear = k + 1;
    }
    jabu_img_out_add(out, "\x89PNG\r\n\x1a\n", 8);
    jabu_img_chunk(out, "IHDR", header, 13);
    jabu_img_chunk(out, "PLTE", rgb, (size_t)used * 3);
    if (last_clear) jabu_img_chunk(out, "tRNS", alpha, (size_t)last_clear);
    jabu_img_chunk(out, "IDAT", zipped, (size_t)zipped_length);
    jabu_img_chunk(out, "IEND", NULL, 0);
    free(zipped);
    return out->data != NULL;
}

/* Encodes into memory. format: 1 png, 2 jpg, 3 bmp, 4 png with a palette of quality colors. */
static int jabu_img_encode(int64_t data, int64_t width, int64_t height, int64_t format, int64_t quality, JabuImgOut *out) {
    const unsigned char *pixels = jabu_std_image_bytes(data);
    if (format == 4) return jabu_img_palette_png(pixels, width, height, quality < 2 ? 2 : quality > 256 ? 256 : (int)quality, out);
    int ok = format == 1 ? stbi_write_png_to_func(jabu_img_to_out, out, (int)width, (int)height, 4, pixels, (int)width * 4)
           : format == 2 ? stbi_write_jpg_to_func(jabu_img_to_out, out, (int)width, (int)height, 4, pixels, (int)(quality < 1 ? 1 : quality > 100 ? 100 : quality))
           : stbi_write_bmp_to_func(jabu_img_to_out, out, (int)width, (int)height, 4, pixels);
    return ok && out->data != NULL;
}

/* The encoded file as a block the collector owns; its size comes from width_raw(). */
static int64_t jabu_std__image__encode_raw(int64_t data, int64_t width, int64_t height, int64_t format, int64_t quality) {
    jabu_std_ok();
    JabuImgOut out = { NULL, 0, 0 };
    if (!jabu_img_encode(data, width, height, format, quality, &out)) {
        free(out.data);
        jabu_std_fail("could not encode the image (not enough memory?)");
        return 0;
    }
    unsigned char *block = (unsigned char *)jabu_alloc(out.length);
    memcpy(block, out.data, out.length);
    free(out.data);
    jabu_std_image_width = (int64_t)out.length;
    return (int64_t)(intptr_t)block;
}

static void jabu_std__image__save_palette_raw(int64_t data, int64_t width, int64_t height, const char *path, int64_t colors) {
    jabu_std_ok();
    JabuImgOut out = { NULL, 0, 0 };
    if (!jabu_img_encode(data, width, height, 4, colors, &out)) {
        free(out.data);
        jabu_std_fail(jabu_concat("could not write ", path));
        return;
    }
    errno = 0;
    FILE *file = fopen(path, "wb");
    if (file == NULL) jabu_std_fail(jabu_concat_n(3, "could not write ", path, jabu_std_reason()));
    else if (fwrite(out.data, 1, out.length, file) != out.length || fclose(file) != 0) jabu_std_fail(jabu_concat("could not write ", path));
    free(out.data);
}
