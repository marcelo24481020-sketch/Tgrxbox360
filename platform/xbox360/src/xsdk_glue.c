#ifdef __XSDK__
/* xsdk_glue.c: what the Xbox 360 build needs around the game. Adapted from
 * dkr360's xsdk_glue.c (after oot360's MemTrace.c): memory and phase logging
 * the Xenos backend calls, 4 MB stacks for every thread, and the heap's span
 * so pointers into it can be told from N64 segment addresses.
 *
 * The link wraps malloc, calloc, realloc, memalign and pthread_create
 * (CMakeLists.txt, -Wl,--wrap=...). */
#include <malloc.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <xsdk/kernel.h>
#include <xsdk/log.h>

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *ptr, size_t size);
void *__real_memalign(size_t align, size_t size);
int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg);

#define TGR360_BIG_ALLOCATION (4u << 20)

static int sInTrace;

void Tgr360_LogMemory(const char *where)
{
	MM_QUERY_STATISTICS_RESULT st = { .size = sizeof(st) };
	struct mallinfo mi;
	if (sInTrace)
		return;
	sInTrace = 1;
	mi = mallinfo();
	if (NT_SUCCESS(MmQueryStatistics(&st))) {
		xsdk_log_write("mem: %s: free %u KB, image %u KB, heap pages %u KB, physical %u KB; malloc arena %u KB, in use "
			       "%u KB",
			       where, (unsigned)(st.title.available_pages * 4), (unsigned)(st.title.image_pages * 4),
			       (unsigned)(st.title.heap_pages * 4), (unsigned)(st.title.physical_pages * 4),
			       (unsigned)(mi.arena >> 10), (unsigned)(mi.uordblks >> 10));
	}
	sInTrace = 0;
}

/* The heap's span as malloc has handed it out, so pointers into it can be
 * told from N64 addresses (the TGR arena is its own buffer, but the game
 * also keeps native pointers beside original addresses). The bounds only
 * move outwards, by compare-and-swap. */
static uintptr_t sHeapLow = UINTPTR_MAX;
static uintptr_t sHeapHigh = 0;

static void NoteHeap(void *p, size_t size)
{
	uintptr_t lo = (uintptr_t)p, hi = lo + size;
	uintptr_t old;
	do {
		old = sHeapLow;
		if (lo >= old)
			break;
	} while (!__sync_bool_compare_and_swap(&sHeapLow, old, lo));
	do {
		old = sHeapHigh;
		if (hi <= old)
			break;
	} while (!__sync_bool_compare_and_swap(&sHeapHigh, old, hi));
}

int Tgr360_PtrInHeap(const void *p)
{
	uintptr_t a = (uintptr_t)p;
	return a >= sHeapLow && a < sHeapHigh;
}

void *__wrap_malloc(size_t size)
{
	void *r = __real_malloc(size);
	if (r)
		NoteHeap(r, size);
	return r;
}

void *__wrap_calloc(size_t count, size_t size)
{
	void *r = __real_calloc(count, size);
	if (r)
		NoteHeap(r, count * size);
	return r;
}

void *__wrap_realloc(void *ptr, size_t size)
{
	void *r = __real_realloc(ptr, size);
	if (r)
		NoteHeap(r, size);
	return r;
}

void *__wrap_memalign(size_t align, size_t size)
{
	void *r = __real_memalign(align, size);
	if (r)
		NoteHeap(r, size);
	return r;
}

/* Every thread gets a 4 MB stack unless the caller asked for more (the
 * game's own thread asks for 16 MB in tgr360_main.c). */
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg)
{
	pthread_attr_t a;
	const pthread_attr_t *use = attr;
	if (attr == NULL) {
		pthread_attr_init(&a);
		pthread_attr_setstacksize(&a, 4u << 20);
		use = &a;
	}
	int r = __real_pthread_create(thread, use, start, arg);
	if (attr == NULL)
		pthread_attr_destroy(&a);
	return r;
}
#endif
