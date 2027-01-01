#include "overdrive_fx.h"

static uint32_t u64_div_u32_fx(uint64_t n, uint32_t d)
{
    uint32_t rem = 0u;
    uint32_t q = 0u;
    int i;
    if ((n >> 32) == 0u) return (uint32_t)n / d;
    for (i = 63; i >= 0; i--) {
        uint32_t bit = (uint32_t)((n >> i) & 1u);
        uint32_t carry = rem >> 31;
        rem = (rem << 1) | bit;
        if (carry || rem >= d) {
            rem -= d;
            if (i < 32) q |= (1u << i);
        }
    }
    return q;
}

static int32_t s64_div_s32_fx(int64_t n, int32_t d)
{
    int neg = 0;
    uint64_t un;
    uint32_t ud;
    uint32_t q;
    if (n < 0) { un = (uint64_t)(-(n + 1)) + 1u; neg ^= 1; } else { un = (uint64_t)n; }
    if (d < 0) { ud = (uint32_t)(-(d + 1)) + 1u; neg ^= 1; } else { ud = (uint32_t)d; }
    q = u64_div_u32_fx(un, ud);
    return neg ? -(int32_t)q : (int32_t)q;
}

/* Parabolic Q16.16 sine approximation (Bhaskara-inspired, zero ROM tables).
 * Input: integer degrees (any range, wrapped to 0..359).
 * Output: [-65536, +65536], max error < 0.002. */
int32_t od_sin_q16(int32_t angle_deg)
{
    int32_t a = angle_deg % 360;
    int32_t neg = 0;
    if (a < 0) a += 360;
    if (a >= 180) { a -= 180; neg = 1; }
    /* Bhaskara I in pure 32-bit unsigned integer arithmetic:
     * sin(x) ~= 4x(180 - x) / (40500 - x(180 - x))
     * max t = 90 * 90 = 8100 -> t << 18 = 2,123,366,400 < UINT32_MAX */
    uint32_t t = (uint32_t)a * (uint32_t)(180 - a);
    uint32_t num = t << 18;
    uint32_t den = 40500u - t;
    int32_t val = (int32_t)(num / den);
    return neg ? -val : val;
}

int32_t od_cos_q16(int32_t angle_deg)
{
    return od_sin_q16(angle_deg + 90);
}

void od_vec3_rotate_y_q16(const int32_t in[3], int32_t out[3], int32_t angle_deg)
{
    int32_t s = od_sin_q16(angle_deg);
    int32_t c = od_cos_q16(angle_deg);
    int32_t x = in[0];
    int32_t y = in[1];
    int32_t z = in[2];
    out[0] = (int32_t)((((int64_t)x * c) + ((int64_t)z * s)) >> 16);
    out[1] = y;
    out[2] = (int32_t)((((int64_t)-x * s) + ((int64_t)z * c)) >> 16);
}

int od_project_3d_q16(const int32_t p[3], int32_t focal_px,
                      int32_t cx, int32_t cy, int32_t *sx, int32_t *sy)
{
    /* Require positive depth >= 0.25 (16384 in Q16.16) to avoid divide-by-zero */
    if (!p || !sx || !sy || p[2] < 16384) return 0;
    *sx = cx + s64_div_s32_fx((int64_t)p[0] * (int64_t)focal_px, p[2]);
    *sy = cy - s64_div_s32_fx((int64_t)p[1] * (int64_t)focal_px, p[2]);
    return 1;
}

void od_particle_step(struct od_particle_q16 *p,
                      int32_t gravity_q16,
                      uint16_t bounce_q8,
                      int32_t min_x_q16, int32_t max_x_q16,
                      int32_t min_y_q16, int32_t max_y_q16)
{
    uint32_t b = (bounce_q8 > 256u) ? 256u : (uint32_t)bounce_q8;
    if (!p) return;
    p->vy += gravity_q16;
    p->x  += p->vx;
    p->y  += p->vy;

    if (p->x < min_x_q16) {
        p->x = min_x_q16;
        p->vx = (int32_t)((-(int64_t)p->vx * (int64_t)b) >> 8);
    } else if (p->x > max_x_q16) {
        p->x = max_x_q16;
        p->vx = (int32_t)((-(int64_t)p->vx * (int64_t)b) >> 8);
    }
    if (p->y < min_y_q16) {
        p->y = min_y_q16;
        p->vy = (int32_t)((-(int64_t)p->vy * (int64_t)b) >> 8);
    } else if (p->y > max_y_q16) {
        p->y = max_y_q16;
        p->vy = (int32_t)((-(int64_t)p->vy * (int64_t)b) >> 8);
    }
}

/* Classic bit-expanded RGB565 blend (alpha 0..255, zero branching) */
uint16_t od_rgb565_blend(uint16_t dst, uint16_t src, uint8_t alpha)
{
    uint32_t a = ((uint32_t)alpha + 4u) >> 3; /* 0..32 */
    if (a == 0u) return dst;
    if (a >= 32u) return src;
    uint32_t d = ((uint32_t)dst | ((uint32_t)dst << 16)) & 0x07E0F81Fu;
    uint32_t s = ((uint32_t)src | ((uint32_t)src << 16)) & 0x07E0F81Fu;
    uint32_t r = ((((s - d) * a) >> 5) + d) & 0x07E0F81Fu;
    return (uint16_t)(r | (r >> 16));
}

/* Saturating additive glow for lighting / sparks on AMOLED black */
uint16_t od_rgb565_add_glow(uint16_t dst, uint16_t glow)
{
    uint32_t r = ((dst >> 11) & 0x1Fu) + ((glow >> 11) & 0x1Fu);
    uint32_t g = ((dst >> 5)  & 0x3Fu) + ((glow >> 5)  & 0x3Fu);
    uint32_t b = (dst & 0x1Fu)         + (glow & 0x1Fu);
    if (r > 31u) r = 31u;
    if (g > 63u) g = 63u;
    if (b > 31u) b = 31u;
    return (uint16_t)((r << 11) | (g << 5) | b);
}
