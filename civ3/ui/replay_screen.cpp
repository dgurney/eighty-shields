// The replay screen (civ3/include/civ3/ui/replay_screen.h): its destructors,
// its showing and set-up, and its slots of input and time.

#include "civ3/ui/native/advisors_form.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/audio.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/front_end.h"
#include "civ3/game/replay.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/native/picker.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_replay_background, "art\\Replay\\replay_background.pcx");
CIV3_STRING(str_replay_nav, "art\\Replay\\replay_nav.pcx");
CIV3_STRING(str_replay_progressbar, "art\\Replay\\replay_progressbar.pcx");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/ui/replay_screen.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/victory_status.h"

namespace civ3::ui {

namespace {

using B = ReplayScreen;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Replay the_replay() { return civ3::the_replay(); }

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
// The sound proxy its check box's window plays (event_hooks[3]): the
// interface's 13th, as the preferences' check boxes have it
// (civ3/game/audio_policy.cpp).
constexpr uint32_t check_box_sound = 13;
CIV3_GLOBAL(interface_sounds, interface_sounds, embed<SoundProxy>[63]);

// A label of the text labels' table (civ3/include/civ3/game/labels.h), as
// the text buffer checks it.
gaddr<char> label(uint32_t offset) {
	return engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[offset / ::civ3::labels::original_pointer_size].get());
}
// The text buffer (temp_str) made a label's text.
void set_temp(uint32_t offset) {
	civ3::temp_str().bytes()[0] = 0;
	const gaddr<char> text = label(offset);
	civ3::bytes_of(temp_str()).strcat(Bytes(text));
}

// The event list's rows emptied, as the originals inline the name list's
// clear: its body, called as C++ rather than through the guest, which makes
// the same calls of the list's slot 4 and its items' and nodes' deleting
// destructors as the inlined code.
void clear_rows_inline(NameList rows) { name_list_clear(rows); }

// The log's first turn shown again, its events emptied, inlined or by the
// clear's call, and the list's selection, top row and lines none.
void restart(B self, bool inline_clear) {
	self.turn().set(replay::first_turn_caught_up(the_replay(), self.view().ptr()));
	const NameList rows = self.events().base().rows();
	if (inline_clear) clear_rows_inline(rows);
	else name_list_clear(rows);
	self.events().base().selected() = 0;
	self.events().top() = 0;
	self.events().lines() = 0;
}

bool inside(B self, uint32_t rect, int32_t x, int32_t y) {
	const UiRect r = self.rects()[rect];
	return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top();
}

void refresh(B self) { self.as<::civ3::Window>().refresh(); }
void sound(uint32_t id) { game::play_sound_effect(id); }

int32_t turn_number(B self) { return self.turn()->turn(); }

// The log's last turn's number, which the original asks before it reads the
// turn shown's (0x0058d46a, 0x0058d4a7, 0x0058dcd8, 0x0058dd15): its catch-up
// adds turns after the last, but changes none of the turns before.
int32_t last_turn() { return replay::last_turn_number(the_replay()); }

} // namespace

