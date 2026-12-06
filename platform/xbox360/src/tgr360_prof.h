/* tgr360_prof.h: a cheap profiler for the game's thread (tgr360_prof.c logs
 * it every 5 s). Adapted from dkr360_prof.h: same shape, slots renamed for
 * the TGR renderer. No REPLAY/COPY slots: the TGR has no interpolated-frame
 * replays and no arena copy (unlike Golden Balloon). */
#ifndef TGR360_PROF_H
#define TGR360_PROF_H

enum {
	TGR360_PROF_RCP,      /* rcp.c: walking the display lists */
	TGR360_PROF_ENDFRAME, /* rdr_frame_end: resolve + present */
	TGR360_PROF_AUDIO,    /* the audio callback draining the mixer */
	TGR360_PROF_TEXTURE,  /* texture uploads to Xenos */
	TGR360_PROF_GPUWAIT,  /* waiting for the GPU or a front buffer */
	TGR360_PROF_MENU,     /* the console menu (stub in v0) */
	TGR360_PROF_TICK,     /* (unused: the game's simulation is what the top-level slots leave) */
	TGR360_PROF_FLUSH,    /* inside rdr_triangles: issuing draws */
	TGR360_PROF_BIND,     /* inside rdr_triangles: texture cache lookups */
	TGR360_PROF_PRESENT,  /* inside endframe: front buffer, resolve, present */
	TGR360_PROF_COUNT
};

#ifdef __cplusplus
extern "C" {
#endif
static inline unsigned long long tgr360_tb(void)
{
	unsigned int hi, lo, hi2;
	do {
		__asm__ volatile("mftbu %0" : "=r"(hi));
		__asm__ volatile("mftb %0" : "=r"(lo));
		__asm__ volatile("mftbu %0" : "=r"(hi2));
	} while (hi != hi2);
	return ((unsigned long long)hi << 32) | lo;
}
/* TODO: confirmar a frequência do timebase do Xenon para converter ticks
 * em ms no log. DKR360_TB_HZ abaixo é o valor a verificar no primeiro log
 * do Xenia (a conversão só afeta o log, nunca o jogo). */
#define TGR360_TB_HZ 50000000ull
void tgr360_prof_add(int slot, unsigned long long ticks);
void tgr360_prof_frame(void);
#ifdef __cplusplus
}
#endif
#endif
