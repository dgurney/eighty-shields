// The engine movie loop on the shared FFmpeg-backed Bink operations.
#include "civ3/engine/movies.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/main_screen.h"
#include "platform/input.h"
#include "platform/movie.h"

namespace civ3::engine {
namespace {
namespace movie = platform::movie;
}

MoviePlayer* movie_player_construct(MoviePlayer* player) {
	new (player) civ3::MoviePlayer;
	player->playback = nullptr;
	player->window = 0;
	return player;
}

} // namespace civ3::engine

civ3::MoviePlayer* civ3::MoviePlayer::scalar_deleting_destructor(uint32_t flags) {
	MoviePlayer* player = this;
	player->destruct();
	if (flags & 1) crt::operator_delete(player);
	return player;
}

void civ3::MoviePlayer::destruct() {
	MoviePlayer* player = this;
	platform::movie::close(player->playback);
	player->playback = nullptr;
}

uint32_t civ3::MoviePlayer::play(const char* path, int32_t x, int32_t y, void*) {
	MoviePlayer* player = this;
	if (!player->window) return 7;
	player->playback = platform::movie::open(civ3::host_text(path), x, y);
	if (!player->playback) return 1;
	key_swallowed() = 1;
	platform::input::show_cursor(false);
	for (;;) {
		while (platform::movie::waiting(*player->playback)) {
			engine::pump_keyboard();
			engine::pump_mouse();
		}
		if (!key_swallowed()) break;
		if (!(player->frame() & 0xff)) break;
	}
	platform::input::show_cursor(true);
	return 0;
}

uint32_t civ3::MoviePlayer::frame() {
	MoviePlayer* player = this;
	return platform::movie::frame(*player->playback);
}

