#!/bin/sh
# Runs the companion's network layer against a stand-in for the console.
#
# The point is to test Proto.java as it is compiled into the APK, not a rewritten copy of it, so the
# source is compiled straight out of app/src/main/java. org.json comes from Maven because android.jar
# only carries stubs that throw outside Android.
#
# The fake plugin is written from PROTOCOL.md alone, so a disagreement between the document, the app and
# the real plugin shows up here as a failing check rather than on a phone in front of a TV.
set -eu

SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-/tmp/androidsdk}}
JAVA_HOME=${JAVA_HOME:-/tmp/andtools/jdk-17.0.21.1+2}
AJ="$SDK/platforms/android-34/android.jar"

HERE=$(cd "$(dirname "$0")" && pwd)
APP="$HERE/../app/src/main/java/com/tkcm/remote"
OUT="$HERE/build"
PORT=${1:-9876}

[ -f "$AJ" ] || { echo "no android.jar at $AJ - set ANDROID_SDK_ROOT" >&2; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT/classes" "$OUT/edge"
if [ ! -f "$HERE/json.jar" ]; then
    echo "fetching org.json (android.jar's copy is a stub that throws)"
    curl -sSL -o "$HERE/json.jar" \
        https://repo1.maven.org/maven2/org/json/json/20240303/json-20240303.jar
fi

echo "== compiling Proto.java as the app ships it"
"$JAVA_HOME/bin/javac" -nowarn -source 11 -target 11 \
    -classpath "$HERE/json.jar" -d "$OUT/classes" \
    "$APP/Proto.java" "$HERE/ProtoHarness.java"

echo "== compiling the edge cases"
"$JAVA_HOME/bin/javac" -nowarn -source 11 -target 11 \
    -classpath "$HERE/json.jar" -d "$OUT/edge" \
    "$APP/Proto.java" "$HERE/EdgeHarness.java"

echo "== starting the fake plugin on $PORT"
python3 "$HERE/fake_plugin.py" "$PORT" > "$OUT/srv.log" 2>&1 &
SRV=$!
trap 'kill $SRV 2>/dev/null || true' EXIT INT TERM
sleep 1

echo
echo "== protocol conformance"
"$JAVA_HOME/bin/java" -classpath "$OUT/classes:$HERE/json.jar" com.tkcm.remote.ProtoHarness 127.0.0.1

echo
echo "== network failure modes"
"$JAVA_HOME/bin/java" -classpath "$OUT/edge:$HERE/json.jar" com.tkcm.remote.EdgeHarness
