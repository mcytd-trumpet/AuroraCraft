#include "aurora.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ registry */

BlockDef g_blocks[BLK_COUNT];
static Atlas *g_atlas;

#define T(name) atlas_find(g_atlas, name)

static void def(int id, const char *name, int solid, int transp, int liquid,
                int emissive, int top, int side, int bottom) {
    BlockDef *b = &g_blocks[id];
    b->id = (uint8_t)id;
    b->name = name;
    b->solid = (uint8_t)solid;
    b->transparent = (uint8_t)transp;
    b->liquid = (uint8_t)liquid;
    b->emissive = (uint8_t)emissive;
    b->top = (uint8_t)(top < 0 ? 0 : top);
    b->side = (uint8_t)(side < 0 ? 0 : side);
    b->bottom = (uint8_t)(bottom < 0 ? 0 : bottom);
}

static int any_of(const char **names, int n) {
    for (int i = 0; i < n; i++) {
        int t = T(names[i]);
        if (t >= 0) return t;
    }
    return -1;
}

void block_registry_init(Atlas *atlas) {
    g_atlas = atlas;
    memset(g_blocks, 0, sizeof(g_blocks));
    /* fallback tile so a missing texture is visible but never crashes */
    const char *fb[] = {"stone", "dirt", "grass_block_top"};
    int f = any_of(fb, 3);
    for (int i = 0; i < BLK_COUNT; i++) def(i, "air", 0, 1, 0, 0, f, f, f);

    def(BLK_AIR, "air", 0, 1, 0, 0, -1, -1, -1);

    const char *grass_top[] = {"grass_block_top"};
    const char *grass_side[] = {"grass_block_side", "grass_block_side_overlay"};
    const char *dirt[] = {"dirt"};
    int gt = any_of(grass_top, 1), gs = any_of(grass_side, 2), dt = any_of(dirt, 1);
    def(BLK_DIRT, "dirt", 1, 0, 0, 0, dt, dt, dt);
    def(BLK_GRASS, "grass", 1, 0, 0, 0, gt, gs, dt);
    def(BLK_STONE, "stone", 1, 0, 0, 0, T("stone"), T("stone"), T("stone"));
    def(BLK_SAND, "sand", 1, 0, 0, 0, T("sand"), T("sand"), T("sand"));
    def(BLK_GRAVEL, "gravel", 1, 0, 0, 0, T("gravel"), T("gravel"), T("gravel"));
    def(BLK_COBBLE, "cobblestone", 1, 0, 0, 0, T("cobblestone"), T("cobblestone"), T("cobblestone"));
    def(BLK_LOG, "oak_log", 1, 0, 0, 0, T("oak_log_top"), T("oak_log"), T("oak_log_top"));
    def(BLK_LEAVES, "oak_leaves", 1, 1, 0, 0, T("oak_leaves"), T("oak_leaves"), T("oak_leaves"));
    def(BLK_PLANKS, "oak_planks", 1, 0, 0, 0, T("oak_planks"), T("oak_planks"), T("oak_planks"));
    def(BLK_WATER, "water", 0, 1, 1, 0, T("water_still"), T("water_still"), T("water_still"));
    def(BLK_GLASS, "glass", 1, 1, 0, 0, T("glass"), T("glass"), T("glass"));
    def(BLK_BRICKS, "bricks", 1, 0, 0, 0, T("bricks"), T("bricks"), T("bricks"));
    def(BLK_STONEBRICK, "stone_bricks", 1, 0, 0, 0, T("stone_bricks"), T("stone_bricks"), T("stone_bricks"));
    def(BLK_SNOW, "snow", 1, 0, 0, 0, T("snow"), T("snow"), T("snow"));
    def(BLK_ICE, "ice", 1, 1, 0, 0, T("ice"), T("ice"), T("ice"));
    def(BLK_CLAY, "clay", 1, 0, 0, 0, T("clay"), T("clay"), T("clay"));
    def(BLK_OBSIDIAN, "obsidian", 1, 0, 0, 0, T("obsidian"), T("obsidian"), T("obsidian"));
    def(BLK_NETHERRACK, "netherrack", 1, 0, 0, 0, T("netherrack"), T("netherrack"), T("netherrack"));
    def(BLK_GLOWSTONE, "glowstone", 1, 0, 0, 1, T("glowstone"), T("glowstone"), T("glowstone"));
    def(BLK_ENSTONE, "end_stone", 1, 0, 0, 0, T("end_stone"), T("end_stone"), T("end_stone"));
    def(BLK_BEDROCK, "bedrock", 1, 0, 0, 0, T("bedrock"), T("bedrock"), T("bedrock"));
    def(BLK_COAL_ORE, "coal_ore", 1, 0, 0, 0, T("coal_ore"), T("coal_ore"), T("coal_ore"));
    def(BLK_IRON_ORE, "iron_ore", 1, 0, 0, 0, T("iron_ore"), T("iron_ore"), T("iron_ore"));
    def(BLK_GOLD_ORE, "gold_ore", 1, 0, 0, 0, T("gold_ore"), T("gold_ore"), T("gold_ore"));
    def(BLK_DIAMOND_ORE, "diamond_ore", 1, 0, 0, 0, T("diamond_ore"), T("diamond_ore"), T("diamond_ore"));
    def(BLK_REDSTONE_ORE, "redstone_ore", 1, 0, 0, 0, T("redstone_ore"), T("redstone_ore"), T("redstone_ore"));
    def(BLK_LAPIS_ORE, "lapis_ore", 1, 0, 0, 0, T("lapis_ore"), T("lapis_ore"), T("lapis_ore"));
    def(BLK_EMERALD_ORE, "emerald_ore", 1, 0, 0, 0, T("emerald_ore"), T("emerald_ore"), T("emerald_ore"));
    def(BLK_COPPER_ORE, "copper_ore", 1, 0, 0, 0, T("copper_ore"), T("copper_ore"), T("copper_ore"));
    def(BLK_CRAFTING, "crafting_table", 1, 0, 0, 0, T("crafting_table_top"), T("crafting_table_side"), T("oak_planks"));
    def(BLK_FURNACE, "furnace", 1, 0, 0, 0, T("furnace_top"), T("furnace_side"), T("furnace_top"));
    def(BLK_TNT, "tnt", 1, 0, 0, 0, T("tnt_top"), T("tnt_side"), T("tnt_top"));
    def(BLK_PUMPKIN, "pumpkin", 1, 0, 0, 0, T("pumpkin_top"), T("pumpkin_side"), T("pumpkin_top"));
    def(BLK_MELON, "melon", 1, 0, 0, 0, T("melon_top"), T("melon_side"), T("melon_top"));
    def(BLK_HAY, "hay_block", 1, 0, 0, 0, T("hay_block_top"), T("hay_block_side"), T("hay_block_top"));
    def(BLK_BOOKSHELF, "bookshelf", 1, 0, 0, 0, T("oak_planks"), T("bookshelf"), T("oak_planks"));
    def(BLK_IRON_BLOCK, "iron_block", 1, 0, 0, 0, T("iron_block"), T("iron_block"), T("iron_block"));
    def(BLK_GOLD_BLOCK, "gold_block", 1, 0, 0, 0, T("gold_block"), T("gold_block"), T("gold_block"));
    def(BLK_DIAMOND_BLOCK, "diamond_block", 1, 0, 0, 0, T("diamond_block"), T("diamond_block"), T("diamond_block"));
    def(BLK_EMERALD_BLOCK, "emerald_block", 1, 0, 0, 0, T("emerald_block"), T("emerald_block"), T("emerald_block"));
    def(BLK_LAPIS_BLOCK, "lapis_block", 1, 0, 0, 0, T("lapis_block"), T("lapis_block"), T("lapis_block"));
    def(BLK_REDSTONE_BLOCK, "redstone_block", 1, 0, 0, 1, T("redstone_block"), T("redstone_block"), T("redstone_block"));
    def(BLK_WOOL_WHITE, "white_wool", 1, 0, 0, 0, T("white_wool"), T("white_wool"), T("white_wool"));
    def(BLK_WOOL_RED, "red_wool", 1, 0, 0, 0, T("red_wool"), T("red_wool"), T("red_wool"));
    def(BLK_WOOL_BLUE, "blue_wool", 1, 0, 0, 0, T("blue_wool"), T("blue_wool"), T("blue_wool"));
    def(BLK_WOOL_GREEN, "green_wool", 1, 0, 0, 0, T("green_wool"), T("green_wool"), T("green_wool"));
    def(BLK_WOOL_YELLOW, "yellow_wool", 1, 0, 0, 0, T("yellow_wool"), T("yellow_wool"), T("yellow_wool"));
    def(BLK_WOOL_BLACK, "black_wool", 1, 0, 0, 0, T("black_wool"), T("black_wool"), T("black_wool"));
    def(BLK_TORCH, "torch", 0, 1, 0, 1, T("torch"), T("torch"), T("torch"));
}

