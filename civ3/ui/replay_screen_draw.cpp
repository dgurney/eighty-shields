// The replay screen's drawing (civ3/include/civ3/ui/replay_screen.h): its
// texts, buttons, histograph, progress and map view; its entries' rows and
// their popup; the date of the turn shown.

#include "platform/timer.h"
#include "civ3/ui/replay_screen.h"

#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/victory_status.h"

#include <cstring>

CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_scroll_v_to);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(name_list_seek);
CIV3_HAND_WRITTEN(name_list_remove_cursor);
CIV3_HAND_WRITTEN(replay_first_turn_caught_up);
CIV3_HAND_WRITTEN(replay_last_turn_number);
CIV3_HAND_WRITTEN(replay_cursor_turn_number);
CIV3_HAND_WRITTEN(replay_screen_add_date);
CIV3_HAND_WRITTEN(replay_screen_list_entry);
CIV3_HAND_WRITTEN(replay_screen_popup_tick);
CIV3_HAND_WRITTEN(map_minimap_place);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(pump_messages_idle);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(date_set_turn);
CIV3_HAND_WRITTEN(date_format);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(list_box_add);
CIV3_HAND_WRITTEN(list_box_refresh);
CIV3_HAND_WRITTEN(list_box_select_row);
CIV3_RECOMPILED(map_view_draw);

namespace civ3::ui {

namespace {

using B = ReplayScreen;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t length(rc::Cpu& c, uint32_t text) { return u32(static_cast<int32_t>(std::strlen(ptr(c, text)))); }

Replay the_replay(rc::Cpu& c) { return Replay(c, globals::replay); }

// The colours, RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
// before each, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat):
// black, and the progress bar's part still to come, a dark blue.
constexpr uint32_t black = 0x80000000u, progress_left = 0x80005a94u;
// The map view's drawing's flags (map_view_draw's).
constexpr uint32_t map_view_flags = 0x11;
// The histograph's place and size, and the last argument the graph is
// drawn with.
constexpr int32_t graph_x = 0xa6, graph_y = 0x1d4, graph_width = 0x140, graph_height = 0xd0;
// The progress bar's place, the width it spans over the turns, and its end.
constexpr int32_t progress_x = 0x12b, progress_y = 0x16c, progress_span = 0x1a3, progress_right = 0x2ce, progress_bottom = 0x174;
// The REPLAY_WIN popup's flags: not shown in a network game's AI turn, and
// no OK button.
constexpr uint32_t popup_flags = Popup::not_now | Popup::no_ok;
// The milliseconds the popup shows.
constexpr uint32_t popup_ms = 1000;

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}
void append(rc::Cpu& c, uint32_t to, uint32_t text) { copy_str(c, to + length(c, to), text); }
void set_temp(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, globals::temp_str, label(c, depth, offset));
}

void set_font(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t size) {
	const uint32_t font = call_at(c, depth, civ3_font_get, {size, 0, 0});
	method_at(c, depth, civ3_surface_set_font, surface, {font, 0, 0, 0});
}

// The texts: the title in its box, spread out; the turn shown's date; the
// histograph's and the check box's headings. `title` is the title's box, a
// local of the original's whose address the drawing passes on.
void draw_texts(rc::Cpu& c, uint32_t depth, B self, UiRect title) {
	const uint32_t surface = self.form().surface().addr;
	method_at(c, depth, civ3_sprite_draw, self.background().addr, {surface, 0, 0, 0});
	set_font(c, depth, surface, 0x18);
	title.left() = 0xf7;
	title.top() = 0x15;
	title.right() = 0x309;
	title.bottom() = 0x2f;
	set_temp(c, depth, labels::replay_title);
	call_at(c, depth, civ3_text_spread, {globals::temp_str, 0x104, 0x20, 2});
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {globals::temp_str, title.addr, length(c, globals::temp_str)});
	set_font(c, depth, surface, 0x12);
	set_temp(c, depth, labels::replay_date);
	append(c, globals::temp_str, globals::str_space);
	direct_at<replay_screen_add_date>(c, depth, self);
	method_at(c, depth, civ3_surface_draw_text, surface, {globals::temp_str, 0x192, 0x70, length(c, globals::temp_str)});
	set_font(c, depth, surface, 0xe);
	set_temp(c, depth, labels::replay_histograph_by);
	method_at(c, depth, civ3_surface_draw_text, surface, {globals::temp_str, 0xf1, 0x1ba, length(c, globals::temp_str)});
	set_temp(c, depth, labels::replay_show_location);
	method_at(c, depth, civ3_surface_draw_text, surface, {globals::temp_str, 0x23e, 0x1ba, length(c, globals::temp_str)});
}

