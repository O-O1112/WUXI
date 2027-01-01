#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "wuxi_3d.h"

#define RW 160
#define RH 160
#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

static uint16_t g_fb[RW * RH];
static uint16_t g_zbuf[RW * RH];
static uint16_t g_tex[16 * 16];

static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    fprintf(f, "P6\n%d %d\n255\n", RW, RH);
    for (int i = 0; i < RW * RH; i++) {
        uint16_t p = g_fb[i];
        fputc((uint8_t)(((p >> 11) & 0x1Fu) << 3), f);
        fputc((uint8_t)(((p >> 5)  & 0x3Fu) << 2), f);
        fputc((uint8_t)((p & 0x1Fu) << 3), f);
    }
    fclose(f);
}

int main(void)
{
    uint16_t bg = RGB565(20, 24, 32);
    uint16_t light_c = RGB565(240, 244, 248);
    uint16_t dark_c  = RGB565(48, 128, 196);
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            g_tex[y * 16 + x] = (((x >> 2) ^ (y >> 2)) & 1) ? light_c : dark_c;
        }
    }

    struct wuxi_texture tex = { g_tex, 16, 16 };
    struct wuxi_render_target rt = {
        g_fb, g_zbuf, RW, RH, 160, RW / 2, RH / 2,
        { 0, 45000, -45000 }, bg, 0, 0, { 0, 0, 0, 0, 0 }
    };

    /* 1. Scissor-clipped textured quad */
    wuxi_3d_clear(&rt, bg);
    wuxi_3d_set_scissor(&rt, 32, 32, 127, 127, 1);

    struct wuxi_screen_vert_uv v0 = { 16,  16,  2000, 0,       0 };
    struct wuxi_screen_vert_uv v1 = { 144, 24,  3000, 15 << 8, 0 };
    struct wuxi_screen_vert_uv v2 = { 144, 144, 5000, 15 << 8, 15 << 8 };
    struct wuxi_screen_vert_uv v3 = { 24,  136, 4000, 0,       15 << 8 };

    uint32_t px = wuxi_draw_tri_tex_zbuf(&rt, &tex, &v0, &v1, &v2, 255u, 0);
    px += wuxi_draw_tri_tex_zbuf(&rt, &tex, &v0, &v2, &v3, 210u, 0);
    assert(px > 6000u);

    /* Verify ZERO pixels written outside scissor [32..127, 32..127] */
    for (int y = 0; y < RH; y++) {
        for (int x = 0; x < RW; x++) {
            if (x < 32 || x > 127 || y < 32 || y > 127) {
                assert(g_fb[y * RW + x] == bg);
            }
        }
    }

    /* Verify both checkerboard colors actually appeared */
    int saw_light = 0, saw_dark = 0;
    for (int y = 32; y <= 127; y++) {
        for (int x = 32; x <= 127; x++) {
            if (g_fb[y * RW + x] == light_c) saw_light = 1;
            if (g_fb[y * RW + x] == dark_c)  saw_dark = 1;
        }
    }
    assert(saw_light && saw_dark);

    wuxi_3d_set_scissor(&rt, 0, 0, 0, 0, 0);
    save_ppm("build/wuxi_tex_check.ppm");
    printf("ALL TEX + SCISSOR TESTS PASSED! px=%u light=%d dark=%d\n", px, saw_light, saw_dark);
    return 0;
}
