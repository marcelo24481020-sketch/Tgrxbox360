# tgr360: Top Gear Rally (brally ports/tgrally) for the Xbox 360 with xsdk.
#
# ESQUELETO v0 — nunca configurado: não há xsdk nesta máquina. A sintaxe é
# plausível e todos os arquivos listados existem (brally) ou estão neste
# esqueleto, exceto o sysroot do xsdk e os shaders gerados.
#
#   cmake -S platform/xbox360/project -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Release \
#         -DCMAKE_TOOLCHAIN_FILE=platform/xbox360/cmake/tgr-xsdk.cmake \
#         -DBRALLY_DIR=<brally com o patch aplicado> -DBRALLY_GEN=<gen de globals.py>
#
# O núcleo do jogo vem do brally (a lista de fontes é a do link.sh dele);
# a camada 360 é src/*.c* daqui. Sem launcher, sem WebGPU/OpenGL, sem menu.
cmake_minimum_required(VERSION 3.24)
project(TGR360 VERSION 0.1.0 LANGUAGES C CXX ASM)

if(NOT XSDK)
	message(FATAL_ERROR "Configure with -DCMAKE_TOOLCHAIN_FILE=<tgr360>/platform/xbox360/cmake/tgr-xsdk.cmake")
endif()
set(BRALLY_DIR "" CACHE PATH "brally checkout, with tgr360's patch applied")
if(NOT IS_DIRECTORY "${BRALLY_DIR}/ports/tgrally")
	message(FATAL_ERROR "missing ${BRALLY_DIR}/ports/tgrally")
endif()
set(BRALLY_GEN "" CACHE PATH "brally generated files (tools/globals.py output)")
if(NOT EXISTS "${BRALLY_GEN}/tgr_syms.c")
	message(FATAL_ERROR "missing ${BRALLY_GEN}/tgr_syms.c — run build.sh first (globals.py)")
endif()
if(NOT EXISTS "${BRALLY_GEN}/tgr_region.h")
	message(FATAL_ERROR "missing ${BRALLY_GEN}/tgr_region.h — run build.sh first (globals.py)")
endif()
# The arena: tgr_rdram (8 MB) and every data symbol as an alias into it.
# Without this file the core's D_80XXXXXX names have no definition and the
# link fails with hundreds of undefined references (globals.py writes it,
# link.sh assembles it on the PC build; here CMake assembles it with the
# xsdk assembler — see LANGUAGES ASM above).
if(NOT EXISTS "${BRALLY_GEN}/arena.s")
	message(FATAL_ERROR "missing ${BRALLY_GEN}/arena.s — run build.sh first (globals.py)")
endif()
set(BRALLY "${BRALLY_DIR}")
set(TGR "${BRALLY}/ports/tgrally")
set(TGR_HOST "${BRALLY}/ports/brally/platform/host")
set(X360 "${TGR_XSDK_PLATFORM_DIR}")

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
set(GEN "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GEN}")

add_library(tgr_sysroot INTERFACE)
target_include_directories(tgr_sysroot INTERFACE "${XSDK_SYSROOT}/include" "${XSDK_SYSROOT}/include/SDL2")
target_link_libraries(tgr_sysroot INTERFACE "${XSDK_SYSROOT}/lib/libSDL2.a" "${XSDK_SYSROOT}/lib/libSDL3X.a")

# --- the game (the decompilation) ---------------------------------------------------------------
# Same set build.sh compiles: every TU under ports/tgrally/src.
# The core TUs are compiled exactly as the brally build.sh compiles them:
# TGR_CORE + tgr_os.h/tgr_core.h/tgr_libc.h/tgr_region.h forced in
# (build.sh's CFLAGS). The platform files get only what the brally link.sh
# gives them (PFLAGS: TGR_REGION_USA + tgr_region.h forced in) — they
# include what else they need themselves, and on the PC build they do NOT
# get TGR_CORE (whose tgr_libc.h renames sprintf to the game's own
# tgr_sprintf). The 360 files get none of the game's forced headers.
file(GLOB_RECURSE CORE_SOURCES "${TGR}/src/*.c")
set_source_files_properties(${CORE_SOURCES} PROPERTIES
	COMPILE_DEFINITIONS TGR_CORE
	COMPILE_OPTIONS
		"-include${TGR}/platform/include/tgr_os.h"
		"-include${TGR}/platform/include/tgr_core.h"
		"-include${TGR}/platform/include/tgr_libc.h"
		"-include${BRALLY_GEN}/tgr_region.h")

