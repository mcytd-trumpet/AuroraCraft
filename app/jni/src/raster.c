/* Software rasterizer - the last rung of the render ladder.
 *
 * Once every GPU path has been ruled out there is still one thing that always
 * produces pixels: casting a ray per pixel on the CPU and writing the result
 * into a texture.  It ignores depth buffers, culling, vertex fetch and (apart
 * from the final blit) the shader pipeline, which is exactly why it survives
 * the driver bugs that make the fast paths go black.
 *
 * It is a scanline raycaster: one call fills a horizontal band, so a single
 * frame costs a few milliseconds spread over several vsyncs instead of one
 * long stall.  The frame buffer is double-duty - it is uploaded with
 * glTexSubImage2D band by band, so the screen shows progressive refinement
 * rather than waiting for the whole image.
 */

#include "aurora.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_STEPS 160

typedef struct {
    float x, y, u, v;
    float r, g, b, a;
} BlitVert;

/* Face brightness, matching the baked light values used by the GPU path so
 * the two ladders look like the same game. */
static const float FACE_LIGHT[6] = {0.86f, 0.86f, 1.0f, 0.55f, 0.72f, 0.92f};

static inline float clampf01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

/* --------------------------------------------------------------- lifecycle */

int raster_init(Raster *r, int w, int h) {
    memset(r, 0, sizeof(*r));
    if (w < 64) w = 64;
    if (h < 48) h = 48;
    if (w > 1280) w = 1280;
    if (h > 720) h = 720;
    r->w = w;
    r->h = h;
    r->rgba = (uint8_t *)calloc((size_t)w * (size_t)h * 4, 1);
    if (!r->rgba) return 0;

    glGenTextures(1, &r->tex);
    glBindTexture(GL_TEXTURE_2D, r->tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, r->rgba);

    glGenBuffers(1, &r->vbo);
    r->ready = 0;
    r->rows_done = h;   /* nothing rendered yet: treat as "needs a full frame" */
    AURORA_LOG("raster: %dx%d software path ready", w, h);
    return 1;
}

void raster_free(Raster *r) {
    if (r->tex) glDeleteTextures(1, &r->tex);
    if (r->vbo) glDeleteBuffers(1, &r->vbo);
    free(r->rgba);
    memset(r, 0, sizeof(*r));
}

/* ------------------------------------------------------------------ rays */

static inline int opaque_block(uint8_t id) {
    if (id == BLK_AIR) return 0;
    return !g_blocks[id].liquid;
}

/* Amanatides & Woo voxel traversal.  Returns the block id hit (0 = sky) and
 * fills the entry face plus the exact hit point. */
static uint8_t trace(const World *w, vec3 o, vec3 d, float max_t,
                     int *face_out, vec3 *hit_out, float *water_t) {
    if (water_t) *water_t = -1.0f;
    float dx = d.x, dy = d.y, dz = d.z;
    int x = (int)floorf(o.x), y = (int)floorf(o.y), z = (int)floorf(o.z);
    int sx = dx >= 0 ? 1 : -1, sy = dy >= 0 ? 1 : -1, sz = dz >= 0 ? 1 : -1;
    float adx = fabsf(dx), ady = fabsf(dy), adz = fabsf(dz);
    float tdx = adx > 1e-6f ? 1.0f / adx : 1e30f;
    float tdy = ady > 1e-6f ? 1.0f / ady : 1e30f;
    float tdz = adz > 1e-6f ? 1.0f / adz : 1e30f;
    float tmx = adx > 1e-6f ? (sx > 0 ? (float)(x + 1) - o.x : o.x - (float)x) * tdx : 1e30f;
    float tmy = ady > 1e-6f ? (sy > 0 ? (float)(y + 1) - o.y : o.y - (float)y) * tdy : 1e30f;
    float tmz = adz > 1e-6f ? (sz > 0 ? (float)(z + 1) - o.z : o.z - (float)z) * tdz : 1e30f;

    float t = 0.0f;
    int face = 1;              /* start as if entering from above */
    if (y >= CHUNK_H) face = 3;

    for (int i = 0; i < MAX_STEPS; i++) {
        if (t > max_t) break;
        if (y < 0 || y >= CHUNK_H) {
            /* outside the vertical band: only sky can be seen */
            if ((y < 0 && dy > 0) || (y >= CHUNK_H && dy < 0)) break;
        }
        uint8_t id = world_get(w, x, y, z);
        if (id != BLK_AIR) {
            if (!opaque_block(id)) {
                /* remember the first liquid surface the ray crosses, so the
                 * pixel can be tinted even though the ray continues to the
                 * solid block behind it */
                if (water_t && *water_t < 0.0f) *water_t = t;
            } else if (opaque_block(id) || i == MAX_STEPS - 1) {
                *face_out = face;
                *hit_out = v3(o.x + dx * t, o.y + dy * t, o.z + dz * t);
                return id;
            }
        }
        if (tmx < tmy && tmx < tmz) {
            x += sx; t = tmx; tmx += tdx; face = sx > 0 ? 0 : 1;
        } else if (tmy < tmz) {
            y += sy; t = tmy; tmy += tdy; face = sy > 0 ? 2 : 3;
        } else {
            z += sz; t = tmz; tmz += tdz; face = sz > 0 ? 4 : 5;
        }
    }
    return 0;
}

