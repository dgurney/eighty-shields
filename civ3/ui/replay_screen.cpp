// The replay screen (civ3/include/civ3/ui/replay_screen.h): its destructors,
// its showing and set-up, and its slots of input and time.

#include "platform/timer.h"
#include "civ3/ui/replay_screen.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/victory_status.h"

#include <cstring>

CIV3_HAND_WRITTEN(map_view_destruct);
CIV3_HAND_WRITTEN(check_box_form_part_destruct);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(picker_destruct);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(window_set_bounds);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(window_set_text_color);
CIV3_HAND_WRITTEN(list_set_selected_text_style);
CIV3_HAND_WRITTEN(list_set_alternate_text_style);
CIV3_HAND_WRITTEN(list_box_clear);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(map_view_lay_out);
CIV3_HAND_WRITTEN(replay_first_turn_caught_up);
CIV3_HAND_WRITTEN(replay_previous_turn);
CIV3_HAND_WRITTEN(replay_next_turn);
CIV3_HAND_WRITTEN(replay_last_turn_number);
CIV3_HAND_WRITTEN(replay_draw_turn);
CIV3_HAND_WRITTEN(replay_undraw_turn);
CIV3_HAND_WRITTEN(replay_screen_set_up);
CIV3_HAND_WRITTEN(replay_screen_destruct);
CIV3_HAND_WRITTEN(replay_screen_delete);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_close);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(check_box_reset);
CIV3_HAND_WRITTEN(check_box_set_text);
CIV3_HAND_WRITTEN(check_box_set_checked);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(eh_vector_destructor_iterator);
CIV3_HAND_WRITTEN(rect_set);

namespace civ3::ui {

namespace {

using B = ReplayScreen;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Replay the_replay(rc::Cpu& c) { return Replay(c, globals::replay); }

// The game's rules that count victory points (Game::flags), under which the
// histograph also offers them (score.h's HistoryTurn).
constexpr uint32_t victory_point_rules = 0x26000;
// The sounds the buttons play (play_sound_effect's): back and rewind's,
// stop's, play and forward's, the screen's opening.
constexpr uint32_t sound_back = 0x1f, sound_stop = 0x1b, sound_play = 0x20, sound_open = 0x15;
// The milliseconds between play's steps.
constexpr uint32_t step_ms = 500;
// The keys that close it.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;
// The list box's part's slot that attaches it (ListBoxBase::attach) and a
// form's slot that opens it (Window::open_slot).
constexpr uint32_t attach_slot = ListBoxBase::attach;
// The sound proxy its check box's window plays (event_hooks[3]): the
// interface's 13th, as the preferences' check boxes have it
// (civ3/game/audio_policy.cpp).
constexpr uint32_t check_box_sound = 13;

// A label of the text labels' table (civ3/include/civ3/game/labels.h), as
// the text buffer checks it.
uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}
// The text buffer (temp_str) made a label's text.
void set_temp(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t text = label(c, depth, offset);
	copy_str(c, globals::temp_str + u32(static_cast<int32_t>(std::strlen(ptr(c, globals::temp_str)))), text);
}

// The event list's rows emptied, as the originals inline the name list's
// clear: its body, called as C++ rather than through the guest, which makes
// the same calls of the list's slot 4 and its items' and nodes' deleting
// destructors as the inlined code.
void clear_rows_inline(rc::Cpu& c, NameList rows) { name_list_clear(c, rows); }

// The log's first turn shown again, its events emptied, inlined or by the
// clear's call, and the list's selection, top row and lines none.
void restart(rc::Cpu& c, uint32_t depth, B self, bool inline_clear) {
	self.turn().set(direct_at<replay::first_turn_caught_up>(c, depth, the_replay(c), self.view().addr));
	const NameList rows = self.events().base().rows();
	if (inline_clear) clear_rows_inline(c, rows);
	else direct_at<name_list_clear>(c, depth, rows);
	self.events().base().selected() = 0;
	self.events().top() = 0;
	self.events().lines() = 0;
}

bool inside(B self, uint32_t rect, int32_t x, int32_t y) {
	const UiRect r = self.rects()[rect];
	return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top();
}

void refresh(rc::Cpu& c, uint32_t depth, B self) { virtual_at(c, depth, self.addr, Window::refresh_slot); }
void sound(rc::Cpu& c, uint32_t depth, uint32_t id) { call_at(c, depth, civ3_play_sound_effect, {id}); }

int32_t turn_number(B self) { return ReplayTurn(self.mem, self.turn().get()).turn(); }

// The log's last turn's number, which the original asks before it reads the
// turn shown's (0x0058d46a, 0x0058d4a7, 0x0058dcd8, 0x0058dd15): its catch-up
// adds turns after the last, but changes none of the turns before.
int32_t last_turn(rc::Cpu& c, uint32_t depth) { return direct_at<replay::last_turn_number>(c, depth, the_replay(c)); }

} // namespace

