#!/usr/bin/env bash
# Runs the real engine draw path on the host against Mesa's GLES 3.2 and writes
# a PPM, so rendering can be checked without a phone.
#
#   sudo apt-get install -y libegl1-mesa-dev   # or any Mesa EGL/GLES package
#   tools/host_render.sh out.ppm 0.9 -0.3 20 [raster]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
GLTEST="$ROOT/build/host-render"
mkdir -p "$GLTEST/include/android"
cat > "$GLTEST/include/android/asset_manager.h" <<'H'
#pragma once
#include <stddef.h>
#include <sys/types.h>
typedef struct AAssetManager AAssetManager;
typedef struct AAsset AAsset;
enum { AASSET_MODE_UNKNOWN = 0, AASSET_MODE_RANDOM = 1, AASSET_MODE_STREAMING = 2, AASSET_MODE_BUFFER = 3 };
AAsset *AAssetManager_open(AAssetManager *m, const char *name, int mode);
off_t AAsset_getLength(AAsset *a);
int AAsset_read(AAsset *a, void *buf, size_t n);
void AAsset_close(AAsset *a);
const void *AAsset_getBuffer(AAsset *a);
H
cat > "$GLTEST/include/android/log.h" <<'H'
#pragma once
enum { ANDROID_LOG_INFO = 4 };
int __android_log_write(int prio, const char *tag, const char *text);
int __android_log_print(int prio, const char *tag, const char *fmt, ...);
H
cp "$ROOT/tools/host_render.c" "$GLTEST/host_render.c"
cc -O1 -DASSET_DIR=\"$ROOT/assets\" -I "$GLTEST/include" -I "$ROOT/app/jni/src" \
   "$GLTEST/host_render.c" \
   "$ROOT/app/jni/src/gfx.c" "$ROOT/app/jni/src/world.c" "$ROOT/app/jni/src/player.c" \
   "$ROOT/app/jni/src/hud.c" "$ROOT/app/jni/src/raster.c" "$ROOT/app/jni/src/util.c" \
   -lEGL -lGLESv2 -lm -o "$GLTEST/host_render"
EGL_PLATFORM=surfaceless "$GLTEST/host_render" "$@"
