// The map's messages (civ3/include/civ3/ui/main_screen.h, MapMessage): a
// message's text read from the script, shown above its tile for its time,
// its place on the screen, its drawing, and the timer that ends its first
// second and then starts its time again.

#include "platform/timer.h"
#include "civ3/crt/scan.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(script_keyword);
CIV3_HAND_WRITTEN(game_prepare_screens);
CIV3_HAND_WRITTEN(timer_set);
CIV3_HAND_WRITTEN(timer_reset);
CIV3_HAND_WRITTEN(pump_discard_keys);
CIV3_HAND_WRITTEN(pump_frame);
CIV3_HAND_WRITTEN(font_text_width);
CIV3_HAND_WRITTEN(surface_fill_rect);
CIV3_HAND_WRITTEN(surface_fill_pattern);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_rect_with_font);
CIV3_HAND_WRITTEN(script_line_condition);
CIV3_HAND_WRITTEN(message_log_add);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(main_screen_tile_to_point);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(map_message_rect);
CIV3_HAND_WRITTEN(animator_end_message);
CIV3_HAND_WRITTEN(timer_construct);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; }
bool zoomed(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0; }
Animator the_animator(rc::Cpu& c) { return Animator(c, globals::animator); }

// The script's condition that gives a message its time, in seconds
// (script_line_condition's 7, "#time").
constexpr int32_t time_condition = 7;
// The timer's mode, and its first second and the rest of the time.
constexpr uint32_t timer_mode = 5, first_second = 1000, rest = 4000;

} // namespace

void map_message_show(rc::Cpu& c, MapMessage self, int32_t x, int32_t y, gaddr<const char> key, uint8_t wait) {
	// The script line's cursor and the time, where the original has them,
	// which the callees write.
	constexpr uint32_t depth = 0x10, line_depth = 0x18;
	const uint32_t cursor = c.esp - 8, duration = c.esp - 4;
	rc::wr32(c.mem, duration, 3000);
	if (multiplayer(c, depth)) wait = 0;
	self.x() = x;
	self.y() = y;
	rc::wr8(c.mem, self.text().addr, 0);
	const uint32_t path = method_at(c, depth + 4, civ3_scenario_resolve, globals::scenario, {rc::rd32(c.mem, globals::script_file), 1});
	if (!call_at(c, depth, civ3_text_open, {path, key.addr})) {
		// The key's lines: its text, but "#time" (a condition of 7), which
		// sets its time in seconds; another condition ends it.
		for (uint32_t line; (line = call_at(c, line_depth, civ3_text_read_line));) {
			rc::wr32(c.mem, cursor, line);
			rc::wr8(c.mem, globals::temp_str, 0);
			call_at(c, line_depth, civ3_process_text_snippet, {line, globals::temp_str});
			rc::wr32(c.mem, cursor, globals::temp_str);
			if (rc::rd8(c.mem, globals::temp_str) == '#') {
				rc::wr32(c.mem, cursor, globals::temp_str + 1);
				if (static_cast<int32_t>(call_at(c, line_depth, civ3_script_keyword, {cursor})) != -1) continue;
				const auto condition = static_cast<int32_t>(call_at(c, line_depth, civ3_script_line_condition, {cursor}));
				if (condition == -1) break;
				if (condition == time_condition) {
					// sscanf's "%d\n" (str_decimal_line): the seconds, or the
					// time as it was where the line has no number. The
					// newline's white space decides nothing after it.
					civ3::crt::scan::Text text{c, rc::rd32(c.mem, cursor)};
					auto seconds = static_cast<int32_t>(rc::rd32(c.mem, duration));
					civ3::crt::scan::decimal(text, seconds);
					rc::wr32(c.mem, duration, static_cast<uint32_t>(seconds) * 1000);
				}
			} else {
				uint32_t end = self.text().addr;
				while (rc::rd8(c.mem, end)) ++end;
				for (uint32_t from = globals::temp_str;; ++from, ++end) {
					const uint8_t b = rc::rd8(c.mem, from);
					rc::wr8(c.mem, end, b);
					if (!b) break;
				}
			}
		}
		const MainScreen screen = the_main_screen(c);
		if (!multiplayer(c, line_depth)) {
			// The map brought to the tile where it is off the screen.
			if (!static_cast<uint8_t>(method_at(c, line_depth, civ3_main_screen_tile_on_screen, screen.addr, {u32(self.x()), u32(self.y()), 4, 6}))) {
				screen.blink() = 0;
				method_at(c, line_depth, civ3_main_screen_center_on, screen.addr, {u32(self.x()), u32(self.y()), 0, 0, 0});
				call_at(c, line_depth, civ3_game_prepare_screens);
			}
		} else {
			method_at(c, line_depth, civ3_message_log_add, globals::main_gui, {self.text().addr, u32(x), u32(y)});
		}
		// Lowered half a tile off another shown message it would cover, and
		// that one ended where it still covers it.
		const Animator animator = the_animator(c);
		const gaddr<const int32_t> place(self.rect().addr);
		method_at(c, line_depth, civ3_map_message_rect, self.addr);
		const uint32_t other = direct_at<animator_message_over>(c, line_depth, animator, place);
		if (other) {
			self.lowered() = 1;
			method_at(c, line_depth, civ3_map_message_rect, self.addr);
			if (direct_at<animator_message_over>(c, line_depth, animator, place) && other != self.addr) {
				method_at(c, line_depth, civ3_animator_end_message, animator.addr, {other});
				self.lowered() = 0;
				method_at(c, line_depth, civ3_map_message_rect, self.addr);
			}
		}
		self.duration() = rc::rd32(c.mem, duration);
		self.shown_at() = civ3::platform_at<platform::timer::milliseconds>(c, line_depth);
		self.shown() = 1;
		direct_at<animator_add_message>(c, line_depth, animator, self);
		self.waiting() = 1;
		method_at(c, line_depth, civ3_timer_set, self.timer().addr, {entries::map_message_first_second, self.addr, first_second, timer_mode});
		if (wait) {
			while (self.waiting()) {
				call_at(c, depth, civ3_pump_discard_keys);
				call_at(c, depth, civ3_pump_frame);
			}
		}
	}
}

