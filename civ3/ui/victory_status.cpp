// The victory status screen's set-up, show, slots and destructors
// (civ3/include/civ3/ui/victory_status.h).

#include "platform/timer.h"
#include "civ3/ui/victory_status.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/victory_status_text.h"

#include <cstring>

CIV3_HAND_WRITTEN(button_base_destruct);
CIV3_HAND_WRITTEN(button_destruct_members);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_close);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_open);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(victory_status_reset);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

namespace {

using namespace victory_text;

// The sounds of its keys and pickers (play_sound_effect's).
constexpr uint32_t sound_close = 0x15, sound_button = 1, sound_picker_open = 0x27, sound_choice = 0xf;
// The keys: Return and Escape close it, as do the function keys F1 to F11
// but F8, its own, which the screen it gives way to then takes (the show
// posts it again).
constexpr int32_t key_return = 0xd, key_escape = 0x1b, key_f1 = 0x70, key_f8 = 0x77, key_f11 = 0x7a;

bool function_key(int32_t key) { return key >= key_f1 && key <= key_f11 && key != key_f8; }

void close(rc::Cpu& c, VictoryStatus self) { call_virtual(c, self.addr, Window::close_slot); }
void reset(rc::Cpu& c, VictoryStatus self) { call_method(c, civ3_victory_status_reset, self.addr); }
void refresh(rc::Cpu& c, VictoryStatus self) { call_virtual(c, self.addr, Window::refresh_slot); }

// The range of the graph converted to the axis it now has, through the
// history's turns from the first: each end the last turn's whose other
// field (its year for turns, its turn for years) is not past it, the second
// end's walk going on from the first's turn.
void convert_range(VictoryStatus self, HistoryTurn first) {
	HistoryTurn t = first;
	const auto walk = [&](int32_t end, bool to_turns) {
		for (HistoryTurn next = *t.next(); next; next = *t.next()) {
			if ((to_turns ? next.year() : next.turn()) > end) break;
			t = next;
		}
		return to_turns ? t.turn().get() : t.year().get();
	};
	if (self.axis() == VictoryStatus::turns) {
		self.range_from() = walk(self.range_from(), true);
		self.range_to() = walk(self.range_to(), true);
	} else if (self.axis() == VictoryStatus::years) {
		self.range_from() = walk(self.range_from(), false);
		self.range_to() = walk(self.range_to(), false);
	}
}

// The surface's jgl surface's height and width (its slots 0xdc and 0xd8),
// each 0 where it has none, as the set-up asks them.
struct Size {
	uint32_t width = 0, height = 0;
};
Size jgl_size(rc::Cpu& c, uint32_t depth, Surface s) {
	Size z;
	if (!s.jgl_surface()) return z;
	z.height = virtual_at(c, depth, s.jgl_surface(), jgl_surface::height);
	if (s.jgl_surface()) z.width = virtual_at(c, depth, s.jgl_surface(), jgl_surface::width);
	return z;
}

// The text's width in the screen's surface's font.
int32_t width_of(rc::Cpu& c, uint32_t depth, VictoryStatus self, uint32_t label) {
	return s32(method_at(c, depth, civ3_surface_text_width, self.form().surface().addr, {label_text(c, depth, label)}));
}

} // namespace

void victory_status_destruct(rc::Cpu& c, VictoryStatus self) {
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.pickers()[0].addr),
	                                           uint32_t{sizeof(VictoryStatusPickerLayout)}, 2, entries::picker_destruct_thunk);
	destruct_button_inline(c, self.close_button().addr);
	destruct_scroll_bar<true>(c, self.scroll_bar().addr);
	destruct_sprite(c, self.histograph_art().addr);
	destruct_sprite(c, self.status_art().addr);
	call_method(c, civ3_form_destruct, self.addr);
}

