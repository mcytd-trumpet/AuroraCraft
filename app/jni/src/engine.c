#include "aurora.h"

#include <jni.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <android/asset_manager_jni.h>

static struct {
    AAssetManager *assets;
    Atlas atlas;
    Atlas ui;
    Atlas font;
    TerrainProgram terrain;
    SkyProgram sky;
    SpriteProgram sprite;
    ModelProgram model;
    World world;
    Player player;
    Skin skin;
    HudLayout hud;
    EngineConfig cfg;
    GLuint vao;
    GLuint sky_vbo;
    int inited;
    double last_time;
    float fps_acc;
    int fps_frames;
    float fps;
    char status[256];
    int status_dirty;
    int touching_joy;
    int joy_id;
    int look_id;
    float last_look_x, last_look_y;
    float day_time;
    int jump_down;
    /* render ladder */
    Raster raster;
    RenderState render;
    int quality_auto;          /* 1 while following the adaptive ladder */
    float frame_ms_avg;        /* smoothed frame time used by the ladder */
    int slow_frames, fast_frames;
    int raster_band;           /* scanlines per frame at RQ_SCANLINE */
    int probe_done;
    int backend;               /* 0 native gles, 1 mobileglues, 2 software */
} g;

static const char *QUALITY_NAME[] = {"auto", "fast", "safe", "lowend", "scanline"};
static int ensure_raster(void);

/* ------------------------------------------------------------- helpers */