/* --------------------------------------------------------------- noise */

static inline uint32_t hash2(int x, int z, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline float randf(uint32_t h) { return (float)(h & 0xFFFFFF) / (float)0xFFFFFF; }

static float value_noise(float x, float z, uint32_t seed) {
    int xi = (int)floorf(x), zi = (int)floorf(z);
    float fx = x - xi, fz = z - zi;
    fx = fx * fx * (3 - 2 * fx);
    fz = fz * fz * (3 - 2 * fz);
    float a = randf(hash2(xi, zi, seed));
    float b = randf(hash2(xi + 1, zi, seed));
    float c = randf(hash2(xi, zi + 1, seed));
    float d = randf(hash2(xi + 1, zi + 1, seed));
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fz);
}

static float fbm(float x, float z, uint32_t seed, int octaves) {
    float sum = 0, amp = 1, freq = 1, norm = 0;
    for (int i = 0; i < octaves; i++) {
        sum += value_noise(x * freq, z * freq, seed + i * 7919u) * amp;
        norm += amp;
        amp *= 0.5f;
        freq *= 2.0f;
    }
    return sum / norm;
}

static int terrain_height(int wx, int wz, uint32_t seed) {
    float h = fbm(wx * 0.0125f, wz * 0.0125f, seed, 4);
    float detail = fbm(wx * 0.06f, wz * 0.06f, seed + 31u, 2);
    float hills = fbm(wx * 0.004f, wz * 0.004f, seed + 77u, 2);
    int height = (int)(WORLD_SEA + 2 + (h - 0.5f) * 26.0f + (detail - 0.5f) * 4.0f +
                       (hills - 0.5f) * 18.0f);
    if (height < 4) height = 4;
    if (height > CHUNK_H - 12) height = CHUNK_H - 12;
    return height;
}

