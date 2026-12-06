#include "aurora.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- texture */

static GLuint upload_rgba(const uint8_t *rgba, int w, int h) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

int skin_from_rgba(Skin *s, const uint8_t *rgba, int w, int h) {
    if (!rgba || w < 64 || h < 32) return 0;
    if (s->tex) glDeleteTextures(1, &s->tex);
    s->tex = upload_rgba(rgba, w, h);
    s->w = w;
    s->h = h;
    s->ready = 1;
    AURORA_LOG("skin: uploaded %dx%d", w, h);
    return 1;
}

/* Minimal PNG reader for skin files: 8 bit RGBA / RGB, non interlaced.
 * Skins are tiny (64x64), so a deflate-free path is enough: we accept only
 * stored/fixed-huffman streams by using zlib, which ships with Android. */
#include <zlib.h>

int skin_load_file(Skin *s, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 4 * 1024 * 1024) {
        fclose(f);
        return 0;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)size);
    if (!buf) {
        fclose(f);
        return 0;
    }
    size_t rd = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (rd != (size_t)size) {
        free(buf);
        return 0;
    }
    if (memcmp(buf, "\x89PNG\r\n\x1a\n", 8) != 0) {
        free(buf);
        return 0;
    }
    int w = 0, h = 0, bitdepth = 0, ctype = 0;
    uint8_t *idat = NULL;
    size_t idat_len = 0;
    size_t off = 8;
    while (off + 8 <= (size_t)size) {
        uint32_t len = ((uint32_t)buf[off] << 24) | (buf[off + 1] << 16) | (buf[off + 2] << 8) | buf[off + 3];
        const char *type = (const char *)(buf + off + 4);
        size_t data = off + 8;
        if (data + len + 4 > (size_t)size) break;
        if (memcmp(type, "IHDR", 4) == 0) {
            w = (buf[data] << 24) | (buf[data + 1] << 16) | (buf[data + 2] << 8) | buf[data + 3];
            h = (buf[data + 4] << 24) | (buf[data + 5] << 16) | (buf[data + 6] << 8) | buf[data + 7];
            bitdepth = buf[data + 8];
            ctype = buf[data + 9];
        } else if (memcmp(type, "IDAT", 4) == 0) {
            uint8_t *n = (uint8_t *)realloc(idat, idat_len + len);
            if (!n) break;
            idat = n;
            memcpy(idat + idat_len, buf + data, len);
            idat_len += len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        off = data + len + 4;
    }
    free(buf);
    if (!idat || w <= 0 || h <= 0 || bitdepth != 8 || (ctype != 6 && ctype != 2)) {
        free(idat);
        return 0;
    }
    int channels = ctype == 6 ? 4 : 3;
    size_t stride = (size_t)w * channels;
    uint8_t *raw = (uint8_t *)malloc(stride * (size_t)h + 1);
    uint8_t *out = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!raw || !out) {
        free(raw); free(out); free(idat);
        return 0;
    }
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (inflateInit(&zs) != Z_OK) {
        free(raw); free(out); free(idat);
        return 0;
    }
    zs.next_in = idat;
    zs.avail_in = (uInt)idat_len;
    zs.next_out = raw;
    zs.avail_out = (uInt)(stride * (size_t)h + 1);
    int zr = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    free(idat);
    if (zr != Z_STREAM_END) {
        free(raw); free(out);
        return 0;
    }
    /* undo PNG filters */
    for (int y = 0; y < h; y++) {
        uint8_t filter = raw[y * (stride + 1)];
        uint8_t *row = raw + y * (stride + 1) + 1;
        uint8_t *prev = y > 0 ? raw + (y - 1) * (stride + 1) + 1 : NULL;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= (size_t)channels ? row[x - channels] : 0;
            int b = prev ? prev[x] : 0;
            int c = (prev && x >= (size_t)channels) ? prev[x - channels] : 0;
            int val = row[x];
            switch (filter) {
                case 1: val += a; break;
                case 2: val += b; break;
                case 3: val += (a + b) / 2; break;
                case 4: {
                    int p = a + b - c;
                    int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
                    val += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                    break;
                }
                default: break;
            }
            row[x] = (uint8_t)val;
        }
        for (int x = 0; x < w; x++) {
            uint8_t *o = out + ((size_t)y * w + x) * 4;
            if (channels == 4) {
                o[0] = row[x * 4 + 0];
                o[1] = row[x * 4 + 1];
                o[2] = row[x * 4 + 2];
                o[3] = row[x * 4 + 3];
            } else {
                o[0] = row[x * 3 + 0];
                o[1] = row[x * 3 + 1];
                o[2] = row[x * 3 + 2];
                o[3] = 255;
            }
        }
    }
    free(raw);
    int ok = skin_from_rgba(s, out, w, h);
    free(out);
    return ok;
}

