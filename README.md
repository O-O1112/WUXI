<p align="center">
  <img src="assets/wuxi_icon_512.png" width="112" alt="WUXI icon" />
</p>

# WUXI `v0.5.0`

免費開源、零依賴、零浮點的 **Canopus ABI 2** 硬體運算與觸覺引擎，專為 Xiaomi Smart Band 系列（已於 **Band 9 Pro `3.1.190`** 實機載入驗證）打造。

## 功能模組

| 模組 | 檔案 | 能力 |
| :--- | :--- | :--- |
| **1. DSP 與觸覺合成** | `src/overdrive_dsp.c` | 零浮點 BPM + Swing + Energy LRA 節奏合成、`isqrt`、Q16.16 EMA / 向量長度 / 緩動、`O(W)` RGB565 滑動模糊、Bayer 4×4 抖動 |
| **2. 3D 投影與混色** | `src/overdrive_fx.c` | 無查表 Bhaskara Q16.16 sin/cos、Y 軸旋轉、透視投影、粒子反彈物理、RGB565 位元混合與飽和光暈 |
| **3. WUXI Core** | `src/wuxi_core.c` | Bresenham 畫線、掃描線三角形填色、64 點 Q15 基 2 FFT（32 頻段）、邊界檢查單字節 RLE 解碼 |
| **4. Canopus 原生介面** | `src/overdrive.c` | 三分區介面（系統遙測 / 觸覺與顯示 / WUXI 引擎）、BPM 步進（72/100/128/150）、一鍵真機自檢（4/4 OK）、自動釋放 WakeLock、多語系 `en-US / zh-CN / zh-TW` |
| **5. 開發者 SDK** | `sdk/overdrive_sdk.h`, `sdk/overdrive.js` | C / JS 雙端對齊介面，含 Bus 主題常數 `overdrive.{battery,haptic,bright,wakelock,bpm,selftest}` |
| **6. 演示快應用** | `demo-quickapp/` | 純黑白極簡風小米快應用示範：BPM 觸覺合成器（含波形預覽與 `@system.vibrator` 播放）、3D 旋轉立方體、FFT 動態條 |

## 快速開始（開發者）

```c
#include "overdrive_sdk.h"

struct od_haptic_spec edm = od_haptic_preset_edm(128);
uint16_t pattern[8];
uint32_t count = od_haptic_synth(&edm, pattern, 8);
ctx->haptics->vibrate_pattern(ctx, pattern, count);
```

```js
import { synthHapticPattern, easeOutCubic, project3d, OD_TOPICS } from './sdk/overdrive.js';

const pattern = synthHapticPattern({ bpm: 128, energy: 90, swingPct: 8, beats: 4 });
```

## 建置與驗證

```powershell
# 1. Cortex-M33 編譯 + Host 單元測試（DSP / FX / WUXI Core）+ JS/C 一致性
.\scripts\build_and_test.ps1

# 2. 使用官方 Canopus CLI 打包（WSL2）
canopus package --build
canopus package verify dist/overdrive-0.5.0.canopus
```

> 所有 C 程式碼在 `-Wall -Wextra -Werror` 下零警告、零 `libgcc` 64 位元除法依賴（`0 undefined`），駐留記憶體約 **8 KB**。

## 已知限制與缺陷（誠實聲明）

- **Band 9 Pro（`3.1.190`）自訂震動波形尚未支援**：Canopus Supervisor 在 `n67cn 3.1.190` 上目前預設關閉 `SUP_VIBRATE = 0`，因此 `vibrate()` 與 `vibrate_pattern()` 會回傳 `-38 UNSUPPORTED`。`WUXI` 已實作自動降級呼叫 `vibrate_preset(CANOPUS_HAPTIC_CLICK)`，但上游採用的 `o66` 效果號 `18u` 在 Band 9 Pro 尚未經過真機驗證（`device: not_probed`），按壓震動可能無反應。
- **目前釋出為 Band 9 Pro 專版**：因舊版 Band 9 Pro Canopus Supervisor 不認得 `"portable-thumbv8m"`（會回傳 `-18 描述無效`），目前 `v0.5.1` 以 `kind = "target"` 綁定 `xiaomi-band-9-pro-3.1.190` 釋出。
- **演示快應用為原始碼範例**：`demo-quickapp/` 僅示範 `sdk/overdrive.js` 呼叫方式；快應用端 `@system.vibrator` 目前僅使用 `short` 模式相容呼叫，並非直接穿透呼叫 Canopus 原生馬達驅動。
- **未經過其他機型真機實測**：僅在 Xiaomi Smart Band 9 Pro（`3.1.190`）與 Host 單元測試 / 模擬 Supervisor 環境驗證，其他手環型號請自行測試。

## 聲明與授權

- **永久免費開源**：本專案所有原創程式碼與圖示免費公開，禁止包裝收費轉售。
- 僅透過官方 Canopus Supervisor 服務物件呼叫硬體能力，不包含任何未驗證的韌體硬編碼位址，亦不含任何小米官方私有資源。