uint32_t victory_status_delete(rc::Cpu& c, VictoryStatus self, uint8_t flags) {
	direct<victory_status_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t victory_status_delete_from_surface(rc::Cpu& c, uint32_t part, uint8_t flags) {
	return direct<victory_status_delete>(c, VictoryStatus(c, part - uint32_t{offsetof(FormLayout, surface)}), flags);
}

void victory_status_command(rc::Cpu& c, VictoryStatus self, int32_t id) {
	if (id != VictoryStatus::close_id) return;
	call(c, civ3_play_sound_effect, {sound_button});
	close(c, self);
	reset(c, self);
}

uint32_t victory_status_raw_key(rc::Cpu& c, VictoryStatus self, int32_t key) {
	if (function_key(key)) {
		close(c, self);
		reset(c, self);
		self.key_after() = u32(key);
	}
	return 1;
}

uint32_t victory_status_key_down(rc::Cpu& c, VictoryStatus self, int32_t character, int32_t key) {
	if (key == key_return || key == key_escape) {
		call(c, civ3_play_sound_effect, {sound_close});
		close(c, self);
		reset(c, self);
		return 1;
	}
	if (function_key(key)) {
		close(c, self);
		reset(c, self);
		self.key_after() = u32(key);
		return 1;
	}
	switch (character) {
	case 'M':
	case 'm':
		// The axis turns, where the scenario counts its time in years (its
		// time unit 0; otherwise the drawing alone).
		if (Field<int32_t>(c.mem, globals::game_setup_time_unit) == 0) {
			self.axis() = (self.axis() + 1) % 2;
			convert_range(self, *History(c, globals::history).first());
		}
		refresh(c, self);
		return 1;
	case 'S':
	case 's': {
		const int32_t pages = (the_game(c).flags() & point_games) ? 5 : 4;
		self.page() = (self.page() + 1) % pages;
		method_at(c, 0, civ3_picker_select, self.pickers()[0].addr, {u32(self.page())});
		refresh(c, self);
		return 1;
	}
	case 't':
		self.turn_scores() = !self.turn_scores();
		refresh(c, self);
		return 1;
	default:
		return 0;
	}
}

void victory_status_scroll_dragged(rc::Cpu& c, VictoryStatus self, int32_t, int32_t position) {
	self.scroll() = position;
	refresh(c, self);
}

void victory_status_wheel(rc::Cpu& c, VictoryStatus self, int32_t delta, int32_t, int32_t) {
	const ScrollBar bar = self.scroll_bar();
	if (!call_method(c, civ3_window_shown, bar.addr)) return;
	if (delta > 0) {
		if (self.scroll() <= 0) return;
		self.scroll() -= 1;
	} else {
		if (delta == 0 || self.scroll() >= bar.maximum()) return;
		self.scroll() += 1;
	}
	direct<scroll_bar_set_position>(c, bar, self.scroll().get());
	refresh(c, self);
}

void victory_status_picker_open(rc::Cpu& c, VictoryStatusPicker self) {
	// The pages' picker closes the axis's, which nothing makes.
	if (self.which() == 0) call_method(c, civ3_picker_close, VictoryStatus(c, self.screen()).pickers()[1].addr);
	call(c, civ3_play_sound_effect, {sound_picker_open});
	call_method(c, civ3_picker_open, self.addr);
}

void victory_status_picker_chosen(rc::Cpu& c, VictoryStatusPicker self) {
	const VictoryStatus screen(c, self.screen());
	const HistoryTurn first = *History(c, globals::history).first();
	if (self.which() == 0) {
		screen.page() = self.picker().chosen();
	} else if (self.which() == 1) {
		screen.axis() = self.picker().chosen();
		convert_range(screen, first);
	}
	call(c, civ3_play_sound_effect, {sound_choice});
	call_method(c, civ3_picker_reset, self.addr);
	refresh(c, VictoryStatus(c, self.screen()));
}

void victory_status_set_up(rc::Cpu& c, VictoryStatus self, bool small) {
	// The surface the backgrounds are read into and its rectangle, in the
	// original's frame (their addresses go to the callees); the calls below.
	constexpr uint32_t depth = 0x2f0;
	const uint32_t entry = c.esp;
	const Surface surface(c, entry - 0x2c4);
	const UiRect rect(c, entry - 0x2d4);
	method_at(c, depth, civ3_surface_construct, surface.addr);
	self.turn_scores() = 0;
	const int32_t sw = Field<int32_t>(c.mem, globals::screen_width), sh = Field<int32_t>(c.mem, globals::screen_height);
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = sw;
	rect.bottom() = sh;
	if (method_at(c, depth, civ3_window_set_rect, self.addr, {rect.addr, 0, 0, 0, 0, 0}) != 0) {
		method_at(c, depth, civ3_surface_destruct, surface.addr);
		return;
	}
	const auto load = [&](uint32_t name, Sprite into) {
		method_at(c, depth, civ3_surface_init, surface.addr,
		          {u32(Field<int32_t>(c.mem, globals::screen_width)), u32(Field<int32_t>(c.mem, globals::screen_height)), 0, 1, 0, 0});
		const uint32_t path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface.addr, {path, 0, 0, 0x100, 1});
		const Size z = jgl_size(c, depth, surface);
		method_at(c, depth, civ3_sprite_copy_surface, into.addr, {surface.addr, 0, 0, z.width, z.height, 1, 1});
		method_at(c, depth, civ3_surface_release, surface.addr);
	};
	load(globals::str_histograph_top5, self.histograph_art());
	load(globals::str_histograph_win5, self.status_art());
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.histograph_art().width()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.histograph_art().height()) / 2;
	const auto font = [&](uint32_t size, uint32_t style) { return call_at(c, depth, civ3_font_get, {size, style, 0}); };
	self.label_font().set(font(0xe, 1));
	self.heading_font().set(font(0xe, 5));
	self.title_font().set(font(0x18, 0));
	self.text_font().set(font(0xc, 0));
	self.graph_font().set(font(small ? 8 : 10, 0));
	self.axis() = VictoryStatus::turns;
	self.page() = VictoryStatus::status;
	const uint32_t s = self.form().surface().addr;
	method_at(c, depth, civ3_surface_set_font, s, {self.text_font().get(), 0, 0, 0});
	const int32_t picker_x = width_of(c, depth, self, label::show) + left + 0xa0;

	// The pages' picker: its drop list emptied, then its choices.
	const Picker picker = self.pickers()[0].picker();
	const ListBox drop_list(c, picker.addr + Picker::drop_list_at);
	const ListBoxBase part = drop_list.base();
	direct_at<name_list_clear>(c, depth, part.rows());
	part.selected() = 0;
	drop_list.top() = 0;
	drop_list.lines() = 0;
	const auto add = [&](uint32_t text, int32_t id) {
		method_at(c, depth, civ3_picker_add, picker.addr, {label_text(c, depth, text), u32(id)});
	};
	add(label::victory_status, VictoryStatus::status);
	if (the_game(c).flags() & point_games) add(label::victory_points, VictoryStatus::victory_points);
	else add(label::score, VictoryStatus::score);
	add(label::power, VictoryStatus::power);
	add(label::culture, VictoryStatus::culture);
	// Its width: the widest of its last three choices, 100 at least, as the
	// original's nested max measures them (each again where it is taken).
	const auto power = [&] {
		return width_of(c, depth, self, label::power) < 100 ? 100 : width_of(c, depth, self, label::power);
	};
	const auto score_or_culture = [&] {
		const int32_t score = width_of(c, depth, self, label::score), culture = width_of(c, depth, self, label::culture);
		return width_of(c, depth, self, score > culture ? label::score : label::culture);
	};
	const int32_t power_width = power();
	const int32_t other_width = score_or_culture();
	const int32_t most = power_width > other_width ? power() : score_or_culture();
	self.pickers()[0].which() = 0;
	self.pickers()[0].screen() = self.addr;
	method_at(c, depth, civ3_picker_create, picker.addr,
	          {u32(picker_x), u32(top + 0x29c), u32(most + 0x19), u32(self.histograph_art().height() - 0x29f), self.addr, 0});
	method_at(c, depth, civ3_window_set_font, drop_list.base().addr, {self.graph_font().get(), 0, 0});
	method_at(c, depth, civ3_surface_set_font, picker.field().form().surface().addr, {self.graph_font().get(), 0, 0, 0});
	method_at(c, depth, civ3_picker_select, picker.addr, {u32(self.page())});
	// The drop list's cursor on the row of the page, as the original inlines
	// its seek, and that row's id the page.
	const int32_t page = self.page();
	const NameList rows = drop_list.base().rows();
	if (rows.first()) {
		rows.cursor() = rows.first();
		rows.index() = 0;
		for (int32_t k = 0; k < rows.count(); ++k) {
			if (rows.at_cursor().id() == page) break;
			rows.index() += 1;
			rows.cursor() = rows.at_cursor().next();
		}
	}
	if (rows.first() && rows.cursor()) rows.at_cursor().id() = self.page();
	method_at(c, depth, civ3_picker_reset, picker.addr);

	// The close button, over the exit box's picture.
	const int32_t bx = left + 0x3b8, by = top + 0x2ce;
	method_at(c, depth, civ3_sprite_draw, globals::exit_box_sprite, {s, u32(bx), u32(by), 0});
	const Button close_button = self.close_button();
	direct_at<button_create>(c, depth, close_button, gaddr<const char>(0u), VictoryStatus::close_id, bx, by, 0x48, 0x30,
	                         gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) close_button.images()[k] = globals::advisor_close_sprites + k * uint32_t{Sprite::size};
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, globals::temp_str, label_text(c, depth, label::exit));
	direct_at<button_set_tooltip>(c, depth, close_button, gaddr<const char>(globals::temp_str));
	virtual_at(c, depth, close_button.addr, Window::close_slot);

	// The scroll bar, where the ranking lists more than its rows.
	self.scroll() = 0;
	int32_t listed = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p)
		if (History(c, globals::history).players() & bit(p) && shown(c, depth, self, p)) ++listed;
	if (listed > VictoryStatus::ranking_rows) {
		const ScrollBar bar = self.scroll_bar();
		method_at(c, depth, civ3_scroll_bar_create, bar.addr, {u32(left + 0x3b0), u32(top + 0x74), 0x14, 0xec, self.addr, 0, 0});
		direct_at<scroll_bar_set_range>(c, depth, bar, 0, listed - VictoryStatus::ranking_rows);
		direct_at<scroll_bar_set_position>(c, depth, bar, self.scroll().get());
		virtual_at(c, depth, bar.addr, Window::open_slot, {0});
		Field<uint8_t>(c.mem, globals::victory_status_scrolls) = 1;
		virtual_at(c, depth, bar.addr, Window::close_slot);
	} else {
		Field<uint8_t>(c.mem, globals::victory_status_scrolls) = 0;
	}
	method_at(c, depth, civ3_surface_destruct, surface.addr);
}

