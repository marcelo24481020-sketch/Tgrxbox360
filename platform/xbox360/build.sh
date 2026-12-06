#!/bin/bash
# tgr360: builds Top Gear Rally (brally ports/tgrally) for the Xbox 360 with xsdk.
#   XSDK_HOME   folder with xsdk/, xsdk-gcc/, SDL-xenon/ (built) and glslang-xenon/ (default $HOME)
#   WORK        where sources and the build go (default ~/tgr360-work)
#   JOBS        parallel compiles (default nproc)
#   TGR360_DIR  this repo (default: the parent of platform/xbox360)
# The brally checkout is cloned at patches/base-commits.txt and
# patches/brally-xsdk.patch is applied. The result is $WORK/build/tgr360.xex.
# Game data is NOT built here: run make-game-data.sh first; it writes
# romdata.bin to $WORK/game, and build.sh only checks it is there.
# ESQUELETO v0: nunca rodado — não há xsdk nesta máquina.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
XSDK_HOME="${XSDK_HOME:-$HOME}"
WORK="${WORK:-$HOME/tgr360-work}"
JOBS="${JOBS:-$(nproc)}"
export GIT_TERMINAL_PROMPT=0
commit() { awk -v k="$1" '$1==k{print $2}' "$ROOT/patches/base-commits.txt"; }
mkdir -p "$WORK"
BR="$WORK/brally"
if [ ! -d "$BR/.git" ]; then
	git clone -q https://github.com/jeff-strutb/brally "$BR"
	git -C "$BR" checkout -q "$(commit brally)"
	git -C "$BR" apply "$ROOT/patches/brally-xsdk.patch"
fi
# The generated tables (tools/globals.py): symbol table, arena, region header.
# TODO: confirmar se o arena.s gerado monta com o assembler do xsdk-gcc.
# Se não montar, gerar a arena por outro caminho antes de culpar o resto.
GEN="$WORK/brally-gen"
if [ ! -f "$GEN/tgr_syms.c" ]; then
	(cd "$BR" && OUT="$GEN" TGR_REGION=usa python3 ports/tgrally/tools/globals.py)
fi
[ -f "$GEN/tgr_syms.c" ] && [ -f "$GEN/arena.s" ] && [ -f "$GEN/tgr_region.h" ] \
	|| { echo "build: globals.py did not produce gen/ (tgr_syms.c, arena.s, tgr_region.h)" >&2; exit 1; }
# Game data: romdata.bin beside the future .xex (ROMDATA=file, see README).
[ -f "$WORK/game/romdata.bin" ] || {
	echo "build: no $WORK/game/romdata.bin — run first:" >&2
	echo "  platform/xbox360/make-game-data.sh \"Top Gear Rally (USA).z64\" \"$WORK/game\"" >&2
	exit 1; }
# SDL2 (sdl2-compat over SDL-xenon) for controllers and sound. Only the SDL2
# part: the dkr360 deps/build-all.sh cannot be reused here — it applies an
# ImGui patch from $BS/libultraship/ and brally has no libultraship/, so it
# fails. The tgr360 CMake links only libSDL2.a + libSDL3X.a, so deps/build-sdl2.sh
# (same SDL2 commands, same pinned sdl2-compat commit) is all this needs.
if [ ! -f "$WORK/sysroot/lib/libSDL2.a" ]; then
	DKR360="${DKR360:-$HOME/Diddy-Kong-Racing-Xbox-360}"
	[ -f "$DKR360/platform/xbox360/deps/patches/sdl2-compat-xsdk.patch" ] || {
		echo "build: no dkr360 SDL2 patch at $DKR360/platform/xbox360/deps" >&2; exit 1; }
	XSDK_HOME="$XSDK_HOME" WORK="$WORK" DKR360="$DKR360" bash "$HERE/deps/build-sdl2.sh"
fi
export HOME="$XSDK_HOME" XSDK_SYSROOT="$WORK/sysroot"
cmake -S "$HERE/project" -B "$WORK/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/tgr-xsdk.cmake" -DBRALLY_DIR="$BR" -DBRALLY_GEN="$GEN" \
	-DTGR360_GAME_DIR="$WORK/game" >"$WORK/configure.log"
cmake --build "$WORK/build" -j "$JOBS" ${KEEP_GOING:+-- -k 0}
ls -la "$WORK/build/tgr360.xex"