void replay_screen_destruct(B self) {
	self.form().window().vtable() = CIV3_VTABLE(replay_screen_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(replay_screen_part_vtable);
	map_view_destruct(self.view());
	// The check box's and the list box's destructors, inlined: their own
	// part's, then their list part's and their form's.
	const CheckBox box = self.locate();
	civ3::ui::check_box_destruct(box.complete_form());
	civ3::ui::list_part_destruct(box.complete_list());
	engine::form_destruct(box.complete_form());
	destruct_button_inline(self.exit());
	const ListBox events = self.events();
	list_box_destruct(events.standalone_form());
	civ3::ui::list_part_destruct(events.standalone_part());
	engine::form_destruct(events.standalone_form());
	civ3::ui::picker_destruct(civ3::cast<civ3::Picker>(self.picker()));
	destruct_sprite(self.progress());
	for (uint32_t k = 5; k-- > 0;)
		crt::eh_vector_destructor_iterator(self.buttons()[3 * k].ptr(), Sprite::size, 3, code_of<&engine::sprite_destruct>());
	destruct_sprite(self.background());
	engine::form_destruct(self.form());
}

B replay_screen_delete(B self, uint32_t flags) {
	replay_screen_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

B replay_screen_surface_delete(Surface surface, uint32_t flags) {
	return replay_screen_delete(Form::from_surface(surface).as<B>(), flags);
}

void replay_screen_show(B self) {
	replay_screen_set_up(self);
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
	sound(sound_open);
	window_open(self.as<Window>(), 0u);
	self.exit().as<::civ3::Window>().open(0);
	close_popups(false);
	self.as<::civ3::Window>().run(0, 0, 0);
}

void replay_screen_set_up(B self) {
	// Its local surface, which the pictures are read into, at the
	// original's place below its exception registration.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	engine::surface_construct(surface);
	const int32_t left = (civ3::the_scenario().screen_width() - 0x400) / 2;
	self.left() = left;
	const int32_t top = (civ3::the_scenario().screen_height() - 0x300) / 2;
	self.top() = top;
	self.hovered() = B::none;
	self.tipped() = B::none;
	self.drawn() = 0;
	self.closing() = 0;
	engine::window_create(self.form(), left, top, 0x400, 0x300, nullptr, 0x20, the_main_screen().as<Window>(), Window::none(), engine::WindowFrameMetrics::none());
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
		engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 2);
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t width, int32_t height) {
		engine::sprite_from_surface(sprite, surface, x, y, width, height, 1, 1);
	};
	read(::source_literals::str_replay_background.ptr());
	cut(self.background(), 0, 0, 0x400, 0x300);
	engine::surface_release(surface);
	// The buttons' pictures: each button's column of the file, its states
	// a row each, 0x1e apart.
	read(::source_literals::str_replay_nav.ptr());
	for (int32_t y = 1, row = 0; y < 0x5b; y += 0x1e, ++row) {
		cut(self.buttons()[B::back_pictures + u32(row)], 1, y, 0x34, 0x1d);
		cut(self.buttons()[B::play_pictures + u32(row)], 0x36, y, 0x2c, 0x1d);
		cut(self.buttons()[B::stop_pictures + u32(row)], 0x63, y, 0x2b, 0x1d);
		cut(self.buttons()[B::forward_pictures + u32(row)], 0x8f, y, 0x36, 0x1d);
		cut(self.buttons()[B::rewind_pictures + u32(row)], 0xc6, y, 0x3d, 0x1d);
	}
	// The progress bar's, the whole of its file.
	read(::source_literals::str_replay_progressbar.ptr());
	int32_t width = 0, height = 0;
	if (const JglSurface image = drawing_surface(surface)) {
		height = image.height();
		if (const JglSurface again = drawing_surface(surface)) width = again.width();
	}
	cut(self.progress(), 0, 0, width, height);
	engine::surface_release(surface);
	// The buttons' rectangles (rect_set's right and bottom, the left and top
	// plus the size) and the map view's.
	const UiRect back = self.rects()[B::back_rect];
	back.left() = 0x180;
	back.top() = 0x188;
	back.right() = 0x1b4;
	back.bottom() = 0x1a5;
	const auto set = [&](uint32_t k, int32_t x, int32_t y, int32_t w, int32_t h) {
		engine::rect_set(self.rects()[k], u32(x), u32(y), u32(w), u32(h));
	};
	set(B::stop_rect, 0x1cc, 0x188, 0x2b, 0x1d);
	set(B::play_rect, 0x204, 0x188, 0x2c, 0x1d);
	set(B::forward_rect, 0x25a, 0x188, 0x36, 0x1d);
	set(B::rewind_rect, 0x127, 0x188, 0x3d, 0x1d);
	set(B::map_rect, 0x127, 0x8e, 0x1aa, 0xca);
	map_view_lay_out(self.view(), 0x1aa, 0xca, uint8_t{0});
	self.playing() = 0;
	self.stepped_at() = 0;
	self.turn().set(replay::first_turn_caught_up(the_replay(), self.view().ptr()));
	victory_status_set_up(net::screens::victory_status(), true);
	// The picker's drop list emptied, its selection, top row and lines none.
	const Picker picker = self.the_picker();
	const ListBox drop = picker.drop().as<ListBox>();
	name_list_clear(drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	// The histograph's measures, by their ids: the victory points only
	// under the rules that count them.
	const auto measure = [&](uint32_t offset, int32_t id) {
		set_temp(offset);
		picker_add(picker, temp_str().ptr(), id);
	};
	measure(labels::power, 1);
	measure(labels::score, 2);
	measure(labels::culture, 3);
	if (the_game().flags() & victory_point_rules) measure(labels::victory_points, 4);
	picker_create(picker, 0x182, 0x1b6, 0x64, 0x5a, self.form().window(), 0);
	civ3::ui::picker_select(picker, net::screens::victory_status().page());
	const auto font = [&](uint32_t size) { return civ3::ui::font_get(static_cast<int32_t>(size), 0); };
	const DrawingFont no_font{0};
	engine::surface_set_font(picker.field().form().surface(), font(0xc), no_font, no_font, no_font);
	civ3::ui::picker_reset(picker);
	self.rows() = 0;
	engine::tooltip_hide();
	engine::sprite_draw(self.background(), self.form().surface(), 0, 0, Palette::none());
	// The location check box, checked, of no text: "Show event location"
	// is drawn beside it (replay_screen_draw).
	const CheckBox box = self.locate();
	civ3::ui::check_box_reset(box);
	civ3::ui::list_part_set_bounds(box.base(), 0x217, 0x1b6, 0x10, 0x10, 0);
	civ3::ui::check_box_set_text(box, ::civ3::source_literals::str_none.ptr(), 0, 1);
	box.base().attach_to(self.form().window(), 0x217, 0x1b6, 0x1000120);
	box.window().as<::civ3::Window>().open(0);
	civ3::ui::check_box_set_checked(box, 1);
	box.window().as<::civ3::Window>().refresh();
	box.window().window().event_hooks()[3] = interface_sounds()[check_box_sound].ptr().as<WindowEventHook>();
	// The event list: rows of 0x14, black, the chosen row's fill a light
	// yellow (RGB555's: the original asks jgl's IsRGB565, slot 0xb4, before
	// each colour, which answers 0, jgl/include/jgl/surface.h).
	const ListBox events = self.events();
	civ3::ui::list_box_clear(events);
	civ3::ui::list_part_set_bounds(events.base(), 0x212, 0x1d4, 0x140, 0xd0, 0);
	events.selecting() = 1;
	events.base().unknown_4c() = 0x14;
	const DrawingFont f1 = font(0xe), f2 = font(0xe), f3 = font(0xe);
	civ3::ui::list_part_set_fonts(events.base(), f3, f2, f1);
	civ3::ui::list_set_normal_text_style(events.base(), static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	civ3::ui::list_set_selected_text_style(events.base(), static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	civ3::ui::list_set_alternate_text_style(events.base(), static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	events.unknown_18() = static_cast<int32_t>(0x80000000u);
	events.row_color() = 0x80007fdbu;
	events.unknown_20() = 0;
	events.unknown_40() = 0;
	events.base().unknown_b8() = 0;
	events.base().gap() = 0;
	events.window().window().flags() |= 0x80008;
	events.unknown_44() = 0;
	events.base().attach_to(self.form().window(), 0x212, 0x1d4, 0x20);
	events.window().as<::civ3::Window>().open(0);
	// The histograph's lines: opaque, a dark yellow (RGB555's, as above),
	// three pixels wide.
	engine::opengl_init(the_line_renderer(), self.form().surface());
	engine::opengl_set_opacity(the_line_renderer(), 0xff);
	engine::opengl_set_color(the_line_renderer(), 0x80005960u);
	engine::opengl_set_line_width(the_line_renderer(), 3);
	// The Exit button, the advisors' close button's pictures.
	const Button exit = self.exit();
	civ3::ui::button_create(exit, nullptr, 0, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0);
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = advisor_close_sprites()[k];
	set_temp(labels::exit_word);
	civ3::ui::button_set_tooltip(exit, civ3::temp_str().ptr());
	exit.as<::civ3::Window>().close();
	engine::surface_destruct(surface);
}

void replay_screen_mouse_move(B self, int32_t x, int32_t y) {
	// The tip's rectangle, whose address goes to the window's invalidate and
	// its tip, at the original's place.
	civ3::storage_t<UiRect> tip_storage{};
	const UiRect tip = civ3::local_view<UiRect>(tip_storage);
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
		if (!engine::window_shown(Window(self.popup_form()))) refresh(self);
	};
	for (const Tip& t : tips) {
		if (!inside(self, t.rect, x, y)) continue;
		const int32_t was = self.tipped();
		self.hovered() = t.button;
		if (was == t.button) return;
		self.tipped() = t.button;
		if (engine::feedback_on())
			engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
		redraw();
		tip.left() = x;
		tip.top() = y - 0x14;
		civ3::temp_str().bytes()[0] = 0;
		tip.right() = x + 0x14;
		tip.bottom() = y - 0xa;
		engine::window_invalidate(self.form().window(), tip);
		civ3::bytes_of(temp_str()).strcpy(Bytes(label(t.label)));
		engine::window_show_tip(self.form().window(), temp_str().ptr(), tip);
		return;
	}
	const int32_t was = self.tipped();
	self.hovered() = B::none;
	if (was == B::none) return;
	self.tipped() = B::none;
	redraw();
	engine::tooltip_hide();
}

void replay_screen_left_up(B self, int32_t x, int32_t y) {
	engine::tooltip_hide();
	civ3::ui::picker_close(civ3::cast<civ3::Picker>(self.picker()));
	const Replay log = the_replay();
	const MapView view = self.view();
	if (inside(self, B::back_rect, x, y)) {
		// Back one turn: the turn shown undone, and the turn before it shown
		// where it was drawn.
		self.playing() = 0;
		if (!self.turn().get()) {
			restart(self, false);
			if (!self.turn().get()) return sound(sound_back);
		}
		if (self.popup_open()) return sound(sound_back);
		if (!self.drawn()) self.turn().set(replay::previous_turn(log));
		replay_undraw_turn(log, view, uint8_t{0});
		self.drawn() = 0;
		refresh(self);
		return sound(sound_back);
	}
	if (inside(self, B::stop_rect, x, y)) {
		self.playing() = 0;
		refresh(self);
		return sound(sound_stop);
	}
	if (inside(self, B::play_rect, x, y)) {
		self.playing() = 1;
		self.stepped_at() = platform::timer::milliseconds();
		return sound(sound_play);
	}
	if (inside(self, B::forward_rect, x, y)) {
		// Forward one turn: the turn shown drawn, and the next one shown,
		// up to the log's last.
		self.playing() = 0;
		if (!self.turn().get()) restart(self, true);
		const int32_t last = last_turn();
		if (turn_number(self) <= last && !self.popup_open()) {
			if (!self.drawn()) replay_draw_turn(log, view);
			self.drawn() = 1;
			const int32_t now_last = last_turn();
			if (turn_number(self) < now_last) {
				self.turn().set(replay::next_turn(log));
				self.drawn() = 0;
			}
			refresh(self);
		}
		return sound(sound_play);
	}
	if (!inside(self, B::rewind_rect, x, y)) return;
	// Rewind: every turn shown so far undone, back to the first, and the
	// events emptied.
	self.playing() = 0;
	while (self.turn().get()) {
		if (!self.drawn()) self.turn().set(replay::previous_turn(log));
		self.drawn() = 0;
		replay_undraw_turn(log, view, uint8_t{1});
	}
	restart(self, true);
	self.rows() = 0;
	refresh(self);
	sound(sound_back);
}

uint32_t replay_screen_key(B self, int32_t, int32_t key) {
	if (key == key_escape || key == key_return) self.closing() = 1;
	return 1;
}

void replay_screen_command(B self, int32_t id) {
	if (id == 0) self.closing() = 1;
}

uint32_t replay_screen_tick(B self) {
	const Replay log = the_replay();
	const auto close = [&] {
		self.playing() = 0;
		restart(self, true);
		self.as<::civ3::Window>().end_modal();
		self.as<::civ3::Window>().close();
	};
	if (self.playing() && !self.popup_open()) {
		if (self.closing()) {
			close();
			return 1;
		}
		if (platform::timer::milliseconds() - self.stepped_at() > step_ms) {
			// Play's step: the turn shown drawn and the next one shown, play
			// stopped at the log's last turn.
			engine::tooltip_hide();
			if (!self.turn().get()) {
				restart(self, true);
			} else if (const int32_t last = last_turn(); turn_number(self) <= last) {
				if (!self.drawn()) replay_draw_turn(log, self.view());
				else self.playing() = 0;
				self.drawn() = 1;
				const int32_t now_last = last_turn();
				if (turn_number(self) < now_last) {
					self.turn().set(replay::next_turn(log));
					self.drawn() = 0;
				}
				self.stepped_at() = platform::timer::milliseconds();
				refresh(self);
			} else {
				self.playing() = 0;
				refresh(self);
			}
		}
	}
	if (self.closing()) close();
	return 1;
}

void replay_picker_choose(Picker self) {
	game::play_sound_effect(0xf);
	if (self.chosen() == -1) return;
	net::screens::victory_status().page() = self.chosen().get();
	window_refresh(the_replay_screen().form());
}

} // namespace civ3::ui

