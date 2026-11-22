// The main screen's view of the map (civ3/include/civ3/ui/main_screen.h):
// which tiles it shows, the tile under a point, the size of a tile at the
// zoom, its centring on a tile; and its small helpers of the turn.

#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(game_prepare_screens);
CIV3_HAND_WRITTEN(timer_reset);
CIV3_HAND_WRITTEN(timer_set);
CIV3_HAND_WRITTEN(preferences_run);
CIV3_HAND_WRITTEN(window_from_pointer);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(sound_stop);
CIV3_HAND_WRITTEN(animator_run);
CIV3_HAND_WRITTEN(unit_skip_turn);
CIV3_HAND_WRITTEN(main_screen_destruct);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool zoomed(rc::Cpu& c) { return static_cast<uint8_t>(call_virtual(c, globals::map, Map::zoomed_slot)) != 0; }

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
	Field<int32_t>(c.mem, tile_x.addr) = x;
	int32_t y = down - across - 1;
	if (map.wrap_flags() & Map::wraps_y) y = wrapped(y, map.height());
	Field<int32_t>(c.mem, tile_y.addr) = y;
	// 1 where the point is off the map.
	const int32_t tx = Field<int32_t>(c.mem, tile_x.addr);
	return !(tx >= 0 && tx < map.width() && y >= 0 && y < map.height());
}

uint8_t main_screen_show_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y) {
	const uint8_t shown = direct<main_screen_tile_on_screen>(c, self, x, y, 4, 6);
	if (!shown) {
		self.blink() = 0;
		direct<main_screen_center_on>(c, self, x, y, 0, 0, 0);
		call(c, civ3_game_prepare_screens);
	}
	return !shown;
}

void main_screen_center_on(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t unread, int32_t force, uint8_t always) {
	// Not under the city screen of a network game, unless asked.
	if (call_method(c, civ3_window_shown, globals::city_form) && static_cast<uint8_t>(call(c, civ3_is_multiplayer)) &&
	    !always)
		return;
	// A tile off the diagonal grid is taken for the one beside it.
	if ((x & 1) != (y & 1)) {
		if (x & 1) --x;
		if (y & 1) ++x;
	}
	const int32_t px = (x + 1) * half(tile_width(c));
	const int32_t py = (y + 1) * half(tile_height(c));
	const Field<int32_t> left(c.mem, globals::map_screen_rect), top(c.mem, globals::map_screen_rect + 4);
	const Field<int32_t> right(c.mem, globals::map_screen_rect + 8), bottom(c.mem, globals::map_screen_rect + 12);
	direct<main_screen_scroll_to>(c, self, px - half(right - left), py - half(bottom - top), unread, static_cast<uint8_t>(force));
}

void main_screen_scroll_to(rc::Cpu& c, MainScreen self, int32_t px, int32_t py, int32_t, uint8_t force) {
	const int32_t old_x = self.scroll_x(), old_y = self.scroll_y();
	self.scroll_x() = px;
	self.scroll_y() = py;
	const Map map = the_map(c);
	const Field<int32_t> left(c.mem, globals::map_screen_rect), top(c.mem, globals::map_screen_rect + 4);
	const Field<int32_t> right(c.mem, globals::map_screen_rect + 8), bottom(c.mem, globals::map_screen_rect + 12);
	// The map's size in pixels (each call of the zoom's tile asks the map).
	const int32_t map_width = half(tile_width(c)) * map.width();
	const int32_t map_height = half(tile_height(c)) * map.height();
	const int32_t view_height = bottom - top;
	// Kept on the map, but under the city screen: round it where it wraps,
	// else within half a tile of its edges (or, with the flag 4 [guess: no
	// poles], from 0 to its edge).
	if (!Field<uint8_t>(c.mem, globals::city_form_open)) {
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
	Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
	const int32_t last_y = (bottom + y) / half(tile_height(c)) + 1;
	self.screen_tile_top() = first_y;
	self.screen_tile_bottom() = last_y;
}

void main_screen_tile_size(rc::Cpu& c, MainScreen self, gaddr<int32_t> width, gaddr<int32_t> height) {
	const int32_t speed = self.scroll_speed() < 0 ? 0 : self.scroll_speed() > 2 ? 2 : self.scroll_speed().get();
	self.scroll_speed() = speed;
	// The step of a scroll by the speed: a whole tile, half or a quarter.
	const auto put = [&](gaddr<int32_t> to, int32_t full, int32_t shift) { Field<int32_t>(c.mem, to.addr) = full >> shift; };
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
		if (u && u.owner() == player) call_method(c, civ3_unit_skip_turn, u.addr);
	}
}

uint8_t main_screen_player_sits_out(rc::Cpu& c, MainScreen, int32_t player) {
	const int32_t id = civ3::player(c, u32(player)).id();
	if (!(the_game(c).human_players() & 1u << (u32(id) & 31))) return 0;
	if (Field<int32_t>(c.mem, globals::scenario_leader_count) <= 0 || Field<int32_t>(c.mem, globals::scenario_human_leader) <= -1)
		return 0;
	if (!id) return 0;
	const biq::Leader leader = Ptr<biq::Leader>(c.mem, globals::scenario_leaders)[u32(id > 0 ? id - 1 : id)];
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
		call_virtual(c, node, 0, {1});
		node = next;
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
}

