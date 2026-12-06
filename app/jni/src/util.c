#include "aurora.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <android/log.h>

#define TAG "AuroraCore"

void aurora_log(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_write(ANDROID_LOG_INFO, TAG, buf);
}

double aurora_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

void mat4_identity(mat4 *o) {
    memset(o->m, 0, sizeof(o->m));
    o->m[0] = o->m[5] = o->m[10] = o->m[15] = 1.0f;
}

void mat4_mul(mat4 *o, const mat4 *a, const mat4 *b) {
    mat4 r;
    for (int c = 0; c < 4; c++) {
        for (int rI = 0; rI < 4; rI++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a->m[k * 4 + rI] * b->m[c * 4 + k];
            r.m[c * 4 + rI] = s;
        }
    }
    *o = r;
}

void mat4_perspective(mat4 *o, float fovy_deg, float aspect, float znear, float zfar) {
    float f = 1.0f / tanf(fovy_deg * 0.5f * 3.14159265358979f / 180.0f);
    memset(o->m, 0, sizeof(o->m));
    o->m[0] = f / aspect;
    o->m[5] = f;
    o->m[10] = (zfar + znear) / (znear - zfar);
    o->m[11] = -1.0f;
    o->m[14] = (2.0f * zfar * znear) / (znear - zfar);
}

void mat4_look_at(mat4 *o, vec3 eye, vec3 center, vec3 up) {
    vec3 f = v3norm(v3sub(center, eye));
    vec3 s = v3norm(v3cross(f, up));
    vec3 u = v3cross(s, f);
    mat4 r;
    memset(&r, 0, sizeof(r));
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -v3dot(s, eye);
    r.m[13] = -v3dot(u, eye);
    r.m[14] = v3dot(f, eye);
    r.m[15] = 1.0f;
    *o = r;
}
