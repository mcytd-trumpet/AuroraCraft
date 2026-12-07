#include "aurora.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <android/asset_manager.h>

/* --------------------------------------------------------------- atlas */

int atlas_load(Atlas *a, AAssetManager *mgr, const char *path) {
    memset(a, 0, sizeof(*a));
    a->fallback = -1;
    AAsset *f = AAssetManager_open(mgr, path, AASSET_MODE_STREAMING);
    if (!f) {
        AURORA_LOG("atlas: cannot open asset %s", path);
        return 0;
    }
    /* aapt2 compresses unknown extensions, so the asset must be read with
     * AAsset_read instead of AAsset_getBuffer (which only works uncompressed) */
    off_t len = AAsset_getLength(f);
    if (len < 16 || len > 64 * 1024 * 1024) {
        AAsset_close(f);
        return 0;
    }
    uint8_t *p = (uint8_t *)malloc((size_t)len);
    if (!p) {
        AAsset_close(f);
        return 0;
    }
    int total = 0;
    while (total < (int)len) {
        int n = AAsset_read(f, p + total, (size_t)(len - total));
        if (n <= 0) break;
        total += n;
    }
    AAsset_close(f);
    if (total != (int)len) {
        free(p);
        return 0;
    }
    if (memcmp(p, "AUA1", 4) != 0) {
        AURORA_LOG("atlas: bad magic in %s", path);
        free(p);
        return 0;
    }
    uint32_t w, h, count;
    memcpy(&w, p + 4, 4);
    memcpy(&h, p + 8, 4);
    memcpy(&count, p + 12, 4);
    size_t off = 16;
    a->entries = (AtlasEntry *)calloc(count ? count : 1, sizeof(AtlasEntry));
    if (!a->entries) {
        free(p);
        return 0;
    }
    for (uint32_t i = 0; i < count; i++) {
        if (off + 1 > (size_t)len) break;
        uint8_t raw = p[off++];
        /* keep the stored length for the cursor even when the name is clipped:
         * advancing by the clipped length desynchronised every following entry
         * and made the whole atlas look truncated (909 tiles, silent failure,
         * black screen). */
        size_t copy = raw;
        if (copy >= sizeof(a->entries[i].name)) copy = sizeof(a->entries[i].name) - 1;
        memcpy(a->entries[i].name, p + off, copy);
        a->entries[i].name[copy] = 0;
        off += raw;
        if (off + 8 > (size_t)len) break;
        uint16_t xy[4];
        memcpy(xy, p + off, 8);
        off += 8;
        a->entries[i].x = xy[0];
        a->entries[i].y = xy[1];
        a->entries[i].w = xy[2];
        a->entries[i].h = xy[3];
    }
    a->count = (int)count;
    size_t need = (size_t)w * h * 4;
    if (off + need > (size_t)len) {
        AURORA_LOG("atlas: truncated pixel data (%zu + %zu > %lld)", off, need, (long long)len);
        free(p);
        free(a->entries);
        a->entries = NULL;
        return 0;
    }

    glGenTextures(1, &a->tex);
    glBindTexture(GL_TEXTURE_2D, a->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, p + off);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    a->w = (int)w;
    a->h = (int)h;
    if (a->count > 0 && a->fallback < 0) a->fallback = 0;

    /* Keep a CPU mirror for the software rasterizer.  It is a straight copy of
     * the same bytes that just went to the GPU, so both paths show identical
     * pixels; atlas_drop_pixels() releases it when only the GPU needs it. */
    a->pixels = (uint8_t *)malloc(need);
    if (a->pixels) memcpy(a->pixels, p + off, need);
    else AURORA_LOG("atlas %s: no cpu mirror (%zu bytes)", path, need);
    free(p);
    AURORA_LOG("atlas %s: %dx%d, %d entries", path, a->w, a->h, a->count);
    return 1;
}

int atlas_find(const Atlas *a, const char *name) {
    for (int i = 0; i < a->count; i++)
        if (strcmp(a->entries[i].name, name) == 0) return i;
    return -1;
}

void atlas_uv(const Atlas *a, int idx, float uv[4]) {
    if (idx < 0 || idx >= a->count) idx = a->fallback;
    if (idx < 0) {
        uv[0] = uv[1] = 0;
        uv[2] = uv[3] = 1;
        return;
    }
    const AtlasEntry *e = &a->entries[idx];
    uv[0] = (float)e->x / (float)a->w;
    uv[1] = (float)e->y / (float)a->h;
    uv[2] = (float)(e->x + e->w) / (float)a->w;
    uv[3] = (float)(e->y + e->h) / (float)a->h;
}

void atlas_free(Atlas *a) {
    if (a->tex) glDeleteTextures(1, &a->tex);
    free(a->entries);
    free(a->pixels);
    memset(a, 0, sizeof(*a));
    a->fallback = -1;
}

