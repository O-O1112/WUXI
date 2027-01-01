/* WUXI (overdrive) — Free Open-Source Hardware Runtime Suite for Canopus ABI 2.
 *
 * Uses only official Supervisor Service Objects (ctx->haptics, ctx->display,
 * ctx->system, ctx->bus, ctx->ui, ctx->services) with zero hardcoded firmware
 * addresses. Supports both target-bound (e.g. Band 9 Pro 3.1.190) and portable
 * builds via WUXI_TARGET_ID.
 */
#include "canopus_module_entry.h"
#include "canopus_ui.h"
#include "canopus_strings.h"
#include "overdrive_sdk.h"
#include "overdrive_fx.h"
#include "wuxi_core.h"
#include "wuxi_hal.h"

#define WUXI_VERSION "0.6.0"
#define WUXI_BUILD_ID "wuxi-" WUXI_VERSION

#ifdef CANOPUS_TARGET_ID
#define WUXI_TARGET_ID CANOPUS_TARGET_ID
#else
#define WUXI_TARGET_ID "portable-thumbv8m"
#endif

#define TR(ctx, key) text_or_key(canopus_i18n_tr(ctx, STR_##key), #key)

static const char *text_or_key(const char *text, const char *key)
{
    return (text && text[0]) ? text : key;
}

enum {
    EV_HAPTIC_BEAT = 1,
    EV_HAPTIC_KICK = 2,
    EV_HAPTIC_WAVE = 3,
    EV_HAPTIC_STOP = 4,
    EV_BRIGHT_STEP = 5,
    EV_WAKELOCK    = 6,
    EV_REFRESH     = 7,
    EV_BPM_STEP    = 8,
    EV_SELFTEST    = 9,
};

static struct {
    int32_t  wake_lock_id;
    uint32_t brightness_idx;
    uint32_t bpm_idx;
    uint32_t haptic_plays;
    uint32_t last_rc;
    uint32_t selftest_mask; /* bits 0..3: DSP, 3D, FFT, RLE */
    uint32_t selftest_runs;
} s_state = { -1, 3u, 2u, 0u, 0u, 0u, 0u };

static const uint32_t k_brightness_steps[] = { 25u, 50u, 75u, 100u };
static const uint16_t k_bpm_steps[]        = { 72u, 100u, 128u, 150u };