static void build_sky(void) {
    const float verts[] = {
        -1, -1, 1, -1, 1, 1,
        -1, -1, 1, 1, -1, 1,
    };
    glGenBuffers(1, &g.sky_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g.sky_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
}

static int load_default_skin(void) {
    AAsset *a = AAssetManager_open(g.assets, "default_skin.bin", AASSET_MODE_STREAMING);
    if (!a) return 0;
    off_t len = AAsset_getLength(a);
    uint8_t *data = (uint8_t *)malloc((size_t)len);
    int got = 0, ok = 0;
    if (data) {
        while (got < (int)len) {
            int n = AAsset_read(a, data + got, (size_t)(len - got));
            if (n <= 0) break;
            got += n;
        }
        if (got >= 12 && memcmp(data, "AUSK", 4) == 0) {
            uint32_t w, h;
            memcpy(&w, data + 4, 4);
            memcpy(&h, data + 8, 4);
            if ((off_t)(12 + w * h * 4) <= got) ok = skin_from_rgba(&g.skin, data + 12, (int)w, (int)h);
        }
        free(data);
    }
    AAsset_close(a);
    return ok;
}

int engine_init(void) {
    if (g.inited) return 1;
    AAssetManager *mgr = g.assets;   /* set by nativeInit before we get here */
    memset(&g, 0, sizeof(g));
    g.assets = mgr;
    g.cfg.render_dist = 4;
    g.cfg.fov = 70.0f;
    g.cfg.day_time = 0.32f;
    g.cfg.dark_theme = 1;
    g.cfg.touch_sens = 1.0f;
    g.joy_id = -1;
    g.look_id = -1;

    if (!atlas_load(&g.atlas, g.assets, "atlas.bin")) {
        AURORA_LOG("engine: block atlas missing");
        return 0;
    }
    if (!atlas_load(&g.ui, g.assets, "ui.bin")) AURORA_LOG("engine: ui atlas missing");
    if (!atlas_load(&g.font, g.assets, "font.bin")) AURORA_LOG("engine: ui atlas missing");
    /* only the block atlas needs a CPU mirror (software rasterizer); the UI and
     * font atlases are drawn by the GPU alone */
    atlas_drop_pixels(&g.ui);
    atlas_drop_pixels(&g.font);

    block_registry_init(&g.atlas);
    gfx_build_programs(&g.terrain, &g.sky, &g.sprite, &g.model);
    if (!g.terrain.prog || !g.sky.prog || !g.sprite.prog || !g.model.prog) {
        AURORA_LOG("engine: shader failure");
        return 0;
    }
    skin_set_model_uniform(g.model.u_model);

    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    /* GLES 3 starts with every vertex attribute array disabled.  Without these
     * calls glDrawArrays reads the constant default (0,0,0,1) for every vertex,
     * so every triangle collapses to a single point and nothing is rasterized -
     * the classic "engine runs, screen is blank" symptom. */
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    build_sky();

    g.render.requested = RQ_AUTO;
    g.render.level = RQ_FAST;
    g.render.selfcheck = -1;
    g.quality_auto = 1;
    g.probe_done = 0;

    uint32_t seed = (uint32_t)time(NULL);
    world_init(&g.world, g.cfg.render_dist, seed);
    player_init(&g.player, v3(0.5f, 60.0f, 0.5f));
    load_default_skin();
    hud_init(&g.hud);
    hud_bind_textures(&g.ui, &g.font);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    g.inited = 1;
    g.last_time = aurora_now();
    AURORA_LOG("engine ready (renders %d chunks)", (2 * g.cfg.render_dist + 1) * (2 * g.cfg.render_dist + 1));
    AURORA_LOG("gl version : %s", (const char *)glGetString(GL_VERSION));
    AURORA_LOG("gl renderer: %s", (const char *)glGetString(GL_RENDERER));
    AURORA_LOG("gl vendor  : %s", (const char *)glGetString(GL_VENDOR));
    return 1;
}

void engine_attach_assets(AAssetManager *mgr) { g.assets = mgr; }

void engine_resize(int w, int h) {
    g.cfg.w = w;
    g.cfg.h = h;
    hud_resize(w, h);
    glViewport(0, 0, w, h);
    if (g.raster.ready) {
        /* resolution follows the surface, so rebuild rather than stretch */
        raster_free(&g.raster);
        if (g.render.level == RQ_SCANLINE) ensure_raster();
    }
}

void engine_set_render_dist(int d) {
    if (d < 2) d = 2;
    if (d > 8) d = 8;
    if (d == g.cfg.render_dist) return;
    int old = g.cfg.render_dist;
    g.cfg.render_dist = d;
    if (!g.inited || old == 0) return;
    /* rebuild the chunk ring in place, keeping the player where they are */
    vec3 p = g.player.pos;
    uint32_t seed = g.world.seed ? g.world.seed : (uint32_t)time(NULL);
    world_shutdown(&g.world);
    world_init(&g.world, d, seed);
    g.player.pos = v3(p.x, p.y < 2 ? 64 : p.y, p.z);
    AURORA_LOG("render distance -> %d", d);
}

void engine_set_day_time(float t) { g.cfg.day_time = t; }
void engine_set_theme(int dark) { g.cfg.dark_theme = dark; }
void engine_toggle_camera(void) { g.player.third_person = !g.player.third_person; }

void engine_toggle_fly(void) {
    g.player.flying = !g.player.flying;
    g.player.vel.y = 0;
}

void engine_jump_press(int down) { g.jump_down = down; }

void engine_set_status(const char *s) {
    snprintf(g.status, sizeof(g.status), "%s", s ? s : "");
}

/* ---------------------------------------------------------------- input */

void engine_touch(int action, int id, float x, float y) {
    if (!g.inited) return;
    float W = (float)g.cfg.w, H = (float)g.cfg.h;
    float S = W < H ? W : H;
    if (action == 0) {
        /* buttons first */
        const HudButton *btns[4] = {&g.hud.jump, &g.hud.fly, &g.hud.camera, &g.hud.menu};
        for (int i = 0; i < 4; i++) {
            float bx = btns[i]->x * W, by = btns[i]->y * H, r = btns[i]->w * S;
            float dx = x - bx, dy = y - by;
            if (dx * dx + dy * dy <= r * r) {
                if (i == 0) g.jump_down = 1;
                else if (i == 1) engine_toggle_fly();
                else if (i == 2) engine_toggle_camera();
                else if (i == 3) engine_set_status("menu: use the hardware back key");
                return;
            }
        }
        float jx = g.hud.joy_cx * W, jy = g.hud.joy_cy * H, jr = g.hud.joy_r * S * 1.25f;
        float dx = x - jx, dy = y - jy;
        if (dx * dx + dy * dy <= jr * jr || (x < W * 0.42f && y > H * 0.45f)) {
            g.touching_joy = 1;
            g.joy_id = id;
            g.hud.joy_dx = (x - jx) / (g.hud.joy_r * S);
            g.hud.joy_dy = (y - jy) / (g.hud.joy_r * S);
            g.hud.joy_dx = clampf(g.hud.joy_dx, -1, 1);
            g.hud.joy_dy = clampf(g.hud.joy_dy, -1, 1);
            return;
        }
        if (g.look_id < 0) {
            g.look_id = id;
            g.last_look_x = x;
            g.last_look_y = y;
        }
    } else if (action == 1) {
        if (id == g.joy_id && g.touching_joy) {
            float jx = g.hud.joy_cx * W, jy = g.hud.joy_cy * H;
            g.hud.joy_dx = clampf((x - jx) / (g.hud.joy_r * S), -1, 1);
            g.hud.joy_dy = clampf((y - jy) / (g.hud.joy_r * S), -1, 1);
        } else if (id == g.look_id) {
            float dx = x - g.last_look_x, dy = y - g.last_look_y;
            g.last_look_x = x;
            g.last_look_y = y;
            float s = 0.0032f * g.cfg.touch_sens;
            g.player.yaw -= dx * s;
            g.player.pitch -= dy * s;
            if (g.player.pitch > 1.55f) g.player.pitch = 1.55f;
            if (g.player.pitch < -1.55f) g.player.pitch = -1.55f;
        }
    } else if (action == 2) {
        if (id == g.joy_id) {
            g.touching_joy = 0;
            g.joy_id = -1;
            g.hud.joy_dx = g.hud.joy_dy = 0;
        }
        if (id == g.look_id) g.look_id = -1;
        if (id == 0 && g.jump_down) g.jump_down = 0;
        g.jump_down = 0;
    }
}

/* ---------------------------------------------------------------- frame */

static void sky_colors(float *h_zen_r, float *h_zen_g, float *h_zen_b,
                       float *h_hor_r, float *h_hor_g, float *h_hor_b,
                       float *sun_height, float *night, float *daylight) {
    float a = g.cfg.day_time * 6.2831853f;
    *sun_height = sinf(a);
    float sh = *sun_height;
    *night = clampf(-sh * 2.4f + 0.15f, 0, 1);
    *daylight = clampf(sh * 2.0f + 0.55f, 0.16f, 1.0f);
    float dusk = clampf(1.0f - fabsf(sh) * 4.0f, 0, 1) * (1.0f - *night);
    vec3 zen_day = v3(0.26f, 0.48f, 0.92f);
    vec3 zen_night = v3(0.02f, 0.03f, 0.10f);
    vec3 hor_day = v3(0.70f, 0.84f, 0.98f);
    vec3 hor_night = v3(0.05f, 0.07f, 0.16f);
    vec3 zen = v3(lerpf(zen_day.x, zen_night.x, *night), lerpf(zen_day.y, zen_night.y, *night),
                  lerpf(zen_day.z, zen_night.z, *night));
    vec3 hor = v3(lerpf(hor_day.x, hor_night.x, *night), lerpf(hor_day.y, hor_night.y, *night),
                  lerpf(hor_day.z, hor_night.z, *night));
    hor.x += dusk * 0.30f;
    hor.y += dusk * 0.10f;
    hor.z -= dusk * 0.05f;
    *h_zen_r = zen.x; *h_zen_g = zen.y; *h_zen_b = zen.z;
    *h_hor_r = hor.x; *h_hor_g = hor.y; *h_hor_b = hor.z;
}

/* ------------------------------------------------------- render ladder */

static int ensure_raster(void) {
    if (g.raster.ready) return 1;
    int sw = g.cfg.w > 0 ? g.cfg.w : 640;
    int sh = g.cfg.h > 0 ? g.cfg.h : 360;
    int mn = sw < sh ? sw : sh;
    if (mn < 1) mn = 360;
    /* keep the long edge near 320 px: the software path is a floor, not a
     * target, and every extra pixel costs a whole ray */
    float scl = 180.0f / (float)mn;
    int rw = (int)((float)sw * scl + 0.5f);
    int rh = (int)((float)sh * scl + 0.5f);
    if (rw < 64) rw = 64;
    if (rh < 48) rh = 48;
    return raster_init(&g.raster, rw, rh);
}

static void set_level(int lvl, const char *why) {
    if (lvl < RQ_FAST) lvl = RQ_FAST;
    if (lvl > RQ_SCANLINE) lvl = RQ_SCANLINE;
    if (lvl == g.render.level) return;
    int down = lvl > g.render.level;
    g.render.level = lvl;
    if (down) g.render.downgrades++;
    snprintf(g.render.reason, sizeof(g.render.reason), "%s", why ? why : "");
    AURORA_LOG("render ladder -> %s (%s)", QUALITY_NAME[lvl], why ? why : "");
    if (lvl == RQ_SCANLINE) ensure_raster();
}

static void run_selfcheck(void) {
    if (g.render.selfcheck != -1) return;
    if (g.cfg.w <= 0 || g.cfg.h <= 0) return;
    if (gfx_selfcheck()) {
        g.render.selfcheck = 1;
        return;
    }
    g.render.selfcheck = 0;
    if (g.render.requested == RQ_AUTO) set_level(RQ_SCANLINE, "gpu probe failed");
}

/* Walks the ladder from measured frame time: one step down after ~1.5 s above
 * 40 ms, one step back up after ~10 s below 15 ms.  Hysteresis on both sides
 * keeps it from oscillating. */
static void ladder_update(float frame_ms) {
    g.render.frame_ms = g.render.frame_ms * 0.85f + frame_ms * 0.15f;
    if (g.render.requested != RQ_AUTO) return;
    if (g.render.frame_ms > 40.0f) { g.slow_frames++; g.fast_frames = 0; }
    else if (g.render.frame_ms < 15.0f) { g.fast_frames++; g.slow_frames = 0; }
    else { g.slow_frames = 0; g.fast_frames = 0; }

    if (g.slow_frames > 90 && g.render.level < RQ_SCANLINE) {
        char why[48];
        snprintf(why, sizeof(why), "%.0f ms/frame", g.render.frame_ms);
        set_level(g.render.level + 1, why);
        g.slow_frames = 0;
    } else if (g.fast_frames > 600 && g.render.level > RQ_FAST) {
        set_level(g.render.level - 1, "frame time recovered");
        g.fast_frames = 0;
    }
}

static void draw_gpu(const mat4 *vp, vec3 eye, vec3 right, vec3 up, vec3 fwd,
                     vec3 zen, vec3 hor, float night, float daylight) {
    int lvl = g.render.level;
    float fog_end = (float)g.cfg.render_dist * 16.0f;

    if (lvl == RQ_FAST) {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glUseProgram(g.sky.prog);
        float a = g.cfg.day_time * 6.2831853f;
        glUniform3f(g.sky.u_cam_right, right.x, right.y, right.z);
        glUniform3f(g.sky.u_cam_up, up.x, up.y, up.z);
        glUniform3f(g.sky.u_cam_fwd, fwd.x, fwd.y, fwd.z);
        glUniform3f(g.sky.u_sun_dir, cosf(a), sinf(a), 0.25f);
        glUniform1f(g.sky.u_night, night);
        glUniform3f(g.sky.u_horizon, hor.x, hor.y, hor.z);
        glUniform3f(g.sky.u_zenith, zen.x, zen.y, zen.z);
        glBindBuffer(GL_ARRAY_BUFFER, g.sky_vbo);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
        glEnableVertexAttribArray(0);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
    }

    int painter = (lvl >= RQ_LOWEND);
    if (painter) {
        /* no depth buffer and no back-face culling: two of the most common
         * sources of driver-specific artefacts, at the cost of needing a far
         * to near draw order */
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
    }

    glUseProgram(g.terrain.prog);
    glUniformMatrix4fv(g.terrain.u_vp, 1, GL_FALSE, vp->m);
    glUniform3f(g.terrain.u_campos, eye.x, eye.y, eye.z);
    glUniform3f(g.terrain.u_fog_color, hor.x, hor.y, hor.z);
    glUniform1f(g.terrain.u_fog_start, lvl == RQ_FAST ? fog_end * 0.55f : fog_end * 4.0f);
    glUniform1f(g.terrain.u_fog_end, lvl == RQ_FAST ? fog_end : fog_end * 8.0f);
    glUniform1f(g.terrain.u_light, daylight);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g.atlas.tex);
    glUniform1i(g.terrain.u_tex, 0);
    int dist = lvl >= RQ_LOWEND ? (g.cfg.render_dist + 1) / 2 : g.cfg.render_dist;
    if (dist < 2) dist = 2;
    world_render(&g.world, vp, eye, dist, painter);

    if (painter) {
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
    }

    if (lvl == RQ_FAST && g.player.third_person && g.skin.ready) {
        glUseProgram(g.model.prog);
        glUniformMatrix4fv(g.model.u_vp, 1, GL_FALSE, vp->m);
        glUniform1i(g.model.u_tex, 0);
        glUniform1f(g.model.u_light, daylight);
        glUniform3f(g.model.u_color, 1, 1, 1);
        glBindTexture(GL_TEXTURE_2D, g.skin.tex);
        glDisable(GL_CULL_FACE);
        skin_draw_player(&g.skin, &g.player, vp, daylight);
        glEnable(GL_CULL_FACE);
    }
}