/* --------------------------------------------------------------- chunks */

static inline int cidx(int x, int y, int z) { return (y * CHUNK_W + z) * CHUNK_W + x; }

Chunk *world_chunk_at(World *w, int cx, int cz, int create) {
    int n = 2 * w->radius + 1;
    int ix = ((cx % n) + n) % n;
    int iz = ((cz % n) + n) % n;
    if (!create) {
        Chunk *c = &w->chunks[iz * n + ix];
        if (c->ready && c->cx == cx && c->cz == cz) return c;
        return NULL;
    }
    Chunk *c = &w->chunks[iz * n + ix];
    if (c->cx != cx || c->cz != cz) {
        c->cx = cx;
        c->cz = cz;
        c->ready = 0;
        c->verts = 0;
        memset(c->blocks, 0, sizeof(c->blocks));
    }
    return c;
}

void world_init(World *w, int radius, uint32_t seed) {
    memset(w, 0, sizeof(*w));
    w->radius = radius;
    int n = 2 * radius + 1;
    w->n = n;
    w->chunks = (Chunk *)calloc((size_t)(n * n), sizeof(Chunk));
    w->seed = seed;
    /* spiral order keeps the chunks closest to the player generated first */
    w->queue = (int *)calloc((size_t)(n * n * 2), sizeof(int));
    w->queue_len = 0;
    for (int r = 0; r <= radius; r++) {
        for (int dz = -r; dz <= r; dz++) {
            for (int dx = -r; dx <= r; dx++) {
                if (r > 0 && abs(dx) != r && abs(dz) != r) continue;
                w->queue[w->queue_len * 2 + 0] = dx;
                w->queue[w->queue_len * 2 + 1] = dz;
                w->queue_len++;
            }
        }
    }
    w->queue_pos = 0;
    AURORA_LOG("world: radius %d (%d chunks), seed %u", radius, n * n, seed);
}

void world_shutdown(World *w) {
    int n = 2 * w->radius + 1;
    for (int i = 0; i < n * n; i++) {
        if (w->chunks[i].vbo) glDeleteBuffers(1, &w->chunks[i].vbo);
    }
    free(w->chunks);
    free(w->queue);
    memset(w, 0, sizeof(*w));
}

