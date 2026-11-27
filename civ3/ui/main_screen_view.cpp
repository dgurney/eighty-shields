// The main screen's view of the map (civ3/include/civ3/ui/main_screen.h):
// which tiles it shows, the tile under a point, the size of a tile at the
// zoom, its centring on a tile; and its small helpers of the turn.

#include "civ3/ui/city_form.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(screen_map_rect, map_screen_rect, UiRect);
CIV3_GLOBAL(input_clock_now, input_tick_now, int64_t);
CIV3_GLOBAL(input_last_blink, input_blink_since, int64_t);
CIV3_GLOBAL(input_timer, input_timer, EngineTimer);
CIV3_GLOBAL(no_game_running, no_game_running, uint32_t);
CIV3_GLOBAL(the_audio_preferences, preferences_screen, AudioPreferences);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool zoomed() { return static_cast<uint8_t>(the_map().zoomed()) != 0; }

// The zoom's tile, in pixels: 0x80 wide and 0x40 high, half as much zoomed
// out.
int32_t tile_width() { return zoomed() ? 0x40 : 0x80; }
int32_t tile_height() { return zoomed() ? 0x20 : 0x40; }

// v brought onto a map that wraps, by one turn round it.
int32_t wrapped(int32_t v, int32_t size) { return v < 0 ? size + v : v >= size ? v - size : v; }

// C's / 2, which rounds towards zero, as the original's cdq; sub; sar does.
int32_t half(int32_t v) { return v / 2; }

} // namespace

uint8_t main_screen_tile_on_screen(MainScreen self, int32_t x, int32_t y, int32_t margin_x, int32_t margin_y) {
	// Only tiles of the map's diagonal grid, whose x and y are both even or
	// both odd, are shown.
	if ((x ^ y) & 1) return 0;
	const Map map = the_map();
	int32_t left = map::wrap_x(map, self.screen_tile_left() + margin_x);
	const int32_t right = map::wrap_x(map, self.screen_tile_right() - margin_x);
	int32_t top = map::wrap_y(map, self.screen_tile_top() + margin_y);
	const int32_t bottom = map::wrap_y(map, self.screen_tile_bottom() - margin_y);
	const uint32_t wraps = map.wrap_flags();
	const int32_t width = map.width(), height = map.height();
	// Where the shown tiles run across the map's edge, a tile past it is
	// counted from the edge, as the left or top one is.
	const auto across = [](bool wrap, int32_t& first, int32_t last, int32_t v, int32_t size) {
		const int32_t start = wrap ? wrapped(first, size) : first;
		if (start <= last) return v;
		if (v > start && v < size) v -= size;
		if (first > 0) first -= size;
		return v;
	};
	const int32_t tx = across(wraps & Map::wraps_x, left, right, x, width);
	const int32_t ty = across(wraps & Map::wraps_y, top, bottom, y, height);
	return tx > left && tx < right && ty > top && ty < bottom;
}

uint8_t main_screen_unit_on_screen(MainScreen self, Unit u, int32_t margin_x, int32_t margin_y) {
	return main_screen_tile_on_screen(self, u.x(), u.y(), margin_x, margin_y);
}

uint8_t main_screen_tile_from_point(MainScreen self, int32_t sx, int32_t sy, gaddr<int32_t> tile_x, gaddr<int32_t> tile_y) {
	const int32_t hh = half(tile_height()), hw = half(tile_width());
	const int32_t px = (self.scroll_x() + sx) * hh, py = (self.scroll_y() + sy) * hw;
	const int32_t cell = 2 * hw * hh, mid = half(cell);
	// Floor divisions of the point's two diagonals by a cell.
	int32_t a = mid - py + px;
	if (a < 0) a -= cell;
	const int32_t across = a / cell;
	int32_t b = mid + px + py;
	if (b < 0) b -= cell;
	const int32_t down = b / cell;
	const Map map = the_map();
	int32_t x = down + across - 1;
	if (map.wrap_flags() & Map::wraps_x) x = wrapped(x, map.width());
	deref(tile_x) = x;
	int32_t y = down - across - 1;
	if (map.wrap_flags() & Map::wraps_y) y = wrapped(y, map.height());
	deref(tile_y) = y;
	// 1 where the point is off the map.
	const int32_t tx = deref(tile_x);
	return !(tx >= 0 && tx < map.width() && y >= 0 && y < map.height());
}