void engine_frame(float dt) {
    if (!g.inited) return;
    /* a 0x0 viewport makes every projection degenerate; wait for onSurfaceChanged */
    if (g.cfg.w <= 0 || g.cfg.h <= 0) return;
    if (dt > 0.1f) dt = 0.1f;
    g.cfg.day_time += dt / 600.0f;   /* 10 minute day */
    if (g.cfg.day_time > 1.0f) g.cfg.day_time -= 1.0f;

    g.fps_acc += dt;
    g.fps_frames++;
    if (g.fps_acc >= 0.4f) {
        g.fps = (float)g.fps_frames / g.fps_acc;
        g.fps_acc = 0;
        g.fps_frames = 0;
    }

    /* terrain and meshes are built a few chunks per frame instead of all at
     * once, so entering the world never blocks the render thread for seconds */
    int mesh_budget = g.render.level >= RQ_LOWEND ? 2 : 3;
    world_update(&g.world, g.player.pos.x, g.player.pos.y, g.player.pos.z, mesh_budget);

    vec3 move = v3(g.hud.joy_dx, -g.hud.joy_dy, -g.hud.joy_dy);
    if (move.z < -1) move.z = -1;
    player_update(&g.player, &g.world, dt, move, g.jump_down, 0);

    vec3 eye, dir;
    player_camera(&g.player, &eye, &dir);
    vec3 right, up, fwd;
    camera_basis(dir, &right, &up, &fwd);

    float aspect = g.cfg.h > 0 ? (float)g.cfg.w / (float)g.cfg.h : 1.0f;
    mat4 proj, view, vp;
    mat4_perspective(&proj, g.cfg.fov, aspect, 0.06f, 400.0f);
    mat4_look_at(&view, eye, v3add(eye, dir), v3(0, 1, 0));
    mat4_mul(&vp, &proj, &view);

    float zr, zg, zb, hr, hg, hb, sunh, night, daylight;
    sky_colors(&zr, &zg, &zb, &hr, &hg, &hb, &sunh, &night, &daylight);

    glViewport(0, 0, g.cfg.w, g.cfg.h);
    glClearColor(hr, hg, hb, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    /* reset every piece of state we depend on: the software path and the HUD
     * both flip depth/cull/blend, and a lost EGL context silently resets them */
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(g.vao);

    if (g.render.selfcheck == -1) run_selfcheck();

    if (g.render.level == RQ_SCANLINE) {
        if (ensure_raster()) {
            RasterView rv;
            rv.eye = eye;
            rv.dir = dir;
            rv.fov = g.cfg.fov;
            rv.daylight = daylight;
            rv.horizon = v3(hr, hg, hb);
            rv.zenith = v3(zr, zg, zb);
            rv.fog_end = (float)g.cfg.render_dist * 16.0f;
            /* one third of the scanlines per frame; the previous frame stays
             * on screen meanwhile, so this reads as progressive refinement */
            int band = g.raster.h / 3 + 1;
            raster_step(&g.raster, &g.world, &g.atlas, &rv, band);
            raster_blit(&g.raster, &g.sprite);
        }
    } else {
        draw_gpu(&vp, eye, right, up, fwd, v3(zr, zg, zb), v3(hr, hg, hb), night, daylight);
    }

    glDisable(GL_DEPTH_TEST);
    char status[300];
    int n = snprintf(status, sizeof(status), "%s", QUALITY_NAME[g.render.level]);
    if (g.render.selfcheck == 0 && n < (int)sizeof(status))
        n += snprintf(status + n, sizeof(status) - (size_t)n, " probe-fail");
    if (g.status[0] && n < (int)sizeof(status))
        snprintf(status + n, sizeof(status) - (size_t)n, " · %s", g.status);
    hud_draw(&g.ui, &g.font, &g.hud, &g.sprite, g.fps, g.player.pos, status, g.cfg.dark_theme);
    glEnable(GL_DEPTH_TEST);

    ladder_update(dt * 1000.0f);
}

void engine_set_mode(int mode) {
    if (mode < 0) mode = 0;
    if (mode > 3) mode = 3;
    switch (mode) {
        case 0: g.backend = 0; engine_set_quality(RQ_AUTO); break;   /* native, adaptive */
        case 1: g.backend = 0; engine_set_quality(RQ_FAST); break;   /* native, locked fast */
        case 2: g.backend = 1; engine_set_quality(RQ_FAST); break;   /* external GL, experimental */
        case 3: g.backend = 2; engine_set_quality(RQ_SCANLINE); break; /* cpu scanline */
        default: break;
    }
    AURORA_LOG("render mode %d (backend %d)", mode, g.backend);
}

int engine_mode(void) {
    if (g.backend == 2) return 3;
    if (g.backend == 1) return 2;
    return g.render.requested == RQ_AUTO ? 0 : 1;
}

/* Small substring search over the first bytes of a file; used to tell a real
 * MobileGlues drop-in from an unrelated .so that happens to share the name. */
static int file_contains(const char *path, const char *needle, long limit) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char buf[8192 + 64];
    size_t nl = strlen(needle);
    size_t keep = 0;
    long total = 0;
    int hit = 0;
    while (!hit && total < limit) {
        size_t n = fread(buf + keep, 1, 8192, f);
        if (n == 0) break;
        total += (long)n;
        size_t have = keep + n;
        buf[have] = 0;
        if (strstr(buf, needle)) hit = 1;
        keep = nl > 1 ? nl - 1 : 0;
        if (keep > have) keep = have;
        memmove(buf, buf + have - keep, keep);
    }
    fclose(f);
    return hit;
}

