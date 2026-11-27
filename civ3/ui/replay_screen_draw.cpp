// The replay screen's drawing (civ3/include/civ3/ui/replay_screen.h): its
// texts, buttons, histograph, progress and map view; its entries' rows and
// their popup; the date of the turn shown.

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/window_scroll.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/native/dates.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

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
#include "civ3/ui/popup.h"
#include "civ3/ui/victory_status.h"

namespace civ3::ui {

namespace {

using B = ReplayScreen;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t length(gaddr<const char> text) { return static_cast<int32_t>(Bytes(text).str().size()); }

Replay the_replay() { return civ3::the_replay(); }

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

gaddr<char> label(uint32_t offset) {
	return engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[offset / ::civ3::labels::original_pointer_size].get());
}
void append(gaddr<char> to, gaddr<const char> text) { Bytes(to).strcat(Bytes(text)); }
void set_temp(uint32_t offset) {
	civ3::temp_str().bytes()[0] = 0;
	append(civ3::temp_str().ptr(), label(offset));
}

void set_font(Surface surface, uint32_t size) {
	const DrawingFont font = ui::font_get(static_cast<int32_t>(size), 0);
	const DrawingFont none{0};
	engine::surface_set_font(surface, font, none, none, none);
}

// The texts: the title in its box, spread out; the turn shown's date; the
// histograph's and the check box's headings. `title` is the title's box, a
// local of the original's whose address the drawing passes on.
void draw_texts(B self, UiRect title) {
	const Surface surface = self.form().surface();
	engine::sprite_draw(self.background(), surface, 0, 0, Palette::none());
	set_font(surface, 0x18);
	title.left() = 0xf7;
	title.top() = 0x15;
	title.right() = 0x309;
	title.bottom() = 0x2f;
	set_temp(labels::replay_title);
	engine::text_spread(temp_str().ptr(), 0x104, 0x20, 2);
	engine::surface_draw_text_in_rect(surface, temp_str().ptr(), title.as<Clip>(), length(temp_str().ptr()));
	set_font(surface, 0x12);
	set_temp(labels::replay_date);
	append(civ3::temp_str().ptr(), ::civ3::source_literals::str_space.ptr());
	replay_screen_add_date(self);
	engine::surface_draw_text(surface, temp_str().ptr(), 0x192, 0x70, length(temp_str().ptr()));
	set_font(surface, 0xe);
	set_temp(labels::replay_histograph_by);
	engine::surface_draw_text(surface, temp_str().ptr(), 0xf1, 0x1ba, length(temp_str().ptr()));
	set_temp(labels::replay_show_location);
	engine::surface_draw_text(surface, temp_str().ptr(), 0x23e, 0x1ba, length(temp_str().ptr()));
}

// A button's picture `state` (0 plain, 1 under the mouse, 2 on) at its
// rectangle's top left.
void draw_button(B self, uint32_t pictures, uint32_t rect, uint32_t state) {
	const UiRect r = self.rects()[rect];
	engine::sprite_draw(self.buttons()[pictures + state], self.form().surface(), u32(r.left()), u32(r.top()), Palette::none());
}

// The map view's place cleared to black and the view drawn in it.
void draw_map(B self) {
	const UiRect rect = self.rects()[B::map_rect];
	engine::form_fill_area(self.form(), rect, black);
	map_view_draw(self.view(), self.form().surface(), rect, map_view_flags);
}

// The turn shown found where there is none, the events then emptied (the
// name list's clear), and their selection, top row and lines none.
void find_turn(B self) {
	if (self.turn().get()) return;
	self.turn().set(replay::first_turn_caught_up(the_replay(), self.view().ptr()));
	name_list_clear(self.events().base().rows());
	self.events().base().selected() = 0;
	self.events().top() = 0;
	self.events().lines() = 0;
}

// The histograph up to the turn shown (none for a turn before the first)
// of the measure the picker shows, which it keeps; the events' form
// refreshed; and the progress bar, its part past the turn shown filled
// over. `rest` is that part's rectangle, a local of the original's whose
// address the drawing passes on.
void draw_progress(B self, UiRect rest) {
	const Surface surface = self.form().surface();
	find_turn(self);
	const VictoryStatus status = net::screens::victory_status();
	if (self.the_picker().chosen() != -1) status.page() = self.the_picker().chosen().get();
	const int32_t turn = ReplayTurn(self.turn().get().as<ReplayTurn>()).turn();
	histograph_draw_graph(status, 0, turn > 0 ? turn : 0, surface.ptr().as<Surface>(), graph_x, graph_y, graph_width, graph_height, true);
	self.events().window().as<::civ3::Window>().refresh();
	const Replay log = the_replay();
	int32_t last = 1;
	if (replay::last_turn_number(log) >= 1) last = replay::last_turn_number(log);
	const int32_t shown = replay::cursor_turn_number(log);
	rest.left() = static_cast<int32_t>(u32(shown) * u32(progress_span)) / last + progress_x;
	rest.top() = progress_y;
	rest.right() = progress_right;
	rest.bottom() = progress_bottom;
	engine::sprite_draw(self.progress(), surface, progress_x, progress_y, Palette::none());
	engine::form_fill_area(self.form(), rest, progress_left);
}

// A DATE local (game.h's Date) at `at` made and set to `turn`, and its
// text added to the text buffer.
Date make_date(Date date) {
	engine::dataio_construct(date.io());
	date.io().vtable() = CIV3_VTABLE(date_vtable);
	date::construct(date);
	return date;
}

} // namespace