// A button's picture `state` (0 plain, 1 under the mouse, 2 on) at its
// rectangle's top left.
void draw_button(rc::Cpu& c, uint32_t depth, B self, uint32_t pictures, uint32_t rect, uint32_t state) {
	const UiRect r = self.rects()[rect];
	method_at(c, depth, civ3_sprite_draw, self.buttons()[pictures + state].addr,
	          {self.form().surface().addr, u32(r.left()), u32(r.top()), 0});
}

// The map view's place cleared to black and the view drawn in it.
void draw_map(rc::Cpu& c, uint32_t depth, B self) {
	const uint32_t rect = self.rects()[B::map_rect].addr;
	method_at(c, depth, civ3_form_fill_area, self.addr, {rect, black});
	method_at(c, depth, civ3_map_view_draw, self.view().addr, {self.form().surface().addr, rect, map_view_flags});
}

// The turn shown found where there is none, the events then emptied (the
// name list's clear), and their selection, top row and lines none.
void find_turn(rc::Cpu& c, uint32_t depth, B self) {
	if (self.turn().get()) return;
	self.turn().set(direct_at<replay::first_turn_caught_up>(c, depth, the_replay(c), self.view().addr));
	direct_at<name_list_clear>(c, depth, self.events().base().rows());
	self.events().base().selected() = 0;
	self.events().top() = 0;
	self.events().lines() = 0;
}

// The histograph up to the turn shown (none for a turn before the first)
// of the measure the picker shows, which it keeps; the events' form
// refreshed; and the progress bar, its part past the turn shown filled
// over. `rest` is that part's rectangle, a local of the original's whose
// address the drawing passes on.
void draw_progress(rc::Cpu& c, uint32_t depth, B self, UiRect rest) {
	const uint32_t surface = self.form().surface().addr;
	find_turn(c, depth, self);
	const VictoryStatus status(c, globals::victory_status);
	if (self.the_picker().chosen() != -1) status.page() = self.the_picker().chosen().get();
	const int32_t turn = ReplayTurn(c, self.turn().get()).turn();
	direct_at<histograph_draw_graph>(c, depth, status, 0, turn > 0 ? turn : 0, gaddr<Surface>(surface), graph_x, graph_y,
	                                 graph_width, graph_height, true);
	virtual_at(c, depth, self.events().window().addr, Window::refresh);
	const Replay log = the_replay(c);
	int32_t last = 1;
	if (direct_at<replay::last_turn_number>(c, depth, log) >= 1) last = direct_at<replay::last_turn_number>(c, depth, log);
	const int32_t shown = direct_at<replay::cursor_turn_number>(c, depth, log);
	rest.left() = static_cast<int32_t>(u32(shown) * u32(progress_span)) / last + progress_x;
	rest.top() = progress_y;
	rest.right() = progress_right;
	rest.bottom() = progress_bottom;
	method_at(c, depth, civ3_sprite_draw, self.progress().addr, {surface, u32(progress_x), u32(progress_y), 0});
	method_at(c, depth, civ3_form_fill_area, self.addr, {rest.addr, progress_left});
}

// A DATE local (game.h's Date) at `at` made and set to `turn`, and its
// text added to the text buffer.
Date make_date(rc::Cpu& c, uint32_t depth, uint32_t at) {
	const Date date(c.mem, at);
	method_at(c, depth, civ3_dataio_construct, date.addr);
	date.io().vtable() = globals::date_vtable;
	direct_at<date::construct>(c, depth, date);
	return date;
}

} // namespace

