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

/* ---- Minimal RGB565 Alpha-Blended UI Primitives ---- */
static void put_blend(int x, int y, uint16_t col, uint8_t a)
{
    if (x >= 0 && x < RW && y >= 0 && y < RH) {
        g_fb[y * RW + x] = od_rgb565_blend(g_fb[y * RW + x], col, a);
    }
}

static void fill_round_rect(int x0, int y0, int w, int h, int r, uint16_t col, uint8_t a)
{
    for (int dy = 0; dy < h; dy++) {
        for (int dx = 0; dx < w; dx++) {
            int cx = dx < r ? r - dx : (dx >= w - r ? dx - (w - r - 1) : 0);
            int cy = dy < r ? r - dy : (dy >= h - r ? dy - (h - r - 1) : 0);
            if (cx * cx + cy * cy <= r * r) {
                put_blend(x0 + dx, y0 + dy, col, a);
            }
        }
    }
}

static void fill_circle(int cx, int cy, int r, uint16_t col, uint8_t a)
{
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r) put_blend(cx + dx, cy + dy, col, a);
        }
    }
}

static void stroke_circle(int cx, int cy, int r, int thick, uint16_t col, uint8_t a)
{
    int r0 = r - thick;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= r * r && d2 >= r0 * r0) put_blend(cx + dx, cy + dy, col, a);
        }
    }
}

/* Crisp 5x7 uppercase/digit bitmap font for in-framebuffer HUD */
static const uint8_t *glyph5x7(char c)
{
    static const uint8_t G_0[7]={14,17,19,21,25,17,14}, G_1[7]={4,12,4,4,4,4,14};
    static const uint8_t G_2[7]={14,17,1,6,8,16,31},   G_3[7]={30,1,1,14,1,1,30};
    static const uint8_t G_4[7]={2,6,10,18,31,2,2},    G_5[7]={31,16,30,1,1,17,14};
    static const uint8_t G_6[7]={14,16,30,17,17,17,14},G_7[7]={31,1,2,4,8,8,8};
    static const uint8_t G_8[7]={14,17,17,14,17,17,14},G_9[7]={14,17,17,15,1,1,14};
    static const uint8_t G_A[7]={14,17,17,31,17,17,17},G_D[7]={30,17,17,17,17,17,30};
    static const uint8_t G_G[7]={14,17,16,23,17,17,15},G_H[7]={17,17,17,31,17,17,17};
    static const uint8_t G_I[7]={14,4,4,4,4,4,14},     G_L[7]={16,16,16,16,16,16,31};
    static const uint8_t G_M[7]={17,27,21,21,17,17,17},G_N[7]={17,25,21,19,17,17,17};
    static const uint8_t G_O[7]={14,17,17,17,17,17,14},G_P[7]={30,17,17,30,16,16,16};
    static const uint8_t G_R[7]={30,17,17,30,20,18,17},G_S[7]={15,16,16,14,1,1,30};
    static const uint8_t G_T[7]={31,4,4,4,4,4,4},      G_U[7]={17,17,17,17,17,17,14};
    static const uint8_t G_SL[7]={1,2,2,4,8,8,16},     G_SP[7]={0,0,0,0,0,0,0};
    switch (c) {
        case '0': return G_0; case '1': return G_1; case '2': return G_2;
        case '3': return G_3; case '4': return G_4; case '5': return G_5;
        case '6': return G_6; case '7': return G_7; case '8': return G_8;
        case '9': return G_9; case 'A': return G_A; case 'D': return G_D;
        case 'G': return G_G; case 'H': return G_H; case 'I': return G_I;
        case 'L': return G_L; case 'M': return G_M; case 'N': return G_N;
        case 'O': return G_O; case 'P': return G_P; case 'R': return G_R;
        case 'S': return G_S; case 'T': return G_T; case 'U': return G_U;
        case '/': return G_SL; default: return G_SP;
    }
}

static void draw_text(int x, int y, const char *s, int scale, uint16_t col)
{
    int cx = x;
    while (*s) {
        const uint8_t *g = glyph5x7(*s++);
        for (int r = 0; r < 7; r++) {
            for (int c = 0; c < 5; c++) {
                if (g[r] & (1u << (4 - c))) {
                    for (int sy = 0; sy < scale; sy++) {
                        for (int sx = 0; sx < scale; sx++) {
                            int px = cx + c * scale + sx;
                            int py = y + r * scale + sy;
                            if (px >= 0 && px < RW && py >= 0 && py < RH) g_fb[py * RW + px] = col;
                        }
                    }
                }
            }
        }
        cx += 6 * scale;
    }
}

