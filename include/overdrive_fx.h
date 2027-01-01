#ifndef OVERDRIVE_FX_H
#define OVERDRIVE_FX_H

#include <stdint.h>

/* 1. Lookup-Free Q16.16 Trig & 3D Projection (angle_deg_q0: 0..359, wrapped) */
int32_t od_sin_q16(int32_t angle_deg);
int32_t od_cos_q16(int32_t angle_deg);
void    od_vec3_rotate_y_q16(const int32_t in[3], int32_t out[3], int32_t angle_deg);

/* Projects a Q16.16 3D point (x, y, z) to 2D screen (sx, sy).
 * Returns 1 if visible (z > focal_min), 0 if clipped behind camera. */
int od_project_3d_q16(const int32_t p[3], int32_t focal_px,
                      int32_t cx, int32_t cy, int32_t *sx, int32_t *sy);

/* 2. Fixed-Point Particle Physics (zero-heap, deterministic bounce) */
struct od_particle_q16 {
    int32_t x, y;   /* Q16.16 position */
    int32_t vx, vy; /* Q16.16 velocity per step */
};

void od_particle_step(struct od_particle_q16 *p,
                      int32_t gravity_q16,
                      uint16_t bounce_q8,
                      int32_t min_x_q16, int32_t max_x_q16,
                      int32_t min_y_q16, int32_t max_y_q16);

/* 3. Fast Bitwise RGB565 Alpha Blend & Saturating Additive Glow */
uint16_t od_rgb565_blend(uint16_t dst, uint16_t src, uint8_t alpha);
uint16_t od_rgb565_add_glow(uint16_t dst, uint16_t glow);

#endif /* OVERDRIVE_FX_H */
