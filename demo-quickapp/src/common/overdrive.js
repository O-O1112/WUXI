/**
 * WUXI (OVERDRIVE) QuickApp / JS Helper SDK (v0.5.0)
 *
 * Lightweight zero-dependency helpers matching `sdk/overdrive_sdk.h`,
 * `include/overdrive_fx.h`, and `include/wuxi_core.h`.
 */

export const WUXI_VERSION = '0.5.0';

export const OD_TOPICS = Object.freeze({
  BATTERY: 'overdrive.battery',
  HAPTIC: 'overdrive.haptic',
  BRIGHT: 'overdrive.bright',
  WAKELOCK: 'overdrive.wakelock',
  BPM: 'overdrive.bpm',
  SELFTEST: 'overdrive.selftest',
});

/**
 * Generates an alternating [onMs, offMs, ...] LRA rhythm array (matches C `od_haptic_synth`).
 * @param {{ bpm?: number, energy?: number, swingPct?: number, beats?: number }} opts
 * @returns {number[]}
 */
export function synthHapticPattern(opts = {}) {
  const bpm = Math.max(60, Math.min(200, (opts.bpm ?? 120) | 0));
  const energy = Math.max(0, Math.min(100, (opts.energy ?? 75) | 0));
  const swingPct = Math.max(0, Math.min(35, (opts.swingPct ?? 0) | 0));
  const beats = Math.max(2, Math.min(8, (opts.beats ?? 4) | 0));

  const beatMs = Math.floor(60000 / bpm);
  const baseOn = 18 + Math.floor((energy * 54) / 100);
  const swingMs = Math.floor((beatMs * swingPct) / 100);
  const out = [];

  for (let i = 0; i < beats; i++) {
    let on = baseOn;
    let slot = beatMs;
    if (i === 0) on += 14;
    else if (beats >= 4 && i === Math.floor(beats / 2)) on += 8;
    if ((i & 1) === 0) slot += swingMs;
    else if (slot > swingMs) slot -= swingMs;
    if (on + 24 >= slot) on = slot > 24 ? slot - 24 : 12;
    const off = slot > on ? slot - on : 12;
    out.push(on, off);
  }
  return out;
}

export const HAPTIC_PRESETS = Object.freeze({
  heartbeat: (bpm = 72) => synthHapticPattern({ bpm, energy: 55, swingPct: 0, beats: 4 }),
  edm: (bpm = 128) => synthHapticPattern({ bpm, energy: 90, swingPct: 8, beats: 4 }),
  swing: (bpm = 112) => synthHapticPattern({ bpm, energy: 70, swingPct: 18, beats: 4 }),
});

/**
 * Q16.16 ease-out cubic (matches C `od_ease_out_cubic_q16`).
 * @param {number} t01 normalized progress in [0, 1]
 * @returns {number} eased value in [0, 1]
 */
export function easeOutCubic(t01) {
  const t = Math.max(0, Math.min(1, Number(t01) || 0));
  const inv = 1 - t;
  return 1 - inv * inv * inv;
}

/**
 * Perspective projection matching C `od_project_3d_q16` convention.
 * @param {[number, number, number]} p 3D point (z > 0.25)
 * @param {number} focalPx focal length in pixels
 * @param {number} cx screen center X
 * @param {number} cy screen center Y
 * @returns {[number, number] | null}
 */
export function project3d(p, focalPx, cx, cy) {
  if (!p || p[2] < 0.25) return null;
  return [
    Math.round(cx + (p[0] * focalPx) / p[2]),
    Math.round(cy - (p[1] * focalPx) / p[2]),
  ];
}