uint8_t world_get(const World *w, int x, int y, int z) {
    if (y < 0 || y >= CHUNK_H) return BLK_AIR;
    int cx = x >> 4, cz = z >> 4;
    int lx = x & 15, lz = z & 15;
    Chunk *c = world_chunk_at((World *)w, cx, cz, 0);
    if (!c) return BLK_AIR;
    return c->blocks[cidx(lx, y, lz)];
}

void world_set(World *w, int x, int y, int z, uint8_t id) {
    if (y < 0 || y >= CHUNK_H) return;
    Chunk *c = world_chunk_at(w, x >> 4, z >> 4, 1);
    if (!c) return;
    c->blocks[cidx(x & 15, y, z & 15)] = id;
    c->dirty = 1;
}

int world_solid_at(const World *w, float x, float y, float z) {
    uint8_t id = world_get(w, (int)floorf(x), (int)floorf(y), (int)floorf(z));
    if (id == BLK_AIR) return 0;
    return g_blocks[id].solid && !g_blocks[id].transparent;
}

/* ---------------------------------------------------------- generation */

static void gen_chunk(World *w, Chunk *c) {
    int bx = c->cx * CHUNK_W, bz = c->cz * CHUNK_W;
    for (int x = 0; x < CHUNK_W; x++) {
        for (int z = 0; z < CHUNK_W; z++) {
            int wx = bx + x, wz = bz + z;
            int h = terrain_height(wx, wz, w->seed);
            float temp = fbm(wx * 0.003f, wz * 0.003f, w->seed + 991u, 2);
            for (int y = 0; y <= h; y++) {
                uint8_t id = BLK_STONE;
                if (y == 0) id = BLK_BEDROCK;
                else if (y > h - 4) {
                    if (h <= WORLD_SEA + 1) id = BLK_SAND;
                    else if (temp > 0.68f && h > WORLD_SEA + 12) id = BLK_SNOW;
                    else id = BLK_GRASS;
                } else if (y > h - 6) id = BLK_DIRT;
                else if ((hash2(wx * 3 + y, wz * 5, w->seed + 17u) & 0xFF) == 0) {
                    id = BLK_COAL_ORE;
                } else if ((hash2(wx + y, wz * 7, w->seed + 53u) & 0x3FF) == 1) {
                    id = BLK_IRON_ORE;
                } else if ((hash2(wx * 5, wz + y * 3, w->seed + 91u) & 0xFFF) == 2) {
                    id = BLK_DIAMOND_ORE;
                }
                c->blocks[cidx(x, y, z)] = id;
            }
            for (int y = h + 1; y <= WORLD_SEA; y++) c->blocks[cidx(x, y, z)] = BLK_WATER;

            /* trees: deterministic per column, kept inside this chunk only */
            uint32_t th = hash2(wx, wz, w->seed + 1234u);
            if (h > WORLD_SEA + 2 && (th & 0xFF) == 7 && temp < 0.68f) {
                int trunk = 4 + (int)((th >> 8) & 1);
                for (int i = 1; i <= trunk; i++) {
                    if (h + i < CHUNK_H) c->blocks[cidx(x, h + i, z)] = BLK_LOG;
                }
                int top = h + trunk;
                for (int dy = -2; dy <= 2; dy++) {
                    int r = (dy <= 0) ? 2 : (dy == 1 ? 2 : 1);
                    for (int dx = -r; dx <= r; dx++) {
                        for (int dz = -r; dz <= r; dz++) {
                            if (abs(dx) == r && abs(dz) == r && dy > 0) continue;
                            int nx = x + dx, nz = z + dz, ny = top + dy;
                            if (nx < 0 || nx > 15 || nz < 0 || nz > 15) continue;
                            if (ny < 0 || ny >= CHUNK_H) continue;
                            if (c->blocks[cidx(nx, ny, nz)] == BLK_AIR)
                                c->blocks[cidx(nx, ny, nz)] = BLK_LEAVES;
                        }
                    }
                }
            }
        }
    }
    c->ready = 1;
}

/* -------------------------------------------------------------- meshing */

typedef struct {
    float *v;
    int count, cap;
} VBuf;

static void vb_push(VBuf *b, float x, float y, float z, float u, float v, float light) {
    if (b->count + 6 > b->cap) {
        b->cap = b->cap ? b->cap * 2 : 4096;
        b->v = (float *)realloc(b->v, (size_t)b->cap * sizeof(float));
    }
    float *p = b->v + b->count;
    p[0] = x; p[1] = y; p[2] = z; p[3] = u; p[4] = v; p[5] = light;
    b->count += 6;
}

