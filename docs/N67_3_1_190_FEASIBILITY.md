# Band 9 Pro (`n67cn v3.1.190`) Feasibility Audit

Verified directly against unpacked official `vela_ap.bin`:
- **Size**: `7,775,288 bytes`
- **SHA-256**: `3e264bc267431ec71843cc7c2e4acd928b9280ea39ee1cd888636adcebabf82f`

> Safety note: String presence confirms the subsystem is compiled into `3.1.190`. External `symbols_full.tsv` addresses are shifted relative to this binary — **never invoke raw firmware addresses without disassembling and verifying them in Unicorn ARM first**.

| Subsystem | Evidence Found in `vela_ap.bin` | Current Status |
| :--- | :--- | :--- |
| **Portable Canopus ABI 2** | `ctx->haptics`, `ctx->display`, `ctx->system`, `ctx->bus`, `ctx->ui` | **Implemented (`v0.2.0`)**, Cortex-M33 `-Werror` clean |
| **LRA Haptic Driver** | `motor/aw86225.c`, `motor/gh225.c`, `motor_ioctl`, `motor_calib` (`16` strings) | Waveform synthesis implemented via `ctx->haptics->vibrate_pattern` |
| **GPU / LVGL 8 Draw** | `lv_gpu_draw_img`, `lv_gpu_draw_layer_create`, `lv_gpu_draw_polygon`, `lv_gpu_draw_rect` (`36` strings) | Ready for `v0.3.0` symbol recovery & Unicorn check |
| **AudioFlinger Capture** | `af_stream_open/setup/start/update_dma_buffer/stop/close` (`6` strings) | Present (MEMS mic; Band 9 Pro has **no speaker**) |
| **Native Opus Codec** | `create_opus_encoder`, `nuttx_audio_opus_encode`, `cp_opus_init` (`28` strings) | Ready for `v0.3.0` voice-note / AI capture bridge |
| **AIVS / Mic Cast** | `aivs_audio_focus_request`, `aivs_vibration`, `mic_cast` (`14` strings) | Present in firmware |