void replay_screen_draw(B self) {
	// The title's box and the progress bar's rest, locals at the
	// original's places.
	civ3::storage_t<UiRect> rest_storage{};
	civ3::storage_t<UiRect> title_storage{};
	const UiRect title = civ3::local_view<UiRect>(title_storage), rest = civ3::local_view<UiRect>(rest_storage);
	engine::tooltip_hide();
	draw_texts(self, title);
	draw_button(self, B::back_pictures, B::back_rect, self.hovered() == B::back);
	draw_button(self, B::play_pictures, B::play_rect, self.hovered() == B::play);
	if (self.playing()) draw_button(self, B::play_pictures, B::play_rect, 2);
	draw_button(self, B::stop_pictures, B::stop_rect, self.hovered() == B::stop);
	draw_button(self, B::forward_pictures, B::forward_rect, self.hovered() == B::forward);
	draw_button(self, B::rewind_pictures, B::rewind_rect, self.hovered() == B::rewind);
	draw_progress(self, rest);
	draw_map(self);
}

void replay_screen_popup_tick(B self) {
	civ3::storage_t<UiRect> rest_storage{};
	civ3::storage_t<UiRect> title_storage{};
	const UiRect title = civ3::local_view<UiRect>(title_storage), rest = civ3::local_view<UiRect>(rest_storage);
	if (!self.popup_open()) return;
	if (platform::timer::milliseconds() - self.popup_at() <= popup_ms) return;
	engine::tooltip_hide();
	::civ3::Window(self.popup_form()).close();
	self.popup_open() = 0;
	draw_texts(self, title);
	// The buttons plain, but play's on while it plays; the map before the
	// histograph.
	draw_button(self, B::back_pictures, B::back_rect, 0);
	draw_button(self, B::play_pictures, B::play_rect, self.playing() ? 2 : 0);
	draw_button(self, B::stop_pictures, B::stop_rect, 0);
	draw_button(self, B::forward_pictures, B::forward_rect, 0);
	draw_button(self, B::rewind_pictures, B::rewind_rect, 0);
	draw_map(self);
	draw_progress(self, rest);
}

void replay_screen_add_date(B self) {
	// The date, a local at the original's place below its exception
	// registration, whose address goes to its methods.
	if (!self.turn().get()) {
		self.turn().set(replay::first_turn_caught_up(the_replay(), self.view().ptr()));
		// The events' rows emptied, the name list's clear inlined: its body,
		// called as C++ rather than through the guest (replay_screen.cpp's
		// clear_rows_inline).
		name_list_clear(self.events().base().rows());
		self.events().base().selected() = 0;
		self.events().top() = 0;
		self.events().lines() = 0;
	}
	const int32_t turn = ReplayTurn(self.turn().get().as<ReplayTurn>()).turn();
	civ3::storage_t<Date> date_storage{};
	const Date date = make_date(civ3::local_view<Date>(date_storage));
	date::set_turn(date, turn);
	game::date_format(temp_str().ptr(), date);
	engine::dataio_destruct(date.io());
}

