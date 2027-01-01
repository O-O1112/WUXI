#include "wuxi_3d.h"
#include "overdrive_dsp.h"
#include "overdrive_fx.h"

/* Pure 32-bit safe unsigned division for fog/depth quantization (zero libgcc) */
static uint32_t clamp_u8_from_i32(int32_t v)
{
    if (v <= 0) return 0u;
    if (v >= 255) return 255u;
    return (uint32_t)v;
}

static uint16_t quantize_z16(int32_t z_q16)
{
    /* Map z in [0 .. 64.0] (Q16.16) -> [0 .. 65535] */
    int32_t z = z_q16 >> 6; /* 1024 per unit */
    if (z <= 0) return 0u;
    if (z >= 65535) return 65535u;
    return (uint16_t)z;
}

static int32_t edge_fn(const struct wuxi_screen_vert *a,
                       const struct wuxi_screen_vert *b,
                       int32_t px, int32_t py)
{
    return (px - a->sx) * (b->sy - a->sy) - (py - a->sy) * (b->sx - a->sx);
}

void wuxi_3d_clear(struct wuxi_render_target *rt, uint16_t bg_color)
{
    int32_t n, i;
    if (!rt || !rt->fb || !rt->zbuf || rt->w <= 0 || rt->h <= 0) return;
    n = rt->w * rt->h;
    for (i = 0; i < n; i++) {
        rt->fb[i] = bg_color;
        rt->zbuf[i] = 0xFFFFu;
    }
}

void wuxi_3d_set_scissor(struct wuxi_render_target *rt,
                         int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                         int enabled)
{
    if (!rt) return;
    rt->scissor.x0 = x0;
    rt->scissor.y0 = y0;
    rt->scissor.x1 = x1;
    rt->scissor.y1 = y1;
    rt->scissor.enabled = enabled ? 1 : 0;
}

static void clip_bounds(const struct wuxi_render_target *rt,
                        int32_t *min_x, int32_t *min_y,
                        int32_t *max_x, int32_t *max_y)
{
    if (*min_x < 0) *min_x = 0;
    if (*min_y < 0) *min_y = 0;
    if (*max_x >= rt->w) *max_x = rt->w - 1;
    if (*max_y >= rt->h) *max_y = rt->h - 1;
    if (rt->scissor.enabled) {
        if (*min_x < rt->scissor.x0) *min_x = rt->scissor.x0;
        if (*min_y < rt->scissor.y0) *min_y = rt->scissor.y0;
        if (*max_x > rt->scissor.x1) *max_x = rt->scissor.x1;
        if (*max_y > rt->scissor.y1) *max_y = rt->scissor.y1;
    }
}

