# OVERDRIVE `v0.2.0` — Bento Hardware Runtime SDK

Pure developer-focused, **100% free & open-source** hardware power suite on **Canopus ABI 2**.
No bundled games or bloat — just five cleanly separated, zero-heap, Cortex-M33-ready compartments that any QuickApp or Canopus module can call.

| Compartment | Header / Topic | What It Gives Developers |
| :--- | :--- | :--- |
| **1. Haptic Synth** | `od_haptic_synth()` | Zero-float, drift-free BPM + swing + energy LRA motor rhythm generator |
| **2. Glass Blur GFX** | `od_rgb565_boxblur_row()` | Zero-alloc `O(W)` sliding-window RGB565 horizontal blur (radius-independent cost) |
| **3. IMU / 3D Math** | `od_isqrt_u32()`, `od_vec3_ema_q16()`, `od_vec3_mag_q16()` | Deterministic Q16.16 fixed-point vector filter & overflow-safe magnitude |
| **4. Display Guard** | `ctx->display` | Safe wake-lock (auto-released on deactivate), brightness steps, resolution probe |
| **5. Telemetry Bus** | `OD_TOPIC_*` | Standardized `overdrive.battery` / `haptic` / `bright` / `wakelock` pub/sub topics |

## Quick Example (C)
```c
#include "overdrive_sdk.h"

struct od_haptic_spec edm = od_haptic_preset_edm(128);
uint16_t pattern[8];
uint32_t count = od_haptic_synth(&edm, pattern, 8);
ctx->haptics->vibrate_pattern(ctx, pattern, count);
```

## Build & Verify
```powershell
# Host unit tests (MSYS2 UCRT64 GCC)
gcc -O2 -Wall -Wextra -Werror -I include src/overdrive_dsp.c tests/test_dsp.c -o build/test_dsp.exe
.\build\test_dsp.exe

# Cortex-M33 object compile (LLVM Clang)
clang --target=thumbv8m.main-none-eabihf -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard `
  -ffreestanding -fno-builtin -fno-stack-protector -Os -Wall -Wextra -Werror `
  -I ../Canopus/sdk/c -I include -I sdk -c src/overdrive_dsp.c -o build/overdrive_dsp.o
```

## Roadmap
- `v0.3.0`: Verified `n67cn v3.1.190` GPU/UI hook & MEMS mic + native Opus capture bridge (tested in Unicorn ARM before hardware).