void replay_screen_draw(rc::Cpu& c, B self) {
	// The title's box and the progress bar's rest, locals at the
	// original's places.
	constexpr uint32_t depth = 0x30;
	const UiRect title(c, c.esp - 0x20), rest(c, c.esp - 0x10);
	call_at(c, depth, civ3_tooltip_hide);
	draw_texts(c, depth, self, title);
	draw_button(c, depth, self, B::back_pictures, B::back_rect, self.hovered() == B::back);
	draw_button(c, depth, self, B::play_pictures, B::play_rect, self.hovered() == B::play);
	if (self.playing()) draw_button(c, depth, self, B::play_pictures, B::play_rect, 2);
	draw_button(c, depth, self, B::stop_pictures, B::stop_rect, self.hovered() == B::stop);
	draw_button(c, depth, self, B::forward_pictures, B::forward_rect, self.hovered() == B::forward);
	draw_button(c, depth, self, B::rewind_pictures, B::rewind_rect, self.hovered() == B::rewind);
	draw_progress(c, depth, self, rest);
	draw_map(c, depth, self);
}

void replay_screen_popup_tick(rc::Cpu& c, B self) {
	constexpr uint32_t depth = 0x30;
	const UiRect title(c, c.esp - 0x20), rest(c, c.esp - 0x10);
	if (!self.popup_open()) return;
	if (platform_at<platform::timer::milliseconds>(c, depth) - self.popup_at() <= popup_ms) return;
	call_at(c, depth, civ3_tooltip_hide);
	virtual_at(c, depth, self.popup_form(), Window::close);
	self.popup_open() = 0;
	draw_texts(c, depth, self, title);
	// The buttons plain, but play's on while it plays; the map before the
	// histograph.
	draw_button(c, depth, self, B::back_pictures, B::back_rect, 0);
	draw_button(c, depth, self, B::play_pictures, B::play_rect, self.playing() ? 2 : 0);
	draw_button(c, depth, self, B::stop_pictures, B::stop_rect, 0);
	draw_button(c, depth, self, B::forward_pictures, B::forward_rect, 0);
	draw_button(c, depth, self, B::rewind_pictures, B::rewind_rect, 0);
	draw_map(c, depth, self);
	draw_progress(c, depth, self, rest);
}

void replay_screen_add_date(rc::Cpu& c, B self) {
	// The date, a local at the original's place below its exception
	// registration, whose address goes to its methods.
	constexpr uint32_t depth = 0x8c;
	if (!self.turn().get()) {
		self.turn().set(direct_at<replay::first_turn_caught_up>(c, depth, the_replay(c), self.view().addr));
		// The events' rows emptied, the name list's clear inlined: its body,
		// called as C++ rather than through the guest (replay_screen.cpp's
		// clear_rows_inline).
		name_list_clear(c, self.events().base().rows());
		self.events().base().selected() = 0;
		self.events().top() = 0;
		self.events().lines() = 0;
	}
	const int32_t turn = ReplayTurn(c, self.turn().get()).turn();
	const Date date = make_date(c, depth, c.esp - 0x7c);
	direct_at<date::set_turn>(c, depth, date, turn);
	call_at(c, depth, civ3_date_format, {globals::temp_str, date.addr});
	method_at(c, depth, civ3_dataio_destruct, date.addr);
}

