/* OVERDRIVE — Free Open-Source Hardware Power Suite for Canopus ABI 2.
 *
 * Zero hardcoded firmware addresses: uses only official Supervisor Service
 * Objects (ctx->haptics, ctx->display, ctx->system, ctx->bus, ctx->ui,
 * ctx->log) so the module is portable across Band 9 Pro, Band 10/10 Pro,
 * Band 11, and Redmi Watch 6.
 */
#include "canopus_module_entry.h"
#include "canopus_ui.h"
#include "canopus_strings.h"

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
};

/* Multi-beat linear-motor rhythm patterns (alternating vibrate / pause ms). */
static const uint16_t k_pattern_beat[] = { 35, 90, 55, 220, 35, 90, 75, 220 };
static const uint16_t k_pattern_kick[] = { 60, 120, 60, 120, 30, 60, 30, 60, 90, 180 };
static const uint16_t k_pattern_wave[] = { 20, 40, 35, 40, 55, 40, 80, 40, 55, 40, 35, 40, 20, 80 };

static struct {
    int32_t  wake_lock_id;
    uint32_t brightness_idx;
    uint32_t haptic_plays;
    uint32_t last_rc;
} s_state = { -1, 3u, 0u, 0u };

static const uint32_t k_brightness_steps[] = { 25u, 50u, 75u, 100u };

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

static void publish_telemetry(const struct canopus_context_v1 *ctx)
{
    if (canopus_services_has(ctx, CANOPUS_SVC_SYSTEM, 1) && ctx->system && ctx->system->battery_level) {
        uint32_t bat = ctx->system->battery_level(ctx);
        publish_bus_u32(ctx, "overdrive.battery", bat);
    }
}

static int32_t play_pattern(const struct canopus_context_v1 *ctx,
                            const uint16_t *pat, uint32_t count, uint32_t id)
{
    int32_t rc = CANOPUS_SVC_ERR_UNSUPPORTED;
    if (canopus_services_has(ctx, CANOPUS_SVC_HAPTICS, 1) &&
        ctx->haptics && ctx->haptics->vibrate_pattern) {
        rc = ctx->haptics->vibrate_pattern(ctx, pat, count);
    }
    if (rc >= 0) {
        s_state.haptic_plays++;
        publish_bus_u32(ctx, "overdrive.haptic", id);
    }
    s_state.last_rc = (uint32_t)rc;
    return rc;
}