static uint32_t u64_div_u32(uint64_t n, uint32_t d)
{
    uint32_t hi = (uint32_t)(n >> 32);
    uint32_t lo = (uint32_t)n;
    uint32_t rem = 0u;
    uint32_t q = 0u;
    int i;
    if (hi == 0u) return lo / d;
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

static uint32_t str_len(const char *s)
{
    uint32_t n = 0u;
    if (!s) return 0u;
    while (s[n] != '\0') n++;
    return n;
}

static void fmt_u32(char *out, uint32_t v)
{
    char tmp[12];
    uint32_t n = 0u, i;
    do {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v != 0u);
    for (i = 0u; i < n; i++) out[i] = tmp[n - 1u - i];
    out[n] = '\0';
}

static void fmt_u32_suffix(char *out, uint32_t v, const char *suffix)
{
    uint32_t n = 0u, j = 0u;
    fmt_u32(out, v);
    while (out[n] != '\0') n++;
    while (suffix[j] != '\0') out[n++] = suffix[j++];
    out[n] = '\0';
}

static void publish_bus_u32(const struct canopus_context_v1 *ctx, const char *topic, uint32_t val)
{
    if (canopus_services_has(ctx, CANOPUS_SVC_BUS, 1) && ctx->bus && ctx->bus->publish) {
        (void)ctx->bus->publish(ctx, topic, &val, sizeof(val));
    }
}

static uint32_t wuxi_hal_capability_mask(const struct canopus_context_v1 *ctx)
{
    uint32_t mask = 0u;
    const struct wuxi_gpu_ops *gpu = wuxi_hal_gpu();
    const struct wuxi_audio_ops *aud = wuxi_hal_audio();
    if (gpu && gpu->backend == WUXI_GPU_BACKEND_SW) mask |= 1u;
    if (gpu && gpu->backend == WUXI_GPU_BACKEND_LVGL_HW) mask |= 2u;
    if (aud && aud->backend == WUXI_AUDIO_BACKEND_AF_OPUS) mask |= 4u;
    if (canopus_services_has(ctx, CANOPUS_SVC_QUICKAPP, 1) &&
        ctx->quickapp && ctx->quickapp->register_feature) {
        mask |= 8u;
    }
    return mask;
}

static void publish_telemetry(const struct canopus_context_v1 *ctx)
{
    if (canopus_services_has(ctx, CANOPUS_SVC_SYSTEM, 1) && ctx->system && ctx->system->battery_level) {
        uint32_t bat = ctx->system->battery_level(ctx);
        publish_bus_u32(ctx, "overdrive.battery", bat);
    }
    publish_bus_u32(ctx, "overdrive.bpm", (uint32_t)k_bpm_steps[s_state.bpm_idx]);
    publish_bus_u32(ctx, "overdrive.hal", wuxi_hal_capability_mask(ctx));
    if (s_state.selftest_runs > 0u) {
        publish_bus_u32(ctx, "overdrive.selftest", s_state.selftest_mask);
    }
}

/* Executes all 4 zero-float WUXI engines directly on the band CPU.
 * Returns bitmask: bit0=DSP, bit1=3D, bit2=FFT, bit3=RLE (0x0F = 4/4 PASS). */
static uint32_t run_engine_selftest(void)
{
    uint32_t mask = 0u;

    /* 1. DSP: BPM + swing haptic synthesizer & Q16 easing */
    {
        struct od_haptic_spec sp = od_haptic_preset_edm(k_bpm_steps[s_state.bpm_idx]);
        uint16_t pat[8];
        uint32_t n = od_haptic_synth(&sp, pat, 8u);
        uint32_t sum = 0u, i;
        for (i = 0u; i < n; i++) sum += pat[i];
        if (n == 8u && sum > 0u && od_ease_out_cubic_q16(65536u) == 65536) {
            mask |= 1u;
        }
    }

    /* 2. 3D FX: Bhaskara Q16.16 trig + perspective projection */
    {
        int32_t p[3] = { 65536, 0, 262144 };
        int32_t r[3];
        int32_t sx = 0, sy = 0;
        od_vec3_rotate_y_q16(p, r, 90);
        if (od_project_3d_q16(p, 200, 168, 240, &sx, &sy) && sx > 168 && sy == 240) {
            mask |= 2u;
        }
    }

    /* 3. FFT: 64-pt Q15 radix-2 spectrum peak at bin 8 */
    {
        int16_t samples[64];
        uint16_t mag[32];
        uint32_t i, peak_bin = 0u;
        uint16_t peak_val = 0u;
        for (i = 0u; i < 64u; i++) {
            samples[i] = (int16_t)(od_sin_q16((int32_t)((i * 8u * 360u) / 64u)) >> 2);
        }
        wuxi_fft64_mag(samples, mag);
        for (i = 1u; i < 32u; i++) {
            if (mag[i] > peak_val) { peak_val = mag[i]; peak_bin = i; }
        }
        if (peak_bin == 8u && peak_val > 1000u) {
            mask |= 4u;
        }
    }

    /* 4. RLE: bounds-checked Xiaomi / LVGL 8 decoder */
    {
        static const uint8_t src[] = { 0x04u, 0xAAu, 0x82u, 0x11u, 0x22u };
        uint8_t dst[6];
        uint32_t out_n = wuxi_rle_decode(src, (uint32_t)sizeof(src), dst, (uint32_t)sizeof(dst));
        if (out_n == 6u && dst[0] == 0xAAu && dst[3] == 0xAAu && dst[4] == 0x11u && dst[5] == 0x22u) {
            mask |= 8u;
        }
    }

    return mask;
}

static int32_t play_pattern(const struct canopus_context_v1 *ctx,
                            const uint16_t *pat, uint32_t count, uint32_t id)
{
    int32_t rc = CANOPUS_SVC_ERR_UNSUPPORTED;
    if (canopus_services_has(ctx, CANOPUS_SVC_HAPTICS, 1) && ctx->haptics) {
        if (ctx->haptics->vibrate_pattern) {
            rc = ctx->haptics->vibrate_pattern(ctx, pat, count);
        }
        /* Band 9 Pro 3.1.190 Supervisor exposes preset CLICK instead of raw pattern */
        if (rc < 0 && ctx->haptics->vibrate_preset) {
            rc = ctx->haptics->vibrate_preset(ctx, CANOPUS_HAPTIC_CLICK);
        }
    }
    if (rc >= 0) {
        s_state.haptic_plays++;
        publish_bus_u32(ctx, "overdrive.haptic", id);
    }
    s_state.last_rc = (uint32_t)rc;
    return rc;
}

static void fmt_selftest(char *out, uint32_t mask, uint32_t runs)
{
    uint32_t pass = 0u, i;
    if (runs == 0u) {
        out[0] = '-'; out[1] = '-'; out[2] = '\0';
        return;
    }
    for (i = 0u; i < 4u; i++) {
        if (mask & (1u << i)) pass++;
    }
    out[0] = (char)('0' + pass);
    out[1] = '/';
    out[2] = '4';
    out[3] = ' ';
    if (pass == 4u) {
        out[4] = 'O'; out[5] = 'K'; out[6] = '\0';
    } else {
        out[4] = '!'; out[5] = '\0';
    }
}

static int32_t render(const struct canopus_context_v1 *ctx, struct canopus_ui_context_v1 *ui)
{
    struct canopus_ui_tree_v1 *tree = 0;
    const char *title = "WUXI";
    char bat_buf[16]  = "--";
    char res_buf[24]  = "--";
    char up_buf[20]   = "--";
    char brt_buf[16]  = "--";
    char bpm_buf[16];
    char play_buf[16];
    char test_buf[12];
    uint32_t w = 0u, h = 0u;
    const char *model_str = "--";

    if (canopus_services_has(ctx, CANOPUS_SVC_SYSTEM, 1) && ctx->system) {
        if (ctx->system->device_model) {
            const char *m = ctx->system->device_model(ctx);
            if (m && m[0]) model_str = m;
        }
        if (ctx->system->battery_level) {
            uint32_t bat = ctx->system->battery_level(ctx);
            int chg = ctx->system->is_charging ? ctx->system->is_charging(ctx) : 0;
            fmt_u32_suffix(bat_buf, bat, chg ? "% +" : "%");
        }
        if (ctx->system->uptime_ms) {
            uint32_t secs = u64_div_u32(ctx->system->uptime_ms(ctx), 1000u);
            fmt_u32_suffix(up_buf, secs, "s");
        }
    }

    if (canopus_services_has(ctx, CANOPUS_SVC_DISPLAY, 1) && ctx->display) {
        if (ctx->display->get_resolution) {
            ctx->display->get_resolution(ctx, &w, &h);
            if (w && h) {
                char hb[12];
                uint32_t n = 0u, j = 0u;
                fmt_u32(res_buf, w);
                while (res_buf[n]) n++;
                res_buf[n++] = 'x';
                fmt_u32(hb, h);
                while (hb[j]) res_buf[n++] = hb[j++];
                res_buf[n] = '\0';
            }
        }
        if (ctx->display->get_brightness) {
            fmt_u32_suffix(brt_buf, ctx->display->get_brightness(ctx), "%");
        }
    }
    fmt_u32_suffix(bpm_buf, (uint32_t)k_bpm_steps[s_state.bpm_idx], " BPM");
    fmt_u32(play_buf, s_state.haptic_plays);
    fmt_selftest(test_buf, s_state.selftest_mask, s_state.selftest_runs);

    const char *sec_telem  = TR(ctx, SEC_TELEM);
    const char *sec_haptic = TR(ctx, SEC_HAPTIC);
    const char *sec_engine = TR(ctx, SEC_ENGINE);

    const char *lbl_model = TR(ctx, LABEL_MODEL);
    const char *lbl_bat   = TR(ctx, LABEL_BATTERY);
    const char *lbl_res   = TR(ctx, LABEL_RES);
    const char *lbl_up    = TR(ctx, LABEL_UPTIME);
    const char *lbl_brt   = TR(ctx, LABEL_BRIGHT);
    const char *lbl_plays = TR(ctx, LABEL_PLAYS);
    const char *lbl_test  = TR(ctx, LABEL_SELFTEST);

    const char *act_bpm   = TR(ctx, ACT_BPM);
    const char *act_beat  = TR(ctx, ACT_BEAT);
    const char *act_kick  = TR(ctx, ACT_KICK);
    const char *act_wave  = TR(ctx, ACT_WAVE);
    const char *act_stop  = TR(ctx, ACT_STOP);
    const char *act_brt   = TR(ctx, ACT_BRIGHT);
    const char *act_ref   = TR(ctx, ACT_REFRESH);
    const char *act_test  = TR(ctx, ACT_SELFTEST);
    const char *sw_wake   = TR(ctx, SW_WAKELOCK);

    const char *h_beat = TR(ctx, HINT_BEAT);
    const char *h_kick = TR(ctx, HINT_KICK);
    const char *h_wave = TR(ctx, HINT_WAVE);
    const char *h_stop = TR(ctx, HINT_STOP);
    const char *h_test = TR(ctx, HINT_TEST);
    const char *h_bus  = TR(ctx, HINT_BUS);

    struct canopus_ui_navigation_page_props_v1 page = { sizeof(page), title, str_len(title) };
    struct canopus_ui_section_props_v1 s1 = { sizeof(s1), sec_telem,  str_len(sec_telem) };
    struct canopus_ui_section_props_v1 s2 = { sizeof(s2), sec_haptic, str_len(sec_haptic) };
    struct canopus_ui_section_props_v1 s3 = { sizeof(s3), sec_engine, str_len(sec_engine) };

    struct canopus_ui_status_row_props_v1 r_model = { sizeof(r_model), lbl_model, str_len(lbl_model), model_str, str_len(model_str) };
    struct canopus_ui_status_row_props_v1 r_bat   = { sizeof(r_bat),   lbl_bat,   str_len(lbl_bat),   bat_buf,   str_len(bat_buf) };
    struct canopus_ui_status_row_props_v1 r_res   = { sizeof(r_res),   lbl_res,   str_len(lbl_res),   res_buf,   str_len(res_buf) };
    struct canopus_ui_status_row_props_v1 r_up    = { sizeof(r_up),    lbl_up,    str_len(lbl_up),    up_buf,    str_len(up_buf) };
    struct canopus_ui_status_row_props_v1 r_brt   = { sizeof(r_brt),   lbl_brt,   str_len(lbl_brt),   brt_buf,   str_len(brt_buf) };
    struct canopus_ui_status_row_props_v1 r_plays = { sizeof(r_plays), lbl_plays, str_len(lbl_plays), play_buf,  str_len(play_buf) };
    struct canopus_ui_status_row_props_v1 r_test  = { sizeof(r_test),  lbl_test,  str_len(lbl_test),  test_buf,  str_len(test_buf) };

    struct canopus_ui_switch_row_props_v1 t_wake = { sizeof(t_wake), sw_wake,  str_len(sw_wake),  "", 0u, EV_WAKELOCK, (s_state.wake_lock_id >= 0) ? 1u : 0u, 1u };
    struct canopus_ui_action_row_props_v1 a_brt  = { sizeof(a_brt),  act_brt,  str_len(act_brt),  brt_buf,  str_len(brt_buf),  EV_BRIGHT_STEP, 1u };
    struct canopus_ui_action_row_props_v1 a_bpm  = { sizeof(a_bpm),  act_bpm,  str_len(act_bpm),  bpm_buf,  str_len(bpm_buf),  EV_BPM_STEP,    1u };
    struct canopus_ui_action_row_props_v1 a_beat = { sizeof(a_beat), act_beat, str_len(act_beat), h_beat,   str_len(h_beat),   EV_HAPTIC_BEAT, 1u };
    struct canopus_ui_action_row_props_v1 a_kick = { sizeof(a_kick), act_kick, str_len(act_kick), h_kick,   str_len(h_kick),   EV_HAPTIC_KICK, 1u };
    struct canopus_ui_action_row_props_v1 a_wave = { sizeof(a_wave), act_wave, str_len(act_wave), h_wave,   str_len(h_wave),   EV_HAPTIC_WAVE, 1u };
    struct canopus_ui_action_row_props_v1 a_stop = { sizeof(a_stop), act_stop, str_len(act_stop), h_stop,   str_len(h_stop),   EV_HAPTIC_STOP, 1u };
    struct canopus_ui_action_row_props_v1 a_test = { sizeof(a_test), act_test, str_len(act_test), h_test,   str_len(h_test),   EV_SELFTEST,    1u };
    struct canopus_ui_action_row_props_v1 a_ref  = { sizeof(a_ref),  act_ref,  str_len(act_ref),  h_bus,    str_len(h_bus),    EV_REFRESH,     1u };

    int32_t rc = ctx->ui->tree_begin(ui, &tree);
    if (rc != CANOPUS_UI_OK) return rc;

    rc = ctx->ui->navigation_page(tree, 1u, &page);

    /* Section 1: Telemetry */
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->section(tree, 100u, &s1);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 101u, &r_model);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 102u, &r_bat);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 103u, &r_res);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 104u, &r_up);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 105u, &r_brt);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->end(tree);

    /* Section 2: Haptics & Display */
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->section(tree, 200u, &s2);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->switch_row(tree, 201u, &t_wake);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 202u, &a_brt);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 203u, &a_bpm);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 204u, &a_beat);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 205u, &a_kick);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 206u, &a_wave);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 207u, &a_stop);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->end(tree);

    /* Section 3: WUXI Engine */
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->section(tree, 300u, &s3);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 301u, &r_test);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 302u, &r_plays);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 303u, &a_test);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 304u, &a_ref);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->end(tree);

    if (rc == CANOPUS_UI_OK) rc = ctx->ui->end(tree); /* navigation_page */
    if (rc == CANOPUS_UI_OK) return ctx->ui->tree_commit(tree);

    ctx->ui->tree_abort(tree);
    return rc;
}

