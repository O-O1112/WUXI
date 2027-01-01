<p align="center">
  <img src="assets/wuxi_icon_512.png" width="112" alt="WUXI icon" />
</p>

# WUXI `v1.0.0`

免費開源、零依賴、零浮點的 **Canopus ABI 2** 通用硬體運算與 3D/DSP 引擎，駐留僅 **12.6 KB**（`0 undefined`、無 `libgcc`）。

> 設計原則：**核心純通用、絕不為單一作品寫特例**；所有遊戲與應用程式皆透過公開標頭呼叫 `WUXI`。

## 核心模組

| 模組 | 檔案 | 能力 |
| :--- | :--- | :--- |
| **1. DSP 與觸覺合成** | `src/overdrive_dsp.c` | 零浮點 BPM + Swing + Energy LRA 節奏合成、`isqrt`、Q16.16 EMA / 向量長度 / 緩動、`O(W)` RGB565 滑動模糊、Bayer 4×4 抖動 |
| **2. 3D 數學與粒子** | `src/overdrive_fx.c` | 無查表 Bhaskara Q16.16 sin/cos、Y 軸旋轉、透視投影、粒子反彈物理、RGB565 位元混合與飽和光暈 |
| **3. 通用 3D 光柵化** | `src/wuxi_3d.c` | **逐像素 16-bit Z-buffer**、背面剔除、Lambert 平行光、距離霧化、**通用 3D 相機（yaw/pitch/roll）**、**仿射 RGB565 貼圖**、**2D Scissor 裁剪** |
| **4. 訊號與資源解碼** | `src/wuxi_core.c` | Bresenham 畫線、掃描線三角形、64 點 Q15 基 2 FFT（32 頻段）、邊界檢查單字節 RLE 解碼 |
| **5. 雙層硬體抽象層** | `src/wuxi_hal.c` | `wuxi_gpu_ops`（預設軟體光柵化，預留 LVGL GPU 註冊介面）與 `wuxi_audio_ops`（預設誠實回傳 `-38 UNSUPPORTED`）＋ `ctx->quickapp` 探針 |
| **6. 資產轉換工具** | `tools/obj2wuxi.py` | 純 Python 標準庫：任意 Wavefront `.obj` → 零 heap Q16.16 `struct wuxi_mesh` C 標頭（自動扇形三角化） |
| **7. Canopus 原生介面** | `src/overdrive.c` | 三分區管理頁（系統遙測 / 觸覺與顯示 / WUXI 引擎）、BPM 步進（72/100/128/150）、一鍵 4/4 自檢、WakeLock 自動釋放、`en-US / zh-CN / zh-TW` |
| **8. 開發者 SDK** | `sdk/overdrive_sdk.h`, `sdk/overdrive.js` | C / JS 雙端對齊 API 與 Bus 主題 `overdrive.{battery,haptic,bright,wakelock,bpm,selftest,hal}` |

## 支援目標矩陣（`v1.0.0` 多機型建置）

- Xiaomi Band 9 Pro（`3.1.190`）— **已於真機載入驗證**
- Xiaomi Band 10（`3.1.33`）— 已編譯通過 ELF 零依賴驗證（待真機實測）
- Xiaomi Band 10 Pro（`3.101.043`）— 已編譯通過 ELF 零依賴驗證（待真機實測）
- Xiaomi Band 11（`4.100.179` / `4.100.211` / `4.100.230`）— 已編譯通過 ELF 零依賴驗證（待真機實測）
- Redmi Watch 6（`3.100.031`）— 已編譯通過 ELF 零依賴驗證（待真機實測）

## 建置與驗證

```powershell
# 1. Host 單元測試（DSP / FX / Core / HAL / 3D Z-buffer + Camera / Texture + Scissor）
.\scripts\build_and_test.ps1

# 2. 任意 .obj 轉零 heap C mesh 標頭
uv run python tools/obj2wuxi.py model.obj --name model --scale 1.0 --color 0x2C7C -o model_mesh.h

# 3. 使用官方 Canopus CLI 打包多機型 .canopus（WSL2）
canopus package --build
canopus package verify dist/overdrive-1.0.0.canopus
```

## 已知限制與缺陷（誠實聲明）

- **Band 9 Pro（`3.1.190`）自訂震動波形尚未支援**：Canopus Supervisor 在 `n67cn 3.1.190` 上預設 `SUP_VIBRATE = 0`，`vibrate()` / `vibrate_pattern()` 回傳 `-38 UNSUPPORTED`。`WUXI` 已降級呼叫 `vibrate_preset(CANOPUS_HAPTIC_CLICK)`，但上游效果號 `18u` 在 Band 9 Pro 尚未真機驗證（`device: not_probed`），按壓震動可能無反應。
- **原生 GPU / 音訊硬體橋接尚未啟用**：`wuxi_hal` 已就緒，但 `vela_ap.bin` 的 `lv_gpu_draw_*` 與 `af_stream_*` / Opus 符號須通過反組譯與 Unicorn 驗證後才會註冊，絕不盲呼未驗證位址。
- **真機驗證範圍**：目前僅於 **Band 9 Pro `3.1.190`** 進行真機安裝載入驗證，其餘 6 個目標已完成 `canopus` 官方零依賴 ELF 編譯與套件驗證。

## 聲明與授權

- **永久免費開源**：本專案所有原創程式碼、工具與圖示免費公開，禁止包裝收費轉售。
- 僅透過官方 Canopus Supervisor 服務物件呼叫硬體能力，不含任何未驗證韌體硬編碼位址，亦不含任何小米官方私有資源。
