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
    assert(total == 2000u); /* Zero drift: 4 * 500 ms = 2000 ms exact */
    assert(pairs[0] > pairs[2]); /* Downbeat accented */

    /* Edge guard: invalid pointers/tiny buffer return 0 */
    assert(od_haptic_synth(0, pairs, 16u) == 0u);
    assert(od_haptic_synth(&sp, pairs, 2u) == 0u);

    /* 2. Integer sqrt & Q16.16 magnitude */
    assert(od_isqrt_u32(0u) == 0);
    assert(od_isqrt_u32(144u) == 12);
    assert(od_isqrt_u32(1000000u) == 1000);
    int32_t v[3] = { 3 * 65536, 4 * 65536, 0 };
    uint32_t mag = od_vec3_mag_q16(v);
    assert(mag == 5u * 65536u);

    /* 3. EMA filter converges smoothly */
    int32_t st[3] = { 0, 0, 0 };
    int32_t tgt[3] = { 65536, -65536, 32768 };
    for (int i = 0; i < 64; i++) od_vec3_ema_q16(st, tgt, 64u);
    assert(st[0] > 65000 && st[1] < -65000 && st[2] > 32500);

    /* 4. Q16.16 lerp & ease-out cubic */
    assert(od_lerp_q16(100, 200, 0u) == 100);
    assert(od_lerp_q16(100, 200, 32768u) == 150);
    assert(od_lerp_q16(100, 200, 65536u) == 200);
    assert(od_lerp_q16(100, 200, 99999u) == 200); /* clamped */
    assert(od_ease_out_cubic_q16(0u) == 0u);
    assert(od_ease_out_cubic_q16(65536u) == 65536u);
    assert(od_ease_out_cubic_q16(32768u) == 57344u); /* 1 - 0.5^3 = 0.875 */

    /* 5. Bayer 4x4 RGB888->RGB565 dithering endpoints & mid-tone variance */
    assert(od_rgb888_to_rgb565_bayer(0, 0, 0, 0, 0) == 0x0000u);
    assert(od_rgb888_to_rgb565_bayer(255, 255, 255, 3, 3) == 0xFFFFu);
    uint16_t d0 = od_rgb888_to_rgb565_bayer(124, 124, 124, 0, 0);
    uint16_t d1 = od_rgb888_to_rgb565_bayer(124, 124, 124, 0, 3);
    assert(d0 != d1); /* Ordered spatial dithering breaks flat banding */

    /* 6. RGB565 O(W) sliding box blur preserves constant color & blurs step edge */
    uint16_t src[16], dst[16];
    for (int i = 0; i < 16; i++) src[i] = 0xF800u;
    od_rgb565_boxblur_row(src, dst, 16u, 3u);
    for (int i = 0; i < 16; i++) assert(dst[i] == 0xF800u);
    for (int i = 0; i < 8; i++) src[i] = 0x0000u;
    for (int i = 8; i < 16; i++) src[i] = 0xFFFFu;
    od_rgb565_boxblur_row(src, dst, 16u, 2u);
    assert(dst[0] == 0x0000u && dst[15] == 0xFFFFu);
    assert(dst[7] > 0x0000u && dst[7] < 0xFFFFu);

    printf("ALL 6 DSP SUITES PASSED! bar_ms=%u mag=%u ease50=%u dither=%04x/%04x\n",
           total, mag, od_ease_out_cubic_q16(32768u), d0, d1);
    return 0;
}
