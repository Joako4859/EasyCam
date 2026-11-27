#!/bin/sh
# Compila y prueba (Git Bash). Uso:  sh scripts/test.sh [pc|android|all]
set -e

target="${1:-all}"
root="$(cd "$(dirname "$0")/.." && pwd -W)"
tools="E:/dev-tools"
cmake_bin="$tools/vs2022/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin"

export JAVA_HOME="C:/Program Files/Microsoft/jdk-17.0.20.101-hotspot"
export ANDROID_HOME="$tools/android-sdk"
export GRADLE_USER_HOME="$tools/gradle-home"
export ANDROID_USER_HOME="$tools/android-user"

if [ "$target" != "android" ]; then
    [ -f "$root/pc/build/CMakeCache.txt" ] || "$cmake_bin/cmake.exe" --preset x64 -S "$root/pc"
    "$cmake_bin/cmake.exe" --build "$root/pc/build" --config Release -- -nologo -verbosity:quiet
    "$cmake_bin/ctest.exe" --test-dir "$root/pc/build" -C Release --output-on-failure
fi

if [ "$target" != "pc" ]; then
    "$root/android/gradlew" -p "$root/android" testDebugUnitTest assembleDebug --console=plain -q
fi
