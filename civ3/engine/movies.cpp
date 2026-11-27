// The engine movie loop on the shared FFmpeg-backed Bink operations.
#include "civ3/engine/native/movies.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/crt/runtime.h"
#include "platform/input.h"
#include "platform/movie.h"

namespace civ3::engine {
namespace {
namespace movie = platform::movie;
CIV3_GLOBAL(key_swallowed, key_swallowed, uint8_t);
}

MoviePlayer movie_player_construct(MoviePlayer player) {
	player.vtable() = CIV3_VTABLE(movie_player_vtable);
	player.native().playback = nullptr;
	player.window() = 0;
	return player;
}

MoviePlayer movie_player_delete(MoviePlayer player, uint32_t flags) {
	movie_player_destruct(player);
	if (flags & 1) crt::operator_delete(player.ptr());
	return player;
}

void movie_player_destruct(MoviePlayer player) {
	player.vtable() = CIV3_VTABLE(movie_player_vtable);
	movie::close(player.native().playback);
	player.native().playback = nullptr;
}

uint32_t movie_player_play(MoviePlayer player, gaddr<const char> path, int32_t x, int32_t y, gaddr<void>) {
	if (!player.window()) return 7;
	player.native().playback = movie::open(civ3::host_text(path), player.window(), x, y);
	if (!player.native().playback) return 1;
	key_swallowed() = 1;
	platform::input::show_cursor(false);
	for (;;) {
		while (movie::waiting(*player.native().playback)) {
			pump_keyboard();
			pump_mouse();
		}
		if (!key_swallowed()) break;
		if (!(movie_player_frame(player) & 0xff)) break;
	}
	platform::input::show_cursor(true);
	return 0;
}

uint32_t movie_player_frame(MoviePlayer player) {
	return movie::frame(*player.native().playback);
}
} // namespace civ3::engine