uint8_t main_screen_show_tile(MainScreen self, int32_t x, int32_t y) {
	const uint8_t shown = main_screen_tile_on_screen(self, x, y, 4, 6);
	if (!shown) {
		self.blink() = 0;
		main_screen_center_on(self, x, y, 0, 0, 0);
		civ3::engine::game_prepare_screens();
	}
	return !shown;
}

void main_screen_center_on(MainScreen self, int32_t x, int32_t y, int32_t unread, int32_t force, uint8_t always) {
	// Not under the city screen of a network game, unless asked.
	if (civ3::engine::window_shown(civ3::the_city_form().as<civ3::Window>()) && static_cast<uint8_t>(civ3::net::is_multiplayer()) &&
	    !always)
		return;
	// A tile off the diagonal grid is taken for the one beside it.
	if ((x & 1) != (y & 1)) {
		if (x & 1) --x;
		if (y & 1) ++x;
	}
	const int32_t px = (x + 1) * half(tile_width());
	const int32_t py = (y + 1) * half(tile_height());
	const UiRect rect = screen_map_rect();
	const Field<int32_t> left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	main_screen_scroll_to(self, px - half(right - left), py - half(bottom - top), unread, static_cast<uint8_t>(force));
}

void main_screen_scroll_to(MainScreen self, int32_t px, int32_t py, int32_t, uint8_t force) {
	const int32_t old_x = self.scroll_x(), old_y = self.scroll_y();
	self.scroll_x() = px;
	self.scroll_y() = py;
	const Map map = the_map();
	const UiRect rect = screen_map_rect();
	const Field<int32_t> left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	// The map's size in pixels (each call of the zoom's tile asks the map).
	const int32_t map_width = half(tile_width()) * map.width();
	const int32_t map_height = half(tile_height()) * map.height();
	const int32_t view_height = bottom - top;
	// Kept on the map, but under the city screen: round it where it wraps,
	// else within half a tile of its edges (or, with the flag 4 [guess: no
	// poles], from 0 to its edge).
	if (!civ3::the_city_form().open()) {
		if (!(map.wrap_flags() & Map::wraps_x)) {
			const int32_t last = left - right + map_width;
			const int32_t edge = half(tile_width());
			const int32_t x = self.scroll_x();
			self.scroll_x() = last < edge || x < edge ? edge : x > last ? last : x;
		} else if (self.scroll_x() < 0) {
			self.scroll_x() += map_width;
		} else if (self.scroll_x() > map_width) {
			self.scroll_x() -= map_width;
		}
		const uint32_t wraps = map.wrap_flags();
		const int32_t y = self.scroll_y();
		if (wraps & Map::wraps_y) {
			if (y < 0)
				self.scroll_y() = y + map_height;
			else if (y > map_height)
				self.scroll_y() = y - map_height;
		} else if (wraps & 4) {
			const int32_t last = half(tile_height()) - view_height + map_height;
			self.scroll_y() = last < 0 || y < 0 ? 0 : y > last ? last : y;
		} else {
			const int32_t last = map_height - view_height;
			const int32_t edge = half(tile_height());
			self.scroll_y() = last < edge || y < edge ? edge : y > last ? last : y;
		}
	}
	if (!force && old_x == self.scroll_x() && old_y == self.scroll_y()) return;
	// The tiles shown, one more around, and the map to be drawn anew.
	const int32_t x = self.scroll_x(), y = self.scroll_y();
	const int32_t first_x = (left + x) / half(tile_width()) - 1;
	const int32_t last_x = (right + x) / half(tile_width()) + 1;
	const int32_t first_y = (top + y) / half(tile_height()) - 1;
	self.screen_tile_left() = first_x;
	self.screen_tile_right() = last_x;
	civ3::cast<Animator>(self.animator()).map_redraw() = 1;
	const int32_t last_y = (bottom + y) / half(tile_height()) + 1;
	self.screen_tile_top() = first_y;
	self.screen_tile_bottom() = last_y;
}

