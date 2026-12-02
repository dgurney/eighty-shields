// The debug overlay (egui): windows over the presented game, toggled
// with the key left of 1 (` on US keyboards, § on Nordic ones), for looking
// at the presenter, the game's heap and debug mode, and the log while it runs.
//
// It lives in the presentation: the presenters draw it after the game's
// screen, on the game's thread, where reading guest memory races nothing.
// It reads; the one thing it writes is the game's own debug mode, and not in
// deterministic mode. It takes input only from the host's devices, never the
// script's, and in deterministic mode keeps all of the host's input while it
// is open, so a scripted session plays the same game with it open or not.
// Screenshots (`shot`, F12) read the game's screen and `pshot` draws without
// it, so neither shows it.
//
// Built with CIV3_DEBUG_OVERLAY (on by default, off in CIV3_RELEASE builds);
// without it set_game_probe is a no-op.
#pragma once

#include <cstdint>

namespace platform::host::overlay {

// What the game's side (civ3/state/debug_probe.cpp, which knows the typed
// views) tells the overlay.
struct GameInfo {
	int32_t turn;
	uint32_t debug_bits;
};
struct GameProbe {
	void (*read)(GameInfo& out);
	void (*set_debug_mode)(bool on); // bits 4 and 8, as the game's toggle sets them
};

#ifdef CIV3R_DEBUG_OVERLAY

void set_game_probe(const GameProbe& probe);

#else

inline void set_game_probe(const GameProbe&) {}

#endif

} // namespace platform::host::overlay