void replay_screen_show_entry(rc::Cpu& c, B self, ReplayEntry entry, int32_t turn, uint8_t remove) {
	// The entry's place on the map view's picture, locals at the original's
	// places whose addresses go to map_minimap_place; the progress bar's
	// rest after them.
	constexpr uint32_t depth = 0x28;
	const uint32_t px = c.esp - 0x18, py = c.esp - 0x14;
	const UiRect rest(c, c.esp - 0x10);
	int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - 0x400) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - 0x300) / 2;
	if (!method_at(c, depth, civ3_window_shown, self.addr)) return;
	const uint8_t kind = entry.kind();
	if (kind == Replay::scenario_placed) {
		virtual_at(c, depth, self.addr, Window::refresh);
	} else if (kind != Replay::territory && kind != Replay::city_founded_0) {
		direct_at<replay_screen_list_entry>(c, depth, self, entry, turn, remove);
		if (self.locate().base().selected()) {
			// The REPLAY_WIN popup over a side of the screen, a line from it to
			// the entry's tile on the view, for a second.
			const Popup popup(c, self.popup_form());
			virtual_at(c, depth, popup.addr, Popup::text_slot, {globals::script_path, globals::str_replay_win, 0xffffffff, 0, 0, 0});
			popup.flags() |= popup_flags;
			const MapView view = self.view();
			direct_at<map::minimap_place>(c, depth, int32_t{uint16_t(entry.x())}, int32_t{uint16_t(entry.y())},
			                              gaddr<int32_t>(px), gaddr<int32_t>(py), view.width().get(), view.height().get());
			// The view's picture is centred in its box across or down, as the
			// map's shape leaves it (map_view_lay_out's aspect).
			int32_t dx = 0, dy = 0;
			const int32_t aspect = view.aspect();
			if (aspect > 1) dy = (view.box_height() - view.height()) / 2;
			else if (aspect < 1) dx = (view.box_width() - view.width()) / 2;
			const int32_t x = Field<int32_t>(c.mem, px) + dx;
			const int32_t y = Field<int32_t>(c.mem, py) + dy;
			Field<int32_t>(c.mem, px) = x;
			Field<int32_t>(c.mem, py) = y;
			const uint32_t end_x = u32(x + 0x127), end_y = u32(y + 0x8f);
			if (x > 0xaf) {
				method_at(c, depth, civ3_opengl_draw_line, globals::opengl_renderer, {0x2df, 0x50, end_x, end_y});
				left += 0x299;
			} else {
				method_at(c, depth, civ3_opengl_draw_line, globals::opengl_renderer, {0x50, 0x50, end_x, end_y});
				left += 10;
			}
			method_at(c, depth, civ3_popup_set_position, popup.addr, {u32(left), u32(top + 0x1e)});
			direct_at<popup_show>(c, depth, popup, 0, 0);
			self.popup_at() = platform_at<platform::timer::milliseconds>(c, depth);
			self.popup_open() = 1;
			virtual_at(c, depth, popup.addr, Window::open, {0});
			call_at(c, depth, civ3_tooltip_hide);
			virtual_at(c, depth, self.addr, Window::present);
		}
		if (!self.popup_open()) {
			draw_map(c, depth, self);
			draw_progress(c, depth, self, rest);
		}
	}
	while (self.popup_open()) {
		call_at(c, depth, civ3_pump_messages_idle);
		direct_at<replay_screen_popup_tick>(c, depth, self);
	}
}

