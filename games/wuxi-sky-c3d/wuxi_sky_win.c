/* WUXI SKY LIVE — Real-Time Interactive Win32 GDI Flight Simulator
 *
 * Runs the EXACT unmodified WUXI v1.0.0 C-native zero-float Z-buffer engine
 * (src/wuxi_3d.c, src/overdrive_fx.c, src/overdrive_dsp.c) at live 60 FPS.
 *
 * Controls:
 *   Left / Right (or A / D) : Bank & steer
 *   Up / Down    (or W / S) : Pitch climb / dive
 *   1 / 2 / 3               : Throttle LO / MID / HI
 *   Space                   : Toggle Autopilot
 *   R                       : Restart course
 *   Esc                     : Quit
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include "overdrive_fx.h"
#include "wuxi_3d.h"

#define RW 336
#define RH 480
#define SCALE 2
#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define Q(x) ((int32_t)((x) * 65536))

static uint16_t g_fb[RW * RH];
static uint16_t g_zbuf[RW * RH];
static uint32_t g_dib[RW * RH]; /* 32-bit BGRA display staging */

static struct {
    int32_t px, py, pz;
    int32_t bank_deg, pitch_deg;
    int throttle; /* 0=LO, 1=MID, 2=HI */
    int auto_pilot;
    int ring_idx;
    int score;
    int hp;
    int frame;
    int landed;
    int ring_hit[4];
} g_sim;

static const int32_t k_rings[4][3] = {
    { Q(0.0),  Q(0.85), Q(14.0) },
    { Q(-1.6), Q(1.25), Q(28.0) },
    { Q(1.5),  Q(0.65), Q(42.0) },
    { Q(0.0),  Q(0.25), Q(56.0) },
};
static const int32_t k_runway_z = Q(68.0);

