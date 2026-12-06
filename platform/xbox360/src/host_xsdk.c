/* host_xsdk.c: the brally host interface (ports/brally/platform/host/host.h)
 * on the Xbox 360 (xsdk + SDL-xenon).
 *
 * Modelled on host/posix (threads, files) and host/null (the minimal shape:
 * the game runs with no window, no input and no audio until each piece is
 * wired). What is real in v0: time, threads, files/dirs, window open (the
 * Xenos display), present (no-op — the renderer presents). What is wired
 * but UNTESTED on Xenon: audio (SDL2 callback) and pads (SDL2 joystick).
 * XAM fallback for pads is a TODO (DKR's platform_sdl_min.c has the pattern).
 *
 * Only POSIX + the xsdk calls the DKR port already uses (xsdk_log_write,
 * xsdk_gpu_open/present via tgr360_video_* in gfx_xenos_tgr.cpp).
 */
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <SDL.h>
#include <xsdk/log.h>

#include "host.h"

/* From gfx_xenos_tgr.cpp: the display the renderer owns. */
extern int tgr360_video_init(int *width, int *height);
extern int tgr360_video_headless(void);
extern void tgr360_video_size(int *w, int *h);

static char s_save[256];
static int s_headless;

/* ---- time ----------------------------------------------------------------- */
uint64_t host_ticks_ns(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

void host_sleep_ms(uint32_t ms)
{
	struct timespec ts = { .tv_sec = (time_t)(ms / 1000), .tv_nsec = (long)(ms % 1000) * 1000000L };
	nanosleep(&ts, NULL);
}

/* ---- threads and synchronisation (host/posix shape) ------------------------- */
struct host_mutex { pthread_mutex_t m; };
struct host_cond { pthread_cond_t c; };
struct host_thread { pthread_t t; };

host_mutex *host_mutex_new(void)
{
	host_mutex *m = malloc(sizeof *m);
	pthread_mutexattr_t a;
	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&m->m, &a);
	pthread_mutexattr_destroy(&a);
	return m;
}
void host_mutex_lock(host_mutex *m) { pthread_mutex_lock(&m->m); }
void host_mutex_unlock(host_mutex *m) { pthread_mutex_unlock(&m->m); }
void host_mutex_free(host_mutex *m)
{
	pthread_mutex_destroy(&m->m);
	free(m);
}

host_cond *host_cond_new(void)
{
	host_cond *c = malloc(sizeof *c);
	pthread_cond_init(&c->c, NULL);
	return c;
}
int host_cond_wait(host_cond *c, host_mutex *m, uint32_t timeout_ms)
{
	if (timeout_ms == 0xFFFFFFFFu)
		return pthread_cond_wait(&c->c, &m->m) == 0 ? 0 : 1;
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	ts.tv_sec += (time_t)(timeout_ms / 1000);
	ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
	if (ts.tv_nsec >= 1000000000L) {
		ts.tv_sec++;
		ts.tv_nsec -= 1000000000L;
	}
	return pthread_cond_timedwait(&c->c, &m->m, &ts) == ETIMEDOUT;
}
void host_cond_broadcast(host_cond *c) { pthread_cond_broadcast(&c->c); }
void host_cond_free(host_cond *c)
{
	pthread_cond_destroy(&c->c);
	free(c);
}

host_thread *host_thread_start(void *(*fn)(void *), void *arg)
{
	host_thread *t = malloc(sizeof *t);
	if (pthread_create(&t->t, NULL, fn, arg) != 0) {
		free(t);
		return NULL;
	}
	return t;
}
void host_thread_exit(void) { pthread_exit(NULL); }
uintptr_t host_thread_self(void) { return (uintptr_t)pthread_self(); }
void host_thread_interactive(void) { /* TODO: xsdk thread priority/affinity for the pacing thread */ }

