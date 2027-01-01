#include "wuxi_hal.h"
#include "overdrive_dsp.h"
#include "wuxi_core.h"

/* Default verified zero-alloc RGB565 software GPU backend */
static const struct wuxi_gpu_ops k_gpu_sw = {
    WUXI_GPU_BACKEND_SW,
    wuxi_draw_line_565,
    wuxi_fill_tri_565,
    od_rgb565_boxblur_row,
};

/* Honest unsupported audio backend (never fabricates PCM/Opus output) */
static int32_t audio_none_start(uint32_t sr, uint32_t ch)
{
    (void)sr; (void)ch;
    return WUXI_HAL_UNSUPPORTED;
}

static int32_t audio_none_read(int16_t *pcm_out, uint32_t max_samples)
{
    (void)pcm_out; (void)max_samples;
    return WUXI_HAL_UNSUPPORTED;
}

static int32_t audio_none_stop(void)
{
    return WUXI_HAL_UNSUPPORTED;
}

static int32_t audio_none_opus(const int16_t *pcm_in, uint32_t samples,
                               uint8_t *opus_out, uint32_t out_cap)
{
    (void)pcm_in; (void)samples; (void)opus_out; (void)out_cap;
    return WUXI_HAL_UNSUPPORTED;
}

static const struct wuxi_audio_ops k_audio_none = {
    WUXI_AUDIO_BACKEND_NONE,
    audio_none_start,
    audio_none_read,
    audio_none_stop,
    audio_none_opus,
};

static const struct wuxi_gpu_ops *s_gpu = &k_gpu_sw;
static const struct wuxi_audio_ops *s_audio = &k_audio_none;

const struct wuxi_gpu_ops *wuxi_hal_gpu(void)
{
    return s_gpu ? s_gpu : &k_gpu_sw;
}

const struct wuxi_audio_ops *wuxi_hal_audio(void)
{
    return s_audio ? s_audio : &k_audio_none;
}

int32_t wuxi_hal_register_gpu_hw(const struct wuxi_gpu_ops *ops)
{
    if (!ops || !ops->line_565 || !ops->tri_565 || !ops->blur_row_565) {
        return WUXI_HAL_ERR_ARG;
    }
    s_gpu = ops;
    return WUXI_HAL_OK;
}

int32_t wuxi_hal_register_audio_hw(const struct wuxi_audio_ops *ops)
{
    if (!ops || !ops->capture_start || !ops->capture_read ||
        !ops->capture_stop || !ops->opus_encode) {
        return WUXI_HAL_ERR_ARG;
    }
    s_audio = ops;
    return WUXI_HAL_OK;
}

void wuxi_hal_reset(void)
{
    s_gpu = &k_gpu_sw;
    s_audio = &k_audio_none;
}