void replay_screen_list_entry(rc::Cpu& c, B self, ReplayEntry entry, int32_t turn, uint8_t remove) {
	// The date, a local at the original's place below its exception
	// registration, whose address goes to its methods.
	constexpr uint32_t depth = 0x8c;
	const Date date = make_date(c, depth, c.esp - 0x7c);
	rc::wr8(c.mem, globals::temp_str, 0);
	call_at(c, depth, civ3_tooltip_hide);
	const ListBox events = self.events();
	const auto param = [&](uint32_t slot, uint32_t text) {
		call_at(c, depth, civ3_text_param_string, {slot, text, 0xffffffff, 0xffffffff});
	};
	const auto who = [&](bool formal) {
		const Player p = player(c, entry.player());
		return (formal ? direct_at<players::civ_formal_name>(c, depth, p) : direct_at<players::civ_noun>(c, depth, p)).addr;
	};
	// The text of `offset` with the parameters set, into the text buffer.
	const auto text = [&](uint32_t offset) {
		call_at(c, depth, civ3_process_text_snippet, {label(c, depth, offset), globals::temp_str});
	};
	const auto dated = [&] {
		direct_at<date::set_turn>(c, depth, date, turn);
		call_at(c, depth, civ3_date_format, {globals::temp_str, date.addr});
	};
	bool listed = true;
	switch (uint8_t{entry.kind()}) {
	case Replay::city_founded:
	case Replay::city_razed:
	case Replay::city_razed_own:
	case Replay::city_taken:
	case Replay::wonder: {
		// A city's, or a wonder's: its name and the date.
		dated();
		param(0, entry.text());
		param(1, globals::temp_str);
		const uint8_t kind = entry.kind();
		text(kind == Replay::city_founded ? labels::replay_founded
		     : kind == Replay::city_taken ? labels::replay_captured
		     : kind == Replay::wonder     ? labels::replay_wonder
		                                  : labels::replay_destroyed);
		break;
	}
	case Replay::king:
		// A king killed: his name, his civilization's noun and the date.
		dated();
		param(0, entry.text());
		param(1, who(false));
		param(2, globals::temp_str);
		text(labels::replay_king_killed);
		break;
	case Replay::princess_captured:
	case Replay::princess_picked_up:
		// A princess captured, or picked up: the civilization's noun and the date.
		dated();
		param(0, who(false));
		param(1, globals::temp_str);
		text(entry.kind() == Replay::princess_captured ? labels::replay_princess_captured : labels::replay_princess_picked_up);
		break;
	case Replay::princess_rescued:
	case Replay::location_taken:
	case Replay::location_lost:
	case Replay::golden_age: {
		// A princess rescued, a victory location secured or lost, a golden
		// age: the civilization's formal name and the date.
		dated();
		param(0, who(true));
		param(1, globals::temp_str);
		const uint8_t kind = entry.kind();
		text(kind == Replay::princess_rescued ? labels::replay_princess_rescued
		     : kind == Replay::location_taken ? labels::replay_location_secured
		     : kind == Replay::location_lost  ? labels::replay_location_lost
		                                      : labels::replay_golden_age);
		break;
	}
	case Replay::leader:
		// A great leader: the civilization's formal name, the leader's name
		// and the date.
		dated();
		param(0, who(true));
		param(1, entry.text());
		param(2, globals::temp_str);
		text(labels::replay_great_leader);
		break;
	default:
		// The others (the 0th founding, a territory's change, a scenario's
		// placing) have no row: only the last row is selected again.
		listed = false;
		break;
	}
	if (listed) {
		if (!remove) {
			const int32_t row = self.rows();
			self.rows() = row + 1;
			direct_at<list_box_add>(c, depth, events, gaddr<const char>(globals::temp_str), row, 0u);
		} else {
			// The last row taken off: the rows' cursor put on it and its node
			// taken out. The original inlines both, but calls the removal for
			// a golden age's: the inlined bodies are called as C++ rather than
			// through the guest, which makes the same calls.
			const int32_t row = self.rows();
			self.rows() = row - 1;
			const NameList rows = events.base().rows();
			name_list_seek(c, rows, row);
			if (entry.kind() == Replay::golden_age) direct_at<name_list_remove_cursor>(c, depth, rows);
			else name_list_remove_cursor(c, rows);
		}
		direct_at<list_box_refresh>(c, depth, events);
	}
	direct_at<list_box_select_row>(c, depth, events, self.rows() - 2, 1);
	method_at(c, depth, civ3_window_scroll_v_to, events.window().addr, {u32(self.rows() - 2)});
	virtual_at(c, depth, events.window().addr, Window::refresh);
	param(0, globals::temp_str);
	method_at(c, depth, civ3_dataio_destruct, date.addr);
}

} // namespace civ3::ui

CIV3_ADAPTER(replay_screen_draw, civ3::ui::replay_screen_draw);
CIV3_ADAPTER(replay_screen_popup_tick, civ3::ui::replay_screen_popup_tick);
CIV3_ADAPTER(replay_screen_add_date, civ3::ui::replay_screen_add_date);
CIV3_ADAPTER(replay_screen_show_entry, civ3::ui::replay_screen_show_entry);
CIV3_ADAPTER(replay_screen_list_entry, civ3::ui::replay_screen_list_entry);
