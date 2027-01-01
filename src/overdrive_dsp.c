#include "overdrive_dsp.h"

/* Clamp helper */
static uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

/* 1. Adaptive LRA Haptic Music Synthesizer
 * Computes a resonant pulse duration proportional to beat energy, enforces
 * a crisp silent gap for LRA braking so consecutive beats never blur together,
 * and applies musical swing to alternating beats. */
uint32_t od_haptic_synth(const struct od_haptic_spec *spec,
                         uint16_t *out_pairs, uint32_t out_cap)
{
    uint32_t bpm, beats, beat_ms, base_on, swing_ms, i, written = 0u;
    if (!spec || !out_pairs || out_cap < 4u) return 0u;

    bpm = clamp_u32(spec->bpm, 60u, 200u);
    beats = clamp_u32(spec->beats, 2u, 8u);
    if (beats * 2u > out_cap) beats = out_cap / 2u;

    beat_ms = 60000u / bpm;
    /* LRA resonant pulse window: 18 ms (soft) to 72 ms (punchy) */
    base_on = 18u + ((uint32_t)clamp_u32(spec->energy, 0u, 100u) * 54u) / 100u;
    swing_ms = (beat_ms * (uint32_t)clamp_u32(spec->swing_pct, 0u, 35u)) / 100u;

    for (i = 0u; i < beats; i++) {
        uint32_t on = base_on;
        uint32_t slot = beat_ms;
        uint32_t off;
        /* Accent downbeat (beat 0) and halfway beat for musical groove */
        if (i == 0u) on += 14u;
        else if ((beats >= 4u) && (i == beats / 2u)) on += 8u;
        /* Swing: push even/odd durations symmetrically without drifting total bar length */
        if ((i & 1u) == 0u) slot += swing_ms;
        else if (slot > swing_ms) slot -= swing_ms;

        if (on + 24u >= slot) on = (slot > 24u) ? (slot - 24u) : 12u;
        off = (slot > on) ? (slot - on) : 12u;

        out_pairs[written++] = (uint16_t)on;
        out_pairs[written++] = (uint16_t)off;
    }
    return written;
}

/* 2. Exact integer square root (bit-by-bit, branch-clean, zero division) */
int32_t od_isqrt_u32(uint32_t x)
{
    uint32_t op = x;
    uint32_t res = 0u;
    uint32_t one = 1u << 30;
    while (one > op) one >>= 2;
    while (one != 0u) {
        if (op >= res + one) {
            op -= res + one;
            res = (res >> 1) + one;
        } else {
            res >>= 1;
        }
        one >>= 2;
    }
    return (int32_t)res;
}

/* Q16.16 exponential moving average low-pass filter (alpha_q8 in 0..256) */
void od_vec3_ema_q16(int32_t state[3], const int32_t sample[3], uint16_t alpha_q8)
{
    uint32_t a = (alpha_q8 > 256u) ? 256u : (uint32_t)alpha_q8;
    for (int i = 0; i < 3; i++) {
        int32_t diff = sample[i] - state[i];
        state[i] += (int32_t)(((int64_t)diff * (int64_t)a) >> 8);
    }
}

/* Q16.16 vector magnitude without overflow on full accelerometer ranges */
uint32_t od_vec3_mag_q16(const int32_t v[3])
{
    /* Scale down by 256 (Q8.8) before squaring, then scale back up after isqrt */
    int64_t x = (int64_t)v[0] >> 8;
    int64_t y = (int64_t)v[1] >> 8;
    int64_t z = (int64_t)v[2] >> 8;
    uint64_t sum = (uint64_t)(x * x + y * y + z * z);
    if (sum > 0xFFFFFFFFULL) sum = 0xFFFFFFFFULL;
    return (uint32_t)od_isqrt_u32((uint32_t)sum) << 8;
}

/* Q16.16 linear interpolation: a + (b - a) * t, t clamped to [0, 65536] */
int32_t od_lerp_q16(int32_t a, int32_t b, uint32_t t_q16)
{
    uint32_t t = (t_q16 > 65536u) ? 65536u : t_q16;
    return a + (int32_t)(((int64_t)(b - a) * (int64_t)t) >> 16);
}

