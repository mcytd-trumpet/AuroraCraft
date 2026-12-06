#include "aurora.h"

#include <jni.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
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
} g;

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
    if (!atlas_load(&g.font, g.assets, "font.bin")) AURORA_LOG("engine: font atlas missing");

    block_registry_init(&g.atlas);
    gfx_build_programs(&g.terrain, &g.sky, &g.sprite, &g.model);
    if (!g.terrain.prog || !g.sky.prog || !g.sprite.prog || !g.model.prog) {
        AURORA_LOG("engine: shader failure");
        return 0;
    }
    skin_set_model_uniform(g.model.u_model);

    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    build_sky();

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
    AURORA_LOG("engine ready (renders %d chunks, GL %s)",
               (2 * g.cfg.render_dist + 1) * (2 * g.cfg.render_dist + 1),
               (const char *)glGetString(GL_VERSION));
    return 1;
}

void engine_attach_assets(AAssetManager *mgr) { g.assets = mgr; }

void engine_resize(int w, int h) {
    g.cfg.w = w;
    g.cfg.h = h;
    hud_resize(w, h);
    glViewport(0, 0, w, h);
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

void engine_frame(float dt) {
    if (!g.inited) return;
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

    world_update(&g.world, g.player.pos.x, g.player.pos.y, g.player.pos.z, 3);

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
    glBindVertexArray(g.vao);

    /* sky */
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glUseProgram(g.sky.prog);
    float a = g.cfg.day_time * 6.2831853f;
    glUniform3f(g.sky.u_cam_right, right.x, right.y, right.z);
    glUniform3f(g.sky.u_cam_up, up.x, up.y, up.z);
    glUniform3f(g.sky.u_cam_fwd, fwd.x, fwd.y, fwd.z);
    glUniform3f(g.sky.u_sun_dir, cosf(a), sinf(a), 0.25f);
    glUniform1f(g.sky.u_night, night);
    glUniform3f(g.sky.u_horizon, hr, hg, hb);
    glUniform3f(g.sky.u_zenith, zr, zg, zb);
    glBindBuffer(GL_ARRAY_BUFFER, g.sky_vbo);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    /* terrain */
    float fog_end = (float)g.cfg.render_dist * 16.0f;
    glUseProgram(g.terrain.prog);
    glUniformMatrix4fv(g.terrain.u_vp, 1, GL_FALSE, vp.m);
    glUniform3f(g.terrain.u_campos, eye.x, eye.y, eye.z);
    glUniform3f(g.terrain.u_fog_color, hr, hg, hb);
    glUniform1f(g.terrain.u_fog_start, fog_end * 0.55f);
    glUniform1f(g.terrain.u_fog_end, fog_end);
    glUniform1f(g.terrain.u_light, daylight);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g.atlas.tex);
    glUniform1i(glGetUniformLocation(g.terrain.prog, "uTex"), 0);
    world_render(&g.world, &vp, eye, g.cfg.render_dist);

    /* player model (third person or while flying) */
    if (g.player.third_person && g.skin.ready) {
        glUseProgram(g.model.prog);
        glUniformMatrix4fv(g.model.u_vp, 1, GL_FALSE, vp.m);
        glUniform1i(g.model.u_tex, 0);
        glUniform1f(g.model.u_light, daylight);
        glUniform3f(g.model.u_color, 1, 1, 1);
        glBindTexture(GL_TEXTURE_2D, g.skin.tex);
        glDisable(GL_CULL_FACE);
        skin_draw_player(&g.skin, &g.player, &vp, daylight);
        glEnable(GL_CULL_FACE);
    }

    /* hud */
    glDisable(GL_DEPTH_TEST);
    char stats[128];
    snprintf(stats, sizeof(stats), "%.0f FPS", g.fps);
    hud_draw(&g.ui, &g.font, &g.hud, &g.sprite, g.fps, g.player.pos,
             g.status[0] ? g.status : NULL, g.cfg.dark_theme);
    glEnable(GL_DEPTH_TEST);
}

void engine_stats(char *buf, int len) {
    snprintf(buf, len, "%.0f|%.1f|%.1f|%.1f|%d|%d", g.fps, g.player.pos.x, g.player.pos.y,
             g.player.pos.z, world_pending(&g.world), g.player.on_ground);
}

void engine_shutdown(void) {
    if (!g.inited) return;
    world_shutdown(&g.world);
    skin_free(&g.skin);
    atlas_free(&g.atlas);
    atlas_free(&g.ui);
    atlas_free(&g.font);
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
