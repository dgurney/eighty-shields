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

MoviePlayer movie_player_construct(rc::Cpu&, MoviePlayer player) {
	player.vtable() = CIV3_VTABLE(movie_player_vtable);
	player.native().playback = nullptr;
	player.window() = 0;
	return player;
}

MoviePlayer movie_player_delete(rc::Cpu& c, MoviePlayer player, uint32_t flags) {
	direct<movie_player_destruct>(c, player);
	if (flags & 1) direct<crt::operator_delete>(c, player.ptr());
	return player;
}

void movie_player_destruct(rc::Cpu&, MoviePlayer player) {
	player.vtable() = CIV3_VTABLE(movie_player_vtable);
	movie::close(player.native().playback);
	player.native().playback = nullptr;
}

uint32_t movie_player_play(rc::Cpu& c, MoviePlayer player, gaddr<const char> path, int32_t x, int32_t y,
                           gaddr<void>) {
	if (!player.window()) return 7;
	player.native().playback = movie::open(civ3::host_text(c, path), player.window(), x, y);
	if (!player.native().playback) return 1;
	key_swallowed(c) = 1;
	platform::input::show_cursor(c, false);
	for (;;) {
		while (movie::waiting(*player.native().playback)) {
			direct<pump_keyboard>(c);
			direct<pump_mouse>(c);
		}
		if (!key_swallowed(c)) break;
		if (!(direct<movie_player_frame>(c, player) & 0xff)) break;
	}
	platform::input::show_cursor(c, true);
	return 0;
}

uint32_t movie_player_frame(rc::Cpu&, MoviePlayer player) {
	return movie::frame(*player.native().playback);
}
} // namespace civ3::engine

CIV3_ADAPTER(movie_player_construct, civ3::engine::movie_player_construct);
CIV3_ADAPTER(movie_player_delete, civ3::engine::movie_player_delete);
CIV3_ADAPTER(movie_player_destruct, civ3::engine::movie_player_destruct);
CIV3_ADAPTER(movie_player_play, civ3::engine::movie_player_play);
CIV3_ADAPTER(movie_player_frame, civ3::engine::movie_player_frame);
