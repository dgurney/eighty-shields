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

bool zoomed(rc::Cpu& c) { return static_cast<uint8_t>(the_map(c).zoomed(c)) != 0; }

// The zoom's tile, in pixels: 0x80 wide and 0x40 high, half as much zoomed
// out.
int32_t tile_width(rc::Cpu& c) { return zoomed(c) ? 0x40 : 0x80; }
int32_t tile_height(rc::Cpu& c) { return zoomed(c) ? 0x20 : 0x40; }

// v brought onto a map that wraps, by one turn round it.
int32_t wrapped(int32_t v, int32_t size) { return v < 0 ? size + v : v >= size ? v - size : v; }

// C's / 2, which rounds towards zero, as the original's cdq; sub; sar does.
int32_t half(int32_t v) { return v / 2; }

} // namespace

uint8_t main_screen_tile_on_screen(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t margin_x, int32_t margin_y) {
	// Only tiles of the map's diagonal grid, whose x and y are both even or
	// both odd, are shown.
	if ((x ^ y) & 1) return 0;
	const Map map = the_map(c);
	int32_t left = direct<map::wrap_x>(c, map, self.screen_tile_left() + margin_x);
	const int32_t right = direct<map::wrap_x>(c, map, self.screen_tile_right() - margin_x);
	int32_t top = direct<map::wrap_y>(c, map, self.screen_tile_top() + margin_y);
	const int32_t bottom = direct<map::wrap_y>(c, map, self.screen_tile_bottom() - margin_y);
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

uint8_t main_screen_unit_on_screen(rc::Cpu& c, MainScreen self, Unit u, int32_t margin_x, int32_t margin_y) {
	return direct<main_screen_tile_on_screen>(c, self, u.x(), u.y(), margin_x, margin_y);
}

uint8_t main_screen_tile_from_point(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy, gaddr<int32_t> tile_x,
                                    gaddr<int32_t> tile_y) {
	const int32_t hh = half(tile_height(c)), hw = half(tile_width(c));
	const int32_t px = (self.scroll_x() + sx) * hh, py = (self.scroll_y() + sy) * hw;
	const int32_t cell = 2 * hw * hh, mid = half(cell);
	// Floor divisions of the point's two diagonals by a cell.
	int32_t a = mid - py + px;
	if (a < 0) a -= cell;
	const int32_t across = a / cell;
	int32_t b = mid + px + py;
	if (b < 0) b -= cell;
	const int32_t down = b / cell;
	const Map map = the_map(c);
	int32_t x = down + across - 1;
	if (map.wrap_flags() & Map::wraps_x) x = wrapped(x, map.width());
	deref(c, tile_x) = x;
	int32_t y = down - across - 1;
	if (map.wrap_flags() & Map::wraps_y) y = wrapped(y, map.height());
	deref(c, tile_y) = y;
	// 1 where the point is off the map.
	const int32_t tx = deref(c, tile_x);
	return !(tx >= 0 && tx < map.width() && y >= 0 && y < map.height());
}

uint8_t main_screen_show_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y) {
	const uint8_t shown = direct<main_screen_tile_on_screen>(c, self, x, y, 4, 6);
	if (!shown) {
		self.blink() = 0;
		direct<main_screen_center_on>(c, self, x, y, 0, 0, 0);
		civ3::direct<civ3::engine::game_prepare_screens>(c);
	}
	return !shown;
}

void main_screen_center_on(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t unread, int32_t force, uint8_t always) {
	// Not under the city screen of a network game, unless asked.
	if (civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, civ3::the_city_form(c).addr)) && static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) &&
	    !always)
		return;
	// A tile off the diagonal grid is taken for the one beside it.
	if ((x & 1) != (y & 1)) {
		if (x & 1) --x;
		if (y & 1) ++x;
	}
	const int32_t px = (x + 1) * half(tile_width(c));
	const int32_t py = (y + 1) * half(tile_height(c));
	const UiRect rect = screen_map_rect(c);
	const Field<int32_t> left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	direct<main_screen_scroll_to>(c, self, px - half(right - left), py - half(bottom - top), unread, static_cast<uint8_t>(force));
}