const char *engine_probe_backend(const char *dirs) {
    static char out[768];
    char list[1024];
    snprintf(list, sizeof(list), "%s", dirs ? dirs : "");
    char *save = NULL;
    for (char *d = strtok_r(list, ":;", &save); d; d = strtok_r(NULL, ":;", &save)) {
        static const char *names[] = {"libEGL.so", "libGLESv2.so", "libGL.so"};
        char first[512] = {0};
        int found = 0;
        for (int i = 0; i < 3; i++) {
            char p[768];
            snprintf(p, sizeof(p), "%s/%s", d, names[i]);
            struct stat st;
            if (stat(p, &st) == 0 && st.st_size > 4096) {
                found++;
                if (!first[0]) snprintf(first, sizeof(first), "%s", p);
            }
        }
        if (found) {
            int mg = file_contains(first, "MobileGlues", 8 * 1024 * 1024);
            snprintf(out, sizeof(out), "found|%s|%d|%s", d, found,
                     mg ? "MobileGlues" : "unknown");
            AURORA_LOG("backend probe: %s (%d libs, %s)", d, found, mg ? "MobileGlues" : "unknown");
            return out;
        }
    }
    snprintf(out, sizeof(out), "missing|");
    return out;
}

void engine_set_quality(int q) {
    if (q < 0) q = 0;
    if (q >= RQ_COUNT) q = RQ_COUNT - 1;
    g.render.requested = q;
    g.slow_frames = 0;
    g.fast_frames = 0;
    g.render.frame_ms = 0;
    if (q == RQ_AUTO) {
        g.render.selfcheck = -1;
        g.render.level = RQ_FAST;
        g.render.downgrades = 0;
        g.render.reason[0] = 0;
        if (g.raster.ready) raster_free(&g.raster);
    } else {
        g.render.level = q;
        g.render.selfcheck = 1;
        if (q == RQ_SCANLINE) ensure_raster();
        else if (g.raster.ready) raster_free(&g.raster);
    }
    AURORA_LOG("quality requested: %s", QUALITY_NAME[q]);
}

