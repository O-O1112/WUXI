#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "wuxi_hal.h"

static int g_hw_audio_started = 0;

static int32_t mock_cap_start(uint32_t sr, uint32_t ch) {
    assert(sr == 16000u && ch == 1u);
    g_hw_audio_started = 1;
    return WUXI_HAL_OK;
}
static int32_t mock_cap_read(int16_t *pcm, uint32_t n) {
    (void)pcm; (void)n; return 0;
}
static int32_t mock_cap_stop(void) {
    g_hw_audio_started = 0; return WUXI_HAL_OK;
}
static int32_t mock_opus(const int16_t *pcm, uint32_t n, uint8_t *out, uint32_t cap) {
    (void)pcm; (void)n; (void)out; (void)cap; return 0;
}

int main(void)
{
    uint16_t fb[16 * 16];
    const struct wuxi_gpu_ops *gpu;
    const struct wuxi_audio_ops *aud;
    struct wuxi_gpu_ops bad_gpu = {0};
    struct wuxi_audio_ops hw_aud = {
        WUXI_AUDIO_BACKEND_AF_OPUS,
        mock_cap_start, mock_cap_read, mock_cap_stop, mock_opus
    };

    memset(fb, 0, sizeof(fb));
    gpu = wuxi_hal_gpu();
    aud = wuxi_hal_audio();
    assert(gpu != 0 && gpu->backend == WUXI_GPU_BACKEND_SW);
    assert(aud != 0 && aud->backend == WUXI_AUDIO_BACKEND_NONE);

    /* Default SW GPU rasterizer works */
    gpu->line_565(fb, 16, 16, 0, 0, 15, 15, 0xFFFFu);
    assert(fb[0] == 0xFFFFu && fb[15 * 16 + 15] == 0xFFFFu);

    /* Default Audio backend honestly reports UNSUPPORTED */
    assert(aud->capture_start(16000u, 1u) == WUXI_HAL_UNSUPPORTED);
    assert(aud->capture_read(0, 0u) == WUXI_HAL_UNSUPPORTED);
    assert(aud->capture_stop() == WUXI_HAL_UNSUPPORTED);
    assert(aud->opus_encode(0, 0u, 0, 0u) == WUXI_HAL_UNSUPPORTED);

    /* Validation rejects incomplete HW registration */
    assert(wuxi_hal_register_gpu_hw(&bad_gpu) == WUXI_HAL_ERR_ARG);
    assert(wuxi_hal_register_audio_hw(&hw_aud) == WUXI_HAL_OK);
    assert(wuxi_hal_audio()->backend == WUXI_AUDIO_BACKEND_AF_OPUS);
    assert(wuxi_hal_audio()->capture_start(16000u, 1u) == WUXI_HAL_OK);
    assert(g_hw_audio_started == 1);
    assert(wuxi_hal_audio()->capture_stop() == WUXI_HAL_OK);

    /* Reset restores safe defaults */
    wuxi_hal_reset();
    assert(wuxi_hal_audio()->backend == WUXI_AUDIO_BACKEND_NONE);

    printf("ALL HAL SUITES PASSED! sw_gpu=OK default_audio=%d\n", WUXI_HAL_UNSUPPORTED);
    return 0;
}
