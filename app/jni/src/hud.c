#include "aurora.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    float x, y, u, v, r, g, b, a;
    float layer;
} SpriteVert;

#define MAX_SPRITES 4096

static GLuint g_sprite_vbo;
static SpriteVert g_batch[MAX_SPRITES];
static int g_batch_n;
static GLuint g_white_tex, g_circle_tex, g_ring_tex;
static int g_w = 1080, g_h = 1920;
static const Atlas *g_ui;
static const Atlas *g_font;

static void tex_init(void) {
    uint8_t px[4] = {255, 255, 255, 255};
    glGenTextures(1, &g_white_tex);
    glBindTexture(GL_TEXTURE_2D, g_white_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    /* soft circle for the on-screen joystick */
    const int S = 128;
    uint8_t *buf = (uint8_t *)malloc(S * S * 4);
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float dx = (x + 0.5f) / S * 2 - 1, dy = (y + 0.5f) / S * 2 - 1;
            float r = sqrtf(dx * dx + dy * dy);
            float a = clampf((1.0f - r) * S * 0.5f, 0, 1);
            uint8_t *p = buf + (y * S + x) * 4;
            p[0] = p[1] = p[2] = 255;
            p[3] = (uint8_t)(a * 255);
        }
    }
    glGenTextures(1, &g_circle_tex);
    glBindTexture(GL_TEXTURE_2D, g_circle_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float dx = (x + 0.5f) / S * 2 - 1, dy = (y + 0.5f) / S * 2 - 1;
            float r = sqrtf(dx * dx + dy * dy);
            float a = clampf((1.0f - fabsf(r - 0.86f) * 14.0f), 0, 1);
            uint8_t *p = buf + (y * S + x) * 4;
            p[0] = p[1] = p[2] = 255;
            p[3] = (uint8_t)(a * 255);
        }
    }
    glGenTextures(1, &g_ring_tex);
    glBindTexture(GL_TEXTURE_2D, g_ring_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    free(buf);

    glGenBuffers(1, &g_sprite_vbo);
}

void hud_init(HudLayout *h) {
    memset(h, 0, sizeof(*h));
    h->jump = (HudButton){0.855f, 0.775f, 0.080f, 0.080f, 1};
    h->fly = (HudButton){0.735f, 0.885f, 0.055f, 0.055f, 1};
    /* keep both clear of the top status strip (86 dpi px tall) */
    h->camera = (HudButton){0.938f, 0.170f, 0.052f, 0.052f, 1};
    h->menu = (HudButton){0.062f, 0.170f, 0.052f, 0.052f, 1};
    h->joy_cx = 0.175f;
    h->joy_cy = 0.760f;
    h->joy_r = 0.115f;
    h->joy_dx = h->joy_dy = 0;
}

void hud_resize(int w, int h) {
    g_w = w > 0 ? w : 1080;
    g_h = h > 0 ? h : 1920;
}

void hud_bind_textures(const Atlas *ui, const Atlas *font) {
    if (!g_white_tex) tex_init();
    g_ui = ui;
    g_font = font;
}

/* ------------------------------------------------------------- batching */

static float layer_of(GLuint tex) {
    if (tex == g_white_tex) return 2.0f;
    if (tex == g_circle_tex) return 3.0f;
    if (tex == g_ring_tex) return 4.0f;
    if (g_font && tex == g_font->tex) return 1.0f;
    return 0.0f;
}

static void sprite_rect(GLuint tex, float x, float y, float w, float h,
                        float u0, float v0, float u1, float v1, vec4 col) {
    if (g_batch_n + 6 > MAX_SPRITES) return;
    SpriteVert *v = &g_batch[g_batch_n];
    float x1 = x + w, y1 = y + h;
    float L = layer_of(tex);
    SpriteVert p[4] = {
        {x, y, u0, v0, col.x, col.y, col.z, col.w, L},
        {x1, y, u1, v0, col.x, col.y, col.z, col.w, L},
        {x1, y1, u1, v1, col.x, col.y, col.z, col.w, L},
        {x, y1, u0, v1, col.x, col.y, col.z, col.w, L},
    };
    v[0] = p[0]; v[1] = p[1]; v[2] = p[2];
    v[3] = p[0]; v[4] = p[2]; v[5] = p[3];
    g_batch_n += 6;
}

