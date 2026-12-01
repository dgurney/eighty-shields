// The replay screen's drawing (civ3/include/civ3/ui/replay_screen.h): its
// texts, buttons, histograph, progress and map view; its entries' rows and
// their popup; the date of the turn shown.

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/engine/files.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/dates.h"
#include "civ3/globals.h"
#include "civ3/net/screens.h"
#include "civ3/ui/popup.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/text.h"

namespace {
namespace source_literals {

CIV3_STRING(str_replay_win, "REPLAY_WIN");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/ui/replay_screen.h"

#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/victory_status.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

using B = ReplayScreen;

int32_t length(const char* text) { return static_cast<int32_t>(std::strlen(text)); }

Replay* the_replay() { return &civ3::the_replay(); }

// The colours, RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
// before each, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat):
// black, and the progress bar's part still to come, a dark blue.
constexpr uint32_t black = 0x80000000u, progress_left = 0x80005a94u;
// The map view's drawing's flags (MapView::draw's).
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

void set_temp(uint32_t offset) {
	civ3::temp_str()[0] = 0;
	civ3::temp_str().append(cstr::view((civ3::labels::get(civ3::game_state, offset))));
}

void set_font(Surface* surface, uint32_t size) {
	DrawingFont* font = ui::font_get(static_cast<int32_t>(size), 0);
	DrawingFont* none{0};
	surface->Surface::set_font(font, none, none, none);
}

// The texts: the title in its box, spread out; the turn shown's date; the
// histograph's and the check box's headings. `title` is the title's box, a
// local of the original's whose address the drawing passes on.
void draw_texts(B* self, UiRect* title) {
	Surface* surface = self;
	self->background.draw(surface, 0, 0, nullptr);
	set_font(surface, 0x18);
	title->left = 0xf7;
	title->top = 0x15;
	title->right = 0x309;
	title->bottom = 0x2f;
	set_temp(labels::replay_title);
	engine::text_spread(temp_str().ptr(), 0x104, 0x20, 2);
	surface->Surface::draw_text_in_rect(temp_str().ptr(), static_cast<Clip*>(title), length(temp_str().ptr()));
	set_font(surface, 0x12);
	set_temp(labels::replay_date);
	civ3::temp_str().append(::civ3::source_literals::str_space.get());
	self->add_date();
	surface->Surface::draw_text(temp_str().ptr(), 0x192, 0x70, length(temp_str().ptr()));
	set_font(surface, 0xe);
	set_temp(labels::replay_histograph_by);
	surface->Surface::draw_text(temp_str().ptr(), 0xf1, 0x1ba, length(temp_str().ptr()));
	set_temp(labels::replay_show_location);
	surface->Surface::draw_text(temp_str().ptr(), 0x23e, 0x1ba, length(temp_str().ptr()));
}

// A button's picture `state` (0 plain, 1 under the mouse, 2 on) at its
// rectangle's top left.
void draw_button(B* self, uint32_t pictures, uint32_t rect, uint32_t state) {
	UiRect* r = &self->rects[static_cast<int32_t>(rect)];
	self->buttons[static_cast<int32_t>(pictures + state)].draw(self, static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top), nullptr);
}

// The map view's place cleared to black and the view drawn in it.
void draw_map(B* self) {
	UiRect* rect = &self->rects[B::map_rect];
	self->Form::fill_area(rect, black);
	self->view.draw(self, rect, map_view_flags);
}

// The turn shown found where there is none, the events then emptied (the
// name list's clear), and their selection, top row and lines none.
void find_turn(B* self) {
	if (self->turn) return;
	self->turn = ui::the_replay()->first_turn_caught_up(civ3::game_state, &self->view);
	self->events.base()->rows.clear_names();
	self->events.base()->selected = 0;
	self->events.top = 0;
	self->events.lines = 0;
}

// The histograph up to the turn shown (none for a turn before the first)
// of the measure the picker shows, which it keeps; the events' form
// refreshed; and the progress bar, its part past the turn shown filled
// over. `rest` is that part's rectangle, a local of the original's whose
// address the drawing passes on.
void draw_progress(B* self, UiRect* rest) {
	Surface* surface = self;
	find_turn(self);
	VictoryStatus* status = &the_victory_status();
	if (self->the_picker()->chosen != -1) status->page = self->the_picker()->chosen;
	const int32_t turn = static_cast<ReplayTurn*>(self->turn)->turn;
	status->draw_graph(0, turn > 0 ? turn : 0, static_cast<Surface*>(surface), graph_x, graph_y, graph_width, graph_height, true);
	static_cast<::civ3::Window*>(self->events.window())->refresh();
	Replay* log = ui::the_replay();
	int32_t last = 1;
	if (log->last_turn_number(civ3::game_state) >= 1) last = log->last_turn_number(civ3::game_state);
	const int32_t shown = log->cursor_turn_number();
	rest->left = static_cast<int32_t>(static_cast<uint32_t>(shown) * static_cast<uint32_t>(progress_span)) / last + progress_x;
	rest->top = progress_y;
	rest->right = progress_right;
	rest->bottom = progress_bottom;
	self->progress.draw(surface, progress_x, progress_y, nullptr);
	self->Form::fill_area(rest, progress_left);
}

} // namespace

} // namespace civ3::ui