void replay_screen_destruct(rc::Cpu& c, B self) {
	self.form().window().vtable() = globals::replay_screen_vtable;
	self.form().surface().vtable() = globals::replay_screen_part_vtable;
	call_method(c, civ3_map_view_destruct, self.view().addr);
	// The check box's and the list box's destructors, inlined: their own
	// part's, then their list part's and their form's.
	const CheckBox box = self.locate();
	call_method(c, civ3_check_box_form_part_destruct, box.addr + CheckBox::form_at);
	call_method(c, civ3_list_part_destruct, box.addr + CheckBox::base_at);
	call_method(c, civ3_form_destruct, box.addr + CheckBox::form_at);
	destruct_button_inline(c, self.exit().addr);
	const ListBox events = self.events();
	call_method(c, civ3_list_box_destruct, events.addr + ListBox::form_at);
	call_method(c, civ3_list_part_destruct, events.addr + ListBox::base_at);
	call_method(c, civ3_form_destruct, events.addr + ListBox::form_at);
	call_method(c, civ3_picker_destruct, self.picker().addr);
	destruct_sprite(c, self.progress().addr);
	for (uint32_t k = 5; k-- > 0;)
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.buttons()[3 * k].addr), Sprite::size, 3,
		                                           entries::sprite_destruct);
	destruct_sprite(c, self.background().addr);
	call_method(c, civ3_form_destruct, self.addr);
}

B replay_screen_delete(rc::Cpu& c, B self, uint32_t flags) {
	direct<replay_screen_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

B replay_screen_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<replay_screen_delete>(c, B(c, surface - Form::surface_at), flags);
}

void replay_screen_show(rc::Cpu& c, B self) {
	constexpr uint32_t depth = 4;
	direct_at<replay_screen_set_up>(c, depth, self);
	const auto rect = [&](uint32_t k, int32_t left, int32_t top, int32_t right, int32_t bottom) {
		const UiRect r = self.rects()[k];
		r.left() = left;
		r.top() = top;
		r.right() = right;
		r.bottom() = bottom;
	};
	rect(B::back_rect, 0x180, 0x188, 0x1b4, 0x1a5);
	rect(B::stop_rect, 0x1cc, 0x188, 0x1f7, 0x1a5);
	rect(B::play_rect, 0x204, 0x188, 0x230, 0x1a5);
	rect(B::forward_rect, 0x25a, 0x188, 0x290, 0x1a5);
	rect(B::rewind_rect, 0x127, 0x188, 0x164, 0x1a5);
	rect(B::map_rect, 0x127, 0x8e, 0x2d1, 0x158);
	sound(c, depth, sound_open);
	direct_at<window_open>(c, depth, Window(c, self.addr), 0u);
	virtual_at(c, depth, self.exit().addr, Window::open_slot, {0});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self.addr, Window::run_slot, {0, 0, 0});
}

