// The replay screen (civ3/include/civ3/ui/replay_screen.h): its destructors,
// its showing and set-up, and its slots of input and time.

#include "civ3/ui/advisors_form.h"
#include "civ3/engine/state.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/guest/global.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/front_end.h"
#include "civ3/game/replay.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/picker.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"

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
#include "civ3/ui/state.h"
#include "civ3/ui/victory_status.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

namespace civ3::ui {

namespace {

using B = ReplayScreen;

Replay* the_replay() { return &civ3::the_replay(); }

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

// A label of the text labels' table (civ3/include/civ3/game/labels.h), as
// the text buffer checks it.
// The text buffer (temp_str) made a label's text.
void set_temp(uint32_t offset) {
	civ3::temp_str()[0] = 0;
	char* const text = civ3::labels::get(offset);
	civ3::temp_str().append(cstr::view(text));
}

// The event list's rows emptied, as the originals inline the name list's
// clear: its body, called as C++ rather than through the guest, which makes
// the same calls of the list's slot 4 and its items' and nodes' deleting
// destructors as the inlined code.
void clear_rows_inline(NameList* rows) { rows->clear_names(); }

// The log's first turn shown again, its events emptied, inlined or by the
// clear's call, and the list's selection, top row and lines none.
void restart(B* self, bool inline_clear) {
	self->turn = ui::the_replay()->first_turn_caught_up(&self->view);
	NameList* rows = &self->events.base()->rows;
	if (inline_clear) clear_rows_inline(rows);
	else rows->clear_names();
	self->events.base()->selected = 0;
	self->events.top = 0;
	self->events.lines = 0;
}

bool inside(B* self, uint32_t rect, int32_t x, int32_t y) {
	UiRect* r = &self->rects[static_cast<int32_t>(rect)];
	return x >= r->left && x <= r->right && y <= r->bottom && y >= r->top;
}

void refresh(B* self) { static_cast<::civ3::Window*>(self)->refresh(); }
void sound(uint32_t id) { game::play_sound_effect(id); }

int32_t turn_number(B* self) { return self->turn->turn; }

// The log's last turn's number, which the original asks before it reads the
// turn shown's (0x0058d46a, 0x0058d4a7, 0x0058dcd8, 0x0058dd15): its catch-up
// adds turns after the last, but changes none of the turns before.
int32_t last_turn() { return ui::the_replay()->last_turn_number(); }

} // namespace

} // namespace civ3::ui

void civ3::ReplayScreen::destruct() {
	ReplayScreen* self = this;
	new (self) civ3::ReplayScreen;
	self->view.destruct();
	// The check box's and the list box's destructors, inlined: their own
	// part's, then their list part's and their form's.
	CheckBox* box = &self->locate;
	civ3::ui::check_box_destruct(box->fixed_form());
	civ3::ui::list_part_destruct(box->fixed_part());
	engine::form_destruct(box->fixed_form());
	ui::button_destruct(&self->exit);
	ListBox* events = &self->events;
	ui::list_box_destruct(events->window());
	civ3::ui::list_part_destruct(events->base());
	engine::form_destruct(events->window());
	static_cast<civ3::Picker*>(&self->picker)->destruct();
	ui::destruct_sprite(&self->progress);
	for (uint32_t k = 5; k-- > 0;)
		crt::eh_vector_destructor_iterator(&self->buttons[static_cast<int32_t>(3 * k)], Sprite::size, 3, &engine::sprite_destruct);
	ui::destruct_sprite(&self->background);
	engine::form_destruct(self);
}