static int32_t edge_fn_i(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t px, int32_t py)
{
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

uint32_t wuxi_draw_tri_tex_zbuf(struct wuxi_render_target *rt,
                                const struct wuxi_texture *tex,
                                const struct wuxi_screen_vert_uv *v0,
                                const struct wuxi_screen_vert_uv *v1,
                                const struct wuxi_screen_vert_uv *v2,
                                uint8_t light_0_255,
                                int cull_backface)
{
    int32_t area, abs_area;
    int32_t min_x, max_x, min_y, max_y, x, y;
    uint32_t written = 0u;
    int32_t max_u, max_v;

    if (!rt || !rt->fb || !rt->zbuf || !tex || !tex->pixels ||
        tex->w == 0u || tex->h == 0u || !v0 || !v1 || !v2) {
        return 0u;
    }
    area = edge_fn_i(v0->sx, v0->sy, v1->sx, v1->sy, v2->sx, v2->sy);
    if (cull_backface && area <= 0) return 0u;
    if (area == 0) return 0u;
    abs_area = area > 0 ? area : -area;

    min_x = v0->sx; if (v1->sx < min_x) min_x = v1->sx; if (v2->sx < min_x) min_x = v2->sx;
    max_x = v0->sx; if (v1->sx > max_x) max_x = v1->sx; if (v2->sx > max_x) max_x = v2->sx;
    min_y = v0->sy; if (v1->sy < min_y) min_y = v1->sy; if (v2->sy < min_y) min_y = v2->sy;
    max_y = v0->sy; if (v1->sy > max_y) max_y = v1->sy; if (v2->sy > max_y) max_y = v2->sy;
    clip_bounds(rt, &min_x, &min_y, &max_x, &max_y);
    if (min_x > max_x || min_y > max_y) return 0u;

    max_u = (int32_t)tex->w - 1;
    max_v = (int32_t)tex->h - 1;

    for (y = min_y; y <= max_y; y++) {
        int32_t row = y * rt->w;
        for (x = min_x; x <= max_x; x++) {
            int32_t w0 = edge_fn_i(v1->sx, v1->sy, v2->sx, v2->sy, x, y);
            int32_t w1 = edge_fn_i(v2->sx, v2->sy, v0->sx, v0->sy, x, y);
            int32_t w2 = edge_fn_i(v0->sx, v0->sy, v1->sx, v1->sy, x, y);
            int inside = (area > 0)
                ? (w0 >= 0 && w1 >= 0 && w2 >= 0)
                : (w0 <= 0 && w1 <= 0 && w2 <= 0);
            if (!inside) continue;

            if (area < 0) { w0 = -w0; w1 = -w1; w2 = -w2; }
            int32_t pz = (w0 * (int32_t)v0->z16 + w1 * (int32_t)v1->z16 + w2 * (int32_t)v2->z16) / abs_area;
            if (pz < 0) pz = 0;
            if (pz > 65535) pz = 65535;
            int32_t idx = row + x;
            if ((uint16_t)pz > rt->zbuf[idx]) continue;

            int32_t u = ((w0 * v0->u + w1 * v1->u + w2 * v2->u) / abs_area) >> 8;
            int32_t v = ((w0 * v0->v + w1 * v1->v + w2 * v2->v) / abs_area) >> 8;
            if (u < 0) u = 0;
            if (u > max_u) u = max_u;
            if (v < 0) v = 0;
            if (v > max_v) v = max_v;

            uint16_t texel = tex->pixels[v * (int32_t)tex->w + u];
            if (light_0_255 < 255u) {
                uint32_t l = (uint32_t)light_0_255;
                uint32_t r = (((uint32_t)(texel >> 11) & 0x1Fu) * l) >> 8;
                uint32_t g = (((uint32_t)(texel >> 5)  & 0x3Fu) * l) >> 8;
                uint32_t b = (((uint32_t)texel & 0x1Fu) * l) >> 8;
                texel = (uint16_t)((r << 11) | (g << 5) | b);
            }
            rt->zbuf[idx] = (uint16_t)pz;
            rt->fb[idx] = texel;
            written++;
        }
    }
    return written;
}

void wuxi_vec3_face_normal(const struct wuxi_vec3 *a,
                           const struct wuxi_vec3 *b,
                           const struct wuxi_vec3 *c,
                           struct wuxi_vec3 *out)
{
    int32_t ux = b->x - a->x, uy = b->y - a->y, uz = b->z - a->z;
    int32_t vx = c->x - a->x, vy = c->y - a->y, vz = c->z - a->z;
    out->x = (int32_t)((((int64_t)uy * vz) - ((int64_t)uz * vy)) >> 16);
    out->y = (int32_t)((((int64_t)uz * vx) - ((int64_t)ux * vz)) >> 16);
    out->z = (int32_t)((((int64_t)ux * vy) - ((int64_t)uy * vx)) >> 16);
}

uint16_t wuxi_shade_rgb565(uint16_t base, uint8_t light_0_255,
                           uint16_t fog_color, uint8_t fog_0_255)
{
    uint32_t r = ((uint32_t)(base >> 11) & 0x1Fu);
    uint32_t g = ((uint32_t)(base >> 5)  & 0x3Fu);
    uint32_t b = ((uint32_t)base & 0x1Fu);
    uint32_t l = (uint32_t)light_0_255;

    r = (r * l) >> 8;
    g = (g * l) >> 8;
    b = (b * l) >> 8;
    uint16_t lit = (uint16_t)((r << 11) | (g << 5) | b);
    return od_rgb565_blend(lit, fog_color, fog_0_255);
}

uint32_t wuxi_draw_tri_zbuf(struct wuxi_render_target *rt,
                            const struct wuxi_screen_vert *v0,
                            const struct wuxi_screen_vert *v1,
                            const struct wuxi_screen_vert *v2,
                            uint16_t shaded_color,
                            int cull_backface)
{
    int32_t area;
    int32_t min_x, max_x, min_y, max_y, x, y;
    uint32_t written = 0u;

    if (!rt || !rt->fb || !rt->zbuf || !v0 || !v1 || !v2) return 0u;

    area = edge_fn(v0, v1, v2->sx, v2->sy);
    if (cull_backface && area <= 0) return 0u;
    if (area == 0) return 0u;

    min_x = v0->sx; if (v1->sx < min_x) min_x = v1->sx; if (v2->sx < min_x) min_x = v2->sx;
    max_x = v0->sx; if (v1->sx > max_x) max_x = v1->sx; if (v2->sx > max_x) max_x = v2->sx;
    min_y = v0->sy; if (v1->sy < min_y) min_y = v1->sy; if (v2->sy < min_y) min_y = v2->sy;
    max_y = v0->sy; if (v1->sy > max_y) max_y = v1->sy; if (v2->sy > max_y) max_y = v2->sy;

    clip_bounds(rt, &min_x, &min_y, &max_x, &max_y);
    if (min_x > max_x || min_y > max_y) return 0u;

    /* Per-pixel barycentric Z interpolation (pure 32-bit int math, zero Z-poke) */
    for (y = min_y; y <= max_y; y++) {
        int32_t row = y * rt->w;
        for (x = min_x; x <= max_x; x++) {
            int32_t w0 = edge_fn(v1, v2, x, y);
            int32_t w1 = edge_fn(v2, v0, x, y);
            int32_t w2 = edge_fn(v0, v1, x, y);
            int inside = (area > 0)
                ? (w0 >= 0 && w1 >= 0 && w2 >= 0)
                : (w0 <= 0 && w1 <= 0 && w2 <= 0);
            if (inside) {
                int32_t idx = row + x;
                int32_t pz = (area > 0)
                    ? ((w0 * (int32_t)v0->z16 + w1 * (int32_t)v1->z16 + w2 * (int32_t)v2->z16) / area)
                    : ((-w0 * (int32_t)v0->z16 - w1 * (int32_t)v1->z16 - w2 * (int32_t)v2->z16) / (-area));
                if (pz < 0) pz = 0;
                if (pz > 65535) pz = 65535;
                if ((uint16_t)pz <= rt->zbuf[idx]) {
                    rt->zbuf[idx] = (uint16_t)pz;
                    rt->fb[idx] = shaded_color;
                    written++;
                }
            }
        }
    }
    return written;
}

static void xform_vert(const struct wuxi_vec3 *in,
                       const struct wuxi_vec3 *pos,
                       int32_t s, int32_t c,
                       struct wuxi_vec3 *out)
{
    int32_t rx = (int32_t)((((int64_t)in->x * c) + ((int64_t)in->z * s)) >> 16);
    int32_t rz = (int32_t)((((int64_t)-in->x * s) + ((int64_t)in->z * c)) >> 16);
    out->x = rx + pos->x;
    out->y = in->y + pos->y;
    out->z = rz + pos->z;
}

void wuxi_camera_apply(const struct wuxi_camera *cam,
                       const struct wuxi_vec3 *world,
                       struct wuxi_vec3 *out)
{
    int32_t x, y, z, t;
    if (!world || !out) return;
    if (!cam) { *out = *world; return; }

    /* 1. Translate relative to camera origin */
    x = world->x - cam->pos.x;
    y = world->y - cam->pos.y;
    z = world->z - cam->pos.z;

    /* 2. Inverse Yaw (Y axis) */
    if (cam->yaw_deg != 0) {
        int32_t s = od_sin_q16(-cam->yaw_deg);
        int32_t c = od_cos_q16(-cam->yaw_deg);
        t = (int32_t)((((int64_t)x * c) + ((int64_t)z * s)) >> 16);
        z = (int32_t)((((int64_t)-x * s) + ((int64_t)z * c)) >> 16);
        x = t;
    }

    /* 3. Inverse Pitch (X axis) */
    if (cam->pitch_deg != 0) {
        int32_t s = od_sin_q16(-cam->pitch_deg);
        int32_t c = od_cos_q16(-cam->pitch_deg);
        t = (int32_t)((((int64_t)y * c) - ((int64_t)z * s)) >> 16);
        z = (int32_t)((((int64_t)y * s) + ((int64_t)z * c)) >> 16);
        y = t;
    }

    /* 4. Inverse Roll (Z axis) */
    if (cam->roll_deg != 0) {
        int32_t s = od_sin_q16(-cam->roll_deg);
        int32_t c = od_cos_q16(-cam->roll_deg);
        t = (int32_t)((((int64_t)x * c) - ((int64_t)y * s)) >> 16);
        y = (int32_t)((((int64_t)x * s) + ((int64_t)y * c)) >> 16);
        x = t;
    }

    out->x = x; out->y = y; out->z = z;
}

uint32_t wuxi_draw_mesh_565(struct wuxi_render_target *rt,
                            const struct wuxi_mesh *mesh,
                            const struct wuxi_vec3 *pos,
                            int32_t rot_y_deg,
                            int cull_backface)
{
    return wuxi_draw_mesh_cam_565(rt, 0, mesh, pos, rot_y_deg, cull_backface);
}

uint32_t wuxi_draw_mesh_cam_565(struct wuxi_render_target *rt,
                                const struct wuxi_camera *cam,
                                const struct wuxi_mesh *mesh,
                                const struct wuxi_vec3 *pos,
                                int32_t rot_y_deg,
                                int cull_backface)
{
    int32_t s, c;
    uint32_t i, total = 0u;
    int32_t fog_span;

    if (!rt || !mesh || !mesh->verts || !mesh->indices || !pos) return 0u;
    s = od_sin_q16(rot_y_deg);
    c = od_cos_q16(rot_y_deg);
    fog_span = rt->fog_end_z - rt->fog_start_z;

    for (i = 0u; i < mesh->tri_count; i++) {
        uint16_t i0 = mesh->indices[i * 3u + 0u];
        uint16_t i1 = mesh->indices[i * 3u + 1u];
        uint16_t i2 = mesh->indices[i * 3u + 2u];
        if (i0 >= mesh->vert_count || i1 >= mesh->vert_count || i2 >= mesh->vert_count) {
            continue;
        }
        struct wuxi_vec3 a, b, d, nrm;
        struct wuxi_screen_vert sa, sb, sd;
        int32_t pa[3], pb[3], pd[3];

        struct wuxi_vec3 wa, wb, wd;
        xform_vert(&mesh->verts[i0], pos, s, c, &wa);
        xform_vert(&mesh->verts[i1], pos, s, c, &wb);
        xform_vert(&mesh->verts[i2], pos, s, c, &wd);
        wuxi_camera_apply(cam, &wa, &a);
        wuxi_camera_apply(cam, &wb, &b);
        wuxi_camera_apply(cam, &wd, &d);

        pa[0] = a.x; pa[1] = a.y; pa[2] = a.z;
        pb[0] = b.x; pb[1] = b.y; pb[2] = b.z;
        pd[0] = d.x; pd[1] = d.y; pd[2] = d.z;

        if (!od_project_3d_q16(pa, rt->focal_px, rt->cx, rt->cy, &sa.sx, &sa.sy)) continue;
        if (!od_project_3d_q16(pb, rt->focal_px, rt->cx, rt->cy, &sb.sx, &sb.sy)) continue;
        if (!od_project_3d_q16(pd, rt->focal_px, rt->cx, rt->cy, &sd.sx, &sd.sy)) continue;

        sa.z16 = quantize_z16(a.z);
        sb.z16 = quantize_z16(b.z);
        sd.z16 = quantize_z16(d.z);

        /* Lambertian flat shading from face normal dot light_dir */
        wuxi_vec3_face_normal(&a, &b, &d, &nrm);
        int32_t nv[3] = { nrm.x, nrm.y, nrm.z };
        int32_t nmag = (int32_t)od_vec3_mag_q16(nv);
        int32_t light = 180;
        if (nmag > 64) {
            int64_t dot = (int64_t)nrm.x * rt->light_dir.x +
                          (int64_t)nrm.y * rt->light_dir.y +
                          (int64_t)nrm.z * rt->light_dir.z;
            int32_t d16 = (int32_t)(dot >> 16);
            int32_t ndl = (d16 * 200) / nmag;
            if (ndl < 0) ndl = 0;
            light = 72 + ndl; /* ambient 72 + diffuse up to 200 */
        }

        /* Distance fog factor */
        int32_t avg_z = (a.z + b.z + d.z) / 3;
        uint32_t fog = 0u;
        if (fog_span > 0 && avg_z > rt->fog_start_z) {
            fog = clamp_u8_from_i32(((avg_z - rt->fog_start_z) >> 8) * 255 / (fog_span >> 8));
        }

        uint16_t base = mesh->tri_cols ? mesh->tri_cols[i] : mesh->base_color;
        uint16_t col = wuxi_shade_rgb565(base, (uint8_t)clamp_u8_from_i32(light),
                                         rt->fog_color, (uint8_t)fog);
        total += wuxi_draw_tri_zbuf(rt, &sa, &sb, &sd, col, cull_backface);
    }
    return total;
}