void replay_screen_set_up(rc::Cpu& c, B self) {
	// Its local surface, which the pictures are read into, at the
	// original's place below its exception registration.
	constexpr uint32_t depth = 0x2d4;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - 0x400) / 2;
	self.left() = left;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - 0x300) / 2;
	self.top() = top;
	self.hovered() = B::none;
	self.tipped() = B::none;
	self.drawn() = 0;
	self.closing() = 0;
	method_at(c, depth, civ3_window_create, self.addr,
	          {u32(left), u32(top), 0x400, 0x300, 0, 0x20, globals::main_screen, 0, 0});
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2});
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, uint32_t width, uint32_t height) {
		method_at(c, depth, civ3_sprite_from_surface, sprite.addr, {surface, u32(x), u32(y), width, height, 1, 1});
	};
	read(globals::str_replay_background);
	cut(self.background(), 0, 0, 0x400, 0x300);
	method_at(c, depth, civ3_surface_release, surface);
	// The buttons' pictures: each button's column of the file, its states
	// a row each, 0x1e apart.
	read(globals::str_replay_nav);
	for (int32_t y = 1, row = 0; y < 0x5b; y += 0x1e, ++row) {
		cut(self.buttons()[B::back_pictures + u32(row)], 1, y, 0x34, 0x1d);
		cut(self.buttons()[B::play_pictures + u32(row)], 0x36, y, 0x2c, 0x1d);
		cut(self.buttons()[B::stop_pictures + u32(row)], 0x63, y, 0x2b, 0x1d);
		cut(self.buttons()[B::forward_pictures + u32(row)], 0x8f, y, 0x36, 0x1d);
		cut(self.buttons()[B::rewind_pictures + u32(row)], 0xc6, y, 0x3d, 0x1d);
	}
	// The progress bar's, the whole of its file.
	read(globals::str_replay_progressbar);
	const Surface read_into(c, surface);
	uint32_t width = 0, height = 0;
	if (const uint32_t jgl = read_into.jgl_surface()) {
		height = virtual_at(c, depth, jgl, 0xdc);
		if (const uint32_t again = read_into.jgl_surface()) width = virtual_at(c, depth, again, 0xd8);
	}
	cut(self.progress(), 0, 0, width, height);
	method_at(c, depth, civ3_surface_release, surface);
	// The buttons' rectangles (rect_set's right and bottom, the left and top
	// plus the size) and the map view's.
	const UiRect back = self.rects()[B::back_rect];
	back.left() = 0x180;
	back.top() = 0x188;
	back.right() = 0x1b4;
	back.bottom() = 0x1a5;
	const auto set = [&](uint32_t k, int32_t x, int32_t y, int32_t w, int32_t h) {
		call_at(c, depth, civ3_rect_set, {self.rects()[k].addr, u32(x), u32(y), u32(w), u32(h)});
	};
	set(B::stop_rect, 0x1cc, 0x188, 0x2b, 0x1d);
	set(B::play_rect, 0x204, 0x188, 0x2c, 0x1d);
	set(B::forward_rect, 0x25a, 0x188, 0x36, 0x1d);
	set(B::rewind_rect, 0x127, 0x188, 0x3d, 0x1d);
	set(B::map_rect, 0x127, 0x8e, 0x1aa, 0xca);
	direct_at<map_view_lay_out>(c, depth, self.view(), 0x1aa, 0xca, uint8_t{0});
	self.playing() = 0;
	self.stepped_at() = 0;
	self.turn().set(direct_at<replay::first_turn_caught_up>(c, depth, the_replay(c), self.view().addr));
	direct_at<victory_status_set_up>(c, depth, VictoryStatus(c, globals::victory_status), true);
	// The picker's drop list emptied, its selection, top row and lines none.
	const Picker picker = self.the_picker();
	const ListBox drop(c, picker.addr + Picker::drop_list_at);
	direct_at<name_list_clear>(c, depth, drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	// The histograph's measures, by their ids: the victory points only
	// under the rules that count them.
	const auto measure = [&](uint32_t offset, uint32_t id) {
		set_temp(c, depth, offset);
		method_at(c, depth, civ3_picker_add, picker.addr, {globals::temp_str, id});
	};
	measure(labels::power, 1);
	measure(labels::score, 2);
	measure(labels::culture, 3);
	if (the_game(c).flags() & victory_point_rules) measure(labels::victory_points, 4);
	method_at(c, depth, civ3_picker_create, picker.addr, {0x182, 0x1b6, 0x64, 0x5a, self.addr, 0});
	method_at(c, depth, civ3_picker_select, picker.addr, {u32(VictoryStatus(c, globals::victory_status).page())});
	const auto font = [&](uint32_t size) { return call_at(c, depth, civ3_font_get, {size, 0, 0}); };
	method_at(c, depth, civ3_surface_set_font, picker.field().form().surface().addr, {font(0xc), 0, 0, 0});
	method_at(c, depth, civ3_picker_reset, picker.addr);
	self.rows() = 0;
	call_at(c, depth, civ3_tooltip_hide);
	method_at(c, depth, civ3_sprite_draw, self.background().addr, {self.form().surface().addr, 0, 0, 0});
	// The location check box, checked, of no text: "Show event location"
	// is drawn beside it (replay_screen_draw).
	const CheckBox box = self.locate();
	method_at(c, depth, civ3_check_box_reset, box.addr);
	method_at(c, depth, civ3_window_set_bounds, box.base().addr, {0x217, 0x1b6, 0x10, 0x10, 0});
	method_at(c, depth, civ3_check_box_set_text, box.addr, {globals::str_none, 0, 1});
	virtual_at(c, depth, box.base().addr, attach_slot, {self.addr, 0x217, 0x1b6, 0x1000120});
	virtual_at(c, depth, box.window().addr, Window::open_slot, {0});
	method_at(c, depth, civ3_check_box_set_checked, box.addr, {1});
	virtual_at(c, depth, box.window().addr, Window::refresh_slot);
	box.window().window().event_hooks()[3] = globals::interface_sounds + check_box_sound * sizeof(SoundProxyLayout);
	// The event list: rows of 0x14, black, the chosen row's fill a light
	// yellow (RGB555's: the original asks jgl's IsRGB565, slot 0xb4, before
	// each colour, which answers 0, jgl/include/jgl/surface.h).
	const ListBox events = self.events();
	method_at(c, depth, civ3_list_box_clear, events.addr);
	method_at(c, depth, civ3_window_set_bounds, events.base().addr, {0x212, 0x1d4, 0x140, 0xd0, 0});
	events.selecting() = 1;
	events.base().unknown_4c() = 0x14;
	const uint32_t f1 = font(0xe), f2 = font(0xe), f3 = font(0xe);
	method_at(c, depth, civ3_window_set_font, events.base().addr, {f3, f2, f1});
	method_at(c, depth, civ3_window_set_text_color, events.base().addr, {0x80000000, 0xffffffff, 1, 1});
	method_at(c, depth, civ3_list_set_selected_text_style, events.base().addr, {0x80000000, 0xffffffff, 1, 1});
	method_at(c, depth, civ3_list_set_alternate_text_style, events.base().addr, {0x80000000, 0xffffffff, 1, 1});
	events.unknown_18() = static_cast<int32_t>(0x80000000u);
	events.row_color() = 0x80007fdbu;
	events.unknown_20() = 0;
	events.unknown_40() = 0;
	events.base().unknown_b8() = 0;
	events.base().gap() = 0;
	events.window().window().flags() |= 0x80008;
	events.unknown_44() = 0;
	virtual_at(c, depth, events.base().addr, attach_slot, {self.addr, 0x212, 0x1d4, 0x20});
	virtual_at(c, depth, events.window().addr, Window::open_slot, {0});
	// The histograph's lines: opaque, a dark yellow (RGB555's, as above),
	// three pixels wide.
	method_at(c, depth, civ3_opengl_init, globals::opengl_renderer, {self.form().surface().addr});
	method_at(c, depth, civ3_opengl_set_opacity, globals::opengl_renderer, {0xff});
	method_at(c, depth, civ3_opengl_set_color, globals::opengl_renderer, {0x80005960u});
	method_at(c, depth, civ3_opengl_set_line_width, globals::opengl_renderer, {3});
	// The Exit button, the advisors' close button's pictures.
	const Button exit = self.exit();
	method_at(c, depth, civ3_button_create, exit.addr, {0, 0, 0x3b8, 0x2ce, 0x48, 0x30, self.addr, 0});
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = globals::advisor_close_sprites + k * Sprite::size;
	set_temp(c, depth, labels::exit_word);
	method_at(c, depth, civ3_button_set_tooltip, exit.addr, {globals::temp_str});
	virtual_at(c, depth, exit.addr, Window::close_slot);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void replay_screen_mouse_move(rc::Cpu& c, B self, int32_t x, int32_t y) {
	// The tip's rectangle, whose address goes to the window's invalidate and
	// its tip, at the original's place.
	constexpr uint32_t depth = 0x1c;
	const UiRect tip(c, c.esp - 0x10);
	struct Tip {
		uint32_t rect;
		B::Button button;
		uint32_t label;
	};
	static constexpr Tip tips[] = {
	    {B::back_rect, B::back, labels::replay_back},       {B::stop_rect, B::stop, labels::replay_stop},
	    {B::play_rect, B::play, labels::replay_play},       {B::forward_rect, B::forward, labels::replay_forward},
	    {B::rewind_rect, B::rewind, labels::replay_rewind},
	};
	const auto redraw = [&] {
		if (!method_at(c, depth, civ3_window_shown, self.popup_form())) refresh(c, depth, self);
	};
	for (const Tip& t : tips) {
		if (!inside(self, t.rect, x, y)) continue;
		const int32_t was = self.tipped();
		self.hovered() = t.button;
		if (was == t.button) return;
		self.tipped() = t.button;
		if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_mouseoverleft});
		redraw();
		tip.left() = x;
		tip.top() = y - 0x14;
		rc::wr8(c.mem, globals::temp_str, 0);
		tip.right() = x + 0x14;
		tip.bottom() = y - 0xa;
		method_at(c, depth, civ3_window_invalidate, self.addr, {tip.addr});
		copy_str(c, globals::temp_str, label(c, depth, t.label));
		method_at(c, depth, civ3_window_show_tip, self.addr, {globals::temp_str, tip.addr});
		return;
	}
	const int32_t was = self.tipped();
	self.hovered() = B::none;
	if (was == B::none) return;
	self.tipped() = B::none;
	redraw();
	call_at(c, depth, civ3_tooltip_hide);
}

