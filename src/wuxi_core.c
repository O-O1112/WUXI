#include "wuxi_core.h"
#include "overdrive_dsp.h"
#include "overdrive_fx.h"

/* -------------------------------------------------------------------------
 * 1. Zero-Alloc RGB565 Rasterizer (Bresenham Line + Flat Scanline Triangle)
 * ------------------------------------------------------------------------- */
static void put_px(uint16_t *fb, int32_t w, int32_t h, int32_t x, int32_t y, uint16_t c)
{
    if (x >= 0 && x < w && y >= 0 && y < h) fb[y * w + x] = c;
}

void wuxi_draw_line_565(uint16_t *fb, int32_t w, int32_t h,
                        int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                        uint16_t color)
{
    if (!fb || w <= 0 || h <= 0) return;
    int32_t dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    int32_t dy = (y1 >= y0) ? (y0 - y1) : (y1 - y0); /* negative */
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;

    for (;;) {
        put_px(fb, w, h, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void swap_i32(int32_t *a, int32_t *b) { int32_t t = *a; *a = *b; *b = t; }

static void draw_span(uint16_t *fb, int32_t w, int32_t h, int32_t y, int32_t xl, int32_t xr, uint16_t c)
{
    if (y < 0 || y >= h) return;
    if (xl > xr) swap_i32(&xl, &xr);
    if (xl < 0) xl = 0;
    if (xr >= w) xr = w - 1;
    uint16_t *row = fb + y * w;
    for (int32_t x = xl; x <= xr; x++) row[x] = c;
}

void wuxi_fill_tri_565(uint16_t *fb, int32_t w, int32_t h,
                       int32_t x0, int32_t y0,
                       int32_t x1, int32_t y1,
                       int32_t x2, int32_t y2,
                       uint16_t color)
{
    if (!fb || w <= 0 || h <= 0) return;
    /* Sort vertices by y ascending */
    if (y0 > y1) { swap_i32(&y0, &y1); swap_i32(&x0, &x1); }
    if (y1 > y2) { swap_i32(&y1, &y2); swap_i32(&x1, &x2); }
    if (y0 > y1) { swap_i32(&y0, &y1); swap_i32(&x0, &x1); }
    if (y0 == y2) {
        int32_t xmin = x0 < x1 ? x0 : x1;
        int32_t xmax = x0 > x1 ? x0 : x1;
        if (x2 < xmin) xmin = x2;
        if (x2 > xmax) xmax = x2;
        draw_span(fb, w, h, y0, xmin, xmax, color);
        return;
    }

    int32_t total_h = y2 - y0;
    for (int32_t y = y0; y <= y2; y++) {
        int second = (y > y1) || (y1 == y0);
        int32_t seg_h = second ? (y2 - y1) : (y1 - y0);
        if (seg_h == 0) continue;
        int32_t ax = x0 + (int32_t)(((int64_t)(x2 - x0) * (y - y0)) / total_h);
        int32_t bx = second
            ? x1 + (int32_t)(((int64_t)(x2 - x1) * (y - y1)) / seg_h)
            : x0 + (int32_t)(((int64_t)(x1 - x0) * (y - y0)) / seg_h);
        draw_span(fb, w, h, y, ax, bx, color);
    }
}

/* -------------------------------------------------------------------------
 * 2. Zero-Heap 64-Point Q15 Radix-2 Iterative Cooley-Tukey FFT
 * ------------------------------------------------------------------------- */
void wuxi_fft64_mag(const int16_t samples[64], uint16_t mag_out[32])
{
    int32_t re[64], im[64];
    if (!samples || !mag_out) return;

    /* Bit-reversal copy (6-bit index) */
    for (uint32_t i = 0u; i < 64u; i++) {
        uint32_t j = ((i & 0x01u) << 5) | ((i & 0x02u) << 3) | ((i & 0x04u) << 1) |
                     ((i & 0x08u) >> 1) | ((i & 0x10u) >> 3) | ((i & 0x20u) >> 5);
        re[j] = (int32_t)samples[i];
        im[j] = 0;
    }

    /* 6 butterfly stages (m = 2, 4, 8, 16, 32, 64) */
    for (uint32_t size = 2u; size <= 64u; size <<= 1) {
        uint32_t half = size >> 1;
        int32_t step_deg = 360 / (int32_t)size;
        for (uint32_t start = 0u; start < 64u; start += size) {
            for (uint32_t k = 0u; k < half; k++) {
                int32_t deg = -(int32_t)k * step_deg;
                int32_t wr = od_cos_q16(deg); /* Q16.16 */
                int32_t wi = od_sin_q16(deg);
                uint32_t i0 = start + k;
                uint32_t i1 = i0 + half;
                int32_t tr = (int32_t)((((int64_t)re[i1] * wr) - ((int64_t)im[i1] * wi)) >> 16);
                int32_t ti = (int32_t)((((int64_t)re[i1] * wi) + ((int64_t)im[i1] * wr)) >> 16);
                re[i1] = (re[i0] - tr) >> 1;
                im[i1] = (im[i0] - ti) >> 1;
                re[i0] = (re[i0] + tr) >> 1;
                im[i0] = (im[i0] + ti) >> 1;
            }
        }
    }

    /* Magnitude of first 32 frequency bins */
    for (uint32_t i = 0u; i < 32u; i++) {
        uint32_t rr = (uint32_t)((int64_t)re[i] * re[i]);
        uint32_t ii = (uint32_t)((int64_t)im[i] * im[i]);
        uint32_t m = (uint32_t)od_isqrt_u32(rr + ii);
        mag_out[i] = (m > 65535u) ? 65535u : (uint16_t)m;
    }
}

/* -------------------------------------------------------------------------
 * 3. Bounds-Checked Single-Byte RLE Decoder (Xiaomi / LVGL 8 polarity)
 * ------------------------------------------------------------------------- */
uint32_t wuxi_rle_decode(const uint8_t *src, uint32_t src_len,
                         uint8_t *dst, uint32_t dst_cap)
{
    uint32_t ip = 0u, op = 0u;
    if (!src || !dst) return 0u;

    while (ip < src_len && op < dst_cap) {
        uint8_t ctrl = src[ip++];
        uint32_t count = (uint32_t)(ctrl & 0x7Fu);
        if (count == 0u || op + count > dst_cap) return 0u;
        if (ctrl & 0x80u) {
            if (ip + count > src_len) return 0u;
            for (uint32_t i = 0u; i < count; i++) dst[op++] = src[ip++];
        } else {
            if (ip >= src_len) return 0u;
            uint8_t val = src[ip++];
            for (uint32_t i = 0u; i < count; i++) dst[op++] = val;
        }
    }
    return op;
}