static void draw_quad(float x, float y, float w, float h, vec4 col) {
    sprite_rect(g_white_tex, x, y, w, h, 0, 0, 1, 1, col);
}

static void draw_circle(float cx, float cy, float r, vec4 col, int ring) {
    sprite_rect(ring ? g_ring_tex : g_circle_tex, cx - r, cy - r, r * 2, r * 2, 0, 0, 1, 1, col);
}

static int sprite_from_atlas(const Atlas *a, const char *name) {
    if (!a) return -1;
    return atlas_find(a, name);
}

static void draw_atlas(const Atlas *a, int idx, float x, float y, float scale, vec4 col) {
    if (!a || idx < 0 || idx >= a->count) return;
    const AtlasEntry *e = &a->entries[idx];
    float u0 = (float)e->x / a->w, v0 = (float)e->y / a->h;
    float u1 = (float)(e->x + e->w) / a->w, v1 = (float)(e->y + e->h) / a->h;
    sprite_rect(a->tex, x, y, e->w * scale, e->h * scale, u0, v0, u1, v1, col);
}

static void hud_text(const char *s, float x, float y, float scale, vec4 col) {
    if (!g_font) return;
    char key[8];
    for (const char *p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 32 || c > 126) continue;
        snprintf(key, sizeof(key), "g%02x", c);
        int idx = atlas_find(g_font, key);
        if (idx >= 0) {
            const AtlasEntry *e = &g_font->entries[idx];
            float u0 = (float)e->x / g_font->w, v0 = (float)e->y / g_font->h;
            float u1 = (float)(e->x + e->w) / g_font->w, v1 = (float)(e->y + e->h) / g_font->h;
            sprite_rect(g_font->tex, x, y, e->w * scale, e->h * scale, u0, v0, u1, v1, col);
        }
        x += 7.0f * scale;
    }
}

static SpriteVert g_group[MAX_SPRITES];

static void flush(const SpriteProgram *sp) {
    if (g_batch_n == 0) return;
    /* Sprite quads are emitted clockwise in screen space (y grows downward),
     * which is the back face for GL's default CCW winding.  Leaving culling on
     * silently discarded the entire HUD: the batch was submitted, nothing ever
     * reached the framebuffer. 2D has no back faces, so just turn it off. */
    glDisable(GL_CULL_FACE);
    glUseProgram(sp->prog);
    glUniform2f(sp->u_res, (float)g_w, (float)g_h);
    glUniform1i(sp->u_tex, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, g_sprite_vbo);
    const GLuint texs[5] = {
        g_ui ? g_ui->tex : g_white_tex,
        g_font ? g_font->tex : g_white_tex,
        g_white_tex, g_circle_tex, g_ring_tex,
    };
    for (int layer = 0; layer < 5; layer++) {
        int n = 0;
        for (int i = 0; i < g_batch_n; i++) {
            if ((int)g_batch[i].layer == layer) g_group[n++] = g_batch[i];
        }
        if (n == 0) continue;
        glBindTexture(GL_TEXTURE_2D, texs[layer]);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(SpriteVert)), g_group, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(SpriteVert), (void *)0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(SpriteVert), (void *)(2 * sizeof(float)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(SpriteVert), (void *)(4 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, n);
    }
    glEnable(GL_CULL_FACE);
    g_batch_n = 0;
}

/* ---------------------------------------------------------------- draw */