static int32_t on_open(const struct canopus_context_v1 *ctx,
                       struct canopus_ui_context_v1 *ui, void *user_data)
{
    (void)user_data;
    publish_telemetry(ctx);
    return render(ctx, ui);
}

static int32_t on_event(const struct canopus_context_v1 *ctx,
                        struct canopus_ui_context_v1 *ui,
                        const struct canopus_ui_event_v1 *event, void *user_data)
{
    uint16_t bpm = k_bpm_steps[s_state.bpm_idx];
    (void)user_data;
    if (event->type != CANOPUS_UI_EVENT_ACTIVATE &&
        event->type != CANOPUS_UI_EVENT_VALUE_CHANGED) {
        return CANOPUS_UI_OK;
    }

    switch (event->event_id) {
    case EV_HAPTIC_BEAT: {
        struct od_haptic_spec sp = od_haptic_preset_heartbeat(bpm);
        uint16_t pat[8];
        uint32_t n = od_haptic_synth(&sp, pat, 8u);
        (void)play_pattern(ctx, pat, n, 1u);
        break;
    }
    case EV_HAPTIC_KICK: {
        struct od_haptic_spec sp = od_haptic_preset_edm(bpm);
        uint16_t pat[8];
        uint32_t n = od_haptic_synth(&sp, pat, 8u);
        (void)play_pattern(ctx, pat, n, 2u);
        break;
    }
    case EV_HAPTIC_WAVE: {
        struct od_haptic_spec sp = od_haptic_preset_swing(bpm);
        uint16_t pat[8];
        uint32_t n = od_haptic_synth(&sp, pat, 8u);
        (void)play_pattern(ctx, pat, n, 3u);
        break;
    }
    case EV_HAPTIC_STOP:
        if (canopus_services_has(ctx, CANOPUS_SVC_HAPTICS, 1) &&
            ctx->haptics && ctx->haptics->cancel) {
            (void)ctx->haptics->cancel(ctx);
        }
        publish_bus_u32(ctx, "overdrive.haptic", 0u);
        break;
    case EV_BRIGHT_STEP:
        s_state.brightness_idx = (s_state.brightness_idx + 1u) %
                                 (uint32_t)(sizeof(k_brightness_steps) / sizeof(k_brightness_steps[0]));
        if (canopus_services_has(ctx, CANOPUS_SVC_DISPLAY, 1) &&
            ctx->display && ctx->display->set_brightness) {
            (void)ctx->display->set_brightness(ctx, k_brightness_steps[s_state.brightness_idx]);
        }
        publish_bus_u32(ctx, "overdrive.bright", k_brightness_steps[s_state.brightness_idx]);
        break;
    case EV_WAKELOCK:
        if (canopus_services_has(ctx, CANOPUS_SVC_DISPLAY, 1) && ctx->display) {
            if (s_state.wake_lock_id >= 0 && ctx->display->release_wake_lock) {
                (void)ctx->display->release_wake_lock(ctx, s_state.wake_lock_id);
                s_state.wake_lock_id = -1;
            } else if (s_state.wake_lock_id < 0 && ctx->display->acquire_wake_lock) {
                int32_t id = ctx->display->acquire_wake_lock(ctx, 1u);
                if (id >= 0) s_state.wake_lock_id = id;
            }
        }
        publish_bus_u32(ctx, "overdrive.wakelock", (s_state.wake_lock_id >= 0) ? 1u : 0u);
        break;
    case EV_BPM_STEP:
        s_state.bpm_idx = (s_state.bpm_idx + 1u) %
                          (uint32_t)(sizeof(k_bpm_steps) / sizeof(k_bpm_steps[0]));
        publish_bus_u32(ctx, "overdrive.bpm", (uint32_t)k_bpm_steps[s_state.bpm_idx]);
        break;
    case EV_SELFTEST:
        s_state.selftest_mask = run_engine_selftest();
        s_state.selftest_runs++;
        publish_bus_u32(ctx, "overdrive.selftest", s_state.selftest_mask);
        break;
    case EV_REFRESH:
        publish_telemetry(ctx);
        break;
    default:
        return CANOPUS_UI_ERR_ARGUMENT;
    }

    return render(ctx, ui);
}

