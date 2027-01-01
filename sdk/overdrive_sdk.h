/* OVERDRIVE Developer SDK — Single unified header (v0.2.0 "Bento")
 *
 * Pure developer runtime for Xiaomi Vela wearables on Canopus ABI 2.
 * No bundled bloat games — clean, zero-heap, deterministic primitives:
 *
 *   1. HAPTICS   — Adaptive LRA music beat synthesizer (BPM + energy + swing)
 *   2. GFX       — Zero-alloc O(W) RGB565 sliding-window glass blur
 *   3. MATH/IMU  — Q16.16 fixed-point isqrt, EMA filter, overflow-safe mag
 *   4. DISPLAY   — Safe wake-lock, brightness control & screen metrics
 *   5. BUS/SYS   — Standardized telemetry event topics for inter-module IPC
 */
#ifndef OVERDRIVE_SDK_H
#define OVERDRIVE_SDK_H

#include "overdrive_dsp.h"
#include "overdrive_fx.h"

#define OVERDRIVE_SDK_VERSION_MAJOR 0u
#define OVERDRIVE_SDK_VERSION_MINOR 3u
#define OVERDRIVE_SDK_VERSION_PATCH 0u

/* Standardized Canopus Bus topics (payload: uint32_t little-endian) */
#define OD_TOPIC_BATTERY   "overdrive.battery"   /* 0..100 % */
#define OD_TOPIC_HAPTIC    "overdrive.haptic"    /* 0=stop, 1=beat, 2=kick, 3=wave */
#define OD_TOPIC_BRIGHT    "overdrive.bright"    /* 0..100 % */
#define OD_TOPIC_WAKELOCK  "overdrive.wakelock"  /* 0=released, 1=active */

/* Quick inline preset constructors for developer ergonomics */
static inline struct od_haptic_spec od_haptic_preset_heartbeat(uint16_t bpm)
{
    struct od_haptic_spec s = { bpm, 55u, 0u, 4u };
    return s;
}

static inline struct od_haptic_spec od_haptic_preset_edm(uint16_t bpm)
{
    struct od_haptic_spec s = { bpm, 90u, 8u, 4u };
    return s;
}

static inline struct od_haptic_spec od_haptic_preset_swing(uint16_t bpm)
{
    struct od_haptic_spec s = { bpm, 70u, 18u, 4u };
    return s;
}

#endif /* OVERDRIVE_SDK_H */