void civ3::ReplayScreen::paint() {
	ReplayScreen* self = this;
	// The title's box and the progress bar's rest, locals at the
	// original's places.
	UiRect rest_storage{};
	UiRect title_storage{};
	UiRect* title = &title_storage, *rest = &rest_storage;
	engine::tooltip_hide();
	ui::draw_texts(self, title);
	ui::draw_button(self, ui::B::back_pictures, ui::B::back_rect, self->hovered == ui::B::back);
	ui::draw_button(self, ui::B::play_pictures, ui::B::play_rect, self->hovered == ui::B::play);
	if (self->playing) ui::draw_button(self, ui::B::play_pictures, ui::B::play_rect, 2);
	ui::draw_button(self, ui::B::stop_pictures, ui::B::stop_rect, self->hovered == ui::B::stop);
	ui::draw_button(self, ui::B::forward_pictures, ui::B::forward_rect, self->hovered == ui::B::forward);
	ui::draw_button(self, ui::B::rewind_pictures, ui::B::rewind_rect, self->hovered == ui::B::rewind);
	ui::draw_progress(self, rest);
	ui::draw_map(self);
}

void civ3::ReplayScreen::popup_tick() {
	ReplayScreen* self = this;
	UiRect rest_storage{};
	UiRect title_storage{};
	UiRect* title = &title_storage, *rest = &rest_storage;
	if (!self->popup_open) return;
	if (platform::timer::milliseconds() - self->popup_at <= ui::popup_ms) return;
	engine::tooltip_hide();
	static_cast<::civ3::Window*>(self->popup_form)->close();
	self->popup_open = 0;
	ui::draw_texts(self, title);
	// The buttons plain, but play's on while it plays; the map before the
	// histograph.
	ui::draw_button(self, ui::B::back_pictures, ui::B::back_rect, 0);
	ui::draw_button(self, ui::B::play_pictures, ui::B::play_rect, self->playing ? 2 : 0);
	ui::draw_button(self, ui::B::stop_pictures, ui::B::stop_rect, 0);
	ui::draw_button(self, ui::B::forward_pictures, ui::B::forward_rect, 0);
	ui::draw_button(self, ui::B::rewind_pictures, ui::B::rewind_rect, 0);
	ui::draw_map(self);
	ui::draw_progress(self, rest);
}

void civ3::ReplayScreen::add_date() {
	ReplayScreen* self = this;
	// The date, a local at the original's place below its exception
	// registration, whose address goes to its methods.
	if (!self->turn) {
		self->turn = ui::the_replay()->first_turn_caught_up(civ3::game_state, &self->view);
		// The events' rows emptied, the name list's clear inlined: its body,
		// called as C++ rather than through the guest (replay_screen.cpp's
		// clear_rows_inline).
		self->events.base()->rows.clear_names();
		self->events.base()->selected = 0;
		self->events.top = 0;
		self->events.lines = 0;
	}
	const int32_t turn = static_cast<ReplayTurn*>(self->turn)->turn;
	ZeroFilled<Date> date_storage(civ3::game_state, turn);
	Date* date = date_storage.get();
	game::date_format(civ3::game_state, temp_str().ptr(), date);
}

void civ3::ReplayScreen::show_entry(ReplayEntry* entry, int32_t turn, uint8_t remove) {
	ReplayScreen* self = this;
	// The entry's place on the map view's picture, locals at the original's
	// places whose addresses go to map_minimap_place; the progress bar's
	// rest after them.

	int32_t py_storage{};
	int32_t px_storage{};
	int32_t& px = px_storage, &py = py_storage;
	UiRect rest_storage{};
	UiRect* rest = &rest_storage;
	int32_t left = (civ3::the_scenario().screen_width - 0x400) / 2;
	const int32_t top = (civ3::the_scenario().screen_height - 0x300) / 2;
	if (!self->Window::shown()) return;
	const uint8_t kind = entry->kind;
	if (kind == Replay::scenario_placed) {
		static_cast<::civ3::Window*>(self)->refresh();
	} else if (kind != Replay::territory && kind != Replay::city_founded_0) {
		self->list_entry(entry, turn, remove);
		if (self->locate.base()->selected) {
			// The REPLAY_WIN popup over a side of the screen, a line from it to
			// the entry's tile on the view, for a second.
			Popup* popup = static_cast<Popup*>(self->popup_form);
			popup->set_script_text(script_path().ptr(), ::source_literals::str_replay_win.ptr(), -1, 0, 0, 0);
			popup->flags |= ui::popup_flags;
			MapView* view = &self->view;
			map::minimap_place(civ3::game_state, int32_t{uint16_t(entry->x)}, int32_t{uint16_t(entry->y)}, &px, &py, view->width, view->height);
			// The view's picture is centred in its box across or down, as the
			// map's shape leaves it (MapView::lay_out's aspect).
			int32_t dx = 0, dy = 0;
			const int32_t aspect = view->aspect;
			if (aspect > 1) dy = (view->box_height - view->height) / 2;
			else if (aspect < 1) dx = (view->box_width - view->width) / 2;
			const int32_t x = px + dx;
			const int32_t y = py + dy;
			px = x;
			py = y;
			const int32_t end_x = x + 0x127, end_y = y + 0x8f;
			if (x > 0xaf) {
				the_line_renderer().draw_line(0x2df, 0x50, end_x, end_y);
				left += 0x299;
			} else {
				the_line_renderer().draw_line(0x50, 0x50, end_x, end_y);
				left += 10;
			}
			popup->set_position(left, top + 0x1e);
			popup->show(0, 0);
			self->popup_at = platform::timer::milliseconds();
			self->popup_open = 1;
			static_cast<::civ3::Window*>(popup)->open(0);
			engine::tooltip_hide();
			static_cast<::civ3::Window*>(self)->present();
		}
		if (!self->popup_open) {
			ui::draw_map(self);
			ui::draw_progress(self, rest);
		}
	}
	while (self->popup_open) {
		engine::pump_messages_idle();
		self->popup_tick();
	}
}