void hud_draw(const Atlas *ui, const Atlas *font, const HudLayout *h, const SpriteProgram *sp,
              float fps, vec3 pos, const char *status, int theme_dark) {
    if (!g_white_tex) tex_init();
    g_ui = ui;
    g_font = font;
    g_batch_n = 0;

    vec4 white = {1, 1, 1, 1};
    vec4 shadow = {0, 0, 0, 0.45f};
    vec4 accent = theme_dark ? (vec4){0.498f, 0.545f, 0.941f, 1.0f} : (vec4){0.247f, 0.318f, 0.710f, 1.0f};
    float W = (float)g_w, H = (float)g_h;
    float S = fminf(W, H);          /* HUD is sized by the short edge so that
                                       landscape and portrait both look right */
    float dpi = clampf(S / 720.0f, 0.75f, 3.0f);

    /* joystick */
    draw_circle(h->joy_cx * W, h->joy_cy * H, h->joy_r * S, (vec4){1, 1, 1, 0.12f}, 0);
    draw_circle(h->joy_cx * W, h->joy_cy * H, h->joy_r * S * 0.98f, (vec4){1, 1, 1, 0.35f}, 1);
    draw_circle((h->joy_cx + h->joy_dx * h->joy_r * S / W) * W,
                (h->joy_cy + h->joy_dy * h->joy_r * S / H) * H,
                h->joy_r * S * 0.42f, (vec4){1, 1, 1, 0.55f}, 0);

    /* action buttons */
    draw_circle(h->jump.x * W, h->jump.y * H, h->jump.w * S, (vec4){1, 1, 1, 0.16f}, 0);
    draw_circle(h->jump.x * W, h->jump.y * H, h->jump.w * S, accent, 1);
    draw_circle(h->fly.x * W, h->fly.y * H, h->fly.w * S, (vec4){1, 1, 1, 0.14f}, 0);
    draw_circle(h->fly.x * W, h->fly.y * H, h->fly.w * S, (vec4){1, 1, 1, 0.30f}, 1);
    draw_circle(h->camera.x * W, h->camera.y * H, h->camera.w * S, (vec4){1, 1, 1, 0.14f}, 0);
    draw_circle(h->menu.x * W, h->menu.y * H, h->menu.w * S, (vec4){1, 1, 1, 0.14f}, 0);

    draw_atlas(ui, sprite_from_atlas(ui, "crosshair"), W * 0.5f - 15 * dpi, H * 0.5f - 15 * dpi,
               2.0f * dpi, white);

    /* hotbar */
    int hotbar = sprite_from_atlas(ui, "hotbar");
    if (hotbar >= 0) {
        const AtlasEntry *e = &ui->entries[hotbar];
        float scale = (e->w > 0) ? (S * 0.40f / (float)e->w) : 2.0f;
        float bw = e->w * scale, bh = e->h * scale;
        float bx = W * 0.5f - bw * 0.5f, by = H - bh - 12.0f * dpi;
        float u0 = (float)e->x / ui->w, v0 = (float)e->y / ui->h;
        float u1 = (float)(e->x + e->w) / ui->w, v1 = (float)(e->y + e->h) / ui->h;
        sprite_rect(ui->tex, bx, by, bw, bh, u0, v0, u1, v1, (vec4){1, 1, 1, 0.92f});
        /* selected slot */
        draw_quad(bx + 3 * scale - 2, by + 2 * scale - 2, 20 * scale + 4, 20 * scale + 4,
                  (vec4){1, 1, 1, 0.28f});
        /* item icons in the first three slots */
        static const char *slot_items[3] = {"icon_diamond", "icon_ingot", "icon_dye"};
        for (int i = 0; i < 3; i++) {
            int ic = sprite_from_atlas(ui, slot_items[i]);
            if (ic >= 0)
                draw_atlas(ui, ic, bx + (4 + i * 20) * scale, by + 3 * scale, scale * 1.05f, white);
        }
    }

    /* hearts */
    int heart = sprite_from_atlas(ui, "heart_full");
    int heart_bg = sprite_from_atlas(ui, "heart_container");
    if (heart >= 0) {
        float scale = 2.2f * dpi;
        for (int i = 0; i < 10; i++) {
            float x = W * 0.5f - 10 * 10 * scale * 0.55f + i * 10 * scale * 1.05f;
            float y = H - 62.0f * dpi;
            draw_atlas(ui, heart_bg, x, y, scale, (vec4){0, 0, 0, 0.35f});
            draw_atlas(ui, heart, x, y, scale, white);
        }
    }

    /* top status strip */
    char line[256];
    draw_quad(0, 0, W, 86 * dpi, shadow);
    snprintf(line, sizeof(line), "AURORA  %.0f FPS", fps);
    hud_text(line, 18 * dpi, 12 * dpi, 1.9f * dpi, white);
    snprintf(line, sizeof(line), "XYZ %.1f %.1f %.1f", pos.x, pos.y, pos.z);
    hud_text(line, 18 * dpi, 44 * dpi, 1.6f * dpi, (vec4){0.85f, 0.88f, 1, 1});
    if (status && *status) {
        hud_text(status, 18 * dpi, 96 * dpi, 1.6f * dpi, (vec4){0.72f, 0.95f, 0.83f, 1});
    }

    flush(sp);
}