void main_screen_scroll_to(rc::Cpu& c, MainScreen self, int32_t px, int32_t py, int32_t, uint8_t force) {
	const int32_t old_x = self.scroll_x(), old_y = self.scroll_y();
	self.scroll_x() = px;
	self.scroll_y() = py;
	const Map map = the_map(c);
	const UiRect rect = screen_map_rect(c);
	const Field<int32_t> left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	// The map's size in pixels (each call of the zoom's tile asks the map).
	const int32_t map_width = half(tile_width(c)) * map.width();
	const int32_t map_height = half(tile_height(c)) * map.height();
	const int32_t view_height = bottom - top;
	// Kept on the map, but under the city screen: round it where it wraps,
	// else within half a tile of its edges (or, with the flag 4 [guess: no
	// poles], from 0 to its edge).
	if (!civ3::the_city_form(c).open()) {
		if (!(map.wrap_flags() & Map::wraps_x)) {
			const int32_t last = left - right + map_width;
			const int32_t edge = half(tile_width(c));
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
			const int32_t last = half(tile_height(c)) - view_height + map_height;
			self.scroll_y() = last < 0 || y < 0 ? 0 : y > last ? last : y;
		} else {
			const int32_t last = map_height - view_height;
			const int32_t edge = half(tile_height(c));
			self.scroll_y() = last < edge || y < edge ? edge : y > last ? last : y;
		}
	}
	if (!force && old_x == self.scroll_x() && old_y == self.scroll_y()) return;
	// The tiles shown, one more around, and the map to be drawn anew.
	const int32_t x = self.scroll_x(), y = self.scroll_y();
	const int32_t first_x = (left + x) / half(tile_width(c)) - 1;
	const int32_t last_x = (right + x) / half(tile_width(c)) + 1;
	const int32_t first_y = (top + y) / half(tile_height(c)) - 1;
	self.screen_tile_left() = first_x;
	self.screen_tile_right() = last_x;
	Animator(c, self.animator().addr).map_redraw() = 1;
	const int32_t last_y = (bottom + y) / half(tile_height(c)) + 1;
	self.screen_tile_top() = first_y;
	self.screen_tile_bottom() = last_y;
}

void main_screen_tile_size(rc::Cpu& c, MainScreen self, gaddr<int32_t> width, gaddr<int32_t> height) {
	const int32_t speed = self.scroll_speed() < 0 ? 0 : self.scroll_speed() > 2 ? 2 : self.scroll_speed().get();
	self.scroll_speed() = speed;
	// The step of a scroll by the speed: a whole tile, half or a quarter.
	const auto put = [&](gaddr<int32_t> to, int32_t full, int32_t shift) { deref(c, to) = full >> shift; };
	switch (speed) {
	case 2: put(width, tile_width(c), 0); put(height, tile_height(c), 0); return;
	case 1: put(width, tile_width(c), 1); put(height, tile_height(c), 1); return;
	default: put(width, tile_width(c), 2); put(height, tile_height(c), 2); return;
	}
}

void main_screen_skip_units(rc::Cpu& c, MainScreen, int32_t player) {
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit u = find_unit(units, id);
		if (u && u.owner() == player) civ3::direct<civ3::units::skip_turn>(c, civ3::Unit(c, u.addr));
	}
}

uint8_t main_screen_player_sits_out(rc::Cpu& c, MainScreen, int32_t player) {
	const int32_t id = civ3::player(c, u32(player)).id();
	if (!(the_game(c).human_players() & 1u << (u32(id) & 31))) return 0;
	if (civ3::the_scenario(c).leader_count() <= 0 || civ3::the_scenario(c).first_human_player() <= -1)
		return 0;
	if (!id) return 0;
	const biq::Leader leader = civ3::the_scenario(c).leaders()[u32(id > 0 ? id - 1 : id)];
	return leader.skip_first_turn() > the_game(c).turn();
}

void main_screen_reset_units(rc::Cpu& c, MainScreen self) {
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id)
		if (const Unit u = find_unit(units, id)) u.unknown_24c() = 0;
	self.cycle_cursor() = 0;
	// The list's nodes deleted, by their vtables' first slot.
	const UnitIdList list = self.selectable();
	for (uint32_t node = list.first(); node;) {
		const uint32_t next = UnitIdNode(c, node).next();
		UnitIdNode(c, node).delete_node(c, 1);
		node = next;
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
}

