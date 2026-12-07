/*
 * AuroraCraft - native renderer core (C11, OpenGL ES 3.0)
 *
 * Everything in this file tree is plain C with no third party dependencies.
 * The Java layer is only a thin shell: it owns the window, the Android UI
 * (themes/animations come from the ShizukuPlus resource set) and forwards
 * input. All simulation and drawing happens here, with zero GC pressure and
 * no JNI calls inside the frame loop.
 */
#ifndef AURORA_H
#define AURORA_H

#include <stdint.h>
#include <stddef.h>
#include <android/asset_manager.h>
#include <GLES3/gl3.h>

/* ------------------------------------------------------------------ math */

typedef struct { float x, y, z; } vec3;
typedef struct { float x, y, z, w; } vec4;
typedef struct { float m[16]; } mat4;

static inline vec3 v3(float x, float y, float z) { vec3 r = {x, y, z}; return r; }
static inline vec3 v3add(vec3 a, vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline vec3 v3sub(vec3 a, vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline vec3 v3mul(vec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float v3dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline vec3 v3cross(vec3 a, vec3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline vec3 v3norm(vec3 a) {
    float l = v3dot(a, a);
    if (l < 1e-12f) return v3(0, 0, 1);
    l = 1.0f / __builtin_sqrtf(l);
    return v3(a.x * l, a.y * l, a.z * l);
}
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

void mat4_identity(mat4 *o);
void mat4_perspective(mat4 *o, float fovy_deg, float aspect, float znear, float zfar);
void mat4_look_at(mat4 *o, vec3 eye, vec3 center, vec3 up);
void mat4_mul(mat4 *o, const mat4 *a, const mat4 *b);

/* ------------------------------------------------------------------ misc */

#define AURORA_LOG(...) aurora_log(__VA_ARGS__)
void aurora_log(const char *fmt, ...);

double aurora_now(void);

/* ----------------------------------------------------------------- atlas */

typedef struct {
    char name[64];   /* longest tile name in the shipped atlas is 41 bytes */
    int x, y, w, h;
} AtlasEntry;

typedef struct {
    GLuint tex;
    int w, h;
    int count;
    AtlasEntry *entries;
    int fallback;
    /* CPU copy of the RGBA pixels.  The software rasterizer samples this
     * directly, because it cannot read back from a GPU texture cheaply. */
    uint8_t *pixels;
} Atlas;

/* Loads the binary atlas produced by tools/build_assets.py ("AUA1"). */
int atlas_load(Atlas *a, AAssetManager *mgr, const char *path);
int atlas_find(const Atlas *a, const char *name);
/* Returns UV rect of an entry index (or the fallback tile when idx < 0). */
void atlas_uv(const Atlas *a, int idx, float uv[4]);
void atlas_free(Atlas *a);
/* Releases the CPU copy once a texture will only ever be drawn by the GPU. */
void atlas_drop_pixels(Atlas *a);

/* --------------------------------------------------------------- shaders */

typedef struct {
    GLuint prog;
    GLint u_vp, u_campos, u_fog_color, u_fog_start, u_fog_end, u_light, u_tex;
} TerrainProgram;

typedef struct {
    GLuint prog;
    GLint u_vp, u_cam_right, u_cam_up, u_cam_fwd, u_sun_dir, u_night, u_horizon, u_zenith;
} SkyProgram;

typedef struct {
    GLuint prog;
    GLint u_res, u_tex;
} SpriteProgram;

typedef struct {
    GLuint prog;
    GLint u_vp, u_model, u_tex, u_light, u_color;
} ModelProgram;

void gfx_build_programs(TerrainProgram *t, SkyProgram *s, SpriteProgram *sp, ModelProgram *m);
/* 1 when a magenta probe triangle reaches the framebuffer. */
int gfx_selfcheck(void);

/* ---------------------------------------------------------------- world */

#define CHUNK_W 16
#define CHUNK_H 96
#define WORLD_SEA 24

enum {
    BLK_AIR = 0,
    BLK_STONE, BLK_DIRT, BLK_GRASS, BLK_SAND, BLK_GRAVEL, BLK_COBBLE,
    BLK_LOG, BLK_LEAVES, BLK_PLANKS, BLK_WATER, BLK_GLASS, BLK_BRICKS,
    BLK_STONEBRICK, BLK_SNOW, BLK_ICE, BLK_CLAY, BLK_OBSIDIAN,
    BLK_NETHERRACK, BLK_GLOWSTONE, BLK_ENSTONE, BLK_BEDROCK,
    BLK_COAL_ORE, BLK_IRON_ORE, BLK_GOLD_ORE, BLK_DIAMOND_ORE,
    BLK_REDSTONE_ORE, BLK_LAPIS_ORE, BLK_EMERALD_ORE, BLK_COPPER_ORE,
    BLK_CRAFTING, BLK_FURNACE, BLK_TNT, BLK_PUMPKIN, BLK_MELON,
    BLK_HAY, BLK_BOOKSHELF, BLK_IRON_BLOCK, BLK_GOLD_BLOCK,
    BLK_DIAMOND_BLOCK, BLK_EMERALD_BLOCK, BLK_LAPIS_BLOCK, BLK_REDSTONE_BLOCK,
    BLK_WOOL_WHITE, BLK_WOOL_RED, BLK_WOOL_BLUE, BLK_WOOL_GREEN,
    BLK_WOOL_YELLOW, BLK_WOOL_BLACK, BLK_TORCH, BLK_COUNT
};

typedef struct {
    uint8_t id;
    uint8_t solid;
    uint8_t transparent;
    uint8_t liquid;
    uint8_t emissive;
    uint8_t top, side, bottom;  /* atlas tile indices */
    const char *name;
} BlockDef;

extern BlockDef g_blocks[BLK_COUNT];

typedef struct {
    int cx, cz;
    uint8_t blocks[CHUNK_W * CHUNK_H * CHUNK_W];
    GLuint vbo;
    int verts;
    int ready;
    int dirty;
} Chunk;

typedef struct {
    int radius;
    Chunk *chunks;      /* (2r+1)^2 ring buffer */
    int n;
    int *queue;
    int queue_len, queue_pos;
    uint32_t seed;
} World;

void block_registry_init(Atlas *atlas);
uint8_t world_get(const World *w, int x, int y, int z);
void world_set(World *w, int x, int y, int z, uint8_t id);
int world_solid_at(const World *w, float x, float y, float z);

void world_init(World *w, int radius, uint32_t seed);
void world_shutdown(World *w);
Chunk *world_chunk_at(World *w, int cx, int cz, int create);
/* Builds up to `budget` chunk meshes per call. Returns number built. */
int world_update(World *w, float px, float py, float pz, int budget);
/* painter=1 sorts chunks far to near for the depth-test-free fallback. */
void world_render(World *w, const mat4 *vp, vec3 eye, int render_dist, int painter);

/* --------------------------------------------------------------- player */

typedef struct {
    vec3 pos;         /* feet */
    vec3 vel;
    float yaw, pitch;
    int on_ground;
    int flying;
    int third_person;
    float walk_phase;
    float bob;
} Player;

typedef struct {
    float m[16];
} PartTransform;

void player_init(Player *p, vec3 spawn);
void player_update(Player *p, World *w, float dt, vec3 move, int jump, int sprint);
void player_camera(const Player *p, vec3 *eye, vec3 *dir);
void camera_basis(vec3 dir, vec3 *right, vec3 *up, vec3 *fwd);

/* ---------------------------------------------------------------- skin */

typedef struct {
    GLuint tex;
    int w, h;
    int slim;
    int ready;
} Skin;

int skin_load_file(Skin *s, const char *path);
int skin_from_rgba(Skin *s, const uint8_t *rgba, int w, int h);
void skin_free(Skin *s);

/* Draws the player model with the given skin at the player feet position. */
void skin_draw_player(const Skin *s, const Player *p, const mat4 *vp, float light);
void skin_set_model_uniform(GLint loc);
int world_pending(const World *w);

/* --------------------------------------------------------- render ladder */

/* Ordered from fastest to most conservative.  The engine walks down this
 * ladder whenever a level cannot produce a usable frame, so a driver quirk or
 * a rejected shader ends in a visible (if uglier) picture instead of a black
 * screen.  RQ_SCANLINE is the floor: it never touches depth testing,
 * culling or the vertex pipeline. */
typedef enum {
    RQ_AUTO = 0,   /* choose at runtime from measured frame time */
    RQ_FAST,       /* batched chunk VBOs, AO, fog, shader sky */
    RQ_COMPAT,     /* no AO, no fog, flat sky, no player model */
    RQ_LOWEND,     /* no depth test, painter sorted, untextured */
    RQ_SCANLINE,   /* CPU raycast, one band of scanlines per frame */
    RQ_COUNT
} RenderQuality;

typedef struct {
    int requested;     /* user selection, RQ_* */
    int level;         /* level actually running, RQ_FAST..RQ_SCANLINE */
    int selfcheck;     /* 1 probe drew, 0 probe failed, -1 not run */
    float frame_ms;    /* smoothed cpu frame time */
    int downgrades;
    char reason[64];
} RenderState;

/* Software rasterizer: perspective raycast into the voxel grid, emitting one
 * band of scanlines per call so a single frame is spread across several
 * vsyncs instead of stalling the render thread. */
typedef struct {
    int w, h;
    int rows_done;
    int ready;
    GLuint tex;
    GLuint vbo;
    uint8_t *rgba;
} Raster;

typedef struct {
    vec3 eye;
    vec3 dir;
    float fov;          /* vertical degrees */
    float daylight;     /* 0..1 */
    vec3 horizon;
    vec3 zenith;
    float fog_end;      /* blocks */
} RasterView;

int raster_init(Raster *r, int w, int h);
void raster_free(Raster *r);
/* Renders up to `rows` scanlines; returns 1 once the whole frame is filled. */
int raster_step(Raster *r, const World *w, const Atlas *atlas, const RasterView *v, int rows);
/* Blits the finished buffer as a fullscreen quad through the sprite program. */
void raster_blit(Raster *r, const SpriteProgram *sp);

/* ------------------------------------------------------------------ hud */

typedef struct {
    float x, y, w, h;  /* normalized 0..1 screen space, y down */
    int visible;
} HudButton;

typedef struct {
    HudButton jump, fly, camera, menu;
    float joy_cx, joy_cy, joy_r;
    int joy_active;
    float joy_dx, joy_dy;
} HudLayout;

void hud_init(HudLayout *h);
void hud_resize(int w, int h);
void hud_bind_textures(const Atlas *ui, const Atlas *font);
void hud_draw(const Atlas *ui, const Atlas *font, const HudLayout *h, const SpriteProgram *sp,
              float fps, vec3 pos, const char *status, int theme_dark);

/* ------------------------------------------------------------------ net */

#define NET_STR 256

typedef struct {
    int ok;
    char motd[NET_STR];
    char version[64];
    int online, max_players;
    int latency_ms;
    char error[NET_STR];
} ServerStatus;

/* Real TCP server-list ping (handshake + status request). Blocking. */
int net_ping(const char *host, int port, ServerStatus *out, int timeout_ms);
/* Offline-mode login handshake, stops at Login Success. Returns 1 on success. */
int net_login_offline(const char *host, int port, const char *name, char *msg, int msg_len);

/* ---------------------------------------------------------------- engine */

typedef struct {
    int w, h;
    int render_dist;
    float day_time;      /* 0..1, 0.25 = noon */
    int paused;
    int dark_theme;
    float fov;
    float touch_sens;
} EngineConfig;

void engine_attach_assets(AAssetManager *mgr);
void engine_resize(int w, int h);
void engine_frame(float dt);
void engine_touch(int action, int id, float x, float y);
void engine_set_skin_rgba(const uint8_t *rgba, int w, int h, int slim);
int engine_init(void);
void engine_shutdown(void);
void engine_set_render_dist(int d);
void engine_set_day_time(float t);
void engine_set_theme(int dark);
/* 0..RQ_COUNT-1; RQ_AUTO re-enables the adaptive ladder. */
void engine_set_quality(int q);
/* 0 auto, 1 native locked, 2 external GL, 3 software scanline. */
void engine_set_mode(int mode);
int engine_mode(void);
/* Scans ':' separated directories for a MobileGlues drop-in.  Returns
 * "found|<dir>|<count>|<kind>" or "missing|". */
const char *engine_probe_backend(const char *dirs);
int engine_quality(void);
const char *engine_render_report(void);
void engine_stats(char *buf, int len);
void engine_set_status(const char *s);
void engine_toggle_camera(void);
void engine_toggle_fly(void);
void engine_jump_press(int down);
int engine_ping(const char *host, int port, ServerStatus *out);
int engine_login(const char *host, int port, const char *name, char *msg, int len);

#endif /* AURORA_H */