static const int FACE_N[6][3] = {
    {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
};
static const int FACE_C[6][4][3] = {
    {{1,0,1},{1,0,0},{1,1,0},{1,1,1}},
    {{0,0,0},{0,0,1},{0,1,1},{0,1,0}},
    {{0,1,1},{1,1,1},{1,1,0},{0,1,0}},
    {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
    {{0,0,1},{1,0,1},{1,1,1},{0,1,1}},
    {{1,0,0},{0,0,0},{0,1,0},{1,1,0}},
};
static const int FACE_UV[6][4][2] = {
    {{1,1},{0,1},{0,0},{1,0}},
    {{0,1},{1,1},{1,0},{0,0}},
    {{0,0},{1,0},{1,1},{0,1}},
    {{0,0},{1,0},{1,1},{0,1}},
    {{0,1},{1,1},{1,0},{0,0}},
    {{0,1},{1,1},{1,0},{0,0}},
};
static const float FACE_SHADE[6] = {0.80f, 0.80f, 1.00f, 0.52f, 0.90f, 0.68f};

static inline int opaque(const World *w, int x, int y, int z) {
    uint8_t id = world_get(w, x, y, z);
    if (id == BLK_AIR) return 0;
    return !g_blocks[id].transparent;
}

static void build_mesh(World *w, Chunk *c) {
    VBuf vb = {0};
    int bx = c->cx * CHUNK_W, bz = c->cz * CHUNK_W;

    for (int y = 0; y < CHUNK_H; y++) {
        for (int z = 0; z < CHUNK_W; z++) {
            for (int x = 0; x < CHUNK_W; x++) {
                uint8_t id = c->blocks[cidx(x, y, z)];
                if (id == BLK_AIR) continue;
                BlockDef *b = &g_blocks[id];
                int wx = bx + x, wz = bz + z;
                for (int f = 0; f < 6; f++) {
                    int nx = wx + FACE_N[f][0], ny = y + FACE_N[f][1], nz = wz + FACE_N[f][2];
                    uint8_t nid = world_get(w, nx, ny, nz);
                    if (nid == id) continue;
                    if (nid != BLK_AIR) {
                        if (opaque(w, nx, ny, nz)) continue;
                        /* only the water surface should be visible from below */
                        if (b->liquid && g_blocks[nid].liquid) continue;
                    }
                    int tile = f == 2 ? b->top : (f == 3 ? b->bottom : b->side);
                    float uv[4];
                    atlas_uv(g_atlas, tile, uv);
                    /* tangent axes for ambient occlusion */
                    int axis = f / 2;
                    int t1 = (axis + 1) % 3, t2 = (axis + 2) % 3;
                    float q[4][6];
                    for (int k = 0; k < 4; k++) {
                        const int *cp = FACE_C[f][k];
                        int s1 = cp[t1] * 2 - 1;
                        int s2 = cp[t2] * 2 - 1;
                        int o1[3] = {0}, o2[3] = {0}, oc[3] = {0};
                        o1[t1] = s1; o2[t2] = s2; oc[t1] = s1; oc[t2] = s2;
                        int a = opaque(w, nx + o1[0], ny + o1[1], nz + o1[2]);
                        int bb = opaque(w, nx + o2[0], ny + o2[1], nz + o2[2]);
                        int cc = opaque(w, nx + oc[0], ny + oc[1], nz + oc[2]);
                        int ao = (a && bb) ? 0 : 3 - (a + bb + cc);
                        q[k][0] = (float)(wx + cp[0]);
                        q[k][1] = (float)(y + cp[1]);
                        q[k][2] = (float)(wz + cp[2]);
                        q[k][3] = uv[0] + (uv[2] - uv[0]) * FACE_UV[f][k][0];
                        q[k][4] = uv[1] + (uv[3] - uv[1]) * FACE_UV[f][k][1];
                        q[k][5] = FACE_SHADE[f] * (0.62f + 0.126f * (float)ao);
                    }
                    /* A quad is two triangles, and GL_TRIANGLES cannot reuse the
                     * fourth vertex: emitting only 4 vertices made every face a
                     * single triangle plus a degenerate one that borrowed the
                     * next face's corners, which shredded the whole mesh. */
                    static const int TRI[6] = {0, 1, 2, 0, 2, 3};
                    for (int t = 0; t < 6; t++) {
                        const float *vp = q[TRI[t]];
                        vb_push(&vb, vp[0], vp[1], vp[2], vp[3], vp[4], vp[5]);
                    }
                }
            }
        }
    }

    if (c->vbo == 0) glGenBuffers(1, &c->vbo);
    c->verts = vb.count / 6;
    glBindBuffer(GL_ARRAY_BUFFER, c->vbo);
    if (vb.count > 0) {
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vb.count * sizeof(float)), vb.v, GL_STATIC_DRAW);
    }
    free(vb.v);
}

