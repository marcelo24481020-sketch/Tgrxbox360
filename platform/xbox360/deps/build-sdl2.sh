#!/bin/bash
# tgr360: builds only the SDL2 the game links (sdl2-compat over SDL-xenon).
#   XSDK_HOME   folder with xsdk/, xsdk-gcc/, SDL-xenon/ (built) (default $HOME)
#   WORK        where sources and the sysroot go (default ~/tgr360-work)
#   DKR360      Diddy-Kong-Racing-Xbox-360 checkout (default ~/Diddy-Kong-Racing-Xbox-360)
#
# Why this script exists instead of dkr360's deps/build-all.sh: that script
# needs BS=<BattleShip/Golden Balloon checkout> because it applies
# "$BS/libultraship/cmake/dependencies/patches/imgui-fixes-and-config.patch"
# to ImGui. brally has no libultraship/, so build-all.sh fails at the ImGui
# step (after SDL2 is already built, but set -e kills the whole build).
# The tgr360 CMake links only libSDL2.a + libSDL3X.a — none of zlib, libzip,
# tinyxml2, json, spdlog, ogg, vorbis, opus or ImGui — so this script does
# just the SDL2 part, with the same commands and the same pinned sdl2-compat
# commit (d8198c2, from dkr360's deps/VERSIONS) as build-all.sh.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
XSDK_HOME="${XSDK_HOME:-$HOME}"
WORK="${WORK:-$HOME/tgr360-work}"
DKR360="${DKR360:-$HOME/Diddy-Kong-Racing-Xbox-360}"
: "${XSDK_HOME:?}" "${WORK:?}" "${DKR360:?}"
export HOME="$XSDK_HOME"
export XSDK_SYSROOT="${XSDK_SYSROOT:-$WORK/sysroot}"
SRC="$WORK/deps-src"
BUILD="$WORK/deps-build"
DKR360_DEPS="$DKR360/platform/xbox360/deps"
P="$XSDK_HOME/xsdk-gcc/bin/powerpc-xsdk-elf-"
mkdir -p "$XSDK_SYSROOT" "$SRC" "$BUILD"

SDL3_LIB="$XSDK_HOME/SDL-xenon/build-xsdk/libSDL3.a"
[ -f "$SDL3_LIB" ] || { echo "SDL-xenon isn't built: $SDL3_LIB is missing (build SDL-xenon first, see CLOUD_BUILD.md)" >&2; exit 1; }
[ -f "$DKR360_DEPS/patches/sdl2-compat-xsdk.patch" ] || { echo "missing $DKR360_DEPS/patches/sdl2-compat-xsdk.patch (clone the Diddy port first)" >&2; exit 1; }

# sdl2-compat, pinned to the same commit dkr360 uses (deps/VERSIONS).
SDL2C="$SRC/sdl2-compat"
if [ ! -e "$SDL2C/.fetched" ]; then
	rm -rf "$SDL2C"
	git clone -q https://github.com/libsdl-org/sdl2-compat "$SDL2C"
	git -C "$SDL2C" checkout -q d8198c2
	touch "$SDL2C/.fetched"
fi

# SDL2's API on the console: SDL-xenon (SDL3) with its SDL_* symbols renamed to SDL3X_*, plus sdl2-compat (patched to
# look SDL3 up in a static table) as a static libSDL2.a.
echo "== SDL2 over SDL-xenon"
mkdir -p "$BUILD/sdl"
"${P}nm" -g --defined-only "$SDL3_LIB" 2>/dev/null | awk '$3 ~ /^SDL_/ {print $3" SDL3X_"substr($3,5)}' |
	sort -u >"$BUILD/sdl/sdl3-rename.map"
"${P}objcopy" --redefine-syms="$BUILD/sdl/sdl3-rename.map" "$SDL3_LIB" "$XSDK_SYSROOT/lib/libSDL3X.a"
git -C "$SDL2C" apply --check -R "$DKR360_DEPS/patches/sdl2-compat-xsdk.patch" 2>/dev/null ||
	git -C "$SDL2C" apply "$DKR360_DEPS/patches/sdl2-compat-xsdk.patch"
for f in src/sdl2_compat.c src/dynapi/SDL_dynapi.c; do
	"${P}gcc" -O2 -mcpu=cell -fno-pic -I"$XSDK_HOME/xsdk/include" -I"$SDL2C/include" -I"$SDL2C/include/SDL2" \
		-I"$XSDK_HOME/SDL-xenon/include" -DNDEBUG -w -c "$SDL2C/$f" -o "$BUILD/sdl/$(basename "$f" .c).o"
done
rm -f "$XSDK_SYSROOT/lib/libSDL2.a"
"${P}ar" rcs "$XSDK_SYSROOT/lib/libSDL2.a" "$BUILD"/sdl/sdl2_compat.o "$BUILD"/sdl/SDL_dynapi.o
mkdir -p "$XSDK_SYSROOT/include/SDL2"
cp -r "$SDL2C/include/SDL2/." "$XSDK_SYSROOT/include/SDL2/"
cp "$DKR360_DEPS/sdl2-headers/SDL_config_xsdk.h" "$XSDK_SYSROOT/include/SDL2/"
# Select it before the __unix__ branch (xsdk's GCC defines __unix__).
sed -i 's|^#if defined(__WIN32__)$|#if defined(__XSDK__)\n#include "SDL_config_xsdk.h"\n#elif defined(__WIN32__)|' \
	"$XSDK_SYSROOT/include/SDL2/SDL_config.h"
echo "SDL2 installed: $XSDK_SYSROOT/lib/libSDL2.a + libSDL3X.a"