void skin_free(Skin *s) {
    if (s->tex) glDeleteTextures(1, &s->tex);
    memset(s, 0, sizeof(*s));
}

/* ---------------------------------------------------------- player mesh */

static GLint g_model_u_model = -1;
void skin_set_model_uniform(GLint loc) { g_model_u_model = loc; }

static GLuint g_model_vbo;
static int g_model_verts;
static const int PART_VERTS = 36;   /* 6 quads * 6 verts */
enum { PART_HEAD = 0, PART_BODY, PART_RARM, PART_LARM, PART_RLEG, PART_LLEG, PART_COUNT };

typedef struct { float v[6]; } MV;

static void box_verts(MV *out, int *n, float w, float h, float d, int u0, int v0, int pivot_bottom) {
    float hw = w * 0.5f, hd = d * 0.5f;
    float y0 = pivot_bottom ? 0.0f : -h;
    float y1 = pivot_bottom ? h : 0.0f;
    const float S = 64.0f;
    static const int C0[4][3] = {{1,0,1},{1,0,0},{1,1,0},{1,1,1}};
    static const int C1[4][3] = {{0,0,0},{0,0,1},{0,1,1},{0,1,0}};
    static const int C2[4][3] = {{0,1,1},{1,1,1},{1,1,0},{0,1,0}};
    static const int C3[4][3] = {{0,0,0},{1,0,0},{1,0,1},{0,0,1}};
    static const int C4[4][3] = {{0,0,1},{1,0,1},{1,1,1},{0,1,1}};
    static const int C5[4][3] = {{1,0,0},{0,0,0},{0,1,0},{1,1,0}};
    static const int UV0[4][2] = {{1,1},{0,1},{0,0},{1,0}};
    static const int UV1[4][2] = {{0,1},{1,1},{1,0},{0,0}};
    static const int UV2[4][2] = {{0,0},{1,0},{1,1},{0,1}};

    const int *corners[6] = {&C0[0][0], &C1[0][0], &C2[0][0], &C3[0][0], &C4[0][0], &C5[0][0]};
    const int *uvs[6] = {&UV0[0][0], &UV1[0][0], &UV2[0][0], &UV2[0][0], &UV1[0][0], &UV1[0][0]};
    int rects[6][4] = {
        {u0, v0 + (int)d, (int)d, (int)h},                              /* +X right */
        {u0 + (int)d + (int)w, v0 + (int)d, (int)d, (int)h},            /* -X left */
        {u0 + (int)d, v0, (int)w, (int)d},                              /* +Y top */
        {u0 + (int)d + (int)w, v0, (int)w, (int)d},                     /* -Y bottom */
        {u0 + (int)d + (int)w + (int)d, v0 + (int)d, (int)w, (int)h},   /* +Z back */
        {u0 + (int)d, v0 + (int)d, (int)w, (int)h},                     /* -Z front */
    };
    float lights[6] = {0.86f, 0.86f, 1.0f, 0.55f, 0.72f, 0.92f};
    for (int f = 0; f < 6; f++) {
        const int *c = corners[f];
        const int *uv = uvs[f];
        MV q[4];
        for (int k = 0; k < 4; k++) {
            float x = (c[k * 3 + 0] ? hw : -hw);
            float y = (c[k * 3 + 1] ? y1 : y0);
            float z = (c[k * 3 + 2] ? hd : -hd);
            float uu = ((float)rects[f][0] + (float)rects[f][2] * (float)uv[k * 2 + 0]) / S;
            float vv = ((float)rects[f][1] + (float)rects[f][3] * (float)uv[k * 2 + 1]) / S;
            q[k].v[0] = x; q[k].v[1] = y; q[k].v[2] = z;
            q[k].v[3] = uu; q[k].v[4] = vv; q[k].v[5] = lights[f];
        }
        for (int k = 0; k < 6; k++) {
            int idx = (k == 0 || k == 5) ? 0 : (k == 1 ? 1 : (k == 2 || k == 4 ? 2 : 3));
            out[(*n)++] = q[idx];
        }
    }
}

