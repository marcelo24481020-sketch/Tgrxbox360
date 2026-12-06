/* tgr360_prof.c: the slots' totals, logged every 5 s. Adapted from
 * dkr360_prof.c (same shape, TGR slots). */
#include <stdio.h>
#include <string.h>
#include <xsdk/log.h>

#include "tgr360_prof.h"

static unsigned long long s_tot[TGR360_PROF_COUNT];
static unsigned long long s_last;
static const char *const k_names[TGR360_PROF_COUNT] = {
	"rcp", "endframe", "audio", "texture", "gpuwait", "menu",
	"tick", "flush", "bind", "present",
};

void tgr360_prof_add(int slot, unsigned long long ticks)
{
	if (slot >= 0 && slot < TGR360_PROF_COUNT)
		s_tot[slot] += ticks;
}

void tgr360_prof_frame(void)
{
	unsigned long long now = tgr360_tb();
	unsigned long long elapsed = now - s_last;
	/* 5 s in timebase ticks. */
	if (elapsed < 5ull * TGR360_TB_HZ)
		return;
	s_last = now;
	char buf[512];
	int n = 0;
	n += snprintf(buf + n, sizeof buf - (size_t)n, "tgr360 prof (ms/s):");
	for (int i = 0; i < TGR360_PROF_COUNT; i++) {
		unsigned long long ms = s_tot[i] * 1000ull / TGR360_TB_HZ;
		if (ms)
			n += snprintf(buf + n, sizeof buf - (size_t)n, " %s %llu", k_names[i], ms);
		s_tot[i] = 0;
	}
	xsdk_log_write("%s", buf);
}
