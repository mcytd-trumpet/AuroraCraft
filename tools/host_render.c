/* Runs the actual engine draw path on the host through Mesa's EGL/GLES stack
 * and writes the framebuffer to a PPM.  This is the closest thing to launching
 * the app that is possible without a device: the same gfx.c / world.c sources,
 * the same shaders, the same vertex layout, the same matrices.
 *
 * It catches the failures that pure reasoning cannot: shader compile errors,
 * vertex attribute mismatches, texture upload problems, bad projections.
 *
 *   build: see build.sh in this directory
 *   run:   ./host_render out.ppm [yaw] [pitch]
 */

#include "aurora.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif
#define OUT_W 960
#define OUT_H 540

/* ------------------------------------------------------------ asset shim */

struct AAsset {
    FILE *f;
    off_t len;
    unsigned char *buf;
    size_t cursor;
};

AAsset *AAssetManager_open(AAssetManager *m, const char *name, int mode) {
    (void)m; (void)mode;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", ASSET_DIR, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "asset missing: %s\n", path);
        return NULL;
    }
    AAsset *a = calloc(1, sizeof(AAsset));
    a->f = f;
    fseek(f, 0, SEEK_END);
    a->len = ftell(f);
    fseek(f, 0, SEEK_SET);
    a->buf = malloc((size_t)a->len);
    if (fread(a->buf, 1, (size_t)a->len, f) != (size_t)a->len) {
        fprintf(stderr, "short read: %s\n", path);
    }
    return a;
}

off_t AAsset_getLength(AAsset *a) { return a ? a->len : 0; }

int AAsset_read(AAsset *a, void *buf, size_t n) {
    if (!a || !a->buf) return -1;
    /* per-handle cursor; a static one leaked between atlases */
    size_t left = (size_t)a->len - a->cursor;
    if (n > left) n = left;
    memcpy(buf, a->buf + a->cursor, n);
    a->cursor += n;
    return (int)n;
}

void AAsset_close(AAsset *a) {
    if (!a) return;
    if (a->f) fclose(a->f);
    free(a->buf);
    free(a);
}

const void *AAsset_getBuffer(AAsset *a) { return a ? a->buf : NULL; }

int __android_log_write(int prio, const char *tag, const char *text) {
    (void)prio;
    printf("[%s] %s\n", tag, text);
    return 0;
}

int __android_log_print(int prio, const char *tag, const char *fmt, ...) {
    (void)prio;
    va_list ap;
    va_start(ap, fmt);
    printf("[%s] ", tag);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
    return 0;
}

/* ------------------------------------------------------------------- EGL */

static EGLDisplay g_dpy;
static EGLSurface g_surf;
static EGLContext g_ctx;