static void draw_sky_and_ground(struct wuxi_render_target *rt)
{
    uint16_t sky_top = RGB565(64, 146, 212);
    uint16_t sky_hor = RGB565(204, 234, 248);
    uint16_t gnd_far = RGB565(120, 190, 122);
    uint16_t gnd_near = RGB565(56, 134, 96);
    int hor = 190;

    for (int y = 0; y < RH; y++) {
        uint16_t c = (y < hor)
            ? lerp565(sky_top, sky_hor, (uint32_t)(y * 255 / hor))
            : lerp565(gnd_far, gnd_near, (uint32_t)((y - hor) * 255 / (RH - hor)));
        for (int x = 0; x < RW; x++) {
            rt->fb[y * RW + x] = c;
            rt->zbuf[y * RW + x] = 0xFFFFu;
        }
    }
    /* Soft procedural clouds in sky */
    fill_round_rect(28, 72, 92, 22, 11, RGB565(250,253,255), 145);
    fill_round_rect(48, 58, 52, 20, 10, RGB565(255,255,255), 160);
    fill_round_rect(210, 88, 102, 24, 12, RGB565(248,252,255), 140);
    fill_round_rect(236, 74, 54, 18, 9, RGB565(255,255,255), 155);
}

static uint32_t draw_box(struct wuxi_render_target *rt,
                         int32_t cx, int32_t cy, int32_t cz,
                         int32_t hw, int32_t hh, int32_t hd,
                         uint16_t c_front, uint16_t c_side, uint16_t c_top,
                         int32_t rot_y_deg)
{
    struct wuxi_vec3 verts[8] = {
        { -hw, -hh, -hd }, {  hw, -hh, -hd }, {  hw,  hh, -hd }, { -hw,  hh, -hd },
        { -hw, -hh,  hd }, {  hw, -hh,  hd }, {  hw,  hh,  hd }, { -hw,  hh,  hd },
    };
    static const uint16_t idx[36] = {
        0,2,1, 0,3,2,  4,5,6, 4,6,7,  0,4,7, 0,7,3,
        1,2,6, 1,6,5,  3,7,6, 3,6,2,  0,1,5, 0,5,4,
    };
    uint16_t cols[12] = {
        c_front, c_front, c_side, c_side, c_side, c_side,
        c_side, c_side, c_top, c_top, c_side, c_side
    };
    struct wuxi_mesh m = { verts, 8, idx, cols, 12, c_front };
    struct wuxi_vec3 p = { cx, cy, cz };
    return wuxi_draw_mesh_565(rt, &m, &p, rot_y_deg, 0);
}

static uint32_t draw_solid_ring(struct wuxi_render_target *rt, int32_t z, int32_t cy, int32_t rad)
{
    /* Connected 16-segment hollow red/white 3D target ring */
    uint32_t px = 0u;
    int32_t thick = Q(0.26);
    for (int i = 0; i < 16; i++) {
        int32_t a0 = i * 360 / 16;
        int32_t a1 = (i + 1) * 360 / 16;
        int32_t c0 = od_cos_q16(a0), s0 = od_sin_q16(a0);
        int32_t c1 = od_cos_q16(a1), s1 = od_sin_q16(a1);
        int32_t ri = rad - thick, ro = rad;
        struct wuxi_vec3 v[4] = {
            { (int32_t)(((int64_t)c0 * ri) >> 16), (int32_t)(((int64_t)s0 * ri) >> 16) + cy, z },
            { (int32_t)(((int64_t)c0 * ro) >> 16), (int32_t)(((int64_t)s0 * ro) >> 16) + cy, z },
            { (int32_t)(((int64_t)c1 * ro) >> 16), (int32_t)(((int64_t)s1 * ro) >> 16) + cy, z },
            { (int32_t)(((int64_t)c1 * ri) >> 16), (int32_t)(((int64_t)s1 * ri) >> 16) + cy, z },
        };
        static const uint16_t idx[6] = { 0,1,2, 0,2,3 };
        uint16_t col = ((i / 2) % 2 == 0) ? RGB565(240, 82, 50) : RGB565(250, 252, 255);
        struct wuxi_mesh seg = { v, 4, idx, NULL, 2, col };
        struct wuxi_vec3 zero = { 0, 0, 0 };
        px += wuxi_draw_mesh_565(rt, &seg, &zero, 0, 0);
    }
    return px;
}