/* Bilinear-free texel lookup: nearest texel inside the tile, which keeps the
 * blocky look of the texture pack and costs one multiply per axis. */
static void sample_texel(const Atlas *a, int tile, float u, float v, uint8_t out[4]) {
    out[0] = out[1] = out[2] = 0;
    out[3] = 255;
    if (!a->pixels || tile < 0 || tile >= a->count) return;
    const AtlasEntry *e = &a->entries[tile];
    if (e->w <= 0 || e->h <= 0) return;
    int px = e->x + (int)(clampf01(u) * (float)(e->w - 1));
    int py = e->y + (int)(clampf01(v) * (float)(e->h - 1));
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px >= a->w) px = a->w - 1;
    if (py >= a->h) py = a->h - 1;
    const uint8_t *c = a->pixels + ((size_t)py * (size_t)a->w + (size_t)px) * 4;
    out[0] = c[0];
    out[1] = c[1];
    out[2] = c[2];
    out[3] = c[3];
}

static void sky_color(const RasterView *v, vec3 d, float *rgb) {
    float t = clampf01(d.y * 1.35f + 0.12f);
    float k = powf(t, 0.75f);
    rgb[0] = v->horizon.x + (v->zenith.x - v->horizon.x) * k;
    rgb[1] = v->horizon.y + (v->zenith.y - v->horizon.y) * k;
    rgb[2] = v->horizon.z + (v->zenith.z - v->horizon.z) * k;
}

/* ------------------------------------------------------------------ frame */