void civ3::ReplayScreen::list_entry(ReplayEntry* entry, int32_t turn, uint8_t remove) {
	ReplayScreen* self = this;
	// The date, a local at the original's place below its exception
	// registration, whose address goes to its methods.
	ZeroFilled<Date> date_storage(civ3::game_state);
	Date* date = date_storage.get();
	civ3::temp_str()[0] = 0;
	engine::tooltip_hide();
	ListBox* events = &self->events;
	const auto param = [&](uint32_t slot, char* text) {
		engine::text_param_string(slot, text, -1, -1);
	};
	const auto who = [&](bool formal) {
		Player* p = player(civ3::game_state, entry->player);
		return (formal ? p->civ_formal_name(civ3::game_state) : p->civ_noun(civ3::game_state));
	};
	// The text of `offset` with the parameters set, into the text buffer.
	const auto text = [&](uint32_t offset) {
		engine::process_text_snippet(civ3::labels::get(civ3::game_state, offset), temp_str().ptr());
	};
	const auto dated = [&] {
		date->set_turn(civ3::game_state, turn);
		game::date_format(civ3::game_state, temp_str().ptr(), date);
	};
	bool listed = true;
	switch (uint8_t{entry->kind}) {
	case Replay::city_founded:
	case Replay::city_razed:
	case Replay::city_razed_own:
	case Replay::city_taken:
	case Replay::wonder: {
		// A city's, or a wonder's: its name and the date.
		dated();
		param(0, entry->text);
		param(1, civ3::temp_str().ptr());
		const uint8_t kind = entry->kind;
		text(kind == Replay::city_founded ? labels::replay_founded
		     : kind == Replay::city_taken ? labels::replay_captured
		     : kind == Replay::wonder     ? labels::replay_wonder
		                                  : labels::replay_destroyed);
		break;
	}
	case Replay::king:
		// A king killed: his name, his civilization's noun and the date.
		dated();
		param(0, entry->text);
		param(1, who(false));
		param(2, civ3::temp_str().ptr());
		text(labels::replay_king_killed);
		break;
	case Replay::princess_captured:
	case Replay::princess_picked_up:
		// A princess captured, or picked up: the civilization's noun and the date.
		dated();
		param(0, who(false));
		param(1, civ3::temp_str().ptr());
		text(entry->kind == Replay::princess_captured ? labels::replay_princess_captured : labels::replay_princess_picked_up);
		break;
	case Replay::princess_rescued:
	case Replay::location_taken:
	case Replay::location_lost:
	case Replay::golden_age: {
		// A princess rescued, a victory location secured or lost, a golden
		// age: the civilization's formal name and the date.
		dated();
		param(0, who(true));
		param(1, civ3::temp_str().ptr());
		const uint8_t kind = entry->kind;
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
		param(1, entry->text);
		param(2, civ3::temp_str().ptr());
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
			const int32_t row = self->rows;
			self->rows = row + 1;
			events->add(static_cast<const char*>(civ3::temp_str().ptr()), row, 0u);
		} else {
			// The last row taken off: the rows' cursor put on it and its node
			// taken out. The original inlines both, but calls the removal for
			// a golden age's: the inlined bodies are called as C++ rather than
			// through the guest, which makes the same calls.
			const int32_t row = self->rows;
			self->rows = row - 1;
			NameList* rows = &events->base()->rows;
			rows->seek(row);
			if (entry->kind == Replay::golden_age) rows->remove_cursor();
			else rows->remove_cursor();
		}
		events->refresh_list();
	}
	events->select_row(self->rows - 2, 1);
	events->window()->Window::scroll_v_to(self->rows - 2);
	static_cast<::civ3::Window*>(events->window())->refresh();
	param(0, civ3::temp_str().ptr());
}

