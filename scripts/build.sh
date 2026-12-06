#!/usr/bin/env bash
# AuroraCraft build script - no Gradle, uses aapt2 + javac + d8 + apksigner directly.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${ANDROID_HOME:-/root/.codebuddy/artifact/dl/sdk}"
BT="$SDK/build-tools/35.0.0"
PLATFORM="$SDK/platforms/android-35/android.jar"
JAVA_HOME="${JAVA_HOME:-/root/.codebuddy/artifact/dl/jdk-25.0.5.1+2}"
JAVA="$JAVA_HOME/bin/java"
JAVAC="$JAVA_HOME/bin/javac"
KEYTOOL="$JAVA_HOME/bin/keytool"
VARIANT="${1:-debug}"
VERSION_NAME="0.1.0"
VERSION_CODE="1"
ABIS="${ABIS:-arm64-v8a x86_64}"
BUILD="$ROOT/build"
DIST="$ROOT/dist"
SECRETS="${SECRETS:-/root/.codebuddy/artifact/secrets}"

NDK="${ANDROID_NDK_HOME:-$SDK/ndk/android-ndk-r29}"
if [ ! -d "$NDK" ]; then
  echo "NDK not found at $NDK (set ANDROID_NDK_HOME)"; exit 1
fi
# Cargo needs concrete linker paths; generate a local, git-ignored config.
cat > "$ROOT/core/.cargo/config.toml" <<CFG
[target.aarch64-linux-android]
ar = "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-ar"
linker = "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android26-clang"
rustflags = ["-C", "link-arg=-Wl,-z,max-page-size=16384"]

[target.x86_64-linux-android]
ar = "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-ar"
linker = "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/x86_64-linux-android26-clang"
rustflags = ["-C", "link-arg=-Wl,-z,max-page-size=16384"]
CFG

echo "== AuroraCraft $VARIANT build =="

rm -rf "$BUILD"
mkdir -p "$BUILD/gen" "$BUILD/classes" "$BUILD/dex" "$DIST" "$SECRETS"

# 1. resources --------------------------------------------------------------
"$BT/aapt2" compile --dir "$ROOT/app/res" -o "$BUILD/res.zip"
"$BT/aapt2" link \
  -o "$BUILD/base.apk" \
  -I "$PLATFORM" \
  --manifest "$ROOT/app/AndroidManifest.xml" \
  "$BUILD/res.zip" \
  --java "$BUILD/gen" \
  --min-sdk-version 26 \
  --target-sdk-version 35 \
  --version-code "$VERSION_CODE" \
  --version-name "$VERSION_NAME" \
  --auto-add-overlay

# 2. java -------------------------------------------------------------------
find "$ROOT/app/src" "$BUILD/gen" -name '*.java' > "$BUILD/sources.txt"
"$JAVAC" --release 17 -encoding UTF-8 -classpath "$PLATFORM" \
  -d "$BUILD/classes" @"$BUILD/sources.txt"

# 3. dex --------------------------------------------------------------------
find "$BUILD/classes" -name '*.class' -print0 | xargs -0 "$BT/d8" --release \
  --min-api 26 --lib "$PLATFORM" --output "$BUILD/dex"

# 4. native libs ------------------------------------------------------------
for abi in $ABIS; do
  case "$abi" in
    arm64-v8a) rust_target=aarch64-linux-android ;;
    x86_64)    rust_target=x86_64-linux-android ;;
    *) echo "unknown abi $abi"; exit 1 ;;
  esac
  ( cd "$ROOT/core" && CARGO_TARGET_DIR="$BUILD/cargo" cargo build --release --target "$rust_target" )
  cp "$BUILD/cargo/$rust_target/release/libauroracraft_core.so" "$BUILD/libauroracraft_core_$abi.so"
done

# 5. keystores --------------------------------------------------------------
if [ "$VARIANT" = "debug" ]; then
  KS="$SECRETS/debug.keystore"
  KSPASS="android"; ALIAS="androiddebugkey"; KEYPASS="android"
  if [ ! -f "$KS" ]; then
    "$KEYTOOL" -genkeypair -keystore "$KS" -storepass "$KSPASS" -keypass "$KEYPASS" \
      -alias "$ALIAS" -keyalg RSA -keysize 2048 -validity 10000 \
      -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1
  fi
  OUTDIR="$DIST/debug"
else
  KS="${RELEASE_KEYSTORE:-/workspace/AuroraCraft-signing/release.keystore}"
  CRED="${RELEASE_CREDENTIALS:-/workspace/AuroraCraft-signing/release-credentials.txt}"
  if [ ! -f "$KS" ]; then
    mkdir -p "$(dirname "$KS")"
    KSPASS="$(head -c 24 /dev/urandom | base64 | tr -dc 'A-Za-z0-9' | head -c 20)"
    ALIAS="auroracraft"; KEYPASS="$KSPASS"
    "$KEYTOOL" -genkeypair -keystore "$KS" -storepass "$KSPASS" -keypass "$KEYPASS" \
      -alias "$ALIAS" -keyalg RSA -keysize 4096 -validity 10000 \
      -dname "CN=AuroraCraft,O=AuroraCraft,C=CN" >/dev/null 2>&1
    printf "storePassword=%s\nkeyPassword=%s\nkeyAlias=%s\n" "$KSPASS" "$KEYPASS" "$ALIAS" > "$CRED"
    chmod 600 "$CRED" "$KS"
  else
    KSPASS="$(grep '^storePassword=' "$CRED" | cut -d= -f2-)"
    KEYPASS="$(grep '^keyPassword=' "$CRED" | cut -d= -f2-)"
    ALIAS="$(grep '^keyAlias=' "$CRED" | cut -d= -f2-)"
  fi
  OUTDIR="$DIST/release"
fi
mkdir -p "$OUTDIR"

# 6. package per ABI --------------------------------------------------------
for abi in $ABIS; do
  work="$BUILD/pkg_$abi"
  rm -rf "$work"; mkdir -p "$work/lib/$abi"
  cp "$BUILD/base.apk" "$work/base.apk"
  cp "$BUILD/dex/classes.dex" "$work/classes.dex"
  cp "$BUILD/libauroracraft_core_$abi.so" "$work/lib/$abi/libauroracraft_core.so"
  ( cd "$work" && zip -X -q base.apk classes.dex && zip -X -0 -q base.apk "lib/$abi/libauroracraft_core.so" )
  name="AuroraCraft_${VARIANT}_V${VERSION_NAME}_${abi}.apk"
  "$BT/zipalign" -P 16 -f 4 "$work/base.apk" "$work/aligned.apk"
  "$BT/apksigner" sign --ks "$KS" --ks-pass "pass:$KSPASS" --ks-key-alias "$ALIAS" \
    --key-pass "pass:$KEYPASS" --min-sdk-version 26 \
    --out "$OUTDIR/$name" "$work/aligned.apk"
  "$BT/apksigner" verify --print-certs "$OUTDIR/$name" | head -4
  ls -lh "$OUTDIR/$name"
done

echo "== done: $OUTDIR =="