void map_message_draw(rc::Cpu& c, MapMessage self, uint32_t surface, uint32_t screen) {
	constexpr uint32_t depth = 0xc;
	// Its rectangle filled with the surface's own colour (its palette's
	// slot 0xc0, or 0xff without one), then shaded from the screen's
	// surface by the explosions' shade tables, then its text in it.
	const uint32_t palette = rc::rd32(c.mem, surface + 4);
	const uint32_t fill = palette ? virtual_at(c, depth, palette, 0xc0) : 0xff;
	method_at(c, depth, civ3_surface_fill_rect, surface, {self.rect().addr, fill});
	method_at(c, depth, civ3_surface_fill_pattern, surface, {self.rect().addr, screen, 0x28, rc::rd32(c.mem, globals::explosion_shade_tables)});
	method_at(c, depth, civ3_surface_set_style0, surface, {self.color(), u32(self.back_color()), 2, 2});
	uint32_t n = 0;
	while (rc::rd8(c.mem, self.text().addr + n)) ++n;
	method_at(c, depth + 4, civ3_surface_draw_text_rect_with_font, surface, {self.font(), self.text().addr, self.rect().addr, n});
}

uint32_t map_message_rect(rc::Cpu& c, MapMessage self) {
	// The tile's point, which the callee writes where the original has it.
	constexpr uint32_t depth = 0x14;
	const uint32_t py = c.esp - 8, px = c.esp - 4;
	const int32_t width = static_cast<int32_t>(method_at(c, depth, civ3_font_text_width, self.font(), {self.text().addr})) + 4;
	// The font's height: its 0x10 and 0x8, or its 0xc where 0x8 is negative.
	const uint32_t font = self.font();
	const int32_t ascent = static_cast<int32_t>(rc::rd32(c.mem, font + 8));
	const int32_t height = ascent < 0 ? static_cast<int32_t>(rc::rd32(c.mem, font + 0xc))
	                                  : static_cast<int32_t>(rc::rd32(c.mem, font + 0x10) + u32(ascent));
	const MainScreen screen = the_main_screen(c);
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, screen.addr, {u32(self.x()), u32(self.y()), 0, 0}))) {
		for (uint32_t k = 0; k < 4; ++k) self.rect()[k] = 0;
		self.on_screen() = 0;
		return self.rect().addr;
	}
	method_at(c, depth, civ3_main_screen_tile_to_point, screen.addr, {u32(self.x()), u32(self.y()), px, py});
	// A tile is 0x80 by 0x40, half that zoomed out; a lowered message is half
	// a tile lower.
	if (self.lowered()) rc::wr32(c.mem, py, rc::rd32(c.mem, py) + u32((zoomed(c, depth) ? 0x20 : 0x40) >> 1));
	const int32_t tile_width = zoomed(c, depth) ? 0x40 : 0x80;
	self.on_screen() = 1;
	const int32_t left = (tile_width >> 1) - width / 2 + static_cast<int32_t>(rc::rd32(c.mem, px)) - 2;
	const int32_t top = static_cast<int32_t>(rc::rd32(c.mem, py)) - height - 2;
	self.rect()[0] = left;
	self.rect()[1] = top;
	self.rect()[3] = top + height;
	self.rect()[2] = left + width;
	return self.rect().addr;
}

MapMessage map_message_construct(rc::Cpu& c, MapMessage self) {
	method_at(c, 4, civ3_timer_construct, self.timer().addr);
	self.vtable() = globals::map_message_vtable;
	self.waiting() = 0;
	self.lowered() = 0;
	self.on_screen() = 0;
	rc::wr8(c.mem, self.text().addr, 0);
	self.font() = 0;
	self.flags() = 0xffffffff;
	self.back_color() = -1;
	self.color() = 0xffffffff;
	self.x() = -1;
	self.y() = -1;
	return self;
}

uint32_t map_message_first_second(rc::Cpu& c, uint32_t message) {
	// The first second over, the timer starts its time again in four.
	if (!message) return 0;
	const MapMessage self(c, message);
	self.waiting() = 0;
	return method_at(c, 0, civ3_timer_set, self.timer().addr, {entries::map_message_time_restart, message, rest, timer_mode});
}

uint32_t map_message_time_restart(rc::Cpu& c, uint32_t message) {
	if (!message) return 0;
	const MapMessage self(c, message);
	method_at(c, 4, civ3_timer_reset, self.timer().addr);
	self.shown_at() = civ3::platform_at<platform::timer::milliseconds>(c, 4);
	return self.shown_at();
}

} // namespace civ3::ui

CIV3_ADAPTER(map_message_construct, civ3::ui::map_message_construct);
CIV3_ADAPTER(map_message_show, civ3::ui::map_message_show);
CIV3_ADAPTER(map_message_draw, civ3::ui::map_message_draw);
CIV3_ADAPTER(map_message_rect, civ3::ui::map_message_rect);
CIV3_ADAPTER(map_message_first_second, civ3::ui::map_message_first_second);
CIV3_ADAPTER(map_message_time_restart, civ3::ui::map_message_time_restart);