void main_screen_tile_size(MainScreen self, gaddr<int32_t> width, gaddr<int32_t> height) {
	const int32_t speed = self.scroll_speed() < 0 ? 0 : self.scroll_speed() > 2 ? 2 : self.scroll_speed().get();
	self.scroll_speed() = speed;
	// The step of a scroll by the speed: a whole tile, half or a quarter.
	const auto put = [&](gaddr<int32_t> to, int32_t full, int32_t shift) { deref(to) = full >> shift; };
	switch (speed) {
	case 2: put(width, tile_width(), 0); put(height, tile_height(), 0); return;
	case 1: put(width, tile_width(), 1); put(height, tile_height(), 1); return;
	default: put(width, tile_width(), 2); put(height, tile_height(), 2); return;
	}
}

void main_screen_skip_units(MainScreen, int32_t player) {
	const IdList units = the_unit_list();
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit u = find_unit(units, id);
		if (u && u.owner() == player) civ3::units::skip_turn(u);
	}
}

uint8_t main_screen_player_sits_out(MainScreen, int32_t player) {
	const int32_t id = civ3::player(u32(player)).id();
	if (!(the_game().human_players() & 1u << (u32(id) & 31))) return 0;
	if (civ3::the_scenario().leader_count() <= 0 || civ3::the_scenario().first_human_player() <= -1)
		return 0;
	if (!id) return 0;
	const biq::Leader leader = civ3::the_scenario().leaders()[u32(id > 0 ? id - 1 : id)];
	return leader.skip_first_turn() > the_game().turn();
}

