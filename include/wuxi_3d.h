/* WUXI Native 3D Rasterizer (v0.7.0)
 *
 * True zero-heap, zero-float, ARM Cortex-M33 3D pipeline:
 *  - 16-bit Z-buffer occlusion (order-independent)
 *  - Integer edge-function triangle rasterizer
 *  - Backface culling via signed screen-space area
 *  - Q16.16 directional flat shading (Lambertian) + RGB565 horizon fog
 *  - Indexed mesh draw call into any RGB565 framebuffer
 */
#ifndef WUXI_3D_H
#define WUXI_3D_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct wuxi_vec3 {
    int32_t x, y, z; /* Q16.16 */
};

struct wuxi_screen_vert {
    int32_t sx, sy;  /* pixel coords */
    uint16_t z16;    /* quantized depth (0=near .. 65535=far) */
};

struct wuxi_mesh {
    const struct wuxi_vec3 *verts;
    uint32_t vert_count;
    const uint16_t *indices;  /* 3 * tri_count */
    const uint16_t *tri_cols; /* optional per-triangle RGB565 (NULL -> base_color) */
    uint32_t tri_count;
    uint16_t base_color;
};

struct wuxi_camera {
    struct wuxi_vec3 pos;       /* world-space camera origin (Q16.16) */
    int32_t yaw_deg;            /* rotate around Y */
    int32_t pitch_deg;          /* rotate around X */
    int32_t roll_deg;           /* rotate around Z */
};

struct wuxi_texture {
    const uint16_t *pixels; /* RGB565 texels (w * h) */
    uint16_t w, h;
};

struct wuxi_screen_vert_uv {
    int32_t sx, sy;
    uint16_t z16;
    int32_t u, v;    /* texel coords in Q8.8 (0 .. (w-1)<<8) */
};

struct wuxi_scissor {
    int32_t x0, y0, x1, y1; /* inclusive pixel bounds */
    int enabled;
};

struct wuxi_render_target {
    uint16_t *fb;     /* RGB565 color buffer (w * h) */
    uint16_t *zbuf;   /* 16-bit depth buffer (w * h) */
    int32_t w, h;
    int32_t focal_px;
    int32_t cx, cy;
    struct wuxi_vec3 light_dir; /* normalized-ish Q16.16 direction TO light */
    uint16_t fog_color;
    int32_t fog_start_z;        /* Q16.16 */
    int32_t fog_end_z;          /* Q16.16 */
    struct wuxi_scissor scissor;
};

/* Clears color and depth buffers (z = 0xFFFF). */
void wuxi_3d_clear(struct wuxi_render_target *rt, uint16_t bg_color);

/* Restricts rasterization to inclusive [x0..x1, y0..y1] (pass enabled=0 to disable). */
void wuxi_3d_set_scissor(struct wuxi_render_target *rt,
                         int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                         int enabled);

/* Rasterizes one Z-buffered affine RGB565 textured triangle with brightness 0..255. */
uint32_t wuxi_draw_tri_tex_zbuf(struct wuxi_render_target *rt,
                                const struct wuxi_texture *tex,
                                const struct wuxi_screen_vert_uv *v0,
                                const struct wuxi_screen_vert_uv *v1,
                                const struct wuxi_screen_vert_uv *v2,
                                uint8_t light_0_255,
                                int cull_backface);

/* Computes unnormalized face normal (b - a) x (c - a) in Q16.16. */
void wuxi_vec3_face_normal(const struct wuxi_vec3 *a,
                           const struct wuxi_vec3 *b,
                           const struct wuxi_vec3 *c,
                           struct wuxi_vec3 *out);

/* Applies Lambertian directional brightness + distance fog to an RGB565 color. */
uint16_t wuxi_shade_rgb565(uint16_t base, uint8_t light_0_255,
                           uint16_t fog_color, uint8_t fog_0_255);

/* Rasterizes one Z-buffered flat-shaded triangle. Returns pixels written.
 * Back-facing triangles (signed area <= 0 when cull != 0) are discarded. */
uint32_t wuxi_draw_tri_zbuf(struct wuxi_render_target *rt,
                            const struct wuxi_screen_vert *v0,
                            const struct wuxi_screen_vert *v1,
                            const struct wuxi_screen_vert *v2,
                            uint16_t shaded_color,
                            int cull_backface);

/* Transforms a world-space point into camera space using yaw/pitch/roll. */
void wuxi_camera_apply(const struct wuxi_camera *cam,
                       const struct wuxi_vec3 *world,
                       struct wuxi_vec3 *out);

/* Transforms, lights, fog-blends, culls, and rasterizes an indexed 3D mesh.
 * Returns total pixels written. */
uint32_t wuxi_draw_mesh_565(struct wuxi_render_target *rt,
                            const struct wuxi_mesh *mesh,
                            const struct wuxi_vec3 *pos,
                            int32_t rot_y_deg,
                            int cull_backface);

/* Same as wuxi_draw_mesh_565, viewed through a generic 3D camera (NULL = identity). */
uint32_t wuxi_draw_mesh_cam_565(struct wuxi_render_target *rt,
                                const struct wuxi_camera *cam,
                                const struct wuxi_mesh *mesh,
                                const struct wuxi_vec3 *pos,
                                int32_t rot_y_deg,
                                int cull_backface);

#ifdef __cplusplus
}
#endif

#endif /* WUXI_3D_H */