/* ---- files ------------------------------------------------------------------ */
struct host_dir {
	DIR *d;
	char path[512];
};
host_dir *host_dir_open(const char *path)
{
	host_dir *d = malloc(sizeof *d);
	d->d = opendir(path);
	if (!d->d) {
		free(d);
		return NULL;
	}
	snprintf(d->path, sizeof d->path, "%s", path ? path : "");
	return d;
}
const char *host_dir_next(host_dir *d, int *is_dir, uint64_t *size)
{
	struct dirent *e = readdir(d->d);
	struct stat st;
	char full[1024];
	if (!e)
		return NULL;
	*is_dir = e->d_type == DT_DIR;
	*size = 0;
	/* stat the entry by its full path, not its bare name: the bare name
	 * only resolves when the process happens to sit in that directory. */
	snprintf(full, sizeof full, "%s/%s", d->path, e->d_name);
	if (stat(full, &st) == 0)
		*size = (uint64_t)st.st_size;
	return e->d_name;
}
void host_dir_close(host_dir *d)
{
	closedir(d->d);
	free(d);
}
int host_mkdir(const char *path) { return mkdir(path, 0777) == 0 || errno == EEXIST; }
int host_rename(const char *from, const char *to) { return rename(from, to) == 0; }

const char *host_game_dir(void) { return "game:\\"; }
const char *host_cd_dir(void) { return "game:\\"; }
const char *host_save_dir(void) { return s_save; }
const char *host_resource_dir(void) { return "game:\\"; }

/* ---- window and input --------------------------------------------------------- */
int host_window_open(int width, int height, const char *title)
{
	(void)width;
	(void)height;
	(void)title;
	int w = 0, h = 0;
	if (tgr360_video_init(&w, &h) != 0)
		return 0;
	s_headless = tgr360_video_headless();
	return 1;
}
void host_window_close(void) {}
int host_window_visible(void) { return !s_headless; }
void host_window_lock_aspect(int lock) { (void)lock; }
/* No keyboard on the console: the game reads pads (host_pad_read), and the
 * pause menu / Exit Game handle quitting. Sleep the wait so the main loop
 * does not spin. */
int host_poll_event(host_event *ev, uint32_t wait_ms)
{
	(void)ev;
	host_sleep_ms(wait_ms);
	return 0;
}
void host_message_box(const char *text, const char *caption)
{
	xsdk_log_write("tgr360: [%s] %s", caption ? caption : "", text ? text : "");
}
void *host_window_handle(void) { return NULL; /* the renderer owns the display */ }
void host_window_pixels(int *w, int *h) { tgr360_video_size(w, h); }
/* The renderer presents itself (rdr_presents() == 1); nothing to blit. */
void host_present(const uint32_t *argb, int w, int h)
{
	(void)argb;
	(void)w;
	(void)h;
}

/* ---- audio out ------------------------------------------------------------------ */
/* SDL2 callback (UNTESTED on Xenon): the game's out.c fills float stereo
 * frames; SDL wants AUDIO_F32SYS, which is the same layout. Buffer size is
 * a guess until the first Xenia/console log says whether it crackles. */
static host_audio_fn s_audio_fn;
static void *s_audio_user;
static SDL_AudioDeviceID s_audio_dev;

static void SDLCALL AudioCallback(void *userdata, Uint8 *stream, int len)
{
	(void)userdata;
	if (s_audio_fn)
		s_audio_fn((float *)stream, len / 8, s_audio_user);
	else
		memset(stream, 0, (size_t)len);
}

int host_audio_open(int rate, host_audio_fn fn, void *user)
{
	if (SDL_Init(SDL_INIT_AUDIO) != 0)
		return 0;
	s_audio_fn = fn;
	s_audio_user = user;
	SDL_AudioSpec want, have;
	memset(&want, 0, sizeof want);
	want.freq = rate;
	want.format = AUDIO_F32SYS;
	want.channels = 2;
	want.samples = 1024;
	want.callback = AudioCallback;
	s_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	if (s_audio_dev == 0)
		return 0;
	SDL_PauseAudioDevice(s_audio_dev, 0);
	return 1;
}
void host_audio_close(void)
{
	if (s_audio_dev) {
		SDL_CloseAudioDevice(s_audio_dev);
		s_audio_dev = 0;
	}
}

/* ---- decoded audio files: the TGR has no CD music (its music is the in-game
 * mixer), so there is nothing to decode. --------------------------------------- */
const char *host_music_dir(void) { return NULL; }
host_stream *host_stream_open(const char *path, int rate)
{
	(void)path;
	(void)rate;
	return NULL;
}
int host_stream_read(host_stream *s, float *lr, int frames)
{
	(void)s;
	(void)lr;
	(void)frames;
	return 0;
}
void host_stream_close(host_stream *s) { (void)s; }

