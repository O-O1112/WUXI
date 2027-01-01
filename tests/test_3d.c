#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "wuxi_3d.h"

#define RW 168
#define RH 240
#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

static uint16_t g_fb[RW * RH];
static uint16_t g_zbuf[RW * RH];

static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    fprintf(f, "P6\n%d %d\n255\n", RW, RH);
    for (int i = 0; i < RW * RH; i++) {
        uint16_t p = g_fb[i];
        uint8_t r = (uint8_t)(((p >> 11) & 0x1Fu) << 3);
        uint8_t g = (uint8_t)(((p >> 5)  & 0x3Fu) << 2);
        uint8_t b = (uint8_t)((p & 0x1Fu) << 3);
        fputc(r, f); fputc(g, f); fputc(b, f);
    }
    fclose(f);
}

int main(void)
{
    struct wuxi_render_target rt = {
        g_fb, g_zbuf, RW, RH,
        150, RW / 2, RH / 2,
        { 32768, 45000, -32768 }, /* light from top-front-right */
        RGB565(138, 198, 232),    /* sky horizon fog */
        8 * 65536, 26 * 65536
    };

    /* 1. Verify Z-buffer occlusion (draw FAR blue first, then NEAR red, then swap!) */
    wuxi_3d_clear(&rt, RGB565(74, 152, 212));
    struct wuxi_screen_vert near_tri[3] = { { 60, 80, 3000 }, { 120, 80, 3000 }, { 90, 150, 3000 } };
    struct wuxi_screen_vert far_tri[3]  = { { 50, 70, 9000 }, { 130, 70, 9000 }, { 90, 160, 9000 } };
    uint16_t col_near = RGB565(240, 80, 60);
    uint16_t col_far  = RGB565(40, 90, 220);

    uint32_t p1 = wuxi_draw_tri_zbuf(&rt, &near_tri[0], &near_tri[1], &near_tri[2], col_near, 0);
    uint32_t p2 = wuxi_draw_tri_zbuf(&rt, &far_tri[0],  &far_tri[1],  &far_tri[2],  col_far,  0);
    assert(p1 > 0 && p2 > 0);
    /* Center pixel (90, 110) MUST be NEAR red even though FAR blue was drawn second! */
    assert(g_fb[110 * RW + 90] == col_near);

    /* 2. Verify backface culling (area <= 0 is culled when cull_backface != 0) */
    assert(wuxi_draw_tri_zbuf(&rt, &near_tri[0], &near_tri[1], &near_tri[2], col_far, 1) == 0u);

    /* 3. Render real Z-buffered 3D cube mesh + distant fogged mountain pyramid */
    wuxi_3d_clear(&rt, RGB565(92, 164, 214));
    /* Sky/ground split */
    for (int y = RH / 2; y < RH; y++) {
        uint16_t gc = (y < RH / 2 + 24) ? RGB565(120, 190, 120) : RGB565(74, 148, 92);
        for (int x = 0; x < RW; x++) g_fb[y * RW + x] = gc;
    }

    static const struct wuxi_vec3 cube_verts[8] = {
        { -65536, -65536, -65536 }, {  65536, -65536, -65536 },
        {  65536,  65536, -65536 }, { -65536,  65536, -65536 },
        { -65536, -65536,  65536 }, {  65536, -65536,  65536 },
        {  65536,  65536,  65536 }, { -65536,  65536,  65536 },
    };
    static const uint16_t cube_idx[36] = {
        0,2,1, 0,3,2,  /* front */
        4,5,6, 4,6,7,  /* back */
        0,4,7, 0,7,3,  /* left */
        1,2,6, 1,6,5,  /* right */
        3,7,6, 3,6,2,  /* top */
        0,1,5, 0,5,4,  /* bottom */
    };
    static const uint16_t cube_cols[12] = {
        RGB565(30,94,145), RGB565(30,94,145),
        RGB565(24,70,110), RGB565(24,70,110),
        RGB565(240,188,74), RGB565(240,188,74),
        RGB565(44,124,184), RGB565(44,124,184),
        RGB565(236,240,246), RGB565(236,240,246),
        RGB565(212,72,56), RGB565(212,72,56),
    };
    struct wuxi_mesh cube = { cube_verts, 8, cube_idx, cube_cols, 12, RGB565(40,110,170) };
    struct wuxi_vec3 pos_near = { 0, -10000, 320000 };
    struct wuxi_vec3 pos_far  = { 150000, 20000, 620000 };

    uint32_t drawn = wuxi_draw_mesh_565(&rt, &cube, &pos_far,  25, 0);
    drawn += wuxi_draw_mesh_565(&rt, &cube, &pos_near, 35, 0);
    assert(drawn > 1000u);

    save_ppm("build/wuxi_3d_render.ppm");

    /* 4. Verify generic 3D camera transform (yaw/pitch/roll) */
    struct wuxi_camera cam = { { 0, 0, -65536 }, 18, -10, 8 };
    struct wuxi_vec3 wp = { 0, 0, 262144 }, cp = { 0, 0, 0 };
    wuxi_camera_apply(&cam, &wp, &cp);
    assert(cp.z > 200000 && cp.x != 0 && cp.y != 0);
    uint32_t cam_px = wuxi_draw_mesh_cam_565(&rt, &cam, &cube, &pos_near, 0, 0);
    assert(cam_px > 500u);

    printf("ALL 3D ZBUF + CAM TESTS PASSED! zbuf_occl=OK cull=OK mesh_px=%u cam_px=%u\n", drawn, cam_px);
    return 0;
}