static const struct canopus_ui_entry_v1 s_entry = {
    sizeof(struct canopus_ui_entry_v1), "WUXI", on_open, on_event, 0, 0, 0, 0, 0, 0,
};

static int32_t on_prepare(const struct canopus_context_v1 *ctx)
{
    (void)ctx;
    return 0;
}

static int32_t on_activate(const struct canopus_context_v1 *ctx)
{
    if (canopus_services_has(ctx, CANOPUS_SVC_LOG, 1) && ctx->services && ctx->services->log_write) {
        ctx->services->log_write(ctx, CANOPUS_LOG_INFO, "wuxi " WUXI_VERSION " active");
    }
    publish_telemetry(ctx);
    if (ctx->ui && ctx->ui->set_entry) {
        return ctx->ui->set_entry(ctx, &s_entry);
    }
    return 0;
}

static int32_t on_deactivate(const struct canopus_context_v1 *ctx)
{
    if (s_state.wake_lock_id >= 0 &&
        canopus_services_has(ctx, CANOPUS_SVC_DISPLAY, 1) &&
        ctx->display && ctx->display->release_wake_lock) {
        (void)ctx->display->release_wake_lock(ctx, s_state.wake_lock_id);
        s_state.wake_lock_id = -1;
    }
    if (ctx->ui && ctx->ui->set_entry) {
        (void)ctx->ui->set_entry(ctx, 0);
    }
    return 0;
}

static int32_t on_stop(const struct canopus_context_v1 *ctx)
{
    return on_deactivate(ctx);
}

static int32_t on_query(struct canopus_status_writer_v1 *writer)
{
    (void)writer;
    return 0;
}

static const struct canopus_module_descriptor_v1 s_descriptor = {
    sizeof(struct canopus_module_descriptor_v1),
    CANOPUS_ABI_MAJOR,
    CANOPUS_ABI_MINOR,
    0u,
    "overdrive",
    WUXI_VERSION,
    WUXI_BUILD_ID,
    WUXI_TARGET_ID,
    on_prepare,
    on_activate,
    on_deactivate,
    on_stop,
    on_query,
    0,
    0,
};

CANOPUS_MODULE_ENTRY(s_descriptor)
