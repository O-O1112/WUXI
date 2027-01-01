#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "wuxi_core.h"
#include "overdrive_fx.h"

int main(void)
{
    /* 1. Rasterizer: line + filled triangle */
    uint16_t fb[32 * 32];
    memset(fb, 0, sizeof(fb));
    wuxi_draw_line_565(fb, 32, 32, 0, 0, 31, 31, 0xFFFFu);
    assert(fb[0] == 0xFFFFu && fb[15 * 32 + 15] == 0xFFFFu && fb[31 * 32 + 31] == 0xFFFFu);

    memset(fb, 0, sizeof(fb));
    wuxi_fill_tri_565(fb, 32, 32, 16, 4, 4, 28, 28, 28, 0x07E0u);
    uint32_t filled = 0u;
    for (int i = 0; i < 32 * 32; i++) if (fb[i] == 0x07E0u) filled++;
    assert(filled > 250u && filled < 360u); /* approx area = 24*24/2 = 288 */

    /* 2. 64-pt Q15 FFT detects pure sine at bin k = 8 */
    int16_t sig[64];
    uint16_t mag[32];
    for (int n = 0; n < 64; n++) {
        int32_t deg = (360 * 8 * n) / 64;
        sig[n] = (int16_t)((od_sin_q16(deg) * 16000) >> 16);
    }
    wuxi_fft64_mag(sig, mag);
    uint32_t peak_bin = 0u;
    for (uint32_t i = 1u; i < 32u; i++) {
        if (mag[i] > mag[peak_bin]) peak_bin = i;
    }
    assert(peak_bin == 8u);

    /* 3. Streaming RLE decode + overflow guard */
    const uint8_t rle_ok[] = { 0x05, 0xAA, 0x83, 0x11, 0x22, 0x33 };
    uint8_t out[8] = {0};
    uint32_t dec = wuxi_rle_decode(rle_ok, sizeof(rle_ok), out, sizeof(out));
    assert(dec == 8u);
    const uint8_t expected[8] = { 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x11, 0x22, 0x33 };
    assert(memcmp(out, expected, 8u) == 0);
    assert(wuxi_rle_decode(rle_ok, sizeof(rle_ok), out, 4u) == 0u); /* overflow rejected */

    printf("ALL 3 WUXI CORE SUITES PASSED! tri_px=%u fft_peak_bin=%u(mag=%u) rle=%u\n",
           filled, peak_bin, mag[peak_bin], dec);
    return 0;
}