static void build_model(void) {
    static MV verts[PART_COUNT * 36];
    int n = 0;
    /* head 8x8x8, base texture 0,0, pivot at the neck */
    box_verts(verts + n, &n, 8, 8, 8, 0, 0, 1);
    /* body 8x12x4, base 16,16, pivot at the shoulders */
    box_verts(verts + n, &n, 8, 12, 4, 16, 16, 0);
    /* right arm 4x12x4 base 40,16 ; left arm base 32,48 */
    box_verts(verts + n, &n, 4, 12, 4, 40, 16, 0);
    box_verts(verts + n, &n, 4, 12, 4, 32, 48, 0);
    /* right leg 4x12x4 base 0,16 ; left leg base 16,48 */
    box_verts(verts + n, &n, 4, 12, 4, 0, 16, 0);
    box_verts(verts + n, &n, 4, 12, 4, 16, 48, 0);

    glGenBuffers(1, &g_model_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_model_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(MV)), verts, GL_STATIC_DRAW);
    g_model_verts = n;
    AURORA_LOG("player model: %d verts", n);
}

static void m_translate(mat4 *o, float x, float y, float z) {
    mat4_identity(o);
    o->m[12] = x; o->m[13] = y; o->m[14] = z;
}

static void m_rot_x(mat4 *o, float a) {
    mat4_identity(o);
    float c = cosf(a), s = sinf(a);
    o->m[5] = c; o->m[6] = s; o->m[9] = -s; o->m[10] = c;
}

static void m_rot_y(mat4 *o, float a) {
    mat4_identity(o);
    float c = cosf(a), s = sinf(a);
    o->m[0] = c; o->m[2] = -s; o->m[8] = s; o->m[10] = c;
}

static void m_scale(mat4 *o, float s) {
    mat4_identity(o);
    o->m[0] = o->m[5] = o->m[10] = s;
}

void skin_draw_player(const Skin *s, const Player *p, const mat4 *vp, float light) {
    if (!s || !s->ready || !s->tex) return;
    if (!g_model_vbo) build_model();

    float swing = sinf(p->walk_phase) * 0.75f;
    float swing2 = sinf(p->walk_phase + 3.14159f) * 0.75f;
    float leg = sinf(p->walk_phase * 2.0f) * 0.85f;

    mat4 base, ry, tmp, sc;
    m_translate(&base, p->pos.x, p->pos.y, p->pos.z);
    m_rot_y(&ry, p->yaw + 3.14159265f);   /* model front is -Z */
    mat4_mul(&tmp, &base, &ry);
    base = tmp;
    m_scale(&sc, 1.0f / 16.0f);

    glBindBuffer(GL_ARRAY_BUFFER, g_model_vbo);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MV), (void *)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(MV), (void *)(3 * sizeof(float)));
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(MV), (void *)(5 * sizeof(float)));

    float part_pos[PART_COUNT][3] = {
        {0, 24, 0}, {0, 24, 0}, {-6, 24, 0}, {6, 24, 0}, {-2, 12, 0}, {2, 12, 0},
    };
    float part_rot[PART_COUNT] = {
        -p->pitch, 0, swing, swing2, leg, -leg,
    };
    for (int i = 0; i < PART_COUNT; i++) {
        mat4 t, r, m1, m2, model;
        m_translate(&t, part_pos[i][0], part_pos[i][1], part_pos[i][2]);
        m_rot_x(&r, part_rot[i]);
        mat4_mul(&m1, &t, &r);
        mat4_mul(&m2, &m1, &sc);
        mat4_mul(&model, &base, &m2);
        glUniformMatrix4fv(g_model_u_model, 1, GL_FALSE, model.m);
        glDrawArrays(GL_TRIANGLES, i * PART_VERTS, PART_VERTS);
    }
    (void)vp;
    (void)light;
}
