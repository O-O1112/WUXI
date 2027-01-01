/* WUXI Hardware Abstraction Layer (v0.6.0)
 *
 * Clean dual-layer interface separating verified zero-float software engines
 * from future Unicorn-verified native firmware bridges (LVGL GPU / AudioFlinger
 * + Opus). Unverified hardware backends ALWAYS return WUXI_HAL_UNSUPPORTED
 * (-38) rather than calling raw firmware addresses.
 */
#ifndef WUXI_HAL_H
#define WUXI_HAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WUXI_HAL_OK           0
#define WUXI_HAL_ERR_ARG      (-22)
#define WUXI_HAL_UNSUPPORTED  (-38)

enum wuxi_gpu_backend {
    WUXI_GPU_BACKEND_SW      = 0, /* Verified zero-alloc RGB565 software rasterizer */
    WUXI_GPU_BACKEND_LVGL_HW = 1, /* Future Unicorn-verified lv_gpu_draw_* bridge */
};

enum wuxi_audio_backend {
    WUXI_AUDIO_BACKEND_NONE    = 0, /* Honest stub until af_stream_* + Opus verified */
    WUXI_AUDIO_BACKEND_AF_OPUS = 1, /* Future Unicorn-verified MEMS capture + Opus */
};

struct wuxi_gpu_ops {
    uint32_t backend;
    void (*line_565)(uint16_t *fb, int32_t w, int32_t h,
                     int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                     uint16_t color);
    void (*tri_565)(uint16_t *fb, int32_t w, int32_t h,
                    int32_t x0, int32_t y0,
                    int32_t x1, int32_t y1,
                    int32_t x2, int32_t y2,
                    uint16_t color);
    void (*blur_row_565)(const uint16_t *src, uint16_t *dst,
                         uint32_t width, uint32_t radius);
};

struct wuxi_audio_ops {
    uint32_t backend;
    int32_t (*capture_start)(uint32_t sample_rate_hz, uint32_t channels);
    int32_t (*capture_read)(int16_t *pcm_out, uint32_t max_samples);
    int32_t (*capture_stop)(void);
    int32_t (*opus_encode)(const int16_t *pcm_in, uint32_t samples,
                           uint8_t *opus_out, uint32_t out_cap);
};

/* Active HAL accessors (always non-NULL) */
const struct wuxi_gpu_ops *wuxi_hal_gpu(void);
const struct wuxi_audio_ops *wuxi_hal_audio(void);

/* Registration hooks for Unicorn-verified hardware backends */
int32_t wuxi_hal_register_gpu_hw(const struct wuxi_gpu_ops *ops);
int32_t wuxi_hal_register_audio_hw(const struct wuxi_audio_ops *ops);

/* Reset back to safe default backends (useful for teardown / tests) */
void wuxi_hal_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* WUXI_HAL_H */