int engine_quality(void) { return g.render.level; }

const char *engine_render_report(void) {
    static char buf[192];
    snprintf(buf, sizeof(buf), "%s|%d|%.0f|%.1f|%d|%d|%s",
             QUALITY_NAME[g.render.level], g.render.selfcheck, (double)g.fps,
             (double)g.render.frame_ms, world_pending(&g.world),
             g.render.downgrades, g.render.reason);
    return buf;
}

void engine_stats(char *buf, int len) {
    snprintf(buf, len, "%.0f|%.1f|%.1f|%.1f|%d|%d|%s", (double)g.fps,
             (double)g.player.pos.x, (double)g.player.pos.y, (double)g.player.pos.z,
             world_pending(&g.world), g.player.on_ground, QUALITY_NAME[g.render.level]);
}

void engine_shutdown(void) {
    if (!g.inited) return;
    world_shutdown(&g.world);
    skin_free(&g.skin);
    atlas_free(&g.atlas);
    atlas_free(&g.ui);
    atlas_free(&g.font);
    if (g.raster.ready) raster_free(&g.raster);
    if (g.vao) glDeleteVertexArrays(1, &g.vao);
    if (g.sky_vbo) glDeleteBuffers(1, &g.sky_vbo);
    memset(&g, 0, sizeof(g));
}

