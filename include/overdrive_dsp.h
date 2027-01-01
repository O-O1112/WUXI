#ifndef OVERDRIVE_DSP_H
#define OVERDRIVE_DSP_H

#include <stdint.h>

/* 1. Adaptive LRA Haptic Music Synthesizer (zero-float, BPM + swing + energy) */
struct od_haptic_spec {
    uint16_t bpm;          /* 60..200 */
    uint8_t  energy;       /* 0..100 */
    uint8_t  swing_pct;    /* 0..35 (% offset for off-beats) */
    uint8_t  beats;        /* 2..8 */
};

/* Generates alternating [on_ms, off_ms, ...] into out_pairs (capacity >= beats*2).
 * Returns number of uint16_t elements written. */
uint32_t od_haptic_synth(const struct od_haptic_spec *spec,
                         uint16_t *out_pairs, uint32_t out_cap);

/* 2. Q16.16 Fixed-Point Fast Vector / IMU / Animation Primitives */
int32_t  od_isqrt_u32(uint32_t x);
void     od_vec3_ema_q16(int32_t state[3], const int32_t sample[3], uint16_t alpha_q8);
uint32_t od_vec3_mag_q16(const int32_t v[3]);
int32_t  od_lerp_q16(int32_t a, int32_t b, uint32_t t_q16);
uint32_t od_ease_out_cubic_q16(uint32_t t_q16);

/* 3. Zero-Alloc RGB565 GFX Primitives (for glass UI & band-free gradients) */
void     od_rgb565_boxblur_row(const uint16_t *src, uint16_t *dst, uint32_t width, uint32_t radius);
uint16_t od_rgb888_to_rgb565_bayer(uint8_t r, uint8_t g, uint8_t b, uint32_t x, uint32_t y);

#endif /* OVERDRIVE_DSP_H */