# --- the platform layer, as the brally link.sh lists it ------------------------------------------
set(PLATFORM_C_SOURCES
	"${TGR}/platform/os/addr.c" "${TGR}/platform/os/romdata.c" "${TGR}/platform/os/lift.c"
	"${TGR}/platform/os/thread.c" "${TGR}/platform/os/checkrun.c" "${TGR}/platform/os/io.c"
	"${TGR}/platform/os/si.c" "${TGR}/platform/os/main.c" "${TGR}/platform/os/trace.c"
	"${TGR}/platform/os/sha1.c"
	"${TGR}/platform/audio/mixer.c" "${TGR}/platform/audio/out.c"
	"${TGR}/platform/gfx/gfx.c" "${TGR}/platform/gfx/rcp.c"
	"${TGR}/platform/libc/xprintf.c" "${TGR}/platform/libc/bstring.c"
	"${BRALLY}/ports/brally/platform/render/brr_png.c"
	"${BRALLY_GEN}/tgr_syms.c")
set(PLATFORM_SOURCES ${PLATFORM_C_SOURCES} "${BRALLY_GEN}/arena.s")
# tgr_region.h forced in, as the link.sh PFLAGS do. The arena is assembly,
# not C: it gets no -include (gas would choke on it).
set_source_files_properties(${PLATFORM_C_SOURCES} PROPERTIES
	COMPILE_OPTIONS "-include${BRALLY_GEN}/tgr_region.h")
# main() is the app's: the 360 build owns main(), the game is tgr_main().
# (link.sh does the same with HOST=lib: -Dmain=tgr_main.)
set_source_files_properties("${TGR}/platform/os/main.c" PROPERTIES COMPILE_DEFINITIONS main=tgr_main)

# --- the Xenos renderer (rdr.h) and the 360 host -------------------------------------------------
# The shaders: rcp.vert/rcp.frag implement the RDR combiner (v0: cycle 1),
# ui.vert/ui.frag draw the overlay. No 256-variant loop: the TGR combiner is
# not the fast3d combiner, so the DKR variant scheme does not apply.
set(XENOS_SHADERS
	"${X360}/src/xenos/rcp.vert" "${X360}/src/xenos/rcp.frag"
	"${X360}/src/xenos/ui.vert" "${X360}/src/xenos/ui.frag")
set(XENOS_GLSLANG "")
if(EXISTS "${XSDK_GLSLANG}")
	set(XENOS_GLSLANG --glslang "${XSDK_GLSLANG}")
endif()
add_custom_command(OUTPUT "${GEN}/tgr360_shaders.h"
	COMMAND python3 "${XSDK_ROOT}/tools/build_shaders.py" ${XENOS_GLSLANG} --output "${GEN}/tgr360_shaders.h"
		${XENOS_SHADERS}
	DEPENDS ${XENOS_SHADERS} "${XSDK_ROOT}/tools/build_shaders.py"
	COMMENT "Compiling the Xenos shaders"
	VERBATIM)

set(X360_SOURCES
	"${X360}/src/gfx_xenos_tgr.cpp" "${X360}/src/host_xsdk.c" "${X360}/src/xsdk_glue.c"
	"${X360}/src/xsdk_posix_stubs.c" "${X360}/src/tgr360_main.c" "${X360}/src/tgr360_menu.cpp"
	"${X360}/src/tgr360_prof.c" "${GEN}/tgr360_shaders.h")

add_executable(tgr360 ${CORE_SOURCES} ${PLATFORM_SOURCES} ${X360_SOURCES})
target_include_directories(tgr360 PRIVATE
	"${GEN}" "${TGR}/include" "${TGR}/platform/include" "${TGR}/platform/os"
	"${TGR_HOST}" "${BRALLY}/ports/brally/platform/render" "${TGR}/platform/render"
	"${X360}/src")
target_compile_options(tgr360 PRIVATE
	-fno-strict-aliasing -fwrapv -fno-common -w
	$<$<COMPILE_LANGUAGE:C>:-Werror=implicit-function-declaration>
	$<$<COMPILE_LANGUAGE:C>:-Werror=int-to-pointer-cast> $<$<COMPILE_LANGUAGE:C>:-Werror=pointer-to-int-cast>
	-Werror=return-type)
target_compile_definitions(tgr360 PRIVATE
	TGR_REGION_USA=1 TGR360=1)
target_link_libraries(tgr360 PRIVATE tgr_sysroot)
target_link_options(tgr360 PRIVATE
	-Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=memalign -Wl,--wrap=pthread_create)
xsdk_add_xex(tgr360 NAME "Top Gear Rally")