void replay_screen_left_up(rc::Cpu& c, B self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x10;
	call_at(c, depth, civ3_tooltip_hide);
	method_at(c, depth, civ3_picker_close, self.picker().addr);
	const Replay log = the_replay(c);
	const MapView view = self.view();
	if (inside(self, B::back_rect, x, y)) {
		// Back one turn: the turn shown undone, and the turn before it shown
		// where it was drawn.
		self.playing() = 0;
		if (!self.turn().get()) {
			restart(c, depth, self, false);
			if (!self.turn().get()) return sound(c, depth, sound_back);
		}
		if (self.popup_open()) return sound(c, depth, sound_back);
		if (!self.drawn()) self.turn().set(direct_at<replay::previous_turn>(c, depth, log));
		direct_at<replay_undraw_turn>(c, depth, log, view, uint8_t{0});
		self.drawn() = 0;
		refresh(c, depth, self);
		return sound(c, depth, sound_back);
	}
	if (inside(self, B::stop_rect, x, y)) {
		self.playing() = 0;
		refresh(c, depth, self);
		return sound(c, depth, sound_stop);
	}
	if (inside(self, B::play_rect, x, y)) {
		self.playing() = 1;
		self.stepped_at() = platform_at<platform::timer::milliseconds>(c, depth);
		return sound(c, depth, sound_play);
	}
	if (inside(self, B::forward_rect, x, y)) {
		// Forward one turn: the turn shown drawn, and the next one shown,
		// up to the log's last.
		self.playing() = 0;
		if (!self.turn().get()) restart(c, depth, self, true);
		const int32_t last = last_turn(c, depth);
		if (turn_number(self) <= last && !self.popup_open()) {
			if (!self.drawn()) direct_at<replay_draw_turn>(c, depth, log, view.addr);
			self.drawn() = 1;
			const int32_t now_last = last_turn(c, depth);
			if (turn_number(self) < now_last) {
				self.turn().set(direct_at<replay::next_turn>(c, depth, log));
				self.drawn() = 0;
			}
			refresh(c, depth, self);
		}
		return sound(c, depth, sound_play);
	}
	if (!inside(self, B::rewind_rect, x, y)) return;
	// Rewind: every turn shown so far undone, back to the first, and the
	// events emptied.
	self.playing() = 0;
	while (self.turn().get()) {
		if (!self.drawn()) self.turn().set(direct_at<replay::previous_turn>(c, depth, log));
		self.drawn() = 0;
		direct_at<replay_undraw_turn>(c, depth, log, view, uint8_t{1});
	}
	restart(c, depth, self, true);
	self.rows() = 0;
	refresh(c, depth, self);
	sound(c, depth, sound_back);
}

