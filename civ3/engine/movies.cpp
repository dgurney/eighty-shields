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
	player.movie() = nullptr;
	player.buffer() = nullptr;
	player.window() = 0;
	player.x() = 0;
	player.y() = 0;
	player.unused18() = 0;
	return player;
}

MoviePlayer movie_player_delete(rc::Cpu& c, MoviePlayer player, uint32_t flags) {
	direct<movie_player_destruct>(c, player);
	if (flags & 1) direct<crt::operator_delete>(c, player.ptr());
	return player;
}

void movie_player_destruct(rc::Cpu& c, MoviePlayer player) {
	player.vtable() = CIV3_VTABLE(movie_player_vtable);
	if (player.movie()) movie::close(c, civ3::to_platform(player.movie().get()));
	if (player.buffer()) movie::buffer_close(c, civ3::to_platform(player.buffer().get()));
	player.movie() = nullptr;
	player.buffer() = nullptr;
}

uint32_t movie_player_play(rc::Cpu& c, MoviePlayer player, gaddr<const char> path, int32_t x, int32_t y,
                           gaddr<void> sound) {
	if (!player.window()) return 7;
	if (sound) movie::use_direct_sound(c, civ3::to_platform(sound));
	movie::io_size(c, 10240000);
	player.movie().set(civ3::from_platform<civ3::gaddr<civ3::MovieInfo>>(movie::open(c, civ3::to_platform(path), 0x1000000)));
	if (!player.movie() || player.movie()->read_error()) return 1;
	player.buffer().set(civ3::from_platform<civ3::gaddr<civ3::MovieBuffer>>(
		movie::buffer_open(c, player.window(), player.movie()->width(), player.movie()->height(), 0)));
	if (!player.buffer()) return 1;
	player.x() = x;
	player.y() = y;
	movie::buffer_offset(c, civ3::to_platform(player.buffer().get()), x, y);
	key_swallowed(c) = 1;
	platform::input::show_cursor(c, false);
	for (;;) {
		while (movie::wait(c, civ3::to_platform(player.movie().get()))) {
			direct<pump_keyboard>(c);
			direct<pump_mouse>(c);
		}
		if (!key_swallowed(c)) break;
		if (!(direct<movie_player_frame>(c, player) & 0xff)) break;
	}
	platform::input::show_cursor(c, true);
	return 0;
}

uint32_t movie_player_frame(rc::Cpu& c, MoviePlayer player) {
	movie::decode(c, civ3::to_platform(player.movie().get()));
	if (movie::buffer_lock(c, civ3::to_platform(player.buffer().get()))) {
		const MovieBuffer buffer = *player.buffer();
		movie::copy(c, civ3::to_platform(player.movie().get()), civ3::to_platform(buffer.pixels().get()), buffer.pitch(), buffer.height(), 0, 0, buffer.format());
		movie::buffer_unlock(c, civ3::to_platform(player.buffer().get()));
	}
	const uint32_t count = movie::rectangles(c, civ3::to_platform(player.movie().get()), player.buffer()->format());
	movie::buffer_blit(c, civ3::to_platform(player.buffer().get()), civ3::to_platform(player.movie()->rectangles().ptr()), count);
	if (player.movie()->frame_number() == player.movie()->frames()) return 0;
	movie::next(c, civ3::to_platform(player.movie().get()));
	return 1;
}
} // namespace civ3::engine

CIV3_ADAPTER(movie_player_construct, civ3::engine::movie_player_construct);
CIV3_ADAPTER(movie_player_delete, civ3::engine::movie_player_delete);
CIV3_ADAPTER(movie_player_destruct, civ3::engine::movie_player_destruct);
CIV3_ADAPTER(movie_player_play, civ3::engine::movie_player_play);
CIV3_ADAPTER(movie_player_frame, civ3::engine::movie_player_frame);