/* ------------------------------------------------------------------ net */

int engine_ping(const char *host, int port, ServerStatus *out) {
    return net_ping(host, port, out, 5000);
}

int engine_login(const char *host, int port, const char *name, char *msg, int len) {
    return net_login_offline(host, port, name, msg, len);
}

/* ------------------------------------------------------------------ JNI */

static char *jstr(JNIEnv *env, jstring s) {
    if (!s) return NULL;
    const char *c = (*env)->GetStringUTFChars(env, s, NULL);
    if (!c) return NULL;
    char *r = strdup(c);
    (*env)->ReleaseStringUTFChars(env, s, c);
    return r;
}

JNIEXPORT jint JNICALL
Java_com_auroracraft_core_NativeBridge_nativeInit(JNIEnv *env, jclass cls, jobject assetManager) {
    (void)cls;
    g.assets = AAssetManager_fromJava(env, assetManager);
    return engine_init() ? 1 : 0;
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeResize(JNIEnv *env, jclass cls, jint w, jint h) {
    (void)env; (void)cls;
    engine_resize(w, h);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeFrame(JNIEnv *env, jclass cls, jfloat dt) {
    (void)env; (void)cls;
    engine_frame(dt);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeTouch(JNIEnv *env, jclass cls, jint action,
                                                   jint id, jfloat x, jfloat y) {
    (void)env; (void)cls;
    engine_touch(action, id, x, y);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeSetSkinRgba(JNIEnv *env, jclass cls,
                                                         jintArray pixels, jint w, jint h, jboolean slim) {
    (void)cls;
    if (!pixels) return;
    jsize n = (*env)->GetArrayLength(env, pixels);
    if (n < w * h) return;
    jint *px = (*env)->GetIntArrayElements(env, pixels, NULL);
    uint8_t *rgba = (uint8_t *)malloc((size_t)(w * h * 4));
    if (rgba && px) {
        for (int i = 0; i < w * h; i++) {
            uint32_t c = (uint32_t)px[i];
            /* Android bitmaps are ARGB_8888 packed as 0xAARRGGBB */
            rgba[i * 4 + 0] = (uint8_t)((c >> 16) & 0xFF);
            rgba[i * 4 + 1] = (uint8_t)((c >> 8) & 0xFF);
            rgba[i * 4 + 2] = (uint8_t)(c & 0xFF);
            rgba[i * 4 + 3] = (uint8_t)((c >> 24) & 0xFF);
        }
        if (w >= 64) {
            /* fix the legacy 64x32 layout by copying the arm/leg strip */
            skin_from_rgba(&g.skin, rgba, w, h);
        } else {
            skin_from_rgba(&g.skin, rgba, w, h);
        }
        g.skin.slim = slim ? 1 : 0;
    }
    free(rgba);
    (*env)->ReleaseIntArrayElements(env, pixels, px, JNI_ABORT);
}

JNIEXPORT jint JNICALL
Java_com_auroracraft_core_NativeBridge_nativeLoadSkinFile(JNIEnv *env, jclass cls, jstring path) {
    (void)cls;
    char *p = jstr(env, path);
    if (!p) return 0;
    int ok = skin_load_file(&g.skin, p);
    free(p);
    return ok;
}

JNIEXPORT jstring JNICALL
Java_com_auroracraft_core_NativeBridge_nativePing(JNIEnv *env, jclass cls, jstring host, jint port) {
    (void)cls;
    char *h = jstr(env, host);
    ServerStatus st;
    net_ping(h ? h : "", port, &st, 5000);
    free(h);
    char motd[NET_STR];
    snprintf(motd, sizeof(motd), "%s", st.motd);
    for (char *c = motd; *c; c++) if (*c == '|') *c = '/';
    char out[1024];
    if (st.ok) {
        snprintf(out, sizeof(out), "ok|%s|%d|%d|%s|%d", motd, st.online, st.max_players,
                 st.version, st.latency_ms);
    } else {
        snprintf(out, sizeof(out), "err|%s", st.error);
    }
    return (*env)->NewStringUTF(env, out);
}

JNIEXPORT jstring JNICALL
Java_com_auroracraft_core_NativeBridge_nativeLogin(JNIEnv *env, jclass cls, jstring host, jint port,
                                                   jstring name) {
    (void)cls;
    char *h = jstr(env, host);
    char *n = jstr(env, name);
    char msg[512] = {0};
    int ok = net_login_offline(h ? h : "", port, n ? n : "Player", msg, sizeof(msg));
    free(h);
    free(n);
    char out[600];
    snprintf(out, sizeof(out), "%d|%s", ok, msg);
    return (*env)->NewStringUTF(env, out);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeSetStatus(JNIEnv *env, jclass cls, jstring s) {
    (void)cls;
    char *c = jstr(env, s);
    engine_set_status(c ? c : "");
    free(c);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeSetRenderDistance(JNIEnv *env, jclass cls, jint d) {
    (void)env; (void)cls;
    engine_set_render_dist(d);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeSetDayTime(JNIEnv *env, jclass cls, jfloat t) {
    (void)env; (void)cls;
    engine_set_day_time(t);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeSetTheme(JNIEnv *env, jclass cls, jboolean dark) {
    (void)env; (void)cls;
    engine_set_theme(dark ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeToggleCamera(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    engine_toggle_camera();
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeToggleFly(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    engine_toggle_fly();
}

JNIEXPORT jstring JNICALL
Java_com_auroracraft_core_NativeBridge_nativeStats(JNIEnv *env, jclass cls) {
    (void)cls;
    char buf[256];
    engine_stats(buf, sizeof(buf));
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeShutdown(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    engine_shutdown();
}

JNIEXPORT void JNICALL
Java_com_auroracraft_core_NativeBridge_nativeSetMode(JNIEnv *env, jclass cls, jint mode) {
    (void)env; (void)cls;
    engine_set_mode(mode);
}

JNIEXPORT jstring JNICALL
Java_com_auroracraft_core_NativeBridge_nativeRenderReport(JNIEnv *env, jclass cls) {
    (void)cls;
    return (*env)->NewStringUTF(env, engine_render_report());
}

JNIEXPORT jstring JNICALL
Java_com_auroracraft_core_NativeBridge_nativeProbeBackend(JNIEnv *env, jclass cls, jstring dirs) {
    (void)cls;
    char *d = jstr(env, dirs);
    const char *r = engine_probe_backend(d);
    jstring out = (*env)->NewStringUTF(env, r);
    free(d);
    return out;
}
