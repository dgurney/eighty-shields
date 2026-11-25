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

Replay the_replay(rc::Cpu& c) { return civ3::the_replay(c); }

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
uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c),
		text_labels(c)[offset / sizeof(gaddr<const char>)].get()).addr;
}
// The text buffer (temp_str) made a label's text.
void set_temp(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	civ3::temp_str(c).bytes()[0] = 0;
	const uint32_t text = label(c, depth, offset);
	Bytes(c, temp_str(c).addr).strcat(Bytes(c, text));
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

void refresh(rc::Cpu& c, uint32_t depth, B self) { ::civ3::Window(c, self.addr).refresh_at(c, depth); }
void sound(rc::Cpu& c, uint32_t depth, uint32_t id) { direct_at<game::play_sound_effect>(c, depth, id); }

int32_t turn_number(B self) { return ReplayTurn(self.mem, self.turn().get()).turn(); }

// The log's last turn's number, which the original asks before it reads the
// turn shown's (0x0058d46a, 0x0058d4a7, 0x0058dcd8, 0x0058dd15): its catch-up
// adds turns after the last, but changes none of the turns before.
int32_t last_turn(rc::Cpu& c, uint32_t depth) { return direct_at<replay::last_turn_number>(c, depth, the_replay(c)); }

} // namespace

void replay_screen_destruct(rc::Cpu& c, B self) {
	self.form().window().vtable() = CIV3_VTABLE(replay_screen_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(replay_screen_part_vtable).addr;
	direct<map_view_destruct>(c, self.view().addr);
	// The check box's and the list box's destructors, inlined: their own
	// part's, then their list part's and their form's.
	const CheckBox box = self.locate();
	civ3::direct<civ3::ui::check_box_destruct>(c, box.complete_form());
	civ3::direct<civ3::ui::list_part_destruct>(c, box.complete_list());
	direct<engine::form_destruct>(c, box.complete_form());
	destruct_button_inline(c, self.exit().addr);
	const ListBox events = self.events();
	direct<list_box_destruct>(c, events.standalone_form());
	civ3::direct<civ3::ui::list_part_destruct>(c, events.standalone_part());
	direct<engine::form_destruct>(c, events.standalone_form());
	civ3::direct<civ3::ui::picker_destruct>(c, civ3::Picker(c, self.picker().addr));
	destruct_sprite(c, self.progress().addr);
	for (uint32_t k = 5; k-- > 0;)
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.buttons()[3 * k].addr), Sprite::size, 3,
		                                           code_of<&engine::sprite_destruct>().addr);
	destruct_sprite(c, self.background().addr);
	direct<engine::form_destruct>(c, self.form());
}

B replay_screen_delete(rc::Cpu& c, B self, uint32_t flags) {
	direct<replay_screen_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

B replay_screen_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<replay_screen_delete>(c, B(c, Form::from_surface(Surface(c, surface)).addr), flags);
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
	::civ3::Window(c, self.exit().addr).open_at(c, depth, 0);
	direct_at<close_popups>(c, depth, false);
	::civ3::Window(c, self.addr).run_at(c, depth, 0, 0, 0);
}