void victory_status_show(rc::Cpu& c, VictoryStatus self) {
	if (multiplayer(c) && call_method(c, civ3_window_shown, globals::right_click_menu))
		direct<window_dismiss>(c, Window(c, globals::right_click_menu));
	self.key_after() = 0;
	self.game_over() = the_game(c).end_kind() != Game::end_none;
	direct<victory_status_set_up>(c, self, false);
	direct<history::rank_cities>(c, History(c, globals::history));
	call(c, civ3_play_sound_effect, {sound_close});
	const History h(c, globals::history);
	if (self.axis() == VictoryStatus::turns) {
		self.range_from() = h.first()->turn();
		self.range_to() = h.last()->turn();
	} else {
		self.range_from() = h.first()->year();
		self.range_to() = h.last()->year();
	}
	direct<window_open>(c, self.form().window(), 0u);
	virtual_at(c, 0, self.close_button().addr, Window::open_slot, {0});
	call(c, civ3_close_popups, {0});
	virtual_at(c, 0, self.addr, Window::run_slot, {0, 0, 0});
	if (const uint32_t key = self.key_after()) {
		const uint32_t window = virtual_at(c, 0, rc::rd32(c.mem, globals::jgl), jgl_object::window);
		civ3::platform_at<platform::timer::post>(c, 0, window, 0x100, key, 0);
		self.key_after() = 0;
	}
}

} // namespace civ3::ui