void atlas_drop_pixels(Atlas *a) {
    free(a->pixels);
    a->pixels = NULL;
}

/* ------------------------------------------------------------- shaders */

static const char *VS_TERRAIN =
    "#version 300 es\n"
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in float aLight;\n"
    "uniform mat4 uVP;\n"
    "uniform vec3 uCamPos;\n"
    "uniform float uFogStart;\n"
    "uniform float uFogEnd;\n"
    "out vec2 vUV;\n"
    "out float vLight;\n"
    "out float vFog;\n"
    "void main(){\n"
    "  gl_Position = uVP * vec4(aPos,1.0);\n"
    "  vUV = aUV;\n"
    "  vLight = aLight;\n"
    "  float d = length(aPos - uCamPos);\n"
    "  vFog = clamp((d - uFogStart) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);\n"
    "}\n";

static const char *FS_TERRAIN =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec2 vUV;\n"
    "in float vLight;\n"
    "in float vFog;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec3 uFogColor;\n"
    "uniform float uDayLight;\n"
    "out vec4 oColor;\n"
    "void main(){\n"
    "  vec4 c = texture(uTex, vUV);\n"
    "  if (c.a < 0.05) discard;\n"
    "  float l = mix(0.42, 1.0, vLight) * uDayLight;\n"
    "  vec3 rgb = c.rgb * l;\n"
    "  rgb = mix(rgb, uFogColor, vFog);\n"
    "  oColor = vec4(rgb, c.a);\n"
    "}\n";

static const char *VS_SKY =
    "#version 300 es\n"
    "layout(location=0) in vec2 aPos;\n"
    "uniform vec3 uCamRight, uCamUp, uCamFwd;\n"
    "out vec3 vDir;\n"
    "void main(){\n"
    "  vDir = uCamFwd + uCamRight * aPos.x + uCamUp * aPos.y;\n"
    "  gl_Position = vec4(aPos, 0.9999, 1.0);\n"
    "}\n";

static const char *FS_SKY =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec3 vDir;\n"
    "uniform vec3 uSunDir;\n"
    "uniform vec3 uHorizon;\n"
    "uniform vec3 uZenith;\n"
    "uniform float uNight;\n"
    "out vec4 oColor;\n"
    "void main(){\n"
    "  vec3 d = normalize(vDir);\n"
    "  float t = clamp(d.y * 1.35 + 0.12, 0.0, 1.0);\n"
    "  vec3 col = mix(uHorizon, uZenith, pow(t, 0.75));\n"
    "  float sun = max(dot(d, normalize(uSunDir)), 0.0);\n"
    "  col += vec3(1.0, 0.86, 0.62) * pow(sun, 220.0) * (1.0 - uNight) * 1.4;\n"
    "  col += vec3(0.45, 0.55, 0.95) * pow(sun, 24.0) * 0.10 * (1.0 - uNight);\n"
    "  float moon = max(dot(d, -normalize(uSunDir)), 0.0);\n"
    "  col += vec3(0.85, 0.9, 1.0) * pow(moon, 320.0) * uNight * 1.6;\n"
    "  // stars\n"
    "  if (uNight > 0.05 && d.y > 0.02) {\n"
    "    vec3 s = floor(d * 220.0);\n"
    "    float h = fract(sin(dot(s, vec3(12.9898,78.233,37.719))) * 43758.5453);\n"
    "    if (h > 0.9975) col += vec3(1.0) * uNight * 0.9;\n"
    "  }\n"
    "  oColor = vec4(col, 1.0);\n"
    "}\n";

static const char *VS_SPRITE =
    "#version 300 es\n"
    "layout(location=0) in vec2 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in vec4 aColor;\n"
    "uniform vec2 uRes;\n"
    "out vec2 vUV;\n"
    "out vec4 vColor;\n"
    "void main(){\n"
    "  vec2 ndc = vec2(aPos.x / uRes.x * 2.0 - 1.0, 1.0 - aPos.y / uRes.y * 2.0);\n"
    "  gl_Position = vec4(ndc, 0.0, 1.0);\n"
    "  vUV = aUV; vColor = aColor;\n"
    "}\n";

static const char *FS_SPRITE =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec2 vUV;\n"
    "in vec4 vColor;\n"
    "uniform sampler2D uTex;\n"
    "out vec4 oColor;\n"
    "void main(){\n"
    "  vec4 c = texture(uTex, vUV);\n"
    "  oColor = c * vColor;\n"
    "}\n";

static const char *VS_MODEL =
    "#version 300 es\n"
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in float aLight;\n"
    "uniform mat4 uVP;\n"
    "uniform mat4 uModel;\n"
    "out vec2 vUV;\n"
    "out float vLight;\n"
    "void main(){\n"
    "  vec4 p = uModel * vec4(aPos, 1.0);\n"
    "  gl_Position = uVP * p;\n"
    "  vUV = aUV; vLight = aLight;\n"
    "}\n";