/* ---- game controllers ------------------------------------------------------------- */
/* SDL2 joystick, XInput button layout (host.h: 0 A, 1 B, 2 X, 3 Y, 4 LB,
 * 5 RB, 6 view, 7 menu, 8 L3, 9 R3, 10 LT, 11 RT, 12-15 d-pad).
 * UNTESTED on Xenon. TODO: XAM fallback when SDL sees no pad, as the DKR
 * port does (platform_sdl_min.c). */
static SDL_Joystick *s_pad;

int host_pad_read(host_pad *p)
{
	if (!s_pad) {
		if (SDL_Init(SDL_INIT_JOYSTICK) != 0)
			return 0;
		if (SDL_NumJoysticks() < 1)
			return 0;
		s_pad = SDL_JoystickOpen(0);
		if (!s_pad)
			return 0;
	}
	SDL_JoystickUpdate();
	memset(p, 0, sizeof *p);
	p->x = SDL_JoystickGetAxis(s_pad, 0) / 32767.0f;
	p->y = SDL_JoystickGetAxis(s_pad, 1) / 32767.0f;
	if (SDL_JoystickNumAxes(s_pad) >= 4) {
		p->rx = SDL_JoystickGetAxis(s_pad, 2) / 32767.0f;
		p->ry = SDL_JoystickGetAxis(s_pad, 3) / 32767.0f;
	}
	if (SDL_JoystickNumAxes(s_pad) >= 6) {
		float lt = (SDL_JoystickGetAxis(s_pad, 4) / 32767.0f + 1.0f) * 0.5f;
		float rt = (SDL_JoystickGetAxis(s_pad, 5) / 32767.0f + 1.0f) * 0.5f;
		p->z = rt - lt;
	}
	unsigned buttons = 0;
	for (int i = 0; i < 16 && i < SDL_JoystickNumButtons(s_pad); i++) {
		if (SDL_JoystickGetButton(s_pad, i))
			buttons |= 1u << i;
	}
	p->buttons = buttons;
	int up = (buttons >> 12) & 1, right = (buttons >> 13) & 1;
	int down = (buttons >> 14) & 1, left = (buttons >> 15) & 1;
	if (up && right)
		p->pov = 4500;
	else if (right && down)
		p->pov = 13500;
	else if (down && left)
		p->pov = 22500;
	else if (left && up)
		p->pov = 31500;
	else if (up)
		p->pov = 0;
	else if (right)
		p->pov = 9000;
	else if (down)
		p->pov = 18000;
	else if (left)
		p->pov = 27000;
	else
		p->pov = -1;
	return 1;
}

/* ---- network, processes: the TGR core uses neither. ------------------------------ */
host_sock *host_udp_open(uint16_t port, uint32_t group)
{
	(void)port;
	(void)group;
	return NULL;
}
uint16_t host_udp_port(host_sock *s)
{
	(void)s;
	return 0;
}
int host_udp_send(host_sock *s, const host_addr *to, const void *p, int n)
{
	(void)s;
	(void)to;
	(void)p;
	(void)n;
	return -1;
}
int host_udp_recv(host_sock *s, host_addr *from, void *p, int cap, uint32_t wait_ms)
{
	(void)s;
	(void)from;
	(void)p;
	(void)cap;
	(void)wait_ms;
	return -1;
}
void host_udp_close(host_sock *s) { (void)s; }
intptr_t host_spawn_self(const char *const *env, const char *log)
{
	(void)env;
	(void)log;
	return 0;
}
void host_kill(intptr_t id, uint32_t grace_ms)
{
	(void)id;
	(void)grace_ms;
}

/* ---- process ---------------------------------------------------------------------- */
void host_set_app_name(const char *dir, const char *title)
{
	(void)title;
	snprintf(s_save, sizeof s_save, "game:\\%s", dir ? dir : "tgr360");
}

void host_init(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	if (!s_save[0])
		snprintf(s_save, sizeof s_save, "game:\\tgr360");
	host_mkdir("tgr360");
	host_mkdir(s_save);
}

void host_shutdown(void)
{
	host_audio_close();
	if (s_pad) {
		SDL_JoystickClose(s_pad);
		s_pad = NULL;
	}
}
