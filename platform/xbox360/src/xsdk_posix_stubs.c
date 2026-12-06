/* xsdk_posix_stubs.c: POSIX calls newlib declares nowhere (see
 * compat/include/tgr_xsdk_prelude.h). No links on the console, so lstat is
 * stat; utime does nothing. Adapted from dkr360. */
#include <sys/stat.h>
#include <sys/types.h>

struct utimbuf;

int lstat(const char *path, struct stat *st)
{
	return stat(path, st);
}

int utime(const char *path, const struct utimbuf *times)
{
	(void)path;
	(void)times;
	return 0;
}