static int gl_boot(void) {
    PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (get_platform_display) {
        g_dpy = get_platform_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    }
    if (!g_dpy || g_dpy == EGL_NO_DISPLAY) g_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(g_dpy, NULL, NULL)) {
        fprintf(stderr, "eglInitialize failed (0x%x)\n", eglGetError());
        return 0;
    }
    if (!eglBindAPI(EGL_OPENGL_ES_API)) {
        fprintf(stderr, "eglBindAPI failed\n");
        return 0;
    }
    EGLint cfg_attr[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24,
        EGL_NONE
    };
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(g_dpy, cfg_attr, &cfg, 1, &n) || n < 1) {
        fprintf(stderr, "eglChooseConfig found %d configs\n", n);
        return 0;
    }
    EGLint pb[] = {EGL_WIDTH, OUT_W, EGL_HEIGHT, OUT_H, EGL_NONE};
    g_surf = eglCreatePbufferSurface(g_dpy, cfg, pb);
    if (g_surf == EGL_NO_SURFACE) {
        fprintf(stderr, "eglCreatePbufferSurface failed 0x%x\n", eglGetError());
        return 0;
    }
    EGLint ctx_attr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    g_ctx = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
    if (g_ctx == EGL_NO_CONTEXT) {
        fprintf(stderr, "eglCreateContext failed 0x%x\n", eglGetError());
        return 0;
    }
    if (!eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx)) {
        fprintf(stderr, "eglMakeCurrent failed 0x%x\n", eglGetError());
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ main */

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : "frame.ppm";
    float yaw = argc > 2 ? (float)atof(argv[2]) : 0.6f;
    float pitch = argc > 3 ? (float)atof(argv[3]) : -0.25f;

    if (!gl_boot()) return 1;
    printf("GL_VERSION  : %s\n", glGetString(GL_VERSION));
    printf("GL_RENDERER : %s\n", glGetString(GL_RENDERER));

    static Atlas atlas, ui;
    if (!atlas_load(&atlas, NULL, "atlas.bin")) {
        fprintf(stderr, "atlas.bin missing - run tools/build_assets.py or make_placeholder_atlas.py\n");
        return 1;
    }
    atlas_load(&ui, NULL, "ui.bin");
    block_registry_init(&atlas);

    static TerrainProgram t;
    static SkyProgram s;
    static SpriteProgram sp;
    static ModelProgram m;
    gfx_build_programs(&t, &s, &sp, &m);
    if (!t.prog || !s.prog) {
        fprintf(stderr, "shader build failed\n");
        return 1;
    }

    GLuint vao = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);

    /* sky quad, same layout as engine.c build_sky() */
    GLuint sky_vbo = 0;
    glGenBuffers(1, &sky_vbo);
    const float sky_verts[] = {-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1};
    glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(sky_verts), sky_verts, GL_STATIC_DRAW);

    World w;
    world_init(&w, 4, 20241207u);
    while (world_pending(&w) > 0) world_update(&w, 0, 0, 0, 64);

    int surface_y = 0;
    for (int y = CHUNK_H - 1; y >= 0; y--) {
        if (world_get(&w, 8, y, 8) != BLK_AIR) { surface_y = y; break; }
    }
    printf("spawn surface y=%d, chunks ready=%d\n", surface_y, (2 * w.radius + 1) * (2 * w.radius + 1));

    float eye_h = argc > 4 ? (float)atof(argv[4]) : 2.6f;
    vec3 eye = v3(8.5f, (float)surface_y + eye_h, 8.5f);
    vec3 dir = v3(sinf(yaw) * cosf(pitch), sinf(pitch), -cosf(yaw) * cosf(pitch));
    vec3 right, up, fwd;
    camera_basis(dir, &right, &up, &fwd);

    mat4 proj, view, vp;
    mat4_perspective(&proj, 70.0f, (float)OUT_W / (float)OUT_H, 0.06f, 400.0f);
    mat4_look_at(&view, eye, v3add(eye, dir), v3(0, 1, 0));
    mat4_mul(&vp, &proj, &view);

    glViewport(0, 0, OUT_W, OUT_H);
    glClearColor(0.70f, 0.84f, 0.98f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    /* sky */
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glUseProgram(s.prog);
    glUniform3f(s.u_cam_right, right.x, right.y, right.z);
    glUniform3f(s.u_cam_up, up.x, up.y, up.z);
    glUniform3f(s.u_cam_fwd, fwd.x, fwd.y, fwd.z);
    glUniform3f(s.u_sun_dir, 0.5f, 0.75f, 0.25f);
    glUniform1f(s.u_night, 0.0f);
    glUniform3f(s.u_horizon, 0.70f, 0.84f, 0.98f);
    glUniform3f(s.u_zenith, 0.26f, 0.48f, 0.92f);
    glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    if (argc > 5 && strcmp(argv[5], "raster") == 0) {
        Raster r;
        raster_init(&r, 320, 180);
        RasterView rv;
        rv.eye = eye;
        rv.dir = dir;
        rv.fov = 70.0f;
        rv.daylight = 1.0f;
        rv.horizon = v3(0.70f, 0.84f, 0.98f);
        rv.zenith = v3(0.26f, 0.48f, 0.92f);
        rv.fog_end = 4 * 16.0f;
        int guard = 0;
        while (!raster_step(&r, &w, &atlas, &rv, 60) && guard++ < 200) {}
        FILE *rf = fopen("/root/work/frame_raster.ppm", "wb");
        fprintf(rf, "P6\n%d %d\n255\n", r.w, r.h);
        for (int y = 0; y < r.h; y++)
            for (int x = 0; x < r.w; x++)
                fwrite(r.rgba + ((size_t)y * r.w + x) * 4, 1, 3, rf);
        fclose(rf);
        printf("raster frame written (%dx%d)\n", r.w, r.h);
        return 0;
    }

    /* terrain */
    float fog_end = 4 * 16.0f;
    glUseProgram(t.prog);
    glUniformMatrix4fv(t.u_vp, 1, GL_FALSE, vp.m);
    glUniform3f(t.u_campos, eye.x, eye.y, eye.z);
    glUniform3f(t.u_fog_color, 0.70f, 0.84f, 0.98f);
    glUniform1f(t.u_fog_start, fog_end * 0.55f);
    glUniform1f(t.u_fog_end, fog_end);
    glUniform1f(t.u_light, 1.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas.tex);
    glUniform1i(t.u_tex, 0);
    world_render(&w, &vp, eye, 4, 0);

    /* hud: joystick, buttons, hotbar, crosshair, text */
    static Atlas font;
    atlas_load(&font, NULL, "font.bin");
    HudLayout hud;
    hud_init(&hud);
    hud_resize(OUT_W, OUT_H);
    hud_bind_textures(&ui, &font);
    glDisable(GL_DEPTH_TEST);
    hud_draw(&ui, &font, &hud, &sp, 58.0f, eye, "fast", 1);
    glEnable(GL_DEPTH_TEST);

    /* read back */
    unsigned char *px = malloc((size_t)OUT_W * OUT_H * 4);
    glFinish();
    glReadPixels(0, 0, OUT_W, OUT_H, GL_RGBA, GL_UNSIGNED_BYTE, px);

    /* analyse before writing: a flat image means nothing was drawn */
    int distinct = 0, lit = 0;
    unsigned long rs = 0, gs = 0, bs = 0;
    for (int i = 0; i < OUT_W * OUT_H; i++) {
        unsigned char r = px[i * 4], g = px[i * 4 + 1], b = px[i * 4 + 2];
        rs += r; gs += g; bs += b;
        if (r > 8 || g > 8 || b > 8) lit++;
        if (i > 0) {
            int j = (i - 1) * 4;
            if (abs((int)px[j] - (int)r) > 6 || abs((int)px[j + 1] - (int)g) > 6) distinct++;
        }
    }
    printf("pixels lit=%d/%d, edges=%d, mean=(%lu,%lu,%lu)\n", lit, OUT_W * OUT_H, distinct,
           rs / (OUT_W * OUT_H), gs / (OUT_W * OUT_H), bs / (OUT_W * OUT_H));

    FILE *f = fopen(out, "wb");
    if (!f) { perror("fopen"); return 1; }
    fprintf(f, "P6\n%d %d\n255\n", OUT_W, OUT_H);
    for (int y = OUT_H - 1; y >= 0; y--)   /* flip: GL origin is bottom-left */
        for (int x = 0; x < OUT_W; x++)
            fwrite(px + ((size_t)y * OUT_W + x) * 4, 1, 3, f);
    fclose(f);
    printf("wrote %s\n", out);
    return 0;
}
