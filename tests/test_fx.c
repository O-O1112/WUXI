#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "overdrive_fx.h"

int main(void)
{
    /* 1. Trig accuracy */
    assert(od_sin_q16(0) == 0);
    assert(abs(od_sin_q16(90) - 65536) <= 16);
    assert(abs(od_sin_q16(180)) <= 16);
    assert(abs(od_sin_q16(270) + 65536) <= 16);
    assert(abs(od_sin_q16(30) - 32768) <= 150); /* < 0.0023 error */
    assert(abs(od_cos_q16(0) - 65536) <= 16);
    assert(abs(od_cos_q16(180) + 65536) <= 16);

    /* 2. 3D Y-rotation + projection */
    int32_t in[3] = { 65536, 0, 0 }; /* (1, 0, 0) */
    int32_t out[3] = { 0 };
    od_vec3_rotate_y_q16(in, out, 90);
    assert(abs(out[0]) <= 32 && abs(out[2] + 65536) <= 32);

    int32_t p[3] = { 65536, 32768, 2 * 65536 }; /* (1, 0.5, 2) */
    int32_t sx = 0, sy = 0;
    assert(od_project_3d_q16(p, 100, 168, 240, &sx, &sy) == 1);
    assert(sx == 218 && sy == 215);
    int32_t behind[3] = { 0, 0, -65536 };
    assert(od_project_3d_q16(behind, 100, 168, 240, &sx, &sy) == 0);

    /* 3. Particle bounce */
    struct od_particle_q16 pt = { 0, 0, 0, 65536 };
    for (int i = 0; i < 10; i++) {
        od_particle_step(&pt, 16384, 200u, -100 * 65536, 100 * 65536, -100 * 65536, 5 * 65536);
    }
    assert(pt.y <= 5 * 65536);

    /* 4. RGB565 blend & saturating additive glow */
    assert(od_rgb565_blend(0x0000u, 0xFFFFu, 0u) == 0x0000u);
    assert(od_rgb565_blend(0x0000u, 0xFFFFu, 255u) == 0xFFFFu);
    uint16_t mid = od_rgb565_blend(0xF800u, 0x001Fu, 128u);
    assert(((mid >> 11) & 31u) > 10u && (mid & 31u) > 10u);
    assert(od_rgb565_add_glow(0xF800u, 0xF800u) == 0xF800u); /* saturates cleanly */
    assert(od_rgb565_add_glow(0xF800u, 0x001Fu) == 0xF81Fu);

    printf("ALL 4 FX/3D SUITES PASSED! proj=(%d,%d) blend=%04x\n", sx, sy, mid);
    return 0;
}