namespace civ3::players {

int32_t count_kings(rc::Cpu& c, Player p) {
	int32_t kings = 0;
	const IdList units = the_unit_list(c);
	for (int32_t k = 0; k <= units.last(); ++k) {
		const Unit u(c, units.object(k));
		if (u && u.owner() == p.id() && direct<units::has_ability>(c, u, int32_t{biq::UnitType::king})) ++kings;
	}
	return kings;
}

} // namespace civ3::players

CIV3_ADAPTER(victory_status_set_up, civ3::ui::victory_status_set_up);
CIV3_ADAPTER(victory_status_show, civ3::ui::victory_status_show);
CIV3_ADAPTER(victory_status_destruct, civ3::ui::victory_status_destruct);
CIV3_ADAPTER(victory_status_delete, civ3::ui::victory_status_delete);
CIV3_ADAPTER(victory_status_delete_from_surface, civ3::ui::victory_status_delete_from_surface);
CIV3_ADAPTER(victory_status_command, civ3::ui::victory_status_command);
CIV3_ADAPTER(victory_status_key_down, civ3::ui::victory_status_key_down);
CIV3_ADAPTER(victory_status_raw_key, civ3::ui::victory_status_raw_key);
CIV3_ADAPTER(victory_status_scroll_dragged, civ3::ui::victory_status_scroll_dragged);
CIV3_ADAPTER(victory_status_wheel, civ3::ui::victory_status_wheel);
CIV3_ADAPTER(victory_status_picker_open, civ3::ui::victory_status_picker_open);
CIV3_ADAPTER(victory_status_picker_chosen, civ3::ui::victory_status_picker_chosen);
CIV3_ADAPTER(player_count_kings, civ3::players::count_kings);