static uint32_t draw_pine(struct wuxi_render_target *rt, int32_t x, int32_t y, int32_t z, int32_t s)
{
    uint32_t px = draw_box(rt, x, y + s / 4, z, s / 10, s / 4, s / 10,
                           RGB565(108, 76, 56), RGB565(88, 62, 46), RGB565(120, 86, 62), 0);
    struct wuxi_vec3 v[5] = {
        { -s / 2, 0, -s / 2 }, { s / 2, 0, -s / 2 },
        {  s / 2, 0,  s / 2 }, { -s / 2, 0,  s / 2 },
        {  0, s * 3 / 2, 0 },
    };
    static const uint16_t idx[12] = { 0,1,4, 1,2,4, 2,3,4, 3,0,4 };
    static const uint16_t cols[4] = {
        RGB565(46, 118, 72), RGB565(74, 158, 92), RGB565(36, 92, 58), RGB565(56, 134, 80)
    };
    struct wuxi_mesh m = { v, 5, idx, cols, 4, RGB565(52, 128, 78) };
    struct wuxi_vec3 p = { x, y + s / 3, z };
    return px + wuxi_draw_mesh_565(rt, &m, &p, 20, 0);
}

static void draw_hud(void)
{
    uint16_t card = RGB565(22, 30, 40);
    uint16_t white = RGB565(246, 250, 255);
    uint16_t amber = RGB565(248, 198, 84);
    uint16_t orange = RGB565(238, 106, 58);
    uint16_t mint = RGB565(118, 232, 166);
    uint16_t muted = RGB565(148, 168, 188);

    /* Top bar: Pause / Mission / Auto */
    fill_round_rect(16, 18, 38, 34, 10, card, 205);
    fill_round_rect(28, 27, 4, 16, 2, white, 255);
    fill_round_rect(38, 27, 4, 16, 2, white, 255);

    fill_round_rect(94, 18, 148, 34, 11, card, 205);
    draw_text(114, 28, "RING 1/4", 2, amber);

    fill_round_rect(260, 18, 60, 34, 10, card, 195);
    draw_text(267, 28, "AUTO", 2, muted);

    /* Bottom-left: ALT / SPD + 3 integrity bars */
    fill_round_rect(14, 386, 92, 74, 14, card, 212);
    draw_text(24, 398, "ALT 16", 2, white);
    draw_text(24, 418, "SPD 87", 2, white);
    fill_round_rect(24, 444, 20, 6, 3, mint, 255);
    fill_round_rect(50, 444, 20, 6, 3, mint, 255);
    fill_round_rect(76, 444, 20, 6, 3, mint, 255);

    /* Bottom-center: Circular Compass */
    fill_circle(168, 418, 44, RGB565(16, 22, 30), 225);
    stroke_circle(168, 418, 44, 2, RGB565(180, 200, 220), 120);
    fill_circle(168, 384, 3, RGB565(240, 86, 56), 255);
    fill_circle(144, 404, 2, white, 120);
    fill_circle(192, 404, 2, white, 120);
    /* Compass chevron */
    for (int r = 0; r < 18; r++) {
        int hw = r / 2;
        for (int x = -hw; x <= hw; x++) put_blend(168 + x, 398 + r, mint, 255);
    }
    draw_text(150, 434, "70M", 2, white);

    /* Bottom-right: HI / MID / LO Throttle */
    fill_round_rect(260, 356, 62, 104, 14, card, 212);
    draw_text(278, 368, "HI", 2, muted);
    fill_round_rect(266, 394, 50, 26, 8, orange, 255);
    draw_text(273, 400, "MID", 2, white);
    draw_text(278, 432, "LO", 2, muted);
}

