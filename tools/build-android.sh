#!/bin/zsh
# Builds the Android app's debug APK: android/app/build/outputs/apk/debug/app-debug.apk
# Needs the Android SDK with NDK 28.2.13676358, CMake 3.31.6 and platform 35 (see docs/DEVELOPING.md).
# Gradle runs at most three jobs at a time and its daemon is stopped afterwards.
set -euo pipefail
cd "$(dirname "$0")/.."

export ANDROID_HOME=${ANDROID_HOME:-$HOME/Library/Android/sdk}
[[ -d $ANDROID_HOME/ndk/28.2.13676358 ]] || { echo "Android NDK 28.2.13676358 not found in $ANDROID_HOME" >&2; exit 1; }

tools/fetch-android.sh
echo "sdk.dir=$ANDROID_HOME" > android/local.properties

cd android
trap './gradlew --stop -q' EXIT
./gradlew assembleDebug --console=plain
echo "APK: android/app/build/outputs/apk/debug/app-debug.apk"