uint32_t replay_screen_key(rc::Cpu&, B self, int32_t, int32_t key) {
	if (key == key_escape || key == key_return) self.closing() = 1;
	return 1;
}

void replay_screen_command(rc::Cpu&, B self, int32_t id) {
	if (id == 0) self.closing() = 1;
}

uint32_t replay_screen_tick(rc::Cpu& c, B self) {
	constexpr uint32_t depth = 0x14;
	const Replay log = the_replay(c);
	const auto close = [&] {
		self.playing() = 0;
		restart(c, depth, self, true);
		virtual_at(c, depth, self.addr, Window::end_modal_slot);
		virtual_at(c, depth, self.addr, Window::close_slot);
	};
	if (self.playing() && !self.popup_open()) {
		if (self.closing()) {
			close();
			return 1;
		}
		if (platform_at<platform::timer::milliseconds>(c, depth) - self.stepped_at() > step_ms) {
			// Play's step: the turn shown drawn and the next one shown, play
			// stopped at the log's last turn.
			call_at(c, depth, civ3_tooltip_hide);
			if (!self.turn().get()) {
				restart(c, depth, self, true);
			} else if (const int32_t last = last_turn(c, depth); turn_number(self) <= last) {
				if (!self.drawn()) direct_at<replay_draw_turn>(c, depth, log, self.view().addr);
				else self.playing() = 0;
				self.drawn() = 1;
				const int32_t now_last = last_turn(c, depth);
				if (turn_number(self) < now_last) {
					self.turn().set(direct_at<replay::next_turn>(c, depth, log));
					self.drawn() = 0;
				}
				self.stepped_at() = platform_at<platform::timer::milliseconds>(c, depth);
				refresh(c, depth, self);
			} else {
				self.playing() = 0;
				refresh(c, depth, self);
			}
		}
	}
	if (self.closing()) close();
	return 1;
}

