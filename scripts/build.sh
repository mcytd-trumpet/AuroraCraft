#!/usr/bin/env bash
# AuroraCraft build script - deliberately toolchain-direct (aapt2 / javac / d8 /
# apksigner) instead of Gradle so the whole build is reproducible offline and the
# repo carries no generated build-system bloat.
#
# Usage:
#   scripts/build.sh [arm64-v8a|x86_64|armeabi-v7a] ...
#   SKIP_NATIVE=1 scripts/build.sh        # reuse an existing libaurora.so
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SDK="${ANDROID_SDK_ROOT:-/opt/android-sdk}"
NDK="${ANDROID_NDK_ROOT:-$SDK/ndk/android-ndk-r27c}"
BT="$SDK/build-tools/34.0.0"
PLATFORM="$SDK/platforms/android-35/android.jar"
OUT="$ROOT/build"
APK_NAME="AuroraCraft-0.1.1-debug.apk"

ABIS=("$@")
if [ ${#ABIS[@]} -eq 0 ]; then
    ABIS=("arm64-v8a")
fi

echo "==> layout audit"
# A view without android:layout_width only fails at runtime, as an
# InflateException on the user's phone.  Gate the build on it instead.
python3 "$ROOT/tools/check_layout.py"

echo "==> clean"
rm -rf "$OUT/res" "$OUT/classes" "$OUT/dex" "$OUT/gen" "$OUT/apk" "$OUT/unsigned.apk"
mkdir -p "$OUT/res" "$OUT/classes" "$OUT/dex" "$OUT/gen" "$OUT/apk/lib"

echo "==> native core (${ABIS[*]})"
if [ "${SKIP_NATIVE:-0}" != "1" ]; then
    for abi in "${ABIS[@]}"; do
        cmake -S "$ROOT/app/jni" -B "$OUT/native-$abi" \
            -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
            -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-24 \
            -DCMAKE_BUILD_TYPE=Release >/dev/null
        cmake --build "$OUT/native-$abi" -j"$(nproc)" >/dev/null
        mkdir -p "$OUT/apk/lib/$abi"
        cp "$OUT/native-$abi/libaurora.so" "$OUT/apk/lib/$abi/"
        echo "    $abi: $(du -h "$OUT/native-$abi/libaurora.so" | cut -f1)"
    done
else
    for abi in "${ABIS[@]}"; do
        mkdir -p "$OUT/apk/lib/$abi"
        cp "$OUT/native-$abi/libaurora.so" "$OUT/apk/lib/$abi/"
    done
fi

echo "==> resources (aapt2)"
"$BT/aapt2" compile --dir "$ROOT/app/res" -o "$OUT/res/resources.zip"
"$BT/aapt2" link \
    -o "$OUT/apk/base.apk" \
    -I "$PLATFORM" \
    --manifest "$ROOT/app/AndroidManifest.xml" \
    --java "$OUT/gen" \
    -A "$ROOT/assets" \
    --min-sdk-version 24 \
    --target-sdk-version 35 \
    --version-code 101 \
    --version-name 0.1.1 \
    --auto-add-overlay \
    "$OUT/res/resources.zip"

echo "==> java"
find "$ROOT/app/src" "$OUT/gen" -name "*.java" > "$OUT/sources.txt"
# Do not pipe javac into grep: the pipe used to swallow compile errors and let
# a stale classes/ directory get packaged.  Fail loudly instead.
if ! javac -encoding UTF-8 -source 8 -target 8 -nowarn \
        -bootclasspath "$PLATFORM" \
        -classpath "$PLATFORM" \
        -d "$OUT/classes" @"$OUT/sources.txt" > "$OUT/javac.log" 2>&1; then
    cat "$OUT/javac.log"
    echo "javac FAILED" >&2
    exit 1
fi
grep -v "^Note:" "$OUT/javac.log" || true

echo "==> dex (d8)"
find "$OUT/classes" -name "*.class" > "$OUT/classes.txt"
"$BT/d8" --lib "$PLATFORM" --min-api 24 --release \
    --output "$OUT/dex" @"$OUT/classes.txt"
cp "$OUT/dex/classes.dex" "$OUT/apk/classes.dex"

echo "==> package"
cp "$OUT/apk/base.apk" "$OUT/unsigned.apk"
( cd "$OUT/apk" && zip -q -r "$OUT/unsigned.apk" classes.dex lib )
"$BT/zipalign" -p -f 4 "$OUT/unsigned.apk" "$OUT/aligned.apk"

echo "==> sign"
KS="$ROOT/build/debug.keystore"
if [ ! -f "$KS" ]; then
    keytool -genkeypair -v -keystore "$KS" -storepass android -keypass android \
        -alias aurora -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=AuroraCraft, OU=Dev, O=Aurora, L=CN, S=CN, C=CN" >/dev/null 2>&1
fi
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android \
    --v1-signing-enabled true --v2-signing-enabled true \
    --out "$ROOT/$APK_NAME" "$OUT/aligned.apk"
"$BT/apksigner" verify --print-certs "$ROOT/$APK_NAME" | head -4

echo
echo "APK: $ROOT/$APK_NAME ($(du -h "$ROOT/$APK_NAME" | cut -f1))"
"$BT/aapt2" dump badging "$ROOT/$APK_NAME" | head -6