static const char *FS_MODEL =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec2 vUV;\n"
    "in float vLight;\n"
    "uniform sampler2D uTex;\n"
    "uniform float uDayLight;\n"
    "uniform vec3 uColor;\n"
    "out vec4 oColor;\n"
    "void main(){\n"
    "  vec4 c = texture(uTex, vUV);\n"
    "  if (c.a < 0.05) discard;\n"
    "  oColor = vec4(c.rgb * mix(0.5, 1.0, vLight) * uDayLight * uColor, c.a);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        AURORA_LOG("shader compile failed: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link(const char *vs, const char *fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        AURORA_LOG("program link failed: %s", log);
        p = 0;
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

static GLint loc(GLuint p, const char *n) { return glGetUniformLocation(p, n); }

void gfx_build_programs(TerrainProgram *t, SkyProgram *s, SpriteProgram *sp, ModelProgram *m) {
    memset(t, 0, sizeof(*t));
    memset(s, 0, sizeof(*s));
    memset(sp, 0, sizeof(*sp));
    memset(m, 0, sizeof(*m));

    t->prog = link(VS_TERRAIN, FS_TERRAIN);
    t->u_vp = loc(t->prog, "uVP");
    t->u_campos = loc(t->prog, "uCamPos");
    t->u_fog_color = loc(t->prog, "uFogColor");
    t->u_fog_start = loc(t->prog, "uFogStart");
    t->u_fog_end = loc(t->prog, "uFogEnd");
    t->u_light = loc(t->prog, "uDayLight");
    t->u_tex = loc(t->prog, "uTex");

    s->prog = link(VS_SKY, FS_SKY);
    s->u_cam_right = loc(s->prog, "uCamRight");
    s->u_cam_up = loc(s->prog, "uCamUp");
    s->u_cam_fwd = loc(s->prog, "uCamFwd");
    s->u_sun_dir = loc(s->prog, "uSunDir");
    s->u_night = loc(s->prog, "uNight");
    s->u_horizon = loc(s->prog, "uHorizon");
    s->u_zenith = loc(s->prog, "uZenith");

    sp->prog = link(VS_SPRITE, FS_SPRITE);
    sp->u_res = loc(sp->prog, "uRes");
    sp->u_tex = loc(sp->prog, "uTex");

    m->prog = link(VS_MODEL, FS_MODEL);
    m->u_vp = loc(m->prog, "uVP");
    m->u_model = loc(m->prog, "uModel");
    m->u_tex = loc(m->prog, "uTex");
    m->u_color = loc(m->prog, "uColor");
    m->u_light = loc(m->prog, "uDayLight");

    AURORA_LOG("programs: terrain=%u sky=%u sprite=%u model=%u", t->prog, s->prog, sp->prog, m->prog);
}

/* -------------------------------------------------------------- selfcheck */

/* Draws one full-screen magenta triangle and reads the centre pixel back.
 * This is the only way to tell "the engine is running" from "the engine is
 * running and the GPU is actually rasterizing" without a human looking at the
 * screen.  A driver that rejects shaders, ignores VAO state or has a broken
 * default framebuffer fails here, and the render ladder starts lower. */
int gfx_selfcheck(void) {
    static const char *vs =
        "#version 300 es\n"
        "layout(location=0) in vec2 aPos;\n"
        "void main(){ gl_Position = vec4(aPos, 0.0, 1.0); }\n";
    static const char *fs =
        "#version 300 es\n"
        "precision mediump float;\n"
        "out vec4 oColor;\n"
        "void main(){ oColor = vec4(1.0, 0.0, 1.0, 1.0); }\n";

    GLuint v = compile(GL_VERTEX_SHADER, vs);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        AURORA_LOG("selfcheck: probe shader rejected");
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        AURORA_LOG("selfcheck: probe link failed: %s", log);
        glDeleteProgram(p);
        return 0;
    }

    GLuint vbo = 0;
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const float tri[] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
    glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STREAM_DRAW);

    glUseProgram(p);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFinish();

    GLint vp[4] = {0, 0, 1, 1};
    glGetIntegerv(GL_VIEWPORT, vp);
    uint8_t px[4] = {0, 0, 0, 0};
    glReadPixels(vp[2] / 2, vp[3] / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);

    glDeleteBuffers(1, &vbo);
    glDeleteProgram(p);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_BLEND);

    int hit = px[0] > 160 && px[1] < 90 && px[2] > 160;
    AURORA_LOG("selfcheck: centre pixel = %u,%u,%u,%u -> %s",
               px[0], px[1], px[2], px[3], hit ? "ok" : "FAILED");
    return hit;
}
