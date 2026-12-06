// tgr360_menu.cpp — STUB MÍNIMO (v0).
//
// Deliberately NOT the dkr360_menu.cpp (1,211 lines of ImGui over Golden
// Balloon's settings). The direction for the skeleton is: only what makes
// the game run. A console menu is an extra — it comes after the game opens,
// draws and plays.
//
// What this file provides so the rest links:
//   tgr360_settings_load() — no-op (no console.ini yet)
//   tgr360_menu_render()   — no-op (called at the end of each frame)
//   tgr360_menu_wants_input() — always 0 (the game always keeps the pads)
//
// TODO (after the game runs): a real menu in the dkr360_menu.cpp shape —
// Back opens/closes, D-pad + A/B, tabs Video/Audio/Game — but over the TGR
// settings (which live in the game's own options, not in a video.ini like
// Golden Balloon's), with Back+Start to quit.

#include <cstdint>

extern "C" {

void tgr360_settings_load(void)
{
	/* v0: nothing to load. */
}

void tgr360_menu_render(void)
{
	/* v0: no menu. */
}

int tgr360_menu_wants_input(void)
{
	return 0;
}

} // extern "C"
