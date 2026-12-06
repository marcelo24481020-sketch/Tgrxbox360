/* tgr360: the Xbox 360's main(). Adapted from dkr360_main.c — same shape,
 * game core swapped: Golden Balloon/DKR out, brally ports/tgrally in.
 *
 * The game's own main (ports/tgrally/platform/os/main.c) is tgr_main() under
 * __XSDK__ (patches/brally-xsdk.patch, hunk 1 — the brally link.sh does the
 * same with HOST=lib). It runs on a thread with 16 MB of stack on hardware
 * thread 2: xsdk's main thread has 1 MB, and a stack overflow locks the
 * console up without a word in the log.
 *
 * Settings and saves live in game:\tgr360\ beside the .xex; the game's data
 * is game:\romdata.bin (make-game-data.sh, ROMDATA=file). No language ROMs,
 * no input scripts, no autopilot in v0 — those were DKR-specific. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <xsdk/kernel.h>
#include <xsdk/log.h>
#include <xsdk/system.h>
#include <xsdk/thread.h>

int tgr_main(int argc, char **argv);
void Tgr360_LogMemory(const char *where);
void tgr360_settings_load(void); /* tgr360_menu.cpp (stub in v0) */

static int sExitCode;

static void *GameThread(void *arg)
{
	(void)arg;
	xsdk_thread_move(2);
	static char *argv[2] = { "tgr360", NULL };
	sExitCode = tgr_main(1, argv);
	xsdk_log_write("tgr360: the game returned %d", sExitCode);
	return NULL;
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	xsdk_log_write("tgr360: Top Gear Rally (brally) for Xbox 360");
	Tgr360_LogMemory("start");
	mkdir("tgr360", 0777);
	mkdir("tgr360/saves", 0777);
	/* tgr_log() only prints when TGR_LOG is set; on the console there is
	 * no stderr to watch, so turn it on. */
	setenv("TGR_LOG", "1", 1);
	tgr360_settings_load(); /* no-op in v0: no console menu yet */
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, 16u << 20);
	pthread_t game;
	if (pthread_create(&game, &attr, GameThread, NULL) != 0) {
		xsdk_log_write("tgr360: could not start the game's thread");
		return 1;
	}
	pthread_attr_destroy(&attr);
	pthread_join(game, NULL);
	return sExitCode;
}