int world_update(World *w, float px, float py, float pz, int budget) {
    int built = 0;
    int total = w->queue_len;
    /* generate near the player first every time the queue wraps */
    while (built < budget && w->queue_pos < total) {
        int dx = w->queue[w->queue_pos * 2 + 0];
        int dz = w->queue[w->queue_pos * 2 + 1];
        w->queue_pos++;
        (void)px; (void)py; (void)pz;
        Chunk *c = world_chunk_at(w, dx, dz, 1);
        if (!c) continue;
        if (!c->ready) {
            gen_chunk(w, c);
            build_mesh(w, c);
            built++;
        } else if (c->dirty) {
            build_mesh(w, c);
            c->dirty = 0;
            built++;
        }
    }
    return built;
}

int world_pending(const World *w) { return w->queue_len - w->queue_pos; }

/* ------------------------------------------------------------ rendering */

static int sphere_visible(const mat4 *vp, vec3 c, float r) {
    /* 6 frustum planes extracted from the view-projection matrix */
    const float *m = vp->m;
    float planes[6][4] = {
        {m[3] + m[0], m[7] + m[4], m[11] + m[8], m[15] + m[12]},
        {m[3] - m[0], m[7] - m[4], m[11] - m[8], m[15] - m[12]},
        {m[3] + m[1], m[7] + m[5], m[11] + m[9], m[15] + m[13]},
        {m[3] - m[1], m[7] - m[5], m[11] - m[9], m[15] - m[13]},
        {m[3] + m[2], m[7] + m[6], m[11] + m[10], m[15] + m[14]},
        {m[3] - m[2], m[7] - m[6], m[11] - m[10], m[15] - m[14]},
    };
    for (int i = 0; i < 6; i++) {
        float len = sqrtf(planes[i][0] * planes[i][0] + planes[i][1] * planes[i][1] +
                          planes[i][2] * planes[i][2]);
        if (len < 1e-6f) continue;
        float d = (planes[i][0] * c.x + planes[i][1] * c.y + planes[i][2] * c.z + planes[i][3]) / len;
        if (d < -r) return 0;
    }
    return 1;
}

void world_render(World *w, const mat4 *vp, vec3 eye, int render_dist, int painter) {
    int n = 2 * w->radius + 1;
    int total = n * n;
    if (total > 4096) total = 4096;

    static int order[4096];
    static float depth[4096];
    int count = 0;

    float maxd = (float)(render_dist * 16) * (float)(render_dist * 16);
    for (int i = 0; i < total; i++) {
        Chunk *c = &w->chunks[i];
        if (!c->ready || c->verts == 0 || c->vbo == 0) continue;
        vec3 center = v3(c->cx * 16.0f + 8.0f, 32.0f, c->cz * 16.0f + 8.0f);
        float dx = center.x - eye.x, dz = center.z - eye.z;
        float d2 = dx * dx + dz * dz;
        if (d2 > maxd) continue;
        if (!sphere_visible(vp, center, 60.0f)) continue;
        order[count] = i;
        depth[count] = d2;
        count++;
    }

    if (painter) {
        /* far to near, so a nearer chunk always overwrites a farther one when
         * depth testing is unavailable */
        for (int i = 1; i < count; i++) {
            int oi = order[i];
            float od = depth[i];
            int j = i - 1;
            while (j >= 0 && depth[j] < od) {
                order[j + 1] = order[j];
                depth[j + 1] = depth[j];
                j--;
            }
            order[j + 1] = oi;
            depth[j + 1] = od;
        }
    }

    for (int k = 0; k < count; k++) {
        Chunk *c = &w->chunks[order[k]];
        glBindBuffer(GL_ARRAY_BUFFER, c->vbo);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(3 * sizeof(float)));
        glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(5 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, c->verts);
    }
}
