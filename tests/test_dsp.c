#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "overdrive_dsp.h"

int main(void)
{
    /* 1. Haptic synthesizer: 120 BPM (500 ms/beat), 4 beats, energy 80, swing 10% */
    struct od_haptic_spec sp = { 120u, 80u, 10u, 4u };
    uint16_t pairs[16] = {0};
    uint32_t n = od_haptic_synth(&sp, pairs, 16u);
    assert(n == 8u);
    uint32_t total = 0u;
    for (uint32_t i = 0u; i < n; i++) total += pairs[i];
    assert(total == 2000u); /* Zero drift: 4 * 500 ms = 2000 ms exact! */
    assert(pairs[0] > pairs[2]); /* Downbeat accented */

    /* 2. Integer sqrt & Q16.16 magnitude */
    assert(od_isqrt_u32(0u) == 0);
    assert(od_isqrt_u32(144u) == 12);
    assert(od_isqrt_u32(1000000u) == 1000);
    int32_t v[3] = { 3 * 65536, 4 * 65536, 0 };
    uint32_t mag = od_vec3_mag_q16(v);
    assert(mag == 5u * 65536u); /* Exact 3-4-5 triangle! */

    /* 3. EMA filter converges smoothly */
    int32_t st[3] = { 0, 0, 0 };
    int32_t tgt[3] = { 65536, -65536, 32768 };
    for (int i = 0; i < 64; i++) od_vec3_ema_q16(st, tgt, 64u);
    assert(st[0] > 65000 && st[1] < -65000 && st[2] > 32500);

    /* 4. RGB565 O(W) sliding box blur preserves constant color exactly */
    uint16_t src[16], dst[16];
    for (int i = 0; i < 16; i++) src[i] = 0xF800u; /* pure red */
    od_rgb565_boxblur_row(src, dst, 16u, 3u);
    for (int i = 0; i < 16; i++) assert(dst[i] == 0xF800u);

    /* Step edge blurs symmetrically */
    for (int i = 0; i < 8; i++) src[i] = 0x0000u;
    for (int i = 8; i < 16; i++) src[i] = 0xFFFFu;
    od_rgb565_boxblur_row(src, dst, 16u, 2u);
    assert(dst[0] == 0x0000u && dst[15] == 0xFFFFu);
    assert(dst[7] > 0x0000u && dst[7] < 0xFFFFu);

    printf("ALL DSP TESTS PASSED! bar_ms=%u mag=%u beat0=%u/%u\n",
           total, mag, pairs[0], pairs[1]);
    return 0;
}
