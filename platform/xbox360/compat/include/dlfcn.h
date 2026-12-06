/* Minimal dlfcn.h for the Xbox 360 build: xsdk's newlib has no dlopen.
   Nothing in the TGR port loads libraries at run time; this only exists so
   headers that mention dlopen still compile. Any actual call fails. */
#ifndef TGR_XSDK_DLFCN_H
#define TGR_XSDK_DLFCN_H
#ifdef __cplusplus
extern "C" {
#endif
#define RTLD_LAZY 1
#define RTLD_NOW 2
static inline void *dlopen(const char *path, int mode) { (void)path; (void)mode; return 0; }
static inline void *dlsym(void *handle, const char *name) { (void)handle; (void)name; return 0; }
static inline int dlclose(void *handle) { (void)handle; return -1; }
static inline const char *dlerror(void) { return "dlopen is not available on the Xbox 360"; }
#ifdef __cplusplus
}
#endif
#endif