void replay_screen_show_entry(B self, ReplayEntry entry, int32_t turn, uint8_t remove) {
	// The entry's place on the map view's picture, locals at the original's
	// places whose addresses go to map_minimap_place; the progress bar's
	// rest after them.

	civ3::storage_t<int32_t> py_storage{};
	civ3::storage_t<int32_t> px_storage{};
	Local<int32_t> px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(py_storage);
	civ3::storage_t<UiRect> rest_storage{};
	const UiRect rest = civ3::local_view<UiRect>(rest_storage);
	int32_t left = (civ3::the_scenario().screen_width() - 0x400) / 2;
	const int32_t top = (civ3::the_scenario().screen_height() - 0x300) / 2;
	if (!engine::window_shown(self.form().window())) return;
	const uint8_t kind = entry.kind();
	if (kind == Replay::scenario_placed) {
		self.as<::civ3::Window>().refresh();
	} else if (kind != Replay::territory && kind != Replay::city_founded_0) {
		replay_screen_list_entry(self, entry, turn, remove);
		if (self.locate().base().selected()) {
			// The REPLAY_WIN popup over a side of the screen, a line from it to
			// the entry's tile on the view, for a second.
			const Popup popup = self.popup_form()->as<Popup>();
			popup.set_script_text(script_path().ptr(), ::source_literals::str_replay_win.ptr(), -1, 0, 0, 0);
			popup.flags() |= popup_flags;
			const MapView view = self.view();
			map::minimap_place(int32_t{uint16_t(entry.x())}, int32_t{uint16_t(entry.y())}, px.ptr(), py.ptr(), view.width().get(), view.height().get());
			// The view's picture is centred in its box across or down, as the
			// map's shape leaves it (map_view_lay_out's aspect).
			int32_t dx = 0, dy = 0;
			const int32_t aspect = view.aspect();
			if (aspect > 1) dy = (view.box_height() - view.height()) / 2;
			else if (aspect < 1) dx = (view.box_width() - view.width()) / 2;
			const int32_t x = px + dx;
			const int32_t y = py + dy;
			px = x;
			py = y;
			const int32_t end_x = x + 0x127, end_y = y + 0x8f;
			if (x > 0xaf) {
				engine::opengl_draw_line(the_line_renderer(), 0x2df, 0x50, end_x, end_y);
				left += 0x299;
			} else {
				engine::opengl_draw_line(the_line_renderer(), 0x50, 0x50, end_x, end_y);
				left += 10;
			}
			popup_set_position(popup, left, top + 0x1e);
			popup_show(popup, 0, 0);
			self.popup_at() = platform::timer::milliseconds();
			self.popup_open() = 1;
			popup.as<::civ3::Window>().open(0);
			engine::tooltip_hide();
			self.as<::civ3::Window>().present();
		}
		if (!self.popup_open()) {
			draw_map(self);
			draw_progress(self, rest);
		}
	}
	while (self.popup_open()) {
		engine::pump_messages_idle();
		replay_screen_popup_tick(self);
	}
}

void replay_screen_list_entry(B self, ReplayEntry entry, int32_t turn, uint8_t remove) {
	// The date, a local at the original's place below its exception
	// registration, whose address goes to its methods.
	civ3::storage_t<Date> date_storage{};
	const Date date = make_date(civ3::local_view<Date>(date_storage));
	civ3::temp_str().bytes()[0] = 0;
	engine::tooltip_hide();
	const ListBox events = self.events();
	const auto param = [&](uint32_t slot, gaddr<char> text) {
		engine::text_param_string(slot, text, -1, -1);
	};
	const auto who = [&](bool formal) {
		const Player p = player(entry.player());
		return (formal ? players::civ_formal_name(p) : players::civ_noun(p));
	};
	// The text of `offset` with the parameters set, into the text buffer.
	const auto text = [&](uint32_t offset) {
		engine::process_text_snippet(label(offset), temp_str().ptr());
	};
	const auto dated = [&] {
		date::set_turn(date, turn);
		game::date_format(temp_str().ptr(), date);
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
		param(1, civ3::temp_str().ptr());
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
		param(2, civ3::temp_str().ptr());
		text(labels::replay_king_killed);
		break;
	case Replay::princess_captured:
	case Replay::princess_picked_up:
		// A princess captured, or picked up: the civilization's noun and the date.
		dated();
		param(0, who(false));
		param(1, civ3::temp_str().ptr());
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
		param(1, civ3::temp_str().ptr());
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
			const int32_t row = self.rows();
			self.rows() = row + 1;
			list_box_add(events, civ3::temp_str().ptr().as<const char>(), row, 0u);
		} else {
			// The last row taken off: the rows' cursor put on it and its node
			// taken out. The original inlines both, but calls the removal for
			// a golden age's: the inlined bodies are called as C++ rather than
			// through the guest, which makes the same calls.
			const int32_t row = self.rows();
			self.rows() = row - 1;
			const NameList rows = events.base().rows();
			name_list_seek(rows, row);
			if (entry.kind() == Replay::golden_age) name_list_remove_cursor(rows);
			else name_list_remove_cursor(rows);
		}
		list_box_refresh(events);
	}
	list_box_select_row(events, self.rows() - 2, 1);
	engine::window_scroll_v_to(events.window().window(), self.rows() - 2);
	events.window().as<::civ3::Window>().refresh();
	param(0, civ3::temp_str().ptr());
	engine::dataio_destruct(date.io());
}

} // namespace civ3::ui