void main_screen_preferences(rc::Cpu& c, MainScreen self) {
	civ3::direct<civ3::game::preferences_run>(c, the_audio_preferences(c));
	if (self.main_gui_open()) ::civ3::Window(c, self.main_gui().addr).refresh(c);
}

// The map scrolled where the pointer is within 16 pixels of the map's edge
// on the screen, and the game's window has the focus (its instance is
// jgl's): each way by twice the tile's size over the distance to the edge
// plus one, centred anew where that moved it. The pointer's place and the
// tile's size are locals 0x1c and 0x18, 0x14 and 0x10 below the entry esp,
// as the original's.
void main_screen_edge_scroll(rc::Cpu& c, MainScreen self) {
	constexpr uint32_t depth = 0x28;
	const uint32_t window = civ3::platform_at<platform::window::focus>(c, depth);
	const uint32_t instance = civ3::platform_at<platform::window::instance>(c, depth, window);
	if (instance != engine::window_graphics(c)->instance_at(c, depth)) return;
	int32_t x = self.scroll_x(), y = self.scroll_y();
	const Frame frame(c);
	const Local<int32_t> px = frame.local<int32_t>(0x1c), py = frame.local<int32_t>(0x18);
	const Local<int32_t> width = frame.local<int32_t>(0x14), height = frame.local<int32_t>(0x10);
	const Window screen(c, self.addr);
	direct_at<engine::window_from_pointer>(c, depth, screen, px.ptr(), py.ptr());
	direct_at<engine::window_to_screen>(c, depth, screen, px.ptr(), py.ptr());
	const UiRect rect = screen_map_rect(c);
	const int32_t mx = px, my = py;
	if (mx < 0 || mx >= rect.right() - rect.left() || my < 0 || my >= rect.bottom() - rect.top()) return;
	direct_at<main_screen_tile_size>(c, depth + 4, self, width.ptr(), height.ptr());
	const int32_t w = width, h = height;
	const int32_t across = rect.right() - rect.left(), down = rect.bottom() - rect.top();
	if (mx >= 0 && mx < 0x10) x += -(w / (mx + 1)) * 2;
	if (mx >= across - 0x10 && mx < across) x += w / (across - mx) * 2;
	if (my >= 0 && my < 0x10) y += -(h / (my + 1)) * 2;
	if (my >= down - 0x10 && my < down) y += h / (down - my) * 2;
	if (x != self.scroll_x() || y != self.scroll_y()) direct_at<main_screen_scroll_to>(c, depth, self, x, y, 1, 0);
}

// The input timer's tick, while a game runs, is not quitting and is no
// network game: with the turn waiting for a person's orders and no unit
// selected or modal window open, the selected unit's blink flipped and the
// main interface refreshed each half second of the performance counter
// (input_tick_now, input_blink_since); then the sound stopped [guess: an
// ended one released], the animations run and, as the turn waits with no
// modal window, the map scrolled at its edges. The counter's frequency is a
// local 8 below the entry esp, as the original's.
namespace {

// The selected unit's blink flipped and the main interface refreshed where
// half a second of the performance counter has passed since its last flip
// (input_tick_now, input_blink_since), the counter's frequency at
// `frequency`.
void blink_tick(rc::Cpu& c, uint32_t depth, Local<int64_t> frequency, uint32_t main_gui) {
	const int64_t since = input_clock_now(c) - input_last_blink(c);
	const double elapsed = static_cast<double>(since) / static_cast<double>(frequency.get());
	const double half = static_cast<double>(::civ3::source_literals::float_half.get());
	// fcom sets C0 for < or unordered (NaN), so !(sw & 0x0100) is >=.
	if (elapsed >= half) {
		::civ3::Window(c, main_gui).refresh_at(c, depth);
		const MainScreen screen = the_main_screen(c);
		screen.blink() = screen.blink() == 0;
		civ3::platform_at<platform::timer::counter>(c, depth, input_last_blink(c).addr);
	}
}

bool modal_open(const rc::Cpu& c) { return engine::window_system(c).modal_count() != 0; }

} // namespace