void replay_picker_choose(rc::Cpu& c, Picker self) {
	call(c, civ3_play_sound_effect, {0xf});
	if (self.chosen() == -1) return;
	VictoryStatus(c, globals::victory_status).page() = self.chosen().get();
	direct<window_refresh>(c, Form(c, globals::replay_screen));
}

} // namespace civ3::ui

CIV3_ADAPTER(replay_screen_destruct, civ3::ui::replay_screen_destruct);
CIV3_ADAPTER(replay_screen_delete, civ3::ui::replay_screen_delete);
CIV3_ADAPTER(replay_screen_surface_delete, civ3::ui::replay_screen_surface_delete);
CIV3_ADAPTER(replay_screen_show, civ3::ui::replay_screen_show);
CIV3_ADAPTER(replay_screen_set_up, civ3::ui::replay_screen_set_up);
CIV3_ADAPTER(replay_screen_mouse_move, civ3::ui::replay_screen_mouse_move);
CIV3_ADAPTER(replay_screen_left_up, civ3::ui::replay_screen_left_up);
CIV3_ADAPTER(replay_screen_key, civ3::ui::replay_screen_key);
CIV3_ADAPTER(replay_screen_command, civ3::ui::replay_screen_command);
CIV3_ADAPTER(replay_screen_tick, civ3::ui::replay_screen_tick);
CIV3_ADAPTER(replay_picker_choose, civ3::ui::replay_picker_choose);