int raster_step(Raster *r, const World *w, const Atlas *a, const RasterView *v, int rows) {
    if (!r->rgba || !a) return 1;
    if (r->rows_done >= r->h) r->rows_done = 0;
    if (rows <= 0) rows = r->h / 3 + 1;

    /* camera basis: forward plus right/up derived from world up */
    vec3 f = v->dir;
    float flen = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
    if (flen < 1e-5f) { f = v3(0, 0, -1); flen = 1; }
    f.x /= flen; f.y /= flen; f.z /= flen;
    vec3 up0 = v3(0, 1, 0);
    vec3 right = v3(f.y * up0.z - f.z * up0.y, f.z * up0.x - f.x * up0.z, f.x * up0.y - f.y * up0.x);
    float rlen = sqrtf(right.x * right.x + right.y * right.y + right.z * right.z);
    if (rlen < 1e-4f) { right = v3(1, 0, 0); rlen = 1; }
    right.x /= rlen; right.y /= rlen; right.z /= rlen;
    vec3 up = v3(right.y * f.z - right.z * f.y, right.z * f.x - right.x * f.z, right.x * f.y - right.y * f.x);

    float tan_half = tanf(v->fov * 0.5f * 3.14159265f / 180.0f);
    float aspect = (float)r->w / (float)r->h;

    int end = r->rows_done + rows;
    if (end > r->h) end = r->h;

    for (int py = r->rows_done; py < end; py++) {
        /* +0.5 samples the pixel centre, y grows downward */
        float sy = (1.0f - 2.0f * ((float)py + 0.5f) / (float)r->h) * tan_half;
        uint8_t *row = r->rgba + (size_t)py * (size_t)r->w * 4;
        for (int px = 0; px < r->w; px++) {
            float sx = (2.0f * ((float)px + 0.5f) / (float)r->w - 1.0f) * tan_half * aspect;
            vec3 d = v3(f.x + right.x * sx + up.x * sy,
                        f.y + right.y * sx + up.y * sy,
                        f.z + right.z * sx + up.z * sy);
            float dl = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            d.x /= dl; d.y /= dl; d.z /= dl;

            int face = 1;
            vec3 hit;
            float water_t = -1.0f;
            uint8_t id = trace(w, v->eye, d, v->fog_end + 8.0f, &face, &hit, &water_t);

            float rgb[3];
            float dist;
            if (id == BLK_AIR && water_t >= 0.0f) {
                /* open water: tint by depth so shallow edges read lighter */
                float deep = clampf01((water_t - 4.0f) / 20.0f);
                rgb[0] = 0.16f - 0.06f * deep;
                rgb[1] = 0.42f - 0.16f * deep;
                rgb[2] = 0.72f - 0.24f * deep;
                dist = water_t;
            } else if (id == BLK_AIR) {
                sky_color(v, d, rgb);
                dist = 1e9f;
            } else {
                BlockDef *b = &g_blocks[id];
                int tile = face == 2 ? b->top : (face == 3 ? b->bottom : b->side);
                float u = 0, vv = 0;
                float fx = hit.x - floorf(hit.x);
                float fy = hit.y - floorf(hit.y);
                float fz = hit.z - floorf(hit.z);
                switch (face) {
                    case 0: u = 1.0f - fz; vv = 1.0f - fy; break;
                    case 1: u = fz; vv = 1.0f - fy; break;
                    case 2: u = fx; vv = fz; break;
                    case 3: u = fx; vv = 1.0f - fz; break;
                    case 4: u = fx; vv = 1.0f - fy; break;
                    default: u = 1.0f - fx; vv = 1.0f - fy; break;
                }
                uint8_t texel[4];
                sample_texel(a, tile, u, vv, texel);
                float light = FACE_LIGHT[face & 7] * (0.55f + 0.45f * v->daylight);
                rgb[0] = (float)texel[0] / 255.0f * light;
                rgb[1] = (float)texel[1] / 255.0f * light;
                rgb[2] = (float)texel[2] / 255.0f * light;
                if (b->liquid) {
                    rgb[0] = rgb[0] * 0.55f + 0.10f;
                    rgb[1] = rgb[1] * 0.55f + 0.22f;
                    rgb[2] = rgb[2] * 0.55f + 0.45f;
                }
                if (water_t >= 0.0f) {
                    /* looking through water at the bottom: tint and dim */
                    rgb[0] = rgb[0] * 0.45f + 0.10f;
                    rgb[1] = rgb[1] * 0.45f + 0.26f;
                    rgb[2] = rgb[2] * 0.45f + 0.46f;
                    dist = water_t;
                } else {
                    dist = sqrtf((hit.x - v->eye.x) * (hit.x - v->eye.x) +
                                 (hit.y - v->eye.y) * (hit.y - v->eye.y) +
                                 (hit.z - v->eye.z) * (hit.z - v->eye.z));
                }
            }

            /* distance fog matches the GPU shader's fog band */
            float fog = clampf01((dist - v->fog_end * 0.55f) / (v->fog_end * 0.45f + 0.001f));
            rgb[0] = rgb[0] + (v->horizon.x - rgb[0]) * fog;
            rgb[1] = rgb[1] + (v->horizon.y - rgb[1]) * fog;
            rgb[2] = rgb[2] + (v->horizon.z - rgb[2]) * fog;

            row[px * 4 + 0] = (uint8_t)(clampf01(rgb[0]) * 255.0f);
            row[px * 4 + 1] = (uint8_t)(clampf01(rgb[1]) * 255.0f);
            row[px * 4 + 2] = (uint8_t)(clampf01(rgb[2]) * 255.0f);
            row[px * 4 + 3] = 255;
        }
    }

    /* upload just the band we touched, flipping rows because GL textures have
     * their origin in the bottom-left corner */
    glBindTexture(GL_TEXTURE_2D, r->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int py = r->rows_done; py < end; py++) {
        const uint8_t *src = r->rgba + (size_t)py * (size_t)r->w * 4;
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, r->h - 1 - py, r->w, 1, GL_RGBA,
                        GL_UNSIGNED_BYTE, src);
    }

    r->rows_done = end;
    return end >= r->h;
}

void raster_blit(Raster *r, const SpriteProgram *sp) {
    if (!r->tex || !sp || !sp->prog) return;
    GLint vp[4] = {0, 0, 1, 1};
    glGetIntegerv(GL_VIEWPORT, vp);
    float W = (float)vp[2], H = (float)vp[3];

    BlitVert verts[6] = {
        {0, 0, 0, 1, 1, 1, 1, 1},
        {W, 0, 1, 1, 1, 1, 1, 1},
        {W, H, 1, 0, 1, 1, 1, 1},
        {0, 0, 0, 1, 1, 1, 1, 1},
        {W, H, 1, 0, 1, 1, 1, 1},
        {0, H, 0, 0, 1, 1, 1, 1},
    };

    glUseProgram(sp->prog);
    glUniform2f(sp->u_res, W, H);
    glUniform1i(sp->u_tex, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindBuffer(GL_ARRAY_BUFFER, r->vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(BlitVert), (void *)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(BlitVert), (void *)(2 * sizeof(float)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(BlitVert), (void *)(4 * sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r->tex);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}
