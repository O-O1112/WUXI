#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "overdrive_fx.h"
#include "wuxi_3d.h"

#define RW 336
#define RH 480
#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define Q(x) ((int32_t)((x) * 65536))

static uint16_t g_fb[RW * RH];
static uint16_t g_zbuf[RW * RH];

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

static uint16_t lerp565(uint16_t a, uint16_t b, uint32_t t_0_255)
{
    uint32_t ar = (a >> 11) & 0x1Fu, ag = (a >> 5) & 0x3Fu, ab = a & 0x1Fu;
    uint32_t br = (b >> 11) & 0x1Fu, bg = (b >> 5) & 0x3Fu, bb = b & 0x1Fu;
    uint32_t r = (ar * (255u - t_0_255) + br * t_0_255) / 255u;
    uint32_t g = (ag * (255u - t_0_255) + bg * t_0_255) / 255u;
    uint32_t bl = (ab * (255u - t_0_255) + bb * t_0_255) / 255u;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

static void draw_sky_and_ground(struct wuxi_render_target *rt)
{
    uint16_t sky_top = RGB565(64, 142, 208);
    uint16_t sky_hor = RGB565(198, 232, 246);
    uint16_t gnd_far = RGB565(116, 184, 118);
    uint16_t gnd_near = RGB565(68, 138, 86);
    int hor = 192;

    for (int y = 0; y < RH; y++) {
        uint16_t c;
        if (y < hor) {
            c = lerp565(sky_top, sky_hor, (uint32_t)(y * 255 / hor));
        } else {
            c = lerp565(gnd_far, gnd_near, (uint32_t)((y - hor) * 255 / (RH - hor)));
        }
        for (int x = 0; x < RW; x++) {
            rt->fb[y * RW + x] = c;
            rt->zbuf[y * RW + x] = 0xFFFFu;
        }
    }
}

/* Helper: draw a box mesh at world pos with rotation */
static uint32_t draw_box(struct wuxi_render_target *rt,
                         int32_t cx, int32_t cy, int32_t cz,
                         int32_t hw, int32_t hh, int32_t hd,
                         uint16_t c_front, uint16_t c_side, uint16_t c_top,
                         int32_t rot_y_deg)
{
    struct wuxi_vec3 verts[8] = {
        { -hw, -hh, -hd }, {  hw, -hh, -hd },
        {  hw,  hh, -hd }, { -hw,  hh, -hd },
        { -hw, -hh,  hd }, {  hw, -hh,  hd },
        {  hw,  hh,  hd }, { -hw,  hh,  hd },
    };
    static const uint16_t idx[36] = {
        0,2,1, 0,3,2,   /* front */
        4,5,6, 4,6,7,   /* back */
        0,4,7, 0,7,3,   /* left */
        1,2,6, 1,6,5,   /* right */
        3,7,6, 3,6,2,   /* top */
        0,1,5, 0,5,4,   /* bottom */
    };
    uint16_t cols[12] = {
        c_front, c_front, c_side, c_side, c_side, c_side,
        c_side, c_side, c_top, c_top, c_side, c_side
    };
    struct wuxi_mesh m = { verts, 8, idx, cols, 12, c_front };
    struct wuxi_vec3 p = { cx, cy, cz };
    return wuxi_draw_mesh_565(rt, &m, &p, rot_y_deg, 0);
}

static uint32_t draw_pine(struct wuxi_render_target *rt, int32_t x, int32_t y, int32_t z, int32_t s)
{
    uint32_t px = 0u;
    /* Trunk */
    px += draw_box(rt, x, y + s / 4, z, s / 10, s / 4, s / 10,
                   RGB565(108, 76, 56), RGB565(88, 62, 46), RGB565(120, 86, 62), 0);
    /* Foliage pyramid (4 faces) */
    struct wuxi_vec3 v[5] = {
        { -s / 2, 0, -s / 2 }, { s / 2, 0, -s / 2 },
        {  s / 2, 0,  s / 2 }, { -s / 2, 0,  s / 2 },
        {  0, s * 3 / 2, 0 },
    };
    static const uint16_t idx[12] = {
        0,1,4, 1,2,4, 2,3,4, 3,0,4
    };
    static const uint16_t cols[4] = {
        RGB565(46, 118, 72), RGB565(74, 158, 92), RGB565(36, 92, 58), RGB565(56, 134, 80)
    };
    struct wuxi_mesh m = { v, 5, idx, cols, 4, RGB565(52, 128, 78) };
    struct wuxi_vec3 p = { x, y + s / 3, z };
    px += wuxi_draw_mesh_565(rt, &m, &p, 20, 0);
    return px;
}

int main(void)
{
    struct wuxi_render_target rt = {
        g_fb, g_zbuf, RW, RH,
        245, RW / 2, 192,
        { Q(0.45), Q(0.75), Q(-0.48) },
        RGB565(188, 224, 240),
        Q(12.0), Q(38.0)
    };
    uint32_t total = 0u;

    draw_sky_and_ground(&rt);

    /* 1. Distant low-poly mountains (fogged nicely!) */
    static const struct wuxi_vec3 m_v[5] = {
        { Q(-4.5), 0, Q(-3.0) }, { Q(4.5), 0, Q(-3.0) },
        { Q(4.5), 0, Q(3.0) },  { Q(-4.5), 0, Q(3.0) },
        { 0, Q(3.6), 0 }
    };
    static const uint16_t m_i[12] = { 0,1,4, 1,2,4, 2,3,4, 3,0,4 };
    static const uint16_t m_c[4] = {
        RGB565(94,158,122), RGB565(118,178,136), RGB565(78,134,104), RGB565(88,148,112)
    };
    struct wuxi_mesh mtn = { m_v, 5, m_i, m_c, 4, RGB565(100,160,120) };
    struct wuxi_vec3 mp1 = { Q(-8.0), Q(-2.2), Q(26.0) };
    struct wuxi_vec3 mp2 = { Q(9.5),  Q(-2.2), Q(29.0) };
    total += wuxi_draw_mesh_565(&rt, &mtn, &mp1, 15, 0);
    total += wuxi_draw_mesh_565(&rt, &mtn, &mp2, -22, 0);

    /* 2. Asphalt Runway strip on Z-buffer */
    total += draw_box(&rt, 0, Q(-2.45), Q(14.0), Q(2.2), Q(0.05), Q(10.0),
                      RGB565(34,40,48), RGB565(34,40,48), RGB565(40,48,58), 0);
    /* Runway white dashes */
    for (int i = 0; i < 6; i++) {
        total += draw_box(&rt, 0, Q(-2.38), Q(6.0 + i * 3.0), Q(0.14), Q(0.02), Q(0.75),
                          RGB565(235,242,248), RGB565(235,242,248), RGB565(240,245,250), 0);
    }

    /* 3. Roadside low-poly pine trees */
    total += draw_pine(&rt, Q(-4.6), Q(-2.3), Q(13.0), Q(1.8));
    total += draw_pine(&rt, Q(-6.2), Q(-2.3), Q(18.0), Q(2.2));
    total += draw_pine(&rt, Q(4.8),  Q(-2.3), Q(14.5), Q(1.9));
    total += draw_pine(&rt, Q(6.6),  Q(-2.3), Q(20.0), Q(2.3));

    /* 4. Target red-white octagonal ring ahead */
    for (int i = 0; i < 8; i++) {
        int32_t ang = i * 45;
        int32_t rx = (int32_t)(((int64_t)od_cos_q16(ang) * Q(2.2)) >> 16);
        int32_t ry = (int32_t)(((int64_t)od_sin_q16(ang) * Q(2.2)) >> 16);
        uint16_t rc = (i % 2 == 0) ? RGB565(238, 84, 52) : RGB565(248, 250, 252);
        total += draw_box(&rt, rx, ry + Q(0.7), Q(12.0), Q(0.46), Q(0.46), Q(0.28),
                          rc, rc, rc, ang);
    }

    /* 5. Low-poly 3D Airplane (fuselage, wings, wingtips, tail, cockpit) */
    int32_t ax = 0, ay = Q(-1.05), az = Q(4.6);
    /* Fuselage */
    total += draw_box(&rt, ax, ay, az, Q(0.32), Q(0.28), Q(1.05),
                      RGB565(26,84,132), RGB565(36,114,174), RGB565(46,132,196), -8);
    /* Main swept wings */
    total += draw_box(&rt, ax, ay + Q(0.06), az + Q(0.1), Q(2.05), Q(0.07), Q(0.42),
                      RGB565(244,192,78), RGB565(220,168,62), RGB565(30,98,148), -8);
    /* Cream wingtips */
    total += draw_box(&rt, ax - Q(1.85), ay + Q(0.06), az - Q(0.14), Q(0.28), Q(0.075), Q(0.42),
                      RGB565(232,226,214), RGB565(212,206,194), RGB565(242,238,228), -8);
    total += draw_box(&rt, ax + Q(1.85), ay + Q(0.06), az + Q(0.34), Q(0.28), Q(0.075), Q(0.42),
                      RGB565(232,226,214), RGB565(212,206,194), RGB565(242,238,228), -8);
    /* Cockpit canopy */
    total += draw_box(&rt, ax, ay + Q(0.36), az + Q(0.18), Q(0.22), Q(0.16), Q(0.36),
                      RGB565(120,210,255), RGB565(92,178,226), RGB565(168,232,255), -8);
    /* Horizontal tailplane */
    total += draw_box(&rt, ax, ay + Q(0.12), az - Q(0.95), Q(0.82), Q(0.05), Q(0.22),
                      RGB565(244,192,78), RGB565(224,174,66), RGB565(248,250,252), -8);
    /* Vertical tail fin */
    total += draw_box(&rt, ax, ay + Q(0.44), az - Q(0.95), Q(0.06), Q(0.36), Q(0.24),
                      RGB565(24,72,114), RGB565(36,104,158), RGB565(46,126,184), -8);

    save_ppm("build/wuxi_sky_c3d_scene.ppm");
    printf("C3D SKY SCENE RENDERED! total_zbuf_px=%u\n", total);
    return 0;
}