void replay_screen_set_up(rc::Cpu& c, B self) {
	// Its local surface, which the pictures are read into, at the
	// original's place below its exception registration.
	constexpr uint32_t depth = 0x2d4;
	const Surface surface = Frame(c).local<Surface>(0x2c4);
	direct_at<engine::surface_construct>(c, depth, surface);
	const int32_t left = (civ3::the_scenario(c).screen_width() - 0x400) / 2;
	self.left() = left;
	const int32_t top = (civ3::the_scenario(c).screen_height() - 0x300) / 2;
	self.top() = top;
	self.hovered() = B::none;
	self.tipped() = B::none;
	self.drawn() = 0;
	self.closing() = 0;
	direct_at<engine::window_create>(c, depth, self.form(), left, top, 0x400, 0x300, 0, 0x20,
		Window(c, the_main_screen(c).addr), Window(c, 0), engine::WindowFrameMetrics(c, 0));
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true).addr;
		direct_at<engine::pcx_read>(c, depth, surface, path, 0, 0, 0x100, 2);
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t width, int32_t height) {
		direct_at<engine::sprite_from_surface>(c, depth, sprite, surface, x, y, width, height, 1, 1);
	};
	read(::source_literals::str_replay_background.ptr().addr);
	cut(self.background(), 0, 0, 0x400, 0x300);
	direct_at<engine::surface_release>(c, depth, surface);
	// The buttons' pictures: each button's column of the file, its states
	// a row each, 0x1e apart.
	read(::source_literals::str_replay_nav.ptr().addr);
	for (int32_t y = 1, row = 0; y < 0x5b; y += 0x1e, ++row) {
		cut(self.buttons()[B::back_pictures + u32(row)], 1, y, 0x34, 0x1d);
		cut(self.buttons()[B::play_pictures + u32(row)], 0x36, y, 0x2c, 0x1d);
		cut(self.buttons()[B::stop_pictures + u32(row)], 0x63, y, 0x2b, 0x1d);
		cut(self.buttons()[B::forward_pictures + u32(row)], 0x8f, y, 0x36, 0x1d);
		cut(self.buttons()[B::rewind_pictures + u32(row)], 0xc6, y, 0x3d, 0x1d);
	}
	// The progress bar's, the whole of its file.
	read(::source_literals::str_replay_progressbar.ptr().addr);
	int32_t width = 0, height = 0;
	if (const JglSurface image = drawing_surface(c, surface)) {
		height = image.height_at(c, depth);
		if (const JglSurface again = drawing_surface(c, surface)) width = again.width_at(c, depth);
	}
	cut(self.progress(), 0, 0, width, height);
	direct_at<engine::surface_release>(c, depth, surface);
	// The buttons' rectangles (rect_set's right and bottom, the left and top
	// plus the size) and the map view's.
	const UiRect back = self.rects()[B::back_rect];
	back.left() = 0x180;
	back.top() = 0x188;
	back.right() = 0x1b4;
	back.bottom() = 0x1a5;
	const auto set = [&](uint32_t k, int32_t x, int32_t y, int32_t w, int32_t h) {
		direct_at<engine::rect_set>(c, depth, self.rects()[k], u32(x), u32(y), u32(w), u32(h));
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
	direct_at<victory_status_set_up>(c, depth, net::screens::victory_status(c), true);
	// The picker's drop list emptied, its selection, top row and lines none.
	const Picker picker = self.the_picker();
	const ListBox drop(c, picker.drop().addr);
	direct_at<name_list_clear>(c, depth, drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	// The histograph's measures, by their ids: the victory points only
	// under the rules that count them.
	const auto measure = [&](uint32_t offset, int32_t id) {
		set_temp(c, depth, offset);
		direct_at<picker_add>(c, depth, picker, temp_str(c).addr, id);
	};
	measure(labels::power, 1);
	measure(labels::score, 2);
	measure(labels::culture, 3);
	if (the_game(c).flags() & victory_point_rules) measure(labels::victory_points, 4);
	direct_at<picker_create>(c, depth, picker, 0x182, 0x1b6, 0x64, 0x5a, self.form().window(), 0);
	civ3::direct_at<civ3::ui::picker_select>(c, depth, civ3::Picker(c, picker.addr),
		net::screens::victory_status(c).page());
	const auto font = [&](uint32_t size) { return civ3::ui::font_get_at(c, depth, static_cast<int32_t>(size), 0, 0).addr; };
	const DrawingFont no_font{c, 0};
	direct_at<engine::surface_set_font>(c, depth, picker.field().form().surface(), DrawingFont(c, font(0xc)),
		no_font, no_font, no_font);
	civ3::direct_at<civ3::ui::picker_reset>(c, depth, civ3::Picker(c, picker.addr));
	self.rows() = 0;
	direct_at<engine::tooltip_hide>(c, depth);
	direct_at<engine::sprite_draw>(c, depth, self.background(), self.form().surface(), 0, 0, Palette(c, 0));
	// The location check box, checked, of no text: "Show event location"
	// is drawn beside it (replay_screen_draw).
	const CheckBox box = self.locate();
	civ3::direct_at<civ3::ui::check_box_reset>(c, depth, civ3::CheckBox(c, box.addr));
	civ3::direct_at<civ3::ui::list_part_set_bounds>(c, depth, civ3::ListBoxBase(c, box.base().addr), 0x217, 0x1b6,
		0x10, 0x10, 0);
	civ3::direct_at<civ3::ui::check_box_set_text>(c, depth, civ3::CheckBox(c, box.addr),
		::civ3::source_literals::str_none.ptr().addr, 0, 1);
	box.base().attach_to_at(c, depth, self.form().window(), 0x217, 0x1b6, 0x1000120);
	::civ3::Window(c, box.window().addr).open_at(c, depth, 0);
	civ3::direct_at<civ3::ui::check_box_set_checked>(c, depth, civ3::CheckBox(c, box.addr), 1);
	::civ3::Window(c, box.window().addr).refresh_at(c, depth);
	box.window().window().event_hooks()[3] = interface_sounds(c)[check_box_sound].addr;
	// The event list: rows of 0x14, black, the chosen row's fill a light
	// yellow (RGB555's: the original asks jgl's IsRGB565, slot 0xb4, before
	// each colour, which answers 0, jgl/include/jgl/surface.h).
	const ListBox events = self.events();
	civ3::direct_at<civ3::ui::list_box_clear>(c, depth, civ3::ListBox(c, events.addr));
	civ3::direct_at<civ3::ui::list_part_set_bounds>(c, depth, civ3::ListBoxBase(c, events.base().addr), 0x212, 0x1d4,
		0x140, 0xd0, 0);
	events.selecting() = 1;
	events.base().unknown_4c() = 0x14;
	const uint32_t f1 = font(0xe), f2 = font(0xe), f3 = font(0xe);
	civ3::direct_at<civ3::ui::list_part_set_fonts>(c, depth, civ3::ListBoxBase(c, events.base().addr),
		civ3::DrawingFont(c, f3), f2, f1);
	civ3::direct_at<civ3::ui::list_set_normal_text_style>(c, depth, civ3::ListBoxBase(c, events.base().addr),
		static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	civ3::direct_at<civ3::ui::list_set_selected_text_style>(c, depth, civ3::ListBoxBase(c, events.base().addr),
		static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	civ3::direct_at<civ3::ui::list_set_alternate_text_style>(c, depth, civ3::ListBoxBase(c, events.base().addr),
		static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	events.unknown_18() = static_cast<int32_t>(0x80000000u);
	events.row_color() = 0x80007fdbu;
	events.unknown_20() = 0;
	events.unknown_40() = 0;
	events.base().unknown_b8() = 0;
	events.base().gap() = 0;
	events.window().window().flags() |= 0x80008;
	events.unknown_44() = 0;
	events.base().attach_to_at(c, depth, self.form().window(), 0x212, 0x1d4, 0x20);
	::civ3::Window(c, events.window().addr).open_at(c, depth, 0);
	// The histograph's lines: opaque, a dark yellow (RGB555's, as above),
	// three pixels wide.
	direct_at<engine::opengl_init>(c, depth, the_line_renderer(c), self.form().surface());
	direct_at<engine::opengl_set_opacity>(c, depth, the_line_renderer(c), 0xff);
	direct_at<engine::opengl_set_color>(c, depth, the_line_renderer(c), 0x80005960u);
	direct_at<engine::opengl_set_line_width>(c, depth, the_line_renderer(c), 3);
	// The Exit button, the advisors' close button's pictures.
	const Button exit = self.exit();
	civ3::direct_at<civ3::ui::button_create>(c, depth, civ3::Button(c, exit.addr), 0, 0, 0x3b8, 0x2ce, 0x48, 0x30,
		self.addr, 0);
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = advisor_close_sprites(c)[k].addr;
	set_temp(c, depth, labels::exit_word);
	civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, civ3::Button(c, exit.addr), civ3::temp_str(c).addr);
	::civ3::Window(c, exit.addr).close_at(c, depth);
	direct_at<engine::surface_destruct>(c, depth, surface);
}

void replay_screen_mouse_move(rc::Cpu& c, B self, int32_t x, int32_t y) {
	// The tip's rectangle, whose address goes to the window's invalidate and
	// its tip, at the original's place.
	constexpr uint32_t depth = 0x1c;
	const UiRect tip = civ3::Frame(c).local<UiRect>(0x10);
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
		if (!direct_at<engine::window_shown>(c, depth, Window(c, self.popup_form()))) refresh(c, depth, self);
	};
	for (const Tip& t : tips) {
		if (!inside(self, t.rect, x, y)) continue;
		const int32_t was = self.tipped();
		self.hovered() = t.button;
		if (was == t.button) return;
		self.tipped() = t.button;
		if (direct_at<engine::feedback_on>(c, depth))
			direct_at<engine::feedback_play>(c, depth, ::civ3::source_literals::str_mouseoverleft.ptr());
		redraw();
		tip.left() = x;
		tip.top() = y - 0x14;
		civ3::temp_str(c).bytes()[0] = 0;
		tip.right() = x + 0x14;
		tip.bottom() = y - 0xa;
		direct_at<engine::window_invalidate>(c, depth, self.form().window(), tip);
		Bytes(c, temp_str(c).addr).strcpy(Bytes(c, label(c, depth, t.label)));
		direct_at<engine::window_show_tip>(c, depth, self.form().window(), temp_str(c).addr, tip);
		return;
	}
	const int32_t was = self.tipped();
	self.hovered() = B::none;
	if (was == B::none) return;
	self.tipped() = B::none;
	redraw();
	direct_at<engine::tooltip_hide>(c, depth);
}

void replay_screen_left_up(rc::Cpu& c, B self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x10;
	direct_at<engine::tooltip_hide>(c, depth);
	civ3::direct_at<civ3::ui::picker_close>(c, depth, civ3::Picker(c, self.picker().addr));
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
			if (!self.drawn()) direct_at<replay_draw_turn>(c, depth, log, view);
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
		::civ3::Window(c, self.addr).end_modal_at(c, depth);
		::civ3::Window(c, self.addr).close_at(c, depth);
	};
	if (self.playing() && !self.popup_open()) {
		if (self.closing()) {
			close();
			return 1;
		}
		if (platform_at<platform::timer::milliseconds>(c, depth) - self.stepped_at() > step_ms) {
			// Play's step: the turn shown drawn and the next one shown, play
			// stopped at the log's last turn.
			direct_at<engine::tooltip_hide>(c, depth);
			if (!self.turn().get()) {
				restart(c, depth, self, true);
			} else if (const int32_t last = last_turn(c, depth); turn_number(self) <= last) {
				if (!self.drawn()) direct_at<replay_draw_turn>(c, depth, log, self.view());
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
	direct<game::play_sound_effect>(c, 0xf);
	if (self.chosen() == -1) return;
	net::screens::victory_status(c).page() = self.chosen().get();
	direct<window_refresh>(c, the_replay_screen(c).form());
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
