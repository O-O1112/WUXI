#ifndef WUXI_CORE_H
#define WUXI_CORE_H

#include <stdint.h>

/* 1. Zero-Alloc RGB565 Rasterizer (pairs with od_project_3d_q16) */
void wuxi_draw_line_565(uint16_t *fb, int32_t w, int32_t h,
                        int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                        uint16_t color);

void wuxi_fill_tri_565(uint16_t *fb, int32_t w, int32_t h,
                       int32_t x0, int32_t y0,
                       int32_t x1, int32_t y1,
                       int32_t x2, int32_t y2,
                       uint16_t color);

/* 2. Zero-Heap 64-Point Q15 Radix-2 Fixed-Point FFT Spectrum Analyzer
 * Input:  64 real Q15-ish samples (e.g. -16384..+16384).
 * Output: 32 magnitude bins (0..DC..Nyquist-1). */
void wuxi_fft64_mag(const int16_t samples[64], uint16_t mag_out[32]);

/* 3. Bounds-Checked Single-Byte RLE Decoder (Xiaomi/LVGL 8 polarity)
 * op & 0x80: copy (op & 0x7F) literal bytes.
 * else:      repeat next byte `op` times.
 * Returns decoded byte count, or 0 on truncated/overflowed stream. */
uint32_t wuxi_rle_decode(const uint8_t *src, uint32_t src_len,
                         uint8_t *dst, uint32_t dst_cap);

#endif /* WUXI_CORE_H */