void civ3::ReplayScreen::delete_instance(uint32_t a0) {
	ReplayScreen* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::ReplayScreen::delete_owned(uint32_t a0) {
	civ3::Surface* surface = static_cast<civ3::Surface*>(this);
	reinterpret_cast<ReplayScreen*>(Form::from_surface(surface))->ReplayScreen::delete_instance(a0);
}

void civ3::ReplayScreen::show() {
	ReplayScreen* self = this;
	self->set_up();
	const auto rect = [&](uint32_t k, int32_t left, int32_t top, int32_t right, int32_t bottom) {
		UiRect* r = &self->rects[static_cast<int32_t>(k)];
		r->left = left;
		r->top = top;
		r->right = right;
		r->bottom = bottom;
	};
	rect(ui::B::back_rect, 0x180, 0x188, 0x1b4, 0x1a5);
	rect(ui::B::stop_rect, 0x1cc, 0x188, 0x1f7, 0x1a5);
	rect(ui::B::play_rect, 0x204, 0x188, 0x230, 0x1a5);
	rect(ui::B::forward_rect, 0x25a, 0x188, 0x290, 0x1a5);
	rect(ui::B::rewind_rect, 0x127, 0x188, 0x164, 0x1a5);
	rect(ui::B::map_rect, 0x127, 0x8e, 0x2d1, 0x158);
	ui::sound(ui::sound_open);
	ui::window_open(static_cast<Window*>(self), 0u);
	static_cast<::civ3::Window*>(&self->exit)->open(0);
	ui::close_popups(false);
	static_cast<::civ3::Window*>(self)->run(0, 0, 0);
}

void civ3::ReplayScreen::set_up() {
	ReplayScreen* self = this;
	// Its local surface, which the pictures are read into, at the
	// original's place below its exception registration.
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	engine::surface_construct(surface);
	const int32_t left = (civ3::the_scenario().screen_width - 0x400) / 2;
	self->left = left;
	const int32_t top = (civ3::the_scenario().screen_height - 0x300) / 2;
	self->top = top;
	self->hovered = ui::B::none;
	self->tipped = ui::B::none;
	self->drawn = 0;
	self->closing = 0;
	engine::window_create(self, left, top, 0x400, 0x300, nullptr, 0x20, static_cast<Window*>(&the_main_screen()), nullptr, nullptr);
	const auto read = [&](const char* name) {
		char* const path =
		    civ3::the_scenario().resolve(static_cast<const char*>(name), true);
		engine::pcx_read(surface, path, nullptr, 0, 0x100, 2);
	};
	const auto cut = [&](Sprite* sprite, int32_t x, int32_t y, int32_t width, int32_t height) {
		engine::sprite_from_surface(sprite, surface, x, y, width, height, 1, 1);
	};
	read(::source_literals::str_replay_background.ptr());
	cut(&self->background, 0, 0, 0x400, 0x300);
	engine::surface_release(surface);
	// The buttons' pictures: each button's column of the file, its states
	// a row each, 0x1e apart.
	read(::source_literals::str_replay_nav.ptr());
	for (int32_t y = 1, row = 0; y < 0x5b; y += 0x1e, ++row) {
		cut(&self->buttons[static_cast<int32_t>(ui::B::back_pictures + static_cast<uint32_t>(row))], 1, y, 0x34, 0x1d);
		cut(&self->buttons[static_cast<int32_t>(ui::B::play_pictures + static_cast<uint32_t>(row))], 0x36, y, 0x2c, 0x1d);
		cut(&self->buttons[static_cast<int32_t>(ui::B::stop_pictures + static_cast<uint32_t>(row))], 0x63, y, 0x2b, 0x1d);
		cut(&self->buttons[static_cast<int32_t>(ui::B::forward_pictures + static_cast<uint32_t>(row))], 0x8f, y, 0x36, 0x1d);
		cut(&self->buttons[static_cast<int32_t>(ui::B::rewind_pictures + static_cast<uint32_t>(row))], 0xc6, y, 0x3d, 0x1d);
	}
	// The progress bar's, the whole of its file.
	read(::source_literals::str_replay_progressbar.ptr());
	int32_t width = 0, height = 0;
	if (JglSurface* image = drawing_surface(surface)) {
		height = image->get_height();
		if (JglSurface* again = drawing_surface(surface)) width = again->get_width();
	}
	cut(&self->progress, 0, 0, width, height);
	engine::surface_release(surface);
	// The buttons' rectangles (rect_set's right and bottom, the left and top
	// plus the size) and the map view's.
	UiRect* back = &self->rects[ui::B::back_rect];
	back->left = 0x180;
	back->top = 0x188;
	back->right = 0x1b4;
	back->bottom = 0x1a5;
	const auto set = [&](uint32_t k, int32_t x, int32_t y, int32_t w, int32_t h) {
		engine::rect_set(&self->rects[static_cast<int32_t>(k)], static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
	};
	set(ui::B::stop_rect, 0x1cc, 0x188, 0x2b, 0x1d);
	set(ui::B::play_rect, 0x204, 0x188, 0x2c, 0x1d);
	set(ui::B::forward_rect, 0x25a, 0x188, 0x36, 0x1d);
	set(ui::B::rewind_rect, 0x127, 0x188, 0x3d, 0x1d);
	set(ui::B::map_rect, 0x127, 0x8e, 0x1aa, 0xca);
	self->view.lay_out(0x1aa, 0xca, uint8_t{0});
	self->playing = 0;
	self->stepped_at = 0;
	self->turn = ui::the_replay()->first_turn_caught_up(&self->view);
	the_victory_status().set_up(true);
	// The picker's drop list emptied, its selection, top row and lines none.
	Picker* picker = self->the_picker();
	ListBox* drop = static_cast<ListBox*>(picker->drop());
	drop->base()->rows.clear_names();
	drop->base()->selected = 0;
	drop->top = 0;
	drop->lines = 0;
	// The histograph's measures, by their ids: the victory points only
	// under the rules that count them.
	const auto measure = [&](uint32_t offset, int32_t id) {
		ui::set_temp(offset);
		picker->add(temp_str().ptr(), id);
	};
	measure(labels::power, 1);
	measure(labels::score, 2);
	measure(labels::culture, 3);
	if (the_game().flags & ui::victory_point_rules) measure(labels::victory_points, 4);
	picker->create(0x182, 0x1b6, 0x64, 0x5a, self, 0);
	picker->select(the_victory_status().page);
	const auto font = [&](uint32_t size) { return civ3::ui::font_get(static_cast<int32_t>(size), 0); };
	DrawingFont* no_font{0};
	engine::surface_set_font(&picker->field, font(0xc), no_font, no_font, no_font);
	picker->reset();
	self->rows = 0;
	engine::tooltip_hide();
	engine::sprite_draw(&self->background, self, 0, 0, nullptr);
	// The location check box, checked, of no text: "Show event location"
	// is drawn beside it (replay_screen_draw).
	CheckBox* box = &self->locate;
	box->reset_control();
	civ3::ui::list_part_set_bounds(box->base(), 0x217, 0x1b6, 0x10, 0x10, 0);
	box->set_text(::civ3::source_literals::str_none.ptr(), 0, 1);
	box->base()->attach_to(self, 0x217, 0x1b6, 0x1000120);
	static_cast<::civ3::Window*>(box->window())->open(0);
	box->set_checked(1);
	static_cast<::civ3::Window*>(box->window())->refresh();
	box->window()->event_hooks[3] = &interface_sounds()[static_cast<int32_t>(ui::check_box_sound)];
	// The event list: rows of 0x14, black, the chosen row's fill a light
	// yellow (RGB555's: the original asks jgl's IsRGB565, slot 0xb4, before
	// each colour, which answers 0, jgl/include/jgl/surface.h).
	ListBox* events = &self->events;
	events->clear();
	civ3::ui::list_part_set_bounds(events->base(), 0x212, 0x1d4, 0x140, 0xd0, 0);
	events->selecting = 1;
	events->base()->unknown_4c = 0x14;
	DrawingFont* f1 = font(0xe), *f2 = font(0xe), *f3 = font(0xe);
	civ3::ui::list_part_set_fonts(events->base(), f3, f2, f1);
	civ3::ui::list_set_normal_text_style(events->base(), static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	civ3::ui::list_set_selected_text_style(events->base(), static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	civ3::ui::list_set_alternate_text_style(events->base(), static_cast<int32_t>(0x80000000), static_cast<int32_t>(0xffffffff), 1, 1);
	events->unknown_18 = static_cast<int32_t>(0x80000000u);
	events->row_color = 0x80007fdbu;
	events->unknown_20 = 0;
	events->unknown_40 = 0;
	events->base()->unknown_b8 = 0;
	events->base()->gap = 0;
	events->window()->flags |= 0x80008;
	events->unknown_44 = 0;
	events->base()->attach_to(self, 0x212, 0x1d4, 0x20);
	static_cast<::civ3::Window*>(events->window())->open(0);
	// The histograph's lines: opaque, a dark yellow (RGB555's, as above),
	// three pixels wide.
	engine::opengl_init(&the_line_renderer(), self);
	engine::opengl_set_opacity(&the_line_renderer(), 0xff);
	engine::opengl_set_color(&the_line_renderer(), 0x80005960u);
	engine::opengl_set_line_width(&the_line_renderer(), 3);
	// The Exit button, the advisors' close button's pictures.
	Button* exit = &self->exit;
	exit->create_button(nullptr, 0, 0x3b8, 0x2ce, 0x48, 0x30, self, 0);
	for (uint32_t k = 0; k < 3; ++k) exit->images[k] = &advisor_close_sprites()[k];
	ui::set_temp(labels::exit_word);
	exit->set_tooltip(civ3::temp_str().ptr());
	static_cast<::civ3::Window*>(exit)->close();
	engine::surface_destruct(surface);
}

void civ3::ReplayScreen::move(int32_t x, int32_t y) {
	ReplayScreen* self = this;
	// The tip's rectangle, whose address goes to the window's invalidate and
	// its tip, at the original's place.
	UiRect tip_storage{};
	UiRect* tip = &tip_storage;
	struct Tip {
		uint32_t rect;
		ui::B::Place button;
		uint32_t label;
	};
	static constexpr Tip tips[] = {
	    {ui::B::back_rect, ui::B::back, labels::replay_back},       {ui::B::stop_rect, ui::B::stop, labels::replay_stop},
	    {ui::B::play_rect, ui::B::play, labels::replay_play},       {ui::B::forward_rect, ui::B::forward, labels::replay_forward},
	    {ui::B::rewind_rect, ui::B::rewind, labels::replay_rewind},
	};
	const auto redraw = [&] {
		if (!engine::window_shown(static_cast<Window*>(self->popup_form))) ui::refresh(self);
	};
	for (const Tip& t : tips) {
		if (!ui::inside(self, t.rect, x, y)) continue;
		const int32_t was = self->tipped;
		self->hovered = t.button;
		if (was == t.button) return;
		self->tipped = t.button;
		if (engine::feedback_on())
			engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
		redraw();
		tip->left = x;
		tip->top = y - 0x14;
		civ3::temp_str()[0] = 0;
		tip->right = x + 0x14;
		tip->bottom = y - 0xa;
		engine::window_invalidate(self, tip);
		civ3::temp_str().assign(cstr::view((civ3::labels::get(t.label))));
		engine::window_show_tip(self, temp_str().ptr(), tip);
		return;
	}
	const int32_t was = self->tipped;
	self->hovered = ui::B::none;
	if (was == ui::B::none) return;
	self->tipped = ui::B::none;
	redraw();
	engine::tooltip_hide();
}

void civ3::ReplayScreen::left_up(int32_t x, int32_t y) {
	ReplayScreen* self = this;
	engine::tooltip_hide();
	static_cast<civ3::Picker*>(&self->picker)->close();
	Replay* log = ui::the_replay();
	MapView* view = &self->view;
	if (ui::inside(self, ui::B::back_rect, x, y)) {
		// Back one turn: the turn shown undone, and the turn before it shown
		// where it was drawn.
		self->playing = 0;
		if (!self->turn) {
			ui::restart(self, false);
			if (!self->turn) return ui::sound(ui::sound_back);
		}
		if (self->popup_open) return ui::sound(ui::sound_back);
		if (!self->drawn) self->turn = log->previous_turn();
		ui::replay_undraw_turn(log, view, uint8_t{0});
		self->drawn = 0;
		ui::refresh(self);
		return ui::sound(ui::sound_back);
	}
	if (ui::inside(self, ui::B::stop_rect, x, y)) {
		self->playing = 0;
		ui::refresh(self);
		return ui::sound(ui::sound_stop);
	}
	if (ui::inside(self, ui::B::play_rect, x, y)) {
		self->playing = 1;
		self->stepped_at = platform::timer::milliseconds();
		return ui::sound(ui::sound_play);
	}
	if (ui::inside(self, ui::B::forward_rect, x, y)) {
		// Forward one turn: the turn shown drawn, and the next one shown,
		// up to the log's last.
		self->playing = 0;
		if (!self->turn) ui::restart(self, true);
		const int32_t last = ui::last_turn();
		if (ui::turn_number(self) <= last && !self->popup_open) {
			if (!self->drawn) ui::replay_draw_turn(log, view);
			self->drawn = 1;
			const int32_t now_last = ui::last_turn();
			if (ui::turn_number(self) < now_last) {
				self->turn = log->next_turn();
				self->drawn = 0;
			}
			ui::refresh(self);
		}
		return ui::sound(ui::sound_play);
	}
	if (!ui::inside(self, ui::B::rewind_rect, x, y)) return;
	// Rewind: every turn shown so far undone, back to the first, and the
	// events emptied.
	self->playing = 0;
	while (self->turn) {
		if (!self->drawn) self->turn = log->previous_turn();
		self->drawn = 0;
		ui::replay_undraw_turn(log, view, uint8_t{1});
	}
	ui::restart(self, true);
	self->rows = 0;
	ui::refresh(self);
	ui::sound(ui::sound_back);
}

uint32_t civ3::ReplayScreen::on_key(int32_t, int32_t key) {
	ReplayScreen* self = this;
	if (key == ui::key_escape || key == ui::key_return) self->closing = 1;
	return 1;
}

void civ3::ReplayScreen::command(int32_t id) {
	ReplayScreen* self = this;
	if (id == 0) self->closing = 1;
}

uint32_t civ3::ReplayScreen::tick() {
	ReplayScreen* self = this;
	Replay* log = ui::the_replay();
	const auto close = [&] {
		self->playing = 0;
		ui::restart(self, true);
		static_cast<::civ3::Window*>(self)->end_modal();
		static_cast<::civ3::Window*>(self)->close();
	};
	if (self->playing && !self->popup_open) {
		if (self->closing) {
			close();
			return 1;
		}
		if (platform::timer::milliseconds() - self->stepped_at > ui::step_ms) {
			// Play's step: the turn shown drawn and the next one shown, play
			// stopped at the log's last turn.
			engine::tooltip_hide();
			if (!self->turn) {
				ui::restart(self, true);
			} else if (const int32_t last = ui::last_turn(); ui::turn_number(self) <= last) {
				if (!self->drawn) ui::replay_draw_turn(log, &self->view);
				else self->playing = 0;
				self->drawn = 1;
				const int32_t now_last = ui::last_turn();
				if (ui::turn_number(self) < now_last) {
					self->turn = log->next_turn();
					self->drawn = 0;
				}
				self->stepped_at = platform::timer::milliseconds();
				ui::refresh(self);
			} else {
				self->playing = 0;
				ui::refresh(self);
			}
		}
	}
	if (self->closing) close();
	return 1;
}

namespace civ3::ui {

void replay_picker_choose(Picker* self) {
	game::play_sound_effect(0xf);
	if (self->chosen == -1) return;
	the_victory_status().page = self->chosen;
	window_refresh(&the_replay_screen());
}

} // namespace civ3::ui