void main_screen_preferences(rc::Cpu& c, MainScreen self) {
	call_method(c, civ3_preferences_run, globals::preferences_screen);
	if (self.main_gui_open()) call_virtual(c, self.addr + MainScreen::main_gui_at, Window::refresh);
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
	if (instance != virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::instance)) return;
	int32_t x = self.scroll_x(), y = self.scroll_y();
	const gaddr<int32_t> px(c.esp - 0x1c), py(c.esp - 0x18), width(c.esp - 0x14), height(c.esp - 0x10);
	method_at(c, depth, civ3_window_from_pointer, self.addr, {px.addr, py.addr});
	method_at(c, depth, civ3_window_to_screen, self.addr, {px.addr, py.addr});
	const auto rect = [&](uint32_t k) { return Field<int32_t>(c.mem, globals::map_screen_rect + 4 * k).get(); };
	const int32_t mx = Field<int32_t>(c.mem, px.addr), my = Field<int32_t>(c.mem, py.addr);
	if (mx < 0 || mx >= rect(2) - rect(0) || my < 0 || my >= rect(3) - rect(1)) return;
	direct_at<main_screen_tile_size>(c, depth + 4, self, width, height);
	const int32_t w = Field<int32_t>(c.mem, width.addr), h = Field<int32_t>(c.mem, height.addr);
	const int32_t across = rect(2) - rect(0), down = rect(3) - rect(1);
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
void blink_tick(rc::Cpu& c, uint32_t depth, uint32_t frequency, uint32_t main_gui) {
	const auto i64 = [&](uint32_t a) { return static_cast<int64_t>(rc::rd32(c.mem, a) | uint64_t{rc::rd32(c.mem, a + 4)} << 32); };
	const int64_t since = i64(globals::input_tick_now) - i64(globals::input_blink_since);
	// The quotient and its compare on the x87's stack, as the original's
	// fild, fdivp and fcomp leave it.
	rc::fpush(c, static_cast<double>(since));
	rc::fpush(c, static_cast<double>(i64(frequency)));
	rc::farith(c, 1, FST(0), '/', false);
	rc::fpop(c);
	rc::fcom(c, FST(0), rc::ldf32(c.mem, globals::float_half));
	rc::fpop(c);
	if (!(c.fpu.sw & 0x0100)) {
		virtual_at(c, depth, main_gui, Window::refresh);
		const MainScreen screen = the_main_screen(c);
		screen.blink() = screen.blink() == 0;
		civ3::platform_at<platform::timer::counter>(c, depth, globals::input_blink_since);
	}
}

bool modal_open(const rc::Cpu& c) { return rc::rd32(c.mem, globals::ui_defaults + window_state::modal_count) != 0; }

} // namespace

void input_tick(rc::Cpu& c) {
	constexpr uint32_t depth = 0x14;
	if (rc::rd32(c.mem, globals::no_game_running) || rc::rd32(c.mem, globals::quit_game)) return;
	if (static_cast<uint8_t>(call_at(c, depth - 4, civ3_is_multiplayer))) return;
	const uint32_t frequency = c.esp - 8;
	civ3::platform_at<platform::timer::frequency>(c, depth, frequency);
	civ3::platform_at<platform::timer::counter>(c, depth, globals::input_tick_now);
	const auto waiting = [&] { return rc::rd8(c.mem, globals::turn_waiting) && !modal_open(c); };
	if (waiting() && !rc::rd32(c.mem, globals::current_unit)) blink_tick(c, depth, frequency, globals::main_gui);
	call_at(c, depth, civ3_sound_stop);
	method_at(c, depth, civ3_animator_run, globals::animator);
	if (waiting()) direct_at<main_screen_edge_scroll>(c, depth - 4, the_main_screen(c));
}

void main_screen_mp_tick(rc::Cpu& c, MainScreen self) {
	// The counter's frequency is a local 8 below the entry esp, as the
	// original's (0x004dd743), the calls under it.
	constexpr uint32_t depth = 0x18;
	const uint32_t frequency = c.esp - 8;
	civ3::platform_at<platform::timer::frequency>(c, depth, frequency);
	civ3::platform_at<platform::timer::counter>(c, depth, globals::input_tick_now);
	if (self.turn_waiting() && !self.current_unit() && !modal_open(c))
		blink_tick(c, depth, frequency, self.addr + MainScreen::main_gui_at);
	call_at(c, depth, civ3_sound_stop);
	method_at(c, depth, civ3_animator_run, self.addr + MainScreen::animator_at);
}

void input_pause(rc::Cpu& c) { call_method(c, civ3_timer_reset, globals::input_timer); }
// The input timer started again: input_tick each 0x42 milliseconds (its
// user 1, its delay 0x42).
void input_resume(rc::Cpu& c) {
	method_at(c, 0, civ3_timer_set, globals::input_timer, {entries::input_tick, 1, 0x42, 0x42});
}

// The main screen left for the menu: its modes cancelled, and back to the
// menu where the game is quitting. Returns what the original leaves: the
// quit's flag.
uint32_t main_screen_leave(rc::Cpu& c, MainScreen self) {
	direct<main_screen_cancel>(c, self);
	const uint32_t quitting = rc::rd32(c.mem, globals::quit_game);
	if (quitting) rc::wr8(c.mem, globals::back_to_menu, 1);
	return quitting;
}

// The map view to be drawn anew (its flags' bit 0).
void request_redraw(rc::Cpu& c) { Field<uint32_t>(c.mem, globals::map_view_flags) |= 1; }

void main_screen_destroy(rc::Cpu& c) { call_method(c, civ3_main_screen_destruct, globals::main_screen); }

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
