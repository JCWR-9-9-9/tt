#!/bin/sh
# Builds the companion APK without Gradle.
#
# Gradle would want to download a distribution and a plugin per build; the whole app is four Java files
# and one manifest, so the SDK's own aapt2/d8/apksigner cover it and the build works offline.
#
#   AAPT2       compile + link resources
#   javac       sources against android.jar
#   d8          jar -> dex
#   zipalign    align before signing (v2 signature needs it)
#   apksigner   sign; a debug key is generated on first run
set -eu

SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-/tmp/androidsdk}}
BT="$SDK/build-tools/34.0.0"
PLATFORM="$SDK/platforms/android-34/android.jar"
JAVA_HOME=${JAVA_HOME:-/tmp/andtools/jdk-17.0.21.1+2}

HERE=$(cd "$(dirname "$0")" && pwd)
APP="$HERE/app/src/main"
OUT="$HERE/build"
NAME=tekken-mods-companion

[ -x "$BT/aapt2" ] || { echo "no aapt2 under $BT - set ANDROID_SDK_ROOT" >&2; exit 1; }
[ -f "$PLATFORM" ] || { echo "no android.jar under $PLATFORM - set ANDROID_SDK_ROOT" >&2; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT/res" "$OUT/gen" "$OUT/classes" "$OUT/dex"

echo "== resources"
"$BT/aapt2" compile --dir "$APP/res" -o "$OUT/res/compiled.zip"
"$BT/aapt2" link \
    -I "$PLATFORM" \
    --manifest "$APP/AndroidManifest.xml" \
    --java "$OUT/gen" \
    --min-sdk-version 21 \
    --target-sdk-version 34 \
    -o "$OUT/base.apk" \
    "$OUT/res/compiled.zip"

echo "== java"
find "$APP/java" "$OUT/gen" -name '*.java' > "$OUT/sources.txt"
# -source/-target 17 with -bootclasspath is rejected by JDK 17; the app targets the Android runtime
# anyway (d8 desugars), so compile to 11 against android.jar on the classpath and let d8 handle the rest.
"$JAVA_HOME/bin/javac" -nowarn -source 11 -target 11 \
    -classpath "$PLATFORM" \
    -d "$OUT/classes" @"$OUT/sources.txt"

echo "== dex"
"$BT/d8" --lib "$PLATFORM" --min-api 21 --output "$OUT/dex" \
    $(find "$OUT/classes" -name '*.class')

echo "== package"
cp "$OUT/base.apk" "$OUT/unsigned.apk"
# `zip` is not guaranteed on a bare SDK image, so the dex is added with python's zipfile in stored mode.
python3 - "$OUT/unsigned.apk" "$OUT/dex/classes.dex" <<'PYEOF'
import sys, zipfile
apk, dex = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(apk, "a", zipfile.ZIP_DEFLATED) as z:
    z.write(dex, "classes.dex")
PYEOF
"$BT/zipalign" -f -p 4 "$OUT/unsigned.apk" "$OUT/aligned.apk"

echo "== sign"
KS="$HERE/debug.keystore"
if [ ! -f "$KS" ]; then
    "$JAVA_HOME/bin/keytool" -genkeypair -v -keystore "$KS" \
        -alias androiddebugkey -storepass android -keypass android \
        -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=Tekken Mods Companion, O=tkcm, C=US" >/dev/null 2>&1
fi
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android \
    --min-sdk-version 21 --out "$HERE/$NAME.apk" "$OUT/aligned.apk"
"$BT/apksigner" verify --print-certs "$HERE/$NAME.apk" | head -3

echo
echo "built: $HERE/$NAME.apk ($(wc -c < "$HERE/$NAME.apk") bytes)"