void main_screen_reset_units(MainScreen self) {
	const IdList units = the_unit_list();
	for (int32_t id = 0; id <= units.last(); ++id)
		if (const Unit u = find_unit(units, id)) u.unknown_24c() = 0;
	self.cycle_cursor() = 0;
	// The list's nodes deleted, by their vtables' first slot.
	const UnitIdList list = self.selectable();
	for (UnitIdNode node = *list.first(); node;) {
		const gaddr<UnitIdNode> next = node.next();
		node.delete_node(1);
		node = UnitIdNode(next);
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
}

void main_screen_preferences(MainScreen self) {
	civ3::game::preferences_run(the_audio_preferences());
	if (self.main_gui_open()) civ3::cast<::civ3::Window>(self.main_gui()).refresh();
}

// The map scrolled where the pointer is within 16 pixels of the map's edge
// on the screen, and the game's window has the focus (its instance is
// jgl's): each way by twice the tile's size over the distance to the edge
// plus one, centred anew where that moved it. The pointer's place and the
// tile's size are locals 0x1c and 0x18, 0x14 and 0x10 below the entry esp,
// as the original's.
void main_screen_edge_scroll(MainScreen self) {
	const uint32_t window = platform::window::focus();
	const uint32_t instance = platform::window::instance(window);
	if (instance != engine::window_graphics()->instance()) return;
	int32_t x = self.scroll_x(), y = self.scroll_y();

	civ3::storage_t<int32_t> py_storage{};
	civ3::storage_t<int32_t> px_storage{};
	const Local<int32_t> px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(py_storage);
	civ3::storage_t<int32_t> height_storage{};
	civ3::storage_t<int32_t> width_storage{};
	const Local<int32_t> width = civ3::local_view<int32_t>(width_storage), height = civ3::local_view<int32_t>(height_storage);
	const Window screen = self.as<Window>();
	engine::window_from_pointer(screen, px.ptr(), py.ptr());
	engine::window_to_screen(screen, px.ptr(), py.ptr());
	const UiRect rect = screen_map_rect();
	const int32_t mx = px, my = py;
	if (mx < 0 || mx >= rect.right() - rect.left() || my < 0 || my >= rect.bottom() - rect.top()) return;
	main_screen_tile_size(self, width.ptr(), height.ptr());
	const int32_t w = width, h = height;
	const int32_t across = rect.right() - rect.left(), down = rect.bottom() - rect.top();
	if (mx >= 0 && mx < 0x10) x += -(w / (mx + 1)) * 2;
	if (mx >= across - 0x10 && mx < across) x += w / (across - mx) * 2;
	if (my >= 0 && my < 0x10) y += -(h / (my + 1)) * 2;
	if (my >= down - 0x10 && my < down) y += h / (down - my) * 2;
	if (x != self.scroll_x() || y != self.scroll_y()) main_screen_scroll_to(self, x, y, 1, 0);
}

// The input timer's tick, while a game runs, is not quitting and is no
// network game: with the turn waiting for a person's orders and no unit
// selected or modal window open, the selected unit's blink flipped and the
// main interface refreshed each half second of the performance counter
// (input_tick_now, input_blink_since); then the sound stopped [guess: an
// ended one released], the animations run and, as the turn waits with no
// modal window, the map scrolled at its edges.
namespace {

// The selected unit's blink flipped and the main interface refreshed where
// half a second of the performance counter has passed since its last flip
// (input_tick_now, input_blink_since), the counter's frequency at
// `frequency`.
void blink_tick(int64_t frequency, Window main_gui) {
	const int64_t since = input_clock_now() - input_last_blink();
	const double elapsed = static_cast<double>(since) / static_cast<double>(frequency);
	const double half = static_cast<double>(::civ3::source_literals::float_half.get());
	// fcom sets C0 for < or unordered (NaN), so !(sw & 0x0100) is >=.
	if (elapsed >= half) {
		main_gui.refresh();
		const MainScreen screen = the_main_screen();
		screen.blink() = screen.blink() == 0;
		input_last_blink() = platform::timer::counter();
	}
}

bool modal_open() { return engine::window_system().modal_count() != 0; }

} // namespace

void input_tick() {
	if (no_game_running() || civ3::quit_game().get()) return;
	if (civ3::net::is_multiplayer()) return;
	const int64_t frequency = platform::timer::frequency();
	input_clock_now() = platform::timer::counter();
	const auto waiting = [&] { return net::net_globals::turn_waiting() && !modal_open(); };
	if (waiting() && !civ3::the_main_screen().current_unit().get()) blink_tick(frequency, civ3::the_main_gui().as<Window>());
	civ3::game::sound_stop();
	civ3::ui::animator_run(civ3::the_animator());
	if (waiting()) main_screen_edge_scroll(the_main_screen());
}

void main_screen_mp_tick(MainScreen self) {
	const int64_t frequency = platform::timer::frequency();
	input_clock_now() = platform::timer::counter();
	if (self.turn_waiting() && !self.current_unit() && !modal_open())
		blink_tick(frequency, civ3::cast<Window>(self.main_gui()));
	civ3::game::sound_stop();
	civ3::ui::animator_run(civ3::cast<civ3::Animator>(self.animator()));
}

void input_pause() { civ3::engine::timer_reset(input_timer()); }
// The input timer started again: input_tick each 0x42 milliseconds (its
// user 1, its delay 0x42).
void input_resume() {
	civ3::engine::timer_set(input_timer(), civ3::timer_callback<&input_tick>(), 1, 0x42, 0x42);
}

// The main screen left for the menu: its modes cancelled, and back to the
// menu where the game is quitting. Returns what the original leaves: the
// quit's flag.
uint32_t main_screen_leave(MainScreen self) {
	main_screen_cancel(self);
	const uint32_t quitting = civ3::quit_game().get();
	if (quitting) net::net_globals::back_to_menu() = 1;
	return quitting;
}

// The map view to be drawn anew (its flags' bit 0).
void request_redraw() { the_main_screen().map_view_flags() |= 1; }

void main_screen_destroy() { civ3::ui::main_screen_destruct(civ3::the_main_screen()); }

} // namespace civ3::ui