static void reset_sim(void)
{
    g_sim.px = 0;
    g_sim.py = Q(-0.85);
    g_sim.pz = 0;
    g_sim.bank_deg = 0;
    g_sim.pitch_deg = 0;
    g_sim.throttle = 1;
    g_sim.auto_pilot = 0;
    g_sim.ring_idx = 0;
    g_sim.score = 0;
    g_sim.hp = 3;
    g_sim.frame = 0;
    g_sim.landed = 0;
    for (int i = 0; i < 4; i++) g_sim.ring_hit[i] = 0;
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
            if (cx * cx + cy * cy <= r * r) put_blend(x0 + dx, y0 + dy, col, a);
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

static const uint8_t *glyph5x7(char c)
{
    static const uint8_t G_0[7]={14,17,19,21,25,17,14}, G_1[7]={4,12,4,4,4,4,14};
    static const uint8_t G_2[7]={14,17,1,6,8,16,31},   G_3[7]={30,1,1,14,1,1,30};
    static const uint8_t G_4[7]={2,6,10,18,31,2,2},    G_5[7]={31,16,30,1,1,17,14};
    static const uint8_t G_6[7]={14,16,30,17,17,17,14},G_7[7]={31,1,2,4,8,8,8};
    static const uint8_t G_8[7]={14,17,17,14,17,17,14},G_9[7]={14,17,17,15,1,1,14};
    static const uint8_t G_A[7]={14,17,17,31,17,17,17},G_D[7]={30,17,17,17,17,17,30};
    static const uint8_t G_E[7]={31,16,16,30,16,16,31},G_G[7]={14,17,16,23,17,17,15};
    static const uint8_t G_H[7]={17,17,17,31,17,17,17},G_I[7]={14,4,4,4,4,4,14};
    static const uint8_t G_L[7]={16,16,16,16,16,16,31},G_M[7]={17,27,21,21,17,17,17};
    static const uint8_t G_N[7]={17,25,21,19,17,17,17},G_O[7]={14,17,17,17,17,17,14};
    static const uint8_t G_P[7]={30,17,17,30,16,16,16},G_R[7]={30,17,17,30,20,18,17};
    static const uint8_t G_S[7]={15,16,16,14,1,1,30},  G_T[7]={31,4,4,4,4,4,4};
    static const uint8_t G_U[7]={17,17,17,17,17,17,14},G_SL[7]={1,2,2,4,8,8,16};
    static const uint8_t G_SP[7]={0,0,0,0,0,0,0};
    switch (c) {
        case '0': return G_0; case '1': return G_1; case '2': return G_2;
        case '3': return G_3; case '4': return G_4; case '5': return G_5;
        case '6': return G_6; case '7': return G_7; case '8': return G_8;
        case '9': return G_9; case 'A': return G_A; case 'D': return G_D;
        case 'E': return G_E; case 'G': return G_G; case 'H': return G_H;
        case 'I': return G_I; case 'L': return G_L; case 'M': return G_M;
        case 'N': return G_N; case 'O': return G_O; case 'P': return G_P;
        case 'R': return G_R; case 'S': return G_S; case 'T': return G_T;
        case 'U': return G_U; case '/': return G_SL; default: return G_SP;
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

static void draw_bg(struct wuxi_render_target *rt, int shift, int hor)
{
    uint16_t sky_top = RGB565(64, 146, 212);
    uint16_t sky_hor = RGB565(204, 234, 248);
    uint16_t gnd_far = RGB565(120, 190, 122);
    uint16_t gnd_near = RGB565(56, 134, 96);
    if (hor < 90) hor = 90;
    if (hor > 260) hor = 260;

    for (int y = 0; y < RH; y++) {
        uint16_t c = (y < hor)
            ? lerp565(sky_top, sky_hor, (uint32_t)(y * 255 / hor))
            : lerp565(gnd_far, gnd_near, (uint32_t)((y - hor) * 255 / (RH - hor)));
        for (int x = 0; x < RW; x++) {
            rt->fb[y * RW + x] = c;
            rt->zbuf[y * RW + x] = 0xFFFFu;
        }
    }
    int c1 = ((28 + shift) % 420) - 60;
    int c2 = ((210 + shift / 2) % 420) - 60;
    fill_round_rect(c1, 70, 92, 22, 11, RGB565(250,253,255), 145);
    fill_round_rect(c1 + 20, 56, 52, 20, 10, RGB565(255,255,255), 160);
    fill_round_rect(c2, 88, 102, 24, 12, RGB565(248,252,255), 140);
}

static void draw_box_cam(struct wuxi_render_target *rt, const struct wuxi_camera *cam,
                         int32_t cx, int32_t cy, int32_t cz,
                         int32_t hw, int32_t hh, int32_t hd,
                         uint16_t cf, uint16_t cs, uint16_t ct, int32_t ry)
{
    struct wuxi_vec3 verts[8] = {
        { -hw, -hh, -hd }, {  hw, -hh, -hd }, {  hw,  hh, -hd }, { -hw,  hh, -hd },
        { -hw, -hh,  hd }, {  hw, -hh,  hd }, {  hw,  hh,  hd }, { -hw,  hh,  hd },
    };
    static const uint16_t idx[36] = {
        0,2,1, 0,3,2,  4,5,6, 4,6,7,  0,4,7, 0,7,3,
        1,2,6, 1,6,5,  3,7,6, 3,6,2,  0,1,5, 0,5,4,
    };
    uint16_t cols[12] = { cf, cf, cs, cs, cs, cs, cs, cs, ct, ct, cs, cs };
    struct wuxi_mesh m = { verts, 8, idx, cols, 12, cf };
    struct wuxi_vec3 p = { cx, cy, cz };
    (void)wuxi_draw_mesh_cam_565(rt, cam, &m, &p, ry, 0);
}

static void draw_ring_cam(struct wuxi_render_target *rt, const struct wuxi_camera *cam,
                          int32_t rx, int32_t ry, int32_t rz, int32_t rad)
{
    int32_t thick = Q(0.28);
    for (int i = 0; i < 16; i++) {
        int32_t a0 = i * 360 / 16;
        int32_t a1 = (i + 1) * 360 / 16;
        int32_t c0 = od_cos_q16(a0), s0 = od_sin_q16(a0);
        int32_t c1 = od_cos_q16(a1), s1 = od_sin_q16(a1);
        int32_t ri = rad - thick, ro = rad;
        struct wuxi_vec3 v[4] = {
            { (int32_t)(((int64_t)c0 * ri) >> 16) + rx, (int32_t)(((int64_t)s0 * ri) >> 16) + ry, rz },
            { (int32_t)(((int64_t)c0 * ro) >> 16) + rx, (int32_t)(((int64_t)s0 * ro) >> 16) + ry, rz },
            { (int32_t)(((int64_t)c1 * ro) >> 16) + rx, (int32_t)(((int64_t)s1 * ro) >> 16) + ry, rz },
            { (int32_t)(((int64_t)c1 * ri) >> 16) + rx, (int32_t)(((int64_t)s1 * ri) >> 16) + ry, rz },
        };
        static const uint16_t idx[6] = { 0,1,2, 0,2,3 };
        uint16_t col = ((i / 2) % 2 == 0) ? RGB565(240, 82, 50) : RGB565(250, 252, 255);
        struct wuxi_mesh seg = { v, 4, idx, NULL, 2, col };
        struct wuxi_vec3 zero = { 0, 0, 0 };
        (void)wuxi_draw_mesh_cam_565(rt, cam, &seg, &zero, 0, 0);
    }
}

static void draw_pine_cam(struct wuxi_render_target *rt, const struct wuxi_camera *cam,
                          int32_t x, int32_t y, int32_t z, int32_t s)
{
    draw_box_cam(rt, cam, x, y + s / 4, z, s / 10, s / 4, s / 10,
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
    (void)wuxi_draw_mesh_cam_565(rt, cam, &m, &p, 20, 0);
}

static void render_frame(void)
{
    static const int32_t k_spd_z[3] = { Q(0.16), Q(0.24), Q(0.35) };
    static const int k_spd_kmh[3] = { 64, 87, 118 };

    if (!g_sim.landed) {
        g_sim.frame++;
        g_sim.pz += k_spd_z[g_sim.throttle];

        int32_t tx = (g_sim.ring_idx < 4) ? k_rings[g_sim.ring_idx][0] : 0;
        int32_t ty = (g_sim.ring_idx < 4) ? k_rings[g_sim.ring_idx][1] - Q(1.9) : Q(-1.6);

        if (g_sim.auto_pilot) {
            int32_t dx = tx - g_sim.px;
            int32_t dy = ty - g_sim.py;
            g_sim.px += dx / 12;
            g_sim.py += dy / 14;
            g_sim.bank_deg = (int32_t)(-(dx >> 13));
            if (g_sim.bank_deg > 18) g_sim.bank_deg = 18;
            if (g_sim.bank_deg < -18) g_sim.bank_deg = -18;
        } else {
            int left  = (GetAsyncKeyState(VK_LEFT)  & 0x8000) || (GetAsyncKeyState('A') & 0x8000);
            int right = (GetAsyncKeyState(VK_RIGHT) & 0x8000) || (GetAsyncKeyState('D') & 0x8000);
            int up    = (GetAsyncKeyState(VK_UP)    & 0x8000) || (GetAsyncKeyState('W') & 0x8000);
            int down  = (GetAsyncKeyState(VK_DOWN)  & 0x8000) || (GetAsyncKeyState('S') & 0x8000);

            if (left)  { g_sim.px -= Q(0.11); g_sim.bank_deg = (g_sim.bank_deg < 18) ? g_sim.bank_deg + 2 : 18; }
            else if (right) { g_sim.px += Q(0.11); g_sim.bank_deg = (g_sim.bank_deg > -18) ? g_sim.bank_deg - 2 : -18; }
            else if (g_sim.bank_deg > 0) g_sim.bank_deg--;
            else if (g_sim.bank_deg < 0) g_sim.bank_deg++;

            if (up)   { g_sim.py += Q(0.08); g_sim.pitch_deg = -6; }
            else if (down) { g_sim.py -= Q(0.08); g_sim.pitch_deg = 6; }
            else g_sim.pitch_deg = 0;

            if (g_sim.px < Q(-5.0)) g_sim.px = Q(-5.0);
            if (g_sim.px > Q(5.0))  g_sim.px = Q(5.0);
            if (g_sim.py < Q(-2.0)) g_sim.py = Q(-2.0);
            if (g_sim.py > Q(2.2))  g_sim.py = Q(2.2);
        }

        /* Ring pass check */
        if (g_sim.ring_idx < 4 && g_sim.pz >= k_rings[g_sim.ring_idx][2]) {
            g_sim.ring_hit[g_sim.ring_idx] = 1;
            int32_t dx = g_sim.px - k_rings[g_sim.ring_idx][0];
            if (dx < 0) dx = -dx;
            if (dx < Q(2.2)) g_sim.score += 100;
            g_sim.ring_idx++;
        }
        if (g_sim.pz >= k_runway_z + Q(10.0)) {
            g_sim.landed = 1;
        }
    }

    struct wuxi_camera cam = {
        { g_sim.px, g_sim.py + Q(1.05), g_sim.pz - Q(4.6) },
        g_sim.bank_deg / 2,
        -2 + g_sim.pitch_deg,
        -g_sim.bank_deg / 2
    };
    struct wuxi_render_target rt = {
        g_fb, g_zbuf, RW, RH, 245, RW / 2, 190,
        { Q(0.45), Q(0.75), Q(-0.48) },
        RGB565(192, 226, 242),
        Q(12.0), Q(40.0),
        { 0, 0, 0, 0, 0 }
    };

    draw_bg(&rt, g_sim.frame / 2, 190 - g_sim.pitch_deg * 5);

    /* Tiled runway (fixes near-plane whole-slab vanish!) */
    for (int i = 0; i < 24; i++) {
        int32_t tz = Q(i * 3.5);
        if (tz < g_sim.pz - Q(2.0) || tz > g_sim.pz + Q(46.0)) continue;
        draw_box_cam(&rt, &cam, 0, Q(-2.45), tz, Q(2.4), Q(0.05), Q(1.85),
                     RGB565(34,40,48), RGB565(34,40,48), RGB565(42,50,60), 0);
        if ((i & 1) == 0) {
            draw_box_cam(&rt, &cam, 0, Q(-2.38), tz, Q(0.14), Q(0.02), Q(0.85),
                         RGB565(235,242,248), RGB565(235,242,248), RGB565(240,245,250), 0);
        }
    }

    /* Distant mountains */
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
    struct wuxi_vec3 mp1 = { Q(-9.0), Q(-2.2), g_sim.pz + Q(30.0) };
    struct wuxi_vec3 mp2 = { Q(9.5),  Q(-2.2), g_sim.pz + Q(34.0) };
    (void)wuxi_draw_mesh_cam_565(&rt, &cam, &mtn, &mp1, 18, 0);
    (void)wuxi_draw_mesh_cam_565(&rt, &cam, &mtn, &mp2, -22, 0);

    /* Pine corridor */
    for (int i = 0; i < 14; i++) {
        int32_t tz = Q(6.0 + i * 5.2);
        if (tz < g_sim.pz - Q(1.0) || tz > g_sim.pz + Q(38.0)) continue;
        draw_pine_cam(&rt, &cam, Q(-4.9), Q(-2.3), tz, Q(1.8));
        draw_pine_cam(&rt, &cam, Q(4.9),  Q(-2.3), tz + Q(2.0), Q(2.0));
    }

    /* Remaining hollow target rings */
    for (int i = 0; i < 4; i++) {
        if (!g_sim.ring_hit[i] && k_rings[i][2] > g_sim.pz - Q(1.0)) {
            draw_ring_cam(&rt, &cam, k_rings[i][0], k_rings[i][1], k_rings[i][2], Q(2.15));
        }
    }

    /* Player low-poly 3D airplane */
    draw_box_cam(&rt, &cam, g_sim.px, g_sim.py, g_sim.pz, Q(0.30), Q(0.26), Q(1.10),
                 RGB565(26,84,132), RGB565(36,114,174), RGB565(46,132,196), g_sim.bank_deg);
    draw_box_cam(&rt, &cam, g_sim.px, g_sim.py + Q(0.05), g_sim.pz + Q(0.1), Q(2.15), Q(0.065), Q(0.40),
                 RGB565(244,192,78), RGB565(220,168,62), RGB565(30,98,148), g_sim.bank_deg);
    draw_box_cam(&rt, &cam, g_sim.px, g_sim.py + Q(0.34), g_sim.pz + Q(0.18), Q(0.21), Q(0.15), Q(0.38),
                 RGB565(120,210,255), RGB565(92,178,226), RGB565(168,232,255), g_sim.bank_deg);
    draw_box_cam(&rt, &cam, g_sim.px, g_sim.py + Q(0.12), g_sim.pz - Q(0.95), Q(0.84), Q(0.05), Q(0.20),
                 RGB565(244,192,78), RGB565(224,174,66), RGB565(248,250,252), g_sim.bank_deg);
    draw_box_cam(&rt, &cam, g_sim.px, g_sim.py + Q(0.44), g_sim.pz - Q(0.95), Q(0.06), Q(0.36), Q(0.22),
                 RGB565(24,72,114), RGB565(36,104,158), RGB565(46,126,184), g_sim.bank_deg);

    /* RGB565 alpha-blended HUD */
    uint16_t card = RGB565(22, 30, 40), white = RGB565(246, 250, 255);
    uint16_t amber = RGB565(248, 198, 84), orange = RGB565(238, 106, 58);
    uint16_t mint = RGB565(118, 232, 166), muted = RGB565(148, 168, 188);
    char b1[20], b2[20], b3[20], b4[20];
    int ri = g_sim.ring_idx < 4 ? g_sim.ring_idx + 1 : 4;
    int32_t target_z = g_sim.ring_idx < 4 ? k_rings[g_sim.ring_idx][2] : k_runway_z;
    int32_t target_x = g_sim.ring_idx < 4 ? k_rings[g_sim.ring_idx][0] : 0;
    int dist_m = (int)((target_z - g_sim.pz) * 5 / 65536);
    if (dist_m < 0) dist_m = 0;

    snprintf(b1, sizeof(b1), g_sim.landed ? "LANDED" : "RING %d/4", ri);
    snprintf(b2, sizeof(b2), "ALT %2d", (int)(16 + ((g_sim.py - Q(-0.85)) >> 14)));
    snprintf(b3, sizeof(b3), "SPD %d", k_spd_kmh[g_sim.throttle]);
    snprintf(b4, sizeof(b4), "%2dM", dist_m);

    fill_round_rect(16, 18, 38, 34, 10, card, 205);
    fill_round_rect(28, 27, 4, 16, 2, white, 255);
    fill_round_rect(38, 27, 4, 16, 2, white, 255);
    fill_round_rect(94, 18, 148, 34, 11, card, 205);
    draw_text(114, 28, b1, 2, g_sim.landed ? mint : amber);
    fill_round_rect(260, 18, 60, 34, 10, card, 195);
    draw_text(267, 28, "AUTO", 2, g_sim.auto_pilot ? mint : muted);

    fill_round_rect(14, 386, 98, 74, 14, card, 212);
    draw_text(22, 398, b2, 2, white);
    draw_text(22, 418, b3, 2, white);
    fill_round_rect(24, 444, 20, 6, 3, mint, 255);
    fill_round_rect(50, 444, 20, 6, 3, mint, 255);
    fill_round_rect(76, 444, 20, 6, 3, mint, 255);

    fill_circle(168, 418, 44, RGB565(16, 22, 30), 225);
    stroke_circle(168, 418, 44, 2, RGB565(180, 200, 220), 120);
    int dx = (int)((target_x - g_sim.px) >> 12);
    if (dx < -24) dx = -24;
    if (dx > 24) dx = 24;
    fill_circle(168 + dx, 386, 3, RGB565(240, 86, 56), 255);
    for (int r = 0; r < 18; r++) {
        int hw = r / 2;
        for (int x = -hw; x <= hw; x++) put_blend(168 + x, 398 + r, mint, 255);
    }
    draw_text(150, 434, b4, 2, white);

    fill_round_rect(260, 356, 62, 104, 14, card, 212);
    if (g_sim.throttle == 2) fill_round_rect(266, 362, 50, 26, 8, orange, 255);
    if (g_sim.throttle == 1) fill_round_rect(266, 394, 50, 26, 8, orange, 255);
    if (g_sim.throttle == 0) fill_round_rect(266, 426, 50, 26, 8, orange, 255);
    draw_text(278, 368, "HI",  2, g_sim.throttle == 2 ? white : muted);
    draw_text(273, 400, "MID", 2, g_sim.throttle == 1 ? white : muted);
    draw_text(278, 432, "LO",  2, g_sim.throttle == 0 ? white : muted);

    /* Convert RGB565 -> 32-bit BGRA for Win32 StretchDIBits */
    for (int i = 0; i < RW * RH; i++) {
        uint16_t p = g_fb[i];
        uint32_t r = ((p >> 11) & 0x1Fu) << 3;
        uint32_t g = ((p >> 5)  & 0x3Fu) << 2;
        uint32_t b = (p & 0x1Fu) << 3;
        g_dib[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { PostQuitMessage(0); return 0; }
        if (wp == '1') g_sim.throttle = 0;
        if (wp == '2') g_sim.throttle = 1;
        if (wp == '3') g_sim.throttle = 2;
        if (wp == VK_SPACE) g_sim.auto_pilot = !g_sim.auto_pilot;
        if (wp == 'R') reset_sim();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProc(hwnd, msg, wp, lp);
    }
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show)
{
    (void)hp; (void)cmd;
    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hi;
    wc.lpszClassName = "WUXI_SKY_LIVE";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    RECT rc = { 0, 0, RW * SCALE, RH * SCALE };
    AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    HWND hwnd = CreateWindowA(wc.lpszClassName, "WUXI SKY LIVE (C-Native 3D · 1/2/3 Throttle · Space AUTO · R Restart)",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                              CW_USEDEFAULT, CW_USEDEFAULT,
                              rc.right - rc.left, rc.bottom - rc.top,
                              NULL, NULL, hi, NULL);
    ShowWindow(hwnd, show);

    BITMAPINFO bmi = { 0 };
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = RW;
    bmi.bmiHeader.biHeight = -RH; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    reset_sim();
    HDC hdc = GetDC(hwnd);
    MSG msg;
    for (;;) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { ReleaseDC(hwnd, hdc); return 0; }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        render_frame();
        StretchDIBits(hdc, 0, 0, RW * SCALE, RH * SCALE, 0, 0, RW, RH, g_dib, &bmi, DIB_RGB_COLORS, SRCCOPY);
        Sleep(16);
    }
}