void input_tick(rc::Cpu& c) {
	constexpr uint32_t depth = 0x14;
	if (no_game_running(c) || civ3::quit_game(c).get()) return;
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth - 4)) return;
	const Local<int64_t> frequency = Frame(c).local<int64_t>(8);
	civ3::platform_at<platform::timer::frequency>(c, depth, frequency.addr);
	civ3::platform_at<platform::timer::counter>(c, depth, input_clock_now(c).addr);
	const auto waiting = [&] { return net::net_globals::turn_waiting(c) && !modal_open(c); };
	if (waiting() && !civ3::the_main_screen(c).current_unit().get()) blink_tick(c, depth, frequency, civ3::the_main_gui(c).addr);
	civ3::direct_at<civ3::game::sound_stop>(c, depth);
	civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
	if (waiting()) direct_at<main_screen_edge_scroll>(c, depth - 4, the_main_screen(c));
}

void main_screen_mp_tick(rc::Cpu& c, MainScreen self) {
	// The counter's frequency is a local 8 below the entry esp, as the
	// original's (0x004dd743), the calls under it.
	constexpr uint32_t depth = 0x18;
	const Local<int64_t> frequency = Frame(c).local<int64_t>(8);
	civ3::platform_at<platform::timer::frequency>(c, depth, frequency.addr);
	civ3::platform_at<platform::timer::counter>(c, depth, input_clock_now(c).addr);
	if (self.turn_waiting() && !self.current_unit() && !modal_open(c))
		blink_tick(c, depth, frequency, self.main_gui().addr);
	civ3::direct_at<civ3::game::sound_stop>(c, depth);
	civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::Animator(c, self.animator().addr));
}

void input_pause(rc::Cpu& c) { civ3::direct<civ3::engine::timer_reset>(c,
	input_timer(c)); }
// The input timer started again: input_tick each 0x42 milliseconds (its
// user 1, its delay 0x42).
void input_resume(rc::Cpu& c) {
	civ3::direct_at<civ3::engine::timer_set>(c, 0, input_timer(c),
		civ3::TimerCallback(code_of<&input_tick>().addr), 1, 0x42, 0x42);
}

// The main screen left for the menu: its modes cancelled, and back to the
// menu where the game is quitting. Returns what the original leaves: the
// quit's flag.
uint32_t main_screen_leave(rc::Cpu& c, MainScreen self) {
	direct<main_screen_cancel>(c, self);
	const uint32_t quitting = civ3::quit_game(c).get();
	if (quitting) net::net_globals::back_to_menu(c) = 1;
	return quitting;
}

// The map view to be drawn anew (its flags' bit 0).
void request_redraw(rc::Cpu& c) { the_main_screen(c).map_view_flags() |= 1; }

void main_screen_destroy(rc::Cpu& c) { civ3::direct<civ3::ui::main_screen_destruct>(c, civ3::the_main_screen(c).addr); }

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_tile_on_screen, civ3::ui::main_screen_tile_on_screen);
CIV3_ADAPTER(main_screen_unit_on_screen, civ3::ui::main_screen_unit_on_screen);
CIV3_ADAPTER(main_screen_tile_from_point, civ3::ui::main_screen_tile_from_point);
CIV3_ADAPTER(main_screen_show_tile, civ3::ui::main_screen_show_tile);
CIV3_ADAPTER(main_screen_center_on, civ3::ui::main_screen_center_on);
CIV3_ADAPTER(main_screen_scroll_to, civ3::ui::main_screen_scroll_to);
CIV3_ADAPTER(main_screen_tile_size, civ3::ui::main_screen_tile_size);
CIV3_ADAPTER(main_screen_skip_units, civ3::ui::main_screen_skip_units);
CIV3_ADAPTER(main_screen_player_sits_out, civ3::ui::main_screen_player_sits_out);
CIV3_ADAPTER(main_screen_reset_units, civ3::ui::main_screen_reset_units);
CIV3_ADAPTER(main_screen_preferences, civ3::ui::main_screen_preferences);
CIV3_ADAPTER(main_screen_edge_scroll, civ3::ui::main_screen_edge_scroll);
CIV3_ADAPTER(input_tick, civ3::ui::input_tick);
CIV3_ADAPTER(main_screen_mp_tick, civ3::ui::main_screen_mp_tick);
CIV3_ADAPTER(input_pause, civ3::ui::input_pause);
CIV3_ADAPTER(input_resume, civ3::ui::input_resume);
CIV3_ADAPTER(main_screen_leave, civ3::ui::main_screen_leave);
CIV3_ADAPTER(request_redraw, civ3::ui::request_redraw);
CIV3_ADAPTER(main_screen_destroy, civ3::ui::main_screen_destroy);
