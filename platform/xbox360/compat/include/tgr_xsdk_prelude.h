/* Included before every source of the Xbox 360 build (platform/xbox360/cmake/tgr-xsdk.cmake, -include).
   Adapted from dkr360's dkr_xsdk_prelude.h.
   newlib's <sys/types.h> keeps BSD's "#define quad quad_t", which renames struct members called quad in some
   translation units and not others (oot360 found it in Ocarina of Time's collider structs). */
#ifndef TGR_XSDK_PRELUDE_H
#define TGR_XSDK_PRELUDE_H
#include <sys/types.h>
#undef quad
/* The console is big-endian like the N64. Code that swaps ROM data in place
   assuming a little-endian host must skip the swap here; the brally-xsdk
   patch keys those gates on this define (same pattern as MDKR_HOST_BIG_ENDIAN
   in the DKR port). Do NOT use it to swap anything blindly: on the Xenon the
   data is already big-endian, so a swap written for a LE host double-swaps. */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define TGR_HOST_BIG_ENDIAN 1
#endif
/* POSIX calls newlib declares nowhere (src/xsdk_posix_stubs.c): no links on the console, so lstat is stat; utime does
   nothing (miniz sets extracted files' times with it). */
#ifdef __cplusplus
extern "C" {
#endif
struct stat;
struct utimbuf;
int lstat(const char *path, struct stat *st);
int utime(const char *path, const struct utimbuf *times);
#ifdef __cplusplus
}
#endif
#endif