/* Q16.16 ease-out cubic: 1 - (1 - t)^3, deterministic & branch-minimal */
uint32_t od_ease_out_cubic_q16(uint32_t t_q16)
{
    uint32_t t = (t_q16 > 65536u) ? 65536u : t_q16;
    uint32_t inv = 65536u - t;
    uint64_t inv2 = ((uint64_t)inv * (uint64_t)inv) >> 16;
    uint64_t inv3 = (inv2 * (uint64_t)inv) >> 16;
    return 65536u - (uint32_t)inv3;
}

/* Ordered 4x4 Bayer matrix (values 0..15) for banding-free AMOLED RGB565 gradients */
static const uint8_t k_bayer4[4][4] = {
    {  0u,  8u,  2u, 10u },
    { 12u,  4u, 14u,  6u },
    {  3u, 11u,  1u,  9u },
    { 15u,  7u, 13u,  5u },
};

uint16_t od_rgb888_to_rgb565_bayer(uint8_t r, uint8_t g, uint8_t b, uint32_t x, uint32_t y)
{
    uint32_t d = (uint32_t)k_bayer4[y & 3u][x & 3u];
    uint32_t r5 = ((uint32_t)r + (d >> 1)) >> 3;
    uint32_t g6 = ((uint32_t)g + (d >> 2)) >> 2;
    uint32_t b5 = ((uint32_t)b + (d >> 1)) >> 3;
    if (r5 > 31u) r5 = 31u;
    if (g6 > 63u) g6 = 63u;
    if (b5 > 31u) b5 = 31u;
    return (uint16_t)((r5 << 11) | (g6 << 5) | b5);
}

/* 3. Zero-Alloc O(W) Sliding-Window RGB565 Horizontal Blur
 * Uses constant-time running channel sums so cost is independent of blur radius. */
void od_rgb565_boxblur_row(const uint16_t *src, uint16_t *dst, uint32_t width, uint32_t radius)
{
    uint32_t win, sr = 0u, sg = 0u, sb = 0u, x, i;
    if (!src || !dst || width == 0u) return;
    if (radius == 0u) {
        for (x = 0u; x < width; x++) dst[x] = src[x];
        return;
    }
    if (radius >= width) radius = width - 1u;
    win = radius * 2u + 1u;

    /* Seed initial window centered at x = 0 with edge clamping */
    for (i = 0u; i <= radius; i++) {
        uint16_t p0 = src[0];
        uint16_t pi = src[(i < width) ? i : (width - 1u)];
        sr += (uint32_t)((p0 >> 11) & 0x1Fu);
        sg += (uint32_t)((p0 >> 5)  & 0x3Fu);
        sb += (uint32_t)(p0 & 0x1Fu);
        if (i > 0u) {
            sr += (uint32_t)((pi >> 11) & 0x1Fu);
            sg += (uint32_t)((pi >> 5)  & 0x3Fu);
            sb += (uint32_t)(pi & 0x1Fu);
        }
    }

    for (x = 0u; x < width; x++) {
        uint32_t r = (sr + (win >> 1)) / win;
        uint32_t g = (sg + (win >> 1)) / win;
        uint32_t b = (sb + (win >> 1)) / win;
        if (r > 31u) r = 31u;
        if (g > 63u) g = 63u;
        if (b > 31u) b = 31u;
        dst[x] = (uint16_t)((r << 11) | (g << 5) | b);

        /* Slide window by +1 */
        uint32_t rem_idx = (x > radius) ? (x - radius) : 0u;
        uint32_t add_idx = (x + radius + 1u < width) ? (x + radius + 1u) : (width - 1u);
        uint16_t pr = src[rem_idx];
        uint16_t pa = src[add_idx];
        sr = sr - ((pr >> 11) & 0x1Fu) + ((pa >> 11) & 0x1Fu);
        sg = sg - ((pr >> 5)  & 0x3Fu) + ((pa >> 5)  & 0x3Fu);
        sb = sb - (pr & 0x1Fu)         + (pa & 0x1Fu);
    }
}
