#include "aurora.h"

#include <math.h>
#include <string.h>

#define HALF_W 0.30f
#define HEIGHT 1.80f
#define EYE 1.62f
#define GRAVITY 30.0f
#define JUMP_V 8.6f
#define WALK 4.4f
#define SPRINT 6.1f
#define FLY_SPEED 12.0f

void player_init(Player *p, vec3 spawn) {
    memset(p, 0, sizeof(*p));
    p->pos = spawn;
    p->yaw = 0.0f;
    p->pitch = 0.0f;
}

static int box_collides(const World *w, vec3 feet) {
    float x0 = feet.x - HALF_W, x1 = feet.x + HALF_W;
    float y0 = feet.y, y1 = feet.y + HEIGHT;
    float z0 = feet.z - HALF_W, z1 = feet.z + HALF_W;
    int ix0 = (int)floorf(x0), ix1 = (int)floorf(x1 - 1e-4f);
    int iy0 = (int)floorf(y0), iy1 = (int)floorf(y1 - 1e-4f);
    int iz0 = (int)floorf(z0), iz1 = (int)floorf(z1 - 1e-4f);
    for (int y = iy0; y <= iy1; y++)
        for (int z = iz0; z <= iz1; z++)
            for (int x = ix0; x <= ix1; x++)
                if (world_solid_at(w, (float)x + 0.5f, (float)y + 0.5f, (float)z + 0.5f)) return 1;
    return 0;
}

static int move_axis(Player *p, World *w, int axis, float amount) {
    if (amount == 0.0f) return 0;
    vec3 np = p->pos;
    if (axis == 0) np.x += amount;
    else if (axis == 1) np.y += amount;
    else np.z += amount;
    if (!box_collides(w, np)) {
        p->pos = np;
        return 1;
    }
    /* step assist: try to climb a 1 block ledge when walking */
    if (axis != 1 && p->on_ground) {
        vec3 s = np;
        s.y += 0.6f;
        if (!box_collides(w, s)) {
            p->pos = s;
            return 1;
        }
    }
    return 0;
}

void player_update(Player *p, World *w, float dt, vec3 move, int jump, int sprint) {
    vec3 fwd, right;
    camera_basis(v3(-sinf(p->yaw), 0, -cosf(p->yaw)), &right, NULL, &fwd);
    vec3 wish = v3add(v3mul(fwd, move.z), v3mul(right, move.x));
    float len = sqrtf(wish.x * wish.x + wish.z * wish.z);
    if (len > 1.0f) {
        wish.x /= len;
        wish.z /= len;
    }

    if (p->flying) {
        float speed = FLY_SPEED;
        p->vel.x = wish.x * speed;
        p->vel.z = wish.z * speed;
        p->vel.y = 0;
        if (jump) p->vel.y = speed * 0.75f;
        if (move.y < -0.1f) p->vel.y = -speed * 0.75f;
    } else {
        float speed = sprint ? SPRINT : WALK;
        float accel = p->on_ground ? 14.0f : 4.0f;
        p->vel.x += (wish.x * speed - p->vel.x) * clampf(accel * dt, 0, 1);
        p->vel.z += (wish.z * speed - p->vel.z) * clampf(accel * dt, 0, 1);
        p->vel.y -= GRAVITY * dt;
        if (p->vel.y < -55.0f) p->vel.y = -55.0f;
        if (jump && p->on_ground) {
            p->vel.y = JUMP_V;
            p->on_ground = 0;
        }
    }

    float dx = p->vel.x * dt, dy = p->vel.y * dt, dz = p->vel.z * dt;
    p->on_ground = 0;

    if (!move_axis(p, w, 1, dy)) {
        if (dy < 0) {
            p->on_ground = 1;
            /* snap to the block surface instead of hovering a fraction above it */
            p->pos.y = floorf(p->pos.y + 1e-4f);
        }
        p->vel.y = 0;
    }
    if (!move_axis(p, w, 0, dx)) p->vel.x = 0;
    if (!move_axis(p, w, 2, dz)) p->vel.z = 0;

    /* keep the player above the void */
    if (p->pos.y < -8) {
        p->pos.y = 40;
        p->vel.y = 0;
    }

    float horizontal = sqrtf(p->vel.x * p->vel.x + p->vel.z * p->vel.z);
    if (p->on_ground && horizontal > 0.6f) {
        p->walk_phase += dt * horizontal * 2.1f;
        p->bob = sinf(p->walk_phase * 2.0f) * 0.035f;
    } else {
        p->walk_phase += dt * 1.2f;
        p->bob *= 0.9f;
    }
}

void camera_basis(vec3 dir, vec3 *right, vec3 *up, vec3 *fwd) {
    vec3 f = v3norm(dir);
    vec3 r = v3norm(v3cross(f, v3(0, 1, 0)));
    if (right) *right = r;
    if (fwd) *fwd = f;
    if (up) *up = v3cross(r, f);
}

void player_camera(const Player *p, vec3 *eye, vec3 *dir) {
    vec3 e = v3(p->pos.x, p->pos.y + EYE + p->bob, p->pos.z);
    float cp = cosf(p->pitch);
    vec3 d = v3(-sinf(p->yaw) * cp, sinf(p->pitch), -cosf(p->yaw) * cp);
    if (p->third_person) {
        e = v3add(e, v3mul(v3norm(d), -3.2f));
        e.y += 0.4f;
    }
    if (eye) *eye = e;
    if (dir) *dir = d;
}