static int32_t render(const struct canopus_context_v1 *ctx, struct canopus_ui_context_v1 *ui)
{
    struct canopus_ui_tree_v1 *tree = 0;
    const char *title = "OVERDRIVE";
    char bat_buf[16] = "--";
    char res_buf[24] = "--";
    char up_buf[20]  = "--";
    char brt_buf[16] = "--";
    char play_buf[16];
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
            uint32_t secs = (uint32_t)(ctx->system->uptime_ms(ctx) / 1000u);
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
    fmt_u32(play_buf, s_state.haptic_plays);

    struct canopus_ui_navigation_page_props_v1 page = { sizeof(page), title, str_len(title) };

    const char *lbl_model = TR(ctx, LABEL_MODEL);
    const char *lbl_bat   = TR(ctx, LABEL_BATTERY);
    const char *lbl_res   = TR(ctx, LABEL_RES);
    const char *lbl_up    = TR(ctx, LABEL_UPTIME);
    const char *lbl_brt   = TR(ctx, LABEL_BRIGHT);
    const char *lbl_plays = TR(ctx, LABEL_PLAYS);

    const char *act_beat  = TR(ctx, ACT_BEAT);
    const char *act_kick  = TR(ctx, ACT_KICK);
    const char *act_wave  = TR(ctx, ACT_WAVE);
    const char *act_stop  = TR(ctx, ACT_STOP);
    const char *act_brt   = TR(ctx, ACT_BRIGHT);
    const char *act_ref   = TR(ctx, ACT_REFRESH);
    const char *sw_wake   = TR(ctx, SW_WAKELOCK);

    struct canopus_ui_status_row_props_v1 r_model = { sizeof(r_model), lbl_model, str_len(lbl_model), model_str, str_len(model_str) };
    struct canopus_ui_status_row_props_v1 r_bat   = { sizeof(r_bat),   lbl_bat,   str_len(lbl_bat),   bat_buf,   str_len(bat_buf) };
    struct canopus_ui_status_row_props_v1 r_res   = { sizeof(r_res),   lbl_res,   str_len(lbl_res),   res_buf,   str_len(res_buf) };
    struct canopus_ui_status_row_props_v1 r_up    = { sizeof(r_up),    lbl_up,    str_len(lbl_up),    up_buf,    str_len(up_buf) };
    struct canopus_ui_status_row_props_v1 r_brt   = { sizeof(r_brt),   lbl_brt,   str_len(lbl_brt),   brt_buf,   str_len(brt_buf) };
    struct canopus_ui_status_row_props_v1 r_plays = { sizeof(r_plays), lbl_plays, str_len(lbl_plays), play_buf,  str_len(play_buf) };

    struct canopus_ui_action_row_props_v1 a_beat = { sizeof(a_beat), act_beat, str_len(act_beat), "4-beat", 6u, EV_HAPTIC_BEAT, 1u };
    struct canopus_ui_action_row_props_v1 a_kick = { sizeof(a_kick), act_kick, str_len(act_kick), "EDM",    3u, EV_HAPTIC_KICK, 1u };
    struct canopus_ui_action_row_props_v1 a_wave = { sizeof(a_wave), act_wave, str_len(act_wave), "Sweep",  5u, EV_HAPTIC_WAVE, 1u };
    struct canopus_ui_action_row_props_v1 a_stop = { sizeof(a_stop), act_stop, str_len(act_stop), "Cancel", 6u, EV_HAPTIC_STOP, 1u };
    struct canopus_ui_action_row_props_v1 a_brt  = { sizeof(a_brt),  act_brt,  str_len(act_brt),  brt_buf,  str_len(brt_buf), EV_BRIGHT_STEP, 1u };
    struct canopus_ui_action_row_props_v1 a_ref  = { sizeof(a_ref),  act_ref,  str_len(act_ref),  "Bus",    3u, EV_REFRESH, 1u };
    struct canopus_ui_switch_row_props_v1 t_wake = { sizeof(t_wake), sw_wake,  str_len(sw_wake),  "", 0u, EV_WAKELOCK, (s_state.wake_lock_id >= 0) ? 1u : 0u, 1u };

    int32_t rc = ctx->ui->tree_begin(ui, &tree);
    if (rc != CANOPUS_UI_OK) return rc;

    rc = ctx->ui->navigation_page(tree, 1u, &page);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 2u, &r_model);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 3u, &r_bat);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 4u, &r_res);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 5u, &r_up);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 6u, &r_brt);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->status_row(tree, 7u, &r_plays);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->switch_row(tree, 8u, &t_wake);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 9u, &a_brt);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 10u, &a_beat);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 11u, &a_kick);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 12u, &a_wave);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 13u, &a_stop);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->action_row(tree, 14u, &a_ref);
    if (rc == CANOPUS_UI_OK) rc = ctx->ui->end(tree);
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
    (void)user_data;
    if (event->type != CANOPUS_UI_EVENT_ACTIVATE &&
        event->type != CANOPUS_UI_EVENT_VALUE_CHANGED) {
        return CANOPUS_UI_OK;
    }

    switch (event->event_id) {
    case EV_HAPTIC_BEAT:
        (void)play_pattern(ctx, k_pattern_beat, sizeof(k_pattern_beat) / sizeof(k_pattern_beat[0]), 1u);
        break;
    case EV_HAPTIC_KICK:
        (void)play_pattern(ctx, k_pattern_kick, sizeof(k_pattern_kick) / sizeof(k_pattern_kick[0]), 2u);
        break;
    case EV_HAPTIC_WAVE:
        (void)play_pattern(ctx, k_pattern_wave, sizeof(k_pattern_wave) / sizeof(k_pattern_wave[0]), 3u);
        break;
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
    case EV_REFRESH:
        publish_telemetry(ctx);
        break;
    default:
        return CANOPUS_UI_ERR_ARGUMENT;
    }

    return render(ctx, ui);
}

static const struct canopus_ui_entry_v1 s_entry = {
    sizeof(struct canopus_ui_entry_v1), "OVERDRIVE", on_open, on_event, 0, 0, 0, 0, 0, 0,
};

static int32_t on_prepare(const struct canopus_context_v1 *ctx)
{
    (void)ctx;
    return 0;
}

static int32_t on_activate(const struct canopus_context_v1 *ctx)
{
    if (canopus_services_has(ctx, CANOPUS_SVC_LOG, 1) && ctx->services && ctx->services->log_write) {
        ctx->services->log_write(ctx, CANOPUS_LOG_INFO, "overdrive v0.1.0 active");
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
    "0.1.0",
    "",
    "",
    on_prepare,
    on_activate,
    on_deactivate,
    on_stop,
    on_query,
    0,
    0,
};

CANOPUS_MODULE_ENTRY(s_descriptor)