int main(void)
{
    struct wuxi_render_target rt = {
        g_fb, g_zbuf, RW, RH,
        245, RW / 2, 190,
        { Q(0.45), Q(0.75), Q(-0.48) },
        RGB565(192, 226, 242),
        Q(12.0), Q(38.0)
    };
    uint32_t total = 0u;

    draw_sky_and_ground(&rt);

    /* Distant fogged mountains */
    static const struct wuxi_vec3 m_v[5] = {
        { Q(-5.0), 0, Q(-3.0) }, { Q(5.0), 0, Q(-3.0) },
        { Q(5.0), 0, Q(3.0) },  { Q(-5.0), 0, Q(3.0) },
        { 0, Q(3.8), 0 }
    };
    static const uint16_t m_i[12] = { 0,1,4, 1,2,4, 2,3,4, 3,0,4 };
    static const uint16_t m_c[4] = {
        RGB565(94,158,122), RGB565(118,178,136), RGB565(78,134,104), RGB565(88,148,112)
    };
    struct wuxi_mesh mtn = { m_v, 5, m_i, m_c, 4, RGB565(100,160,120) };
    struct wuxi_vec3 mp1 = { Q(-8.5), Q(-2.2), Q(26.0) };
    struct wuxi_vec3 mp2 = { Q(9.5),  Q(-2.2), Q(28.0) };
    total += wuxi_draw_mesh_565(&rt, &mtn, &mp1, 18, 0);
    total += wuxi_draw_mesh_565(&rt, &mtn, &mp2, -22, 0);

    /* Runway + dashes */
    total += draw_box(&rt, 0, Q(-2.45), Q(14.0), Q(2.2), Q(0.05), Q(10.0),
                      RGB565(34,40,48), RGB565(34,40,48), RGB565(40,48,58), 0);
    for (int i = 0; i < 6; i++) {
        total += draw_box(&rt, 0, Q(-2.38), Q(6.0 + i * 3.0), Q(0.14), Q(0.02), Q(0.75),
                          RGB565(235,242,248), RGB565(235,242,248), RGB565(240,245,250), 0);
    }

    /* Pine trees */
    total += draw_pine(&rt, Q(-4.6), Q(-2.3), Q(13.0), Q(1.8));
    total += draw_pine(&rt, Q(-6.5), Q(-2.3), Q(19.0), Q(2.2));
    total += draw_pine(&rt, Q(4.8),  Q(-2.3), Q(14.5), Q(1.9));
    total += draw_pine(&rt, Q(6.8),  Q(-2.3), Q(20.0), Q(2.3));

    /* Connected 16-segment hollow red-white 3D target ring */
    total += draw_solid_ring(&rt, Q(11.5), Q(0.85), Q(2.15));

    /* Low-poly 3D Airplane (cleanly centered above runway) */
    int32_t ax = 0, ay = Q(-1.05), az = Q(4.6);
    total += draw_box(&rt, ax, ay, az, Q(0.30), Q(0.26), Q(1.10),
                      RGB565(26,84,132), RGB565(36,114,174), RGB565(46,132,196), -4);
    total += draw_box(&rt, ax, ay + Q(0.05), az + Q(0.1), Q(2.15), Q(0.065), Q(0.40),
                      RGB565(244,192,78), RGB565(220,168,62), RGB565(30,98,148), -4);
    total += draw_box(&rt, ax - Q(1.95), ay + Q(0.05), az - Q(0.04), Q(0.28), Q(0.07), Q(0.40),
                      RGB565(232,226,214), RGB565(212,206,194), RGB565(242,238,228), -4);
    total += draw_box(&rt, ax + Q(1.95), ay + Q(0.05), az + Q(0.24), Q(0.28), Q(0.07), Q(0.40),
                      RGB565(232,226,214), RGB565(212,206,194), RGB565(242,238,228), -4);
    total += draw_box(&rt, ax, ay + Q(0.34), az + Q(0.18), Q(0.21), Q(0.15), Q(0.38),
                      RGB565(120,210,255), RGB565(92,178,226), RGB565(168,232,255), -4);
    total += draw_box(&rt, ax, ay + Q(0.12), az - Q(0.95), Q(0.84), Q(0.05), Q(0.20),
                      RGB565(244,192,78), RGB565(224,174,66), RGB565(248,250,252), -4);
    total += draw_box(&rt, ax, ay + Q(0.44), az - Q(0.95), Q(0.06), Q(0.36), Q(0.22),
                      RGB565(24,72,114), RGB565(36,104,158), RGB565(46,126,184), -4);

    /* Real C RGB565 alpha-blended game HUD overlay */
    draw_hud();

    save_ppm("build/wuxi_sky_c3d_scene.ppm");
    printf("C3D SKY SCENE + UI RENDERED! total_zbuf_px=%u\n", total);
    return 0;
}
