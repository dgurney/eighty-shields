// The city screen's own methods (civ3/include/civ3/ui/city_form.h): its
// close and its walk to the next or previous city of the owner's, the
// citizens' box laid out for the city's size, the production list's and
// queue's closing, the queue's changes, the hover over a tile, a citizen
// and a unit's row, and the screen's parts that its draw draws through
// them: the header, the stocks, the luxuries, the yields of a tile, the
// improvements' list and the production's picture.

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_present);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(main_screen_scroll_to);
CIV3_RECOMPILED(animator_run);
CIV3_HAND_WRITTEN(city_can_draft);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(city_queue_set);
CIV3_RECOMPILED(mp_send_queue_set);
CIV3_RECOMPILED(mp_send_production);
CIV3_HAND_WRITTEN(citizen_set_tip);
CIV3_HAND_WRITTEN(sort_by_values);
CIV3_HAND_WRITTEN(popup_clear_choices);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(window_present_pending);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(city_worker_of_tile);
CIV3_HAND_WRITTEN(map_draw_tile_yields);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_RECOMPILED(improvement_art_row);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(window_set_text_color);
CIV3_HAND_WRITTEN(list_set_selected_text_style);
CIV3_HAND_WRITTEN(list_set_alternate_text_style);
CIV3_HAND_WRITTEN(list_part_set_bounds_rect);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(player_food_cost_factor);
CIV3_HAND_WRITTEN(date_format);
CIV3_HAND_WRITTEN(date_append_text);
CIV3_HAND_WRITTEN(city_count_improvements_with_flag);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(luxury_list_reset);
CIV3_HAND_WRITTEN(luxury_list_at);
CIV3_HAND_WRITTEN(vector_out_of_range);
CIV3_HAND_WRITTEN(lava_size);
CIV3_HAND_WRITTEN(luxury_list_construct);
CIV3_HAND_WRITTEN(luxury_list_destruct);
CIV3_HAND_WRITTEN(atexit);
CIV3_RECOMPILED(animation_advance);
CIV3_HAND_WRITTEN(game_has_setup_kind);
CIV3_HAND_WRITTEN(animation_player_palette);
CIV3_HAND_WRITTEN(flc_player_sprite);
CIV3_HAND_WRITTEN(sprite_draw_filtered);
CIV3_HAND_WRITTEN(sprite_draw_blended);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool yes(uint32_t al) { return static_cast<uint8_t>(al) != 0; }

bool multiplayer(rc::Cpu& c) { return yes(call(c, civ3_is_multiplayer)); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears, as the draft button's
// test inlines it.
bool controls_inline(rc::Cpu& c, City city) {
	if (city.owner() == rc::rd32(c.mem, globals::screen_player)) return true;
	if (multiplayer(c)) return false;
	Game game = the_game(c);
	if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

// A list's virtual bases, by its vbtable from its vbptr: its form and its
// list part.
Form list_form(TaggedListBox list) { return list.box().window(); }
ListBoxBase list_part(TaggedListBox list) { return list.box().base(); }
Form queue_list_form(CityForm self) { return list_form(self.queue_list()); }

// The production queue's window's surface, or none for none, as the casts
// compile to.
uint32_t queue_surface(CityForm self) { return self.queue_window().addr ? self.queue_window().surface().addr : 0; }

// The type of the production list's row that its rows' cursor is on, its
// item's tag (City::unit or City::improvement), or none without rows.
uint32_t chosen_type(CityForm self) {
	const NameList rows = list_part(self.production_list()).rows();
	return rows.first() ? rows.current().unknown_8().get() : 0;
}

// Whether the shown city has the improvement queued or builds it.
bool queued_or_built(City city, int32_t building) {
	for (int32_t k = 0; k < city.queue_count(); ++k) {
		const CityOrder o = city.queue()[u32(k)];
		if (o.id() == building && o.type() == City::improvement) return true;
	}
	return city.order().type() == City::improvement && city.order().id() == building;
}

// The unit's animation's FLC player (its +0x58), whose sprite is its
// frame.
constexpr uint32_t animation_flc_at = 0x58;

// A record of the buildings' art (improvement_art's), its kind first and
// its row in the art's pictures second.
constexpr uint32_t improvement_art_size = 0x40;

// The production list's window's flag (Window::flags) that its layout adds,
// which is not known.
constexpr uint32_t production_list_flag = 0x80000;

// The production queue's chosen row after a change at `row`, round the
// queue's nine.
int32_t next_row(int32_t row) { return (row + 1) % 9; }

// The screen moved on to `other`, a city of the shown one's owner: the
// production list and queue closed, the citizens' box laid out anew, the
// map centred two tiles above it, the unit it builds loaded, the citizens
// drawn and the draft button shown where the city can draft, then the
// screen refreshed. The next city's walk clears the units' first row after
// centring the map, the previous city's before.
void go_to(rc::Cpu& c, CityForm self, uint32_t other, bool rows_first) {
	call_virtual(c, self.queue_window().addr, Window::close);
	direct<city_form_close_production>(c, self);
	direct<city_form_close_queue>(c, self);
	self.city() = other;
	direct<city_form_center>(c, self);
	Field<uint32_t>(c.mem, globals::map_city_shown) = self.city();
	if (rows_first) self.first_unit_row() = 0;
	const auto city = [&] { return City(c, self.city()); };
	call_method(c, civ3_main_screen_center_on, globals::main_screen,
	            {u32(city().x()), u32(city().y() + 2), 0, 1, 1});
	if (!rows_first) self.first_unit_row() = 0;
	if (city().order().type() == City::unit) load_unit_animation(c, self);
	call_method(c, civ3_animator_run, globals::animator);
	direct<city_draw_citizens>(c, City(c, self.city()), self.form().surface().addr, UiRect(c, self.citizens_box().addr), uint8_t{0});
	const Button draft = self.draft_button();
	if (yes(call_method(c, civ3_city_can_draft, self.city(), {0})) && controls_inline(c, city()))
		call_virtual(c, draft.addr, Window::open, {0});
	else
		call_virtual(c, draft.addr, Window::close);
	call_virtual(c, self.addr, Window::refresh);
}

// Whether the city list holds another city than `self`'s one: its count
// (the slots up to the last, less the free ones) above 1.
bool more_than_one_city(const IdList& list) { return list.last() - list.free_count() + 1 > 1; }

// The city in slot `k` where it is the owner's, as the walks inline the
// list's lookup.
uint32_t owners_city(const IdList& list, int32_t k, uint8_t owner) {
	const uint32_t city = list.object(k);
	return city && City(list.mem, city).owner() == owner ? city : 0;
}

} // namespace

void city_form_center(rc::Cpu& c, CityForm self) {
	const int32_t free_x = Field<int32_t>(c.mem, globals::screen_width) - self.background().width();
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.background().height()) / 2;
	// A head for each citizen, up to 16.
	int32_t heads = 1;
	if (self.city()) {
		const int32_t size = City(c, self.city()).population().size();
		heads = (size > 15 ? 15 : size) + 1;
	}
	const Array<Field<int32_t>, 4> box = self.citizens_box();
	box[1] = top + 0x1b1;
	const int32_t left = free_x / 2 - 25 * heads + 0x200;
	box[0] = left;
	box[3] = top + 0x1e3;
	box[2] = left + (heads * 5 + 10) * 10;
}

void city_form_close_queue(rc::Cpu& c, CityForm self) {
	if (!self.queue_shown()) return;
	call_virtual(c, queue_list_form(self).addr, Window::close);
	self.queue_shown() = 0;
	call_virtual(c, self.addr, Window::refresh);
}

void city_form_close_production(rc::Cpu& c, CityForm self) {
	if (!self.list_shown()) return;
	direct<tagged_list_box_clear_values>(c, self.production_list());
	direct<list_box_clear>(c, self.production_list().box());
	self.list_shown() = 0;
	if (call_method(c, civ3_window_shown, queue_list_form(self).addr) && self.queue_shown()) {
		call_virtual(c, queue_list_form(self).addr, Window::close);
		self.queue_shown() = 0;
		call_virtual(c, self.addr, Window::refresh);
	}
}

void city_form_close(rc::Cpu& c, CityForm self) {
	if (!self.open()) return;
	self.open() = 0;
	call_virtual(c, self.addr, Window::close);
	// The main screen as the screen found it.
	Field<uint8_t>(c.mem, globals::map_zoomed) = Field<uint8_t>(c.mem, globals::city_form_kept_zoom).get();
	if (self.city()) {
		const City city(c, self.city());
		call_method(c, civ3_main_screen_center_on, globals::main_screen,
		            {u32(int32_t{city.x()}), u32(int32_t{city.y()}), 0, 1, 0});
	}
	call_method(c, civ3_animator_run, globals::animator);
	call_virtual(c, self.queue_window().addr, Window::close);
	if (self.list_shown()) {
		direct<tagged_list_box_clear_values>(c, self.production_list());
		direct<list_box_clear>(c, self.production_list().box());
		self.list_shown() = 0;
		if (call_method(c, civ3_window_shown, queue_list_form(self).addr)) direct<city_form_close_queue>(c, self);
	}
	direct<city_form_close_queue>(c, self);
	self.city() = 0;
	direct<city_form_center>(c, self);
	Field<uint32_t>(c.mem, globals::battle_shown) &= ~1u;
	Field<uint32_t>(c.mem, globals::map_city_shown) = 0;
	const MainScreen screen(c, globals::main_screen);
	call_method(c, civ3_main_screen_scroll_to, screen.addr, {u32(screen.scroll_x()), u32(screen.scroll_y()), 0, 1});
	direct<window_refresh>(c, Form(c, globals::main_screen));
	direct<window_refresh>(c, Form(c, globals::main_gui));
	call_method(c, civ3_window_present, globals::main_screen, {0});
	if (Field<uint8_t>(c.mem, globals::city_form_kept_log)) {
		for (const uint32_t panel : {globals::turn_panel_1, globals::turn_panel_2, globals::turn_panel_3})
			call_virtual(c, panel, Window::open, {0});
		if (!Field<uint8_t>(c.mem, globals::main_gui_open)) {
			Field<uint8_t>(c.mem, globals::main_gui_open) = 1;
			call_virtual(c, globals::main_gui, Window::refresh);
		} else {
			direct<window_open>(c, Window(c, globals::main_gui), 0u);
		}
	}
	// The key that closed it to an advisor (F1 to F6), passed on to the main
	// screen.
	if (const int32_t key = self.opener()) {
		const uint32_t window = call_virtual(c, rc::rd32(c.mem, globals::jgl), jgl_object::window);
		call_import(c, imports::PostMessageA, {window, 0x100, u32(key), 0});
		self.opener() = 0;
	}
}

void city_form_next_city(rc::Cpu& c, CityForm self) {
	const IdList list = the_city_list(c);
	if (!more_than_one_city(list)) return;
	const City city(c, self.city());
	const int32_t id = city.id();
	// From the one after it round to it: past the last back to the first,
	// which is the shown city itself where it is the first.
	for (int32_t k = id == list.last() ? 0 : id + 1; k != id; ++k) {
		if (k > list.last()) k = 0;
		if (const uint32_t other = owners_city(list, k, city.owner())) {
			go_to(c, self, other, false);
			return;
		}
	}
}

void city_form_previous_city(rc::Cpu& c, CityForm self) {
	const IdList list = the_city_list(c);
	if (!more_than_one_city(list)) return;
	const City city(c, self.city());
	const int32_t id = city.id();
	for (int32_t k = id == 0 ? list.last() : id - 1; k != id; --k) {
		if (k < 0) k = list.last();
		if (const uint32_t other = owners_city(list, k, city.owner())) {
			go_to(c, self, other, true);
			return;
		}
	}
}

void city_form_queue_set(rc::Cpu& c, CityForm self, int32_t type, int32_t id, int32_t row, uint32_t add) {
	const City city(c, self.city());
	// In a network game the change goes to the host, with the queue's chosen
	// row; the screen shows it when the host's message comes back
	// (city_form_queue_changed).
	if (multiplayer(c)) {
		const int32_t selected = list_part(self.queue_list()).selected();
		call_method(c, civ3_mp_send_queue_set, globals::mp_object,
		            {city.addr, u32(type), u32(id), u32(row), add, u32(selected)});
		return;
	}
	call_virtual(c, queue_list_form(self).addr, Window::close);
	call_method(c, civ3_sprite_draw, self.queue_box().addr, {queue_surface(self), 0, 0, 0});
	// An improvement that the city has queued or builds is not queued again.
	if (type == City::improvement) {
		if (queued_or_built(City(c, self.city()), id)) {
			direct<city_form_queue_fill>(c, self);
			direct<city_form_lay_out_production>(c, self);
			return;
		}
		direct<list_box_select_row>(c, self.production_list().box(), -1, 1);
	}
	call_method(c, civ3_city_queue_set, self.city(), {u32(type), u32(id), u32(row), add});
	if (add == 1) City(c, self.city()).queue_row() = next_row(list_part(self.queue_list()).selected());
	direct<city_form_queue_fill>(c, self);
	direct<city_form_list_refresh>(c, self.production_list());
	direct<city_form_lay_out_production>(c, self);
}

void city_form_queue_changed(rc::Cpu& c, CityForm self, int32_t type, int32_t id, uint32_t add, int32_t row) {
	if (multiplayer(c) && !call_method(c, civ3_window_shown, self.addr)) return;
	call_virtual(c, queue_list_form(self).addr, Window::close);
	call_method(c, civ3_sprite_draw, self.queue_box().addr, {queue_surface(self), 0, 0, 0});
	if (type == City::improvement) {
		if (multiplayer(c)) City(c, self.city()).queue_row() = next_row(row);
		if (queued_or_built(City(c, self.city()), id)) {
			direct<city_form_queue_fill>(c, self);
			direct<city_form_lay_out_production>(c, self);
			return;
		}
		direct<list_box_select_row>(c, self.production_list().box(), -1, 1);
	}
	if (add == 1) City(c, self.city()).queue_row() = next_row(row);
	direct<city_form_queue_fill>(c, self);
	direct<city_form_list_refresh>(c, self.production_list());
	direct<city_form_lay_out_production>(c, self);
}

void city_form_lay_out_production(rc::Cpu& c, CityForm self) {
	const Form window = self.queue_window();
	const uint32_t window_jgl = window.surface().jgl_surface();
	const int32_t height = window_jgl ? static_cast<int32_t>(call_virtual(c, window_jgl, jgl_surface::height)) : 0;
	// What the queue leaves of the window's height, which the list takes.
	const int32_t room = height - queue_list_form(self).window().area_bottom() - 0x1e;
	const Form list = list_form(self.production_list());
	call_virtual(c, list.addr, Window::close);
	const uint32_t font = call(c, civ3_font_get, {0xa, 1, 0});
	call_method(c, civ3_sprite_draw, self.queue_box().addr, {queue_surface(self), 0, 0, 0});
	// The queue's title, red with Shift held (its orders then go into the
	// queue rather than the city's production).
	const bool shift = Field<uint8_t>(c.mem, globals::city_form_shift_held) != 0;
	const uint32_t mode = call_virtual(c, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565);
	const uint32_t color = shift ? (mode == 1 ? 0x8000f800u : 0x80007c00u) : 0x80000000u;
	const Surface surface = window.surface();
	call_method(c, civ3_surface_set_style0, surface.addr, {color, ~0u, 2, 2});
	// The original reads the rectangle without a test, as the queue's window
	// always has a jgl surface.
	const UiRect rect(c, surface.jgl_surface() ? call_virtual(c, surface.jgl_surface(), jgl_surface::bounds) : 0);
	if (const uint32_t title = self.queue_texts()[shift ? 1 : 0]) {
		const int32_t width = rect.right() - rect.left();
		call_method(c, civ3_surface_draw_text_centered_in, surface.addr,
		            {font, title, 5, 0xb, u32(width), u32(std::strlen(ptr(c, title)))});
	}
	// The list laid out below the queue, as wide as its window was.
	const uint32_t list_jgl = list.surface().jgl_surface();
	const int32_t width = list_jgl ? static_cast<int32_t>(call_virtual(c, list_jgl, jgl_surface::width)) : 0;
	call_virtual(c, list.addr, Window::resize, {u32(width), u32(room), 0, 0});
	const ListBoxBase part = list_part(self.production_list());
	part.height() = list.window().area_bottom() - list.window().area_top();
	const ListBox box = self.production_list().box();
	box.on_select() = 0;
	const int32_t top = queue_list_form(self).window().area_bottom() + 0x14;
	call_virtual(c, part.addr, ListBoxBase::attach, {window.addr, 5, u32(top), 0x20});
	list.window().flags() |= production_list_flag;
	box.on_select() = entries::city_form_production_choose;
	call_virtual(c, list.addr, Window::open, {0});
	call_virtual(c, window.addr, Window::refresh);
	const int32_t bottom = queue_list_form(self).window().area_bottom();
	call_method(c, civ3_sprite_draw, self.queue_bar().addr, {queue_surface(self), 3, u32(bottom + 0xa), 0});
	call_virtual(c, window.addr, Window::present);
}

void city_form_choose_order(rc::Cpu& c, CityForm self, int32_t id) {
	call(c, civ3_play_sound_effect, {5});
	if ((call_import(c, imports::GetAsyncKeyState, {0x10}) >> 8) & 0xff) self.adding_to_queue() = 1;
	if (self.adding_to_queue()) {
		// Into the queue at its chosen row, at most just past its last.
		const int32_t count = City(c, self.city()).queue_count();
		if (list_part(self.queue_list()).selected() > count)
			direct<list_box_select_row>(c, self.queue_list().box(), count, 1);
		const int32_t row = list_part(self.queue_list()).selected();
		direct<city_form_queue_set>(c, self, static_cast<int32_t>(chosen_type(self)), id, row, 1u);
		self.adding_to_queue() = 0;
		return;
	}
	// An improvement the city has queued or builds is not chosen again.
	if (chosen_type(self) == City::improvement && queued_or_built(City(c, self.city()), id)) return;
	if (multiplayer(c)) {
		call_method(c, civ3_mp_send_production, globals::mp_object, {self.city(), chosen_type(self), u32(id)});
		self.adding_to_queue() = 0;
		return;
	}
	direct<cities::set_production>(c, City(c, self.city()), static_cast<int32_t>(chosen_type(self)), id, 1u);
	self.adding_to_queue() = 0;
}

void city_form_after_draft(rc::Cpu& c, CityForm self) {
	if (!yes(call_method(c, civ3_city_can_draft, self.city(), {0})))
		call_virtual(c, self.draft_button().addr, Window::close);
	call_virtual(c, self.addr, Window::refresh);
}

int32_t city_form_citizen_place(rc::Cpu& c, CityForm self, Citizen citizen) {
	const City city(c, self.city());
	const int32_t last = city.citizens().last();
	int32_t place = 0;
	// The heads by mood, a place apart between moods that have any.
	for (int32_t mood = 0; mood < 5; ++mood) {
		bool any = false;
		for (int32_t k = 0; k <= last; ++k) {
			if (!city.citizens().slots().get() || k < 0 || k > last) continue;
			const uint32_t item = city.citizens().slots()[u32(k)].item();
			if (!item || item == IdList::item_base) continue;
			const Citizen z(c, item - IdList::item_base);
			if (z.mood() != mood) continue;
			any = true;
			if (z == citizen) return place;
			++place;
		}
		if (any) ++place;
	}
	return -1;
}

void city_form_citizen_tip(rc::Cpu& c, CityForm self, int32_t x, int32_t y, bool popup, bool again) {
	// The tip's rectangle, the causes' indexes and shares as the sort takes
	// them, and a line of the popup, where the original's frame has them;
	// the calls go below it.
	constexpr uint32_t depth = 0x178;
	const UiRect rect(c, c.esp - 0x158);
	const uint32_t causes = c.esp - 0x148, shares = c.esp - 0x124, line = c.esp - 0x100;
	const uint32_t box = self.citizens_box().addr;
	bool hide = false;
	if (import_at(c, depth, imports::PtInRect, {box, u32(x), u32(y)})) {
		const auto at = [&] { return direct_at<city_citizen_at>(c, depth, City(c, self.city()), x, y, UiRect(c, box)); };
		const int32_t n = at();
		if (n == self.hover_citizen() && !again) return;
		const Citizen citizen(c, direct_at<id_list::object>(c, depth, City(c, self.city()).citizens(), at()));
		if (citizen) {
			direct_at<city_form_citizen_place>(c, depth, self, citizen);
			rect.left() = x;
			rect.top() = self.citizens_box()[1];
			rect.right() = x + Field<int32_t>(c.mem, globals::citizen_head_width);
			rect.bottom() = rect.top() + 0x19;
			// An unhappy citizen's popup of the causes of the city's unhappiness,
			// by their shares.
			if (citizen.mood() == Citizen::unhappy && popup) {
				const Popup form(c, direct_at<get_popup_form>(c, depth).addr);
				int32_t listed = 0;
				const City city(c, self.city());
				for (uint32_t k = 0; k < 9; ++k) {
					const uint8_t share = city.unhappiness()[k];
					if (share) ++listed;
					rc::wr32(c.mem, causes + 4 * k, k);
					rc::wr32(c.mem, shares + 4 * k, share);
				}
				call_at(c, depth, civ3_sort_by_values, {9, causes, shares, 1});
				method_at(c, depth, civ3_popup_clear_choices, form.addr, {0, 0});
				const uint32_t title = method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
				                                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + labels::unhappiness_causes)});
				method_at(c, depth, civ3_popup_set_title, form.addr, {title});
				for (int32_t k = 0; k < listed; ++k) {
					const uint32_t cause = rc::rd32(c.mem, causes + 4 * u32(k));
					civ3::crt::format(c, line, globals::str_unhappiness_share,
						static_cast<int32_t>(rc::rd32(c.mem, shares + 4 * u32(k))),
						civ3::crt::string_arg(c, globals::unhappiness_cause_names + 0x104 * cause));
					direct_at<popup_add_text>(c, depth, form, gaddr<const char>(line), false);
				}
				direct_at<popup_show>(c, depth, form, 0, 0);
			}
			method_at(c, depth, civ3_citizen_set_tip, citizen.addr);
			copy_str(c, globals::citizen_tip_text, citizen.tip().addr);
			method_at(c, depth, civ3_window_show_tip, self.addr, {globals::citizen_tip_text, rect.addr});
			call_at(c, depth, civ3_window_present_pending);
			self.tip_shown() = 1;
			self.hover_citizen() = n;
		} else if (self.hover_citizen() != -1) {
			hide = true;
		}
	} else {
		hide = true;
	}
	if (self.hover_citizen() != -1 && hide) {
		call_at(c, depth, civ3_tooltip_hide);
		self.hover_citizen() = -1;
		self.unknown_19d0() = 0;
	}
}

namespace {

// The map's zoom (its slot 0x28), by which a tile is drawn 0x80 by 0x40
// pixels, or 0x40 by 0x20 zoomed out.
bool zoomed(rc::Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0;
}
int32_t tile_width(rc::Cpu& c, uint32_t depth) { return zoomed(c, depth) ? 0x40 : 0x80; }
int32_t tile_height(rc::Cpu& c, uint32_t depth) { return zoomed(c, depth) ? 0x20 : 0x40; }

// The map's tile at (x, y), its index as the original computes it inline.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
}

// The player's city, or another's for anyone outside a network game with
// the debug bits' `bit`, which a network game clears.
bool owner_or_debug(rc::Cpu& c, uint32_t owner, uint32_t bit) {
	if (owner == rc::rd32(c.mem, globals::screen_player)) return true;
	Game game = the_game(c);
	if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & bit) == bit;
}

} // namespace

bool city_form_draw_highlighted_yields(rc::Cpu& c, CityForm self, int32_t x, int32_t y, int32_t n) {
	// The city's place on the screen and the tile's offset, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x20;
	const uint32_t sx_at = c.esp - 0x14, sy_at = c.esp - 0x10, dx_at = c.esp - 8, dy_at = c.esp - 4;
	Field<int32_t> sx(c.mem, sx_at), sy(c.mem, sy_at), dx(c.mem, dx_at), dy(c.mem, dy_at);
	const City city(c, self.city());
	direct_at<main_screen_tile_to_point>(c, depth, MainScreen(c, globals::main_screen), int32_t{city.x()},
	                                     int32_t{city.y()}, gaddr<int32_t>(sx_at), gaddr<int32_t>(sy_at));
	sx = sx.get() + tile_width(c, depth) / 2;
	sy = sy.get() + tile_height(c, depth) / 2;
	direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
	const int32_t px = tile_width(c, depth) / 2 * dx.get() + sx.get();
	const int32_t py = tile_height(c, depth) / 2 * dy.get() + sy.get();
	const Map map = the_map(c);
	const auto tile = [&] { return direct_at<map::tile>(c, depth, map, tile_index(map, x, y)); };
	const uint32_t surface = self.form().surface().addr;
	// A tile of another city's area marked as worked elsewhere.
	if (!direct_at<tile::has_city>(c, depth, tile()) && tile().city_area() != -1 &&
	    tile().city_area() != City(c, self.city()).id()) {
		const int32_t w = tile_width(c, depth) / 2;
		const int32_t h = tile_height(c, depth) / 2;
		method_at(c, depth, civ3_sprite_draw, globals::worked_elsewhere_sprite, {surface, u32(px - w), u32(py - h), 0});
	}
	// The tile highlighted before, unless it is this one, given back its
	// yields.
	if (self.hover_tile()) {
		if (self.hover_tile() == tile().addr) return true;
		direct_at<city_form_draw_yields>(c, depth, self);
	}
	if (tile().city_area() != City(c, self.city()).id()) return false;
	method_at(c, depth, civ3_map_draw_tile_yields, globals::map,
	          {surface, u32(x), u32(y), u32(px), u32(py), City(c, self.city()).owner(), 1});
	call_virtual(c, self.addr, Window::present);
	return true;
}

bool city_form_hover_tile(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The tile's place, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x14;
	const uint32_t tx_at = c.esp - 4, ty_at = c.esp - 8;
	const auto city = [&] { return City(c, self.city()); };
	// The player's city, or another's with the debug bits' 8.
	if (!owner_or_debug(c, city().owner(), 8)) return false;
	if (method_at(c, depth, civ3_main_screen_tile_from_point, globals::main_screen, {u32(x), u32(y), tx_at, ty_at}))
		return false;
	const Map map = the_map(c);
	const int32_t tx = Field<int32_t>(c.mem, tx_at), ty = Field<int32_t>(c.mem, ty_at);
	if (tx < 0 || tx >= map.width() || ty < 0 || ty >= map.height()) return false;
	const auto n = static_cast<int32_t>(method_at(c, depth, civ3_map_neighbor_index, globals::map,
	                                              {u32(int32_t{city().x()}), u32(int32_t{city().y()}), u32(tx), u32(ty), 21}));
	if (n >= 21 || n < 0) return false;
	// The tile's worker among the city's citizens.
	const Citizen worker(c, method_at(c, depth, civ3_city_worker_of_tile, self.city(), {u32(n)}));
	if (!worker) return false;
	if (!direct_at<city_form_draw_highlighted_yields>(c, depth, self, tx, ty, n) && self.hover_tile()) {
		self.hover_tile() = 0;
		return true;
	}
	// The citizens drawn again, the worker's head highlighted.
	const uint32_t box = self.citizens_box().addr;
	const uint32_t jgl = self.form().surface().jgl_surface();
	method_at(c, depth, civ3_form_fill_area, self.addr, {box, jgl ? virtual_at(c, depth, jgl, jgl_surface::clear_colour) : 0xff});
	direct_at<city_draw_citizens>(c, depth, City(c, self.city()), self.form().surface().addr, UiRect(c, box), uint8_t{0});
	self.hover_tile() = direct_at<map::tile>(c, depth, map, tile_index(map, tx, ty)).addr;
	const int32_t place = direct_at<city_form_citizen_place>(c, depth, self, worker);
	if (place <= -1) return true;
	const Array<Field<int32_t>, 4> heads = self.citizens_box();
	const int32_t room = heads[2] - heads[0], w = Field<int32_t>(c.mem, globals::citizen_head_width);
	const int32_t count = city().population().size() + 4;
	int32_t step = w;
	if (count > 1 && w * count > room) {
		step = (room - w) / (count - 1);
		step = w < 1 || step < 1 ? 1 : step > w ? w : step;
	}
	method_at(c, depth, civ3_sprite_draw, self.citizens_head().addr,
	          {self.form().surface().addr, u32(step * place + heads[0]), u32(heads[1].get()), 0});
	self.citizens_due() = 1;
	if (city().owner() != rc::rd32(c.mem, globals::screen_player)) {
		if (multiplayer(c)) return true;
		if (!owner_or_debug(c, city().owner(), 4)) return true;
	}
	// The mouse's region the worker's, with the sound of the mouse onto it.
	const int32_t region = -0x17 - worker.index();
	if (self.hover_region() != region) {
		self.hover_region() = region;
		if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_mouseoverleft});
	}
	return true;
}

int32_t city_form_unit_row_at(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The row's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x20;
	const UiRect rect(c, c.esp - 0x10);
	const Array<Field<int32_t>, 4> box = self.units_box();
	rect.left() = box[0];
	rect.top() = box[1];
	rect.right() = box[0] + 0x20;
	rect.bottom() = box[3];
	const City city(c, self.city());
	const int16_t cx = city.x();
	const int32_t cy = city.y();
	const Map map = the_map(c);
	int32_t row = 0;
	if (cx < 0 || cx >= map.width() || cy < 0 || cy >= map.height()) return -1;
	const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, cx, cy));
	// The units of the city's tile, as the original inlines tile_units_get:
	// a row of 0x20 pixels each, from the left of the units' box.
	const TileUnits slots = the_tile_units(c);
	int32_t next = 0;
	const auto get = [&](int32_t slot) {
		if (slots.slots().get() && slot >= 0 && slot <= slots.last()) {
			const TileUnitSlot s = slots.slots()[u32(slot)];
			next = s.next();
			return s.unit().get();
		}
		next = -1;
		return slots.no_unit().get();
	};
	for (int32_t id = get(static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::get_unit))); id != -1; id = get(next)) {
		if (!the_unit_list(c).object(id)) continue;
		if (import_at(c, depth, imports::PtInRect, {rect.addr, u32(x), u32(y)})) return row;
		import_at(c, depth, imports::OffsetRect, {rect.addr, 0x20, 0});
		++row;
	}
	return -1;
}

void city_form_list_refresh(rc::Cpu& c, TaggedListBox self) {
	const NameList rows = list_part(self).rows();
	rows.rewind();
	// Each improvement's row's value: 1 where the shown city cannot build it
	// yet (it would be second in the queue), has it queued or builds it, 0
	// where it can; 0 for every row with Shift held.
	for (int32_t k = 0; k < rows.count(); ++k) {
		if (rows.first() && rows.current().unknown_8() == City::improvement) {
			uint32_t value = 0;
			if (!Field<uint8_t>(c.mem, globals::city_form_shift_held)) {
				const City city(c, rc::rd32(c.mem, globals::city_form_city));
				const auto id = [&] { return rows.first() ? rows.at_cursor().id().get() : 0; };
				if (!direct<cities::can_build_improvement>(c, city, id(), 1u))
					value = 1;
				else
					value = queued_or_built(City(c, rc::rd32(c.mem, globals::city_form_city)), id()) ? 1 : 0;
			}
			rc::wr32(c.mem, self.values() + 4 * u32(k), value);
		}
		rows.advance();
	}
	call_virtual(c, list_form(self).addr, Window::refresh);
}

void tagged_list_box_set_rect(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, uint32_t flag) {
	direct<list_box_clear>(c, self.box());
	call_method(c, civ3_list_part_set_bounds_rect, list_part(self).addr, {rect.addr, flag});
}

Sprite city_form_building_icon(rc::Cpu& c, CityForm self, int32_t building, bool large) {
	direct<city_form_load_improvement_art>(c, self);
	const uint32_t icons = large ? self.improvement_icons_large() : self.improvement_icons_small();
	return {c.mem, icons + Sprite::size * u32(building)};
}

void city_form_load_improvement_art(rc::Cpu& c, CityForm self) {
	// The picture's surface, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x2dc;
	const Surface surface(c, c.esp - 0x2c4);
	method_at(c, depth, civ3_surface_construct, surface.addr);
	// The era and the culture group of the shown city's owner, or the screen
	// player's without a city, which the art's columns are of.
	const uint32_t owner = self.city() ? uint32_t{City(c, self.city()).owner()} : rc::rd32(c.mem, globals::screen_player);
	self.era() = player(c, owner).era();
	const biq::Civilization civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(player(c, owner).race())];
	self.culture_group() = civ.culture_group();
	bool changed = false;
	if (self.era() != self.art_era() || self.culture_group() != self.art_culture_group()) {
		self.art_era() = self.era();
		changed = true;
		self.art_culture_group() = self.culture_group();
	}
	const auto count = [&] { return Field<int32_t>(c.mem, globals::scenario_building_count).get(); };
	const auto delete_array = [&](Field<uint32_t> array) {
		if (const uint32_t old = array) {
			virtual_at(c, depth, old, 0, {3});
			array = 0;
		}
	};
	// Read again where they are missing or the era or culture changed.
	if (self.improvement_icons_small() && self.improvement_icons_large() && !changed) {
		method_at(c, depth, civ3_surface_destruct, surface.addr);
		return;
	}
	delete_array(self.improvement_icons_small());
	delete_array(self.improvement_icons_large());
	// An array of the heap of `n` sprites, new[]'s, its count before it.
	const auto sprites = [&](int32_t n) -> uint32_t {
		const uint32_t block = direct_at<crt::operator_new>(c, depth, u32(n) * Sprite::size + 4).addr;
		if (!block) return 0;
		rc::wr32(c.mem, block, u32(n));
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(block + 4), Sprite::size, n,
		                                               entries::sprite_construct, entries::sprite_destruct);
		return block + 4;
	};
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface.addr, {path, 0, 0, 0x100, 1});
	};
	// A building's column in the art: of its era, of its culture group, or the
	// first, by its art's kind; its row its art's.
	const auto column = [&](uint32_t art) -> int32_t {
		switch (civ3::ImprovementArt(c, art).kind().get()) {
		case 1: return self.era();
		case 2: return self.culture_group();
		default: return 0;
		}
	};
	const auto art = [&](int32_t b) { return rc::rd32(c.mem, globals::improvement_art) + improvement_art_size * u32(b); };
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface.addr, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	if (const int32_t n = count()) self.improvement_icons_small() = sprites(n);
	read(globals::str_art_city_buildings_small);
	for (int32_t b = 0; b < count(); ++b) {
		const auto row = static_cast<int32_t>(method_at(c, depth, civ3_improvement_art_row, art(b)));
		const int32_t col = column(art(b));
		cut(self.improvement_icons_small() + Sprite::size * u32(b), (col + 1) * 0x21, (row + 1) * 0x21, 0x20, 0x20);
	}
	self.improvement_icons_large() = sprites(count());
	if (count()) read(globals::str_art_city_buildings_large);
	for (int32_t b = 0; b < count(); ++b) {
		const auto row = static_cast<int32_t>(method_at(c, depth, civ3_improvement_art_row, art(b)));
		const int32_t col = column(art(b));
		cut(self.improvement_icons_large() + Sprite::size * u32(b), col * 0x33 + 0x21, row * 0x29 + 0x21, 0x32, 0x28);
	}
	method_at(c, depth, civ3_surface_destruct, surface.addr);
}

uint32_t city_form_draw_improvement_text(rc::Cpu& c, uint32_t form, int32_t id, int32_t, UiRect box, gaddr<const char> text) {
	// The text's box, where the original's frame has it; the call goes below
	// it.
	constexpr uint32_t depth = 0x14;
	const UiRect rect(c, c.esp - 0x10);
	rect.left() = box.left();
	rect.top() = box.top();
	rect.right() = box.right();
	rect.bottom() = (box.bottom() - box.top()) / 2 + box.top();
	direct_at<city_form_load_improvement_art>(c, depth, CityForm(c, globals::city_form));
	// Right of the icon, two pixels down and to the right.
	const int32_t width = Ptr<Sprite>(c.mem, globals::building_icons)[u32(id)].width();
	rect.left() = rect.left() + width + 2;
	rect.top() = rect.top() + 2;
	rect.right() = rect.right() + 2;
	rect.bottom() = rect.bottom() + 2;
	if (text.addr)
		method_at(c, depth, civ3_surface_draw_text_left_in_rect, form + Form::surface_at,
		          {text.addr, rect.addr, u32(std::strlen(ptr(c, text.addr)))});
	return 1;
}

void city_form_fill_improvements(rc::Cpu& c, CityForm self) {
	// The list's box, where the original's frame has it; the calls go below
	// it.
	constexpr uint32_t depth = 0x28;
	const UiRect rect(c, c.esp - 0x10);
	const Array<Field<int32_t>, 4> area = self.improvements_box();
	rect.left() = area[0];
	rect.top() = area[1];
	rect.right() = area[2];
	rect.bottom() = area[3];
	call_at(c, depth, civ3_scroll_bar_defaults_small);
	// Below its heading.
	rect.top() = rect.top() + 0x10;
	const TaggedListBox list = self.improvements_list();
	const auto count = [&] { return Field<int32_t>(c.mem, globals::scenario_building_count).get(); };
	list.parent() = self.addr;
	list.capacity() = count();
	if (!list.values()) list.values() = direct_at<crt::operator_new>(c, depth, u32(count()) * 4).addr;
	list.count() = 0;
	direct_at<tagged_list_box_set_rect>(c, depth, list, gaddr<void>(rect.addr), 0u);
	const ListBox box = list.box();
	box.row_draw() = entries::city_form_draw_improvement_icons;
	box.unknown_50() = entries::city_form_draw_improvement_text;
	const ListBoxBase part = list_part(list);
	part.unknown_4c() = 0x20;
	const uint32_t a = call_at(c, depth, civ3_font_get, {0xa, 0, 0});
	const uint32_t b = call_at(c, depth, civ3_font_get, {0xa, 0, 0});
	const uint32_t f = call_at(c, depth, civ3_font_get, {0xa, 0, 0});
	method_at(c, depth, civ3_window_set_font, part.addr, {f, b, a});
	const auto mode = [&] { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565); };
	mode();
	method_at(c, depth, civ3_window_set_text_color, part.addr, {0x80000000u, ~0u, 1, 1});
	mode();
	method_at(c, depth, civ3_list_set_selected_text_style, part.addr, {0x80000000u, ~0u, 1, 1});
	mode();
	method_at(c, depth, civ3_list_set_alternate_text_style, part.addr, {0x80000000u, ~0u, 1, 1});
	const uint32_t chosen = mode() == 1 ? 0x80000397u : 0x800001d7u;
	box.unknown_40() = 0;
	box.unknown_18() = static_cast<int32_t>(chosen);
	box.row_color() = ~0u;
	box.unknown_20() = 0;
	box.unknown_44() = static_cast<int32_t>(globals::str_mouseoverright);
	part.unknown_b8() = 0;
	part.text_indent() = 0x20;
	part.gap() = 0;
	box.on_select() = entries::debug_trace;
	// The city's improvements: the plain ones, those of the capitalization's
	// kind, the wonders, the small wonders and the spaceship's parts, each a
	// row of its name, of a value and a tag of 0.
	using Building = biq::Building;
	const Ptr<Building> buildings(c.mem, globals::scenario_buildings);
	const auto add = [&](int32_t k) {
		if (!direct_at<cities::has_improvement>(c, depth, City(c, self.city()), k, true)) return;
		rc::wr8(c.mem, globals::temp_str, 0);
		copy_str(c, globals::temp_str, buildings[u32(k)].name().addr);
		direct_at<tagged_list_box_add>(c, depth, list, gaddr<const char>(globals::temp_str), k, 0u, 0u);
	};
	const auto plain = [&](const Building r) {
		return !(r.characteristics() & Building::wonder) && !(r.characteristics() & Building::small_wonder) &&
		       r.spaceship_part() == -1;
	};
	for (int32_t k = 0; k < count(); ++k)
		if (plain(buildings[u32(k)]) && !(buildings[u32(k)].flags() & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (plain(buildings[u32(k)]) && (buildings[u32(k)].flags() & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((buildings[u32(k)].characteristics() & Building::wonder) && buildings[u32(k)].spaceship_part() == -1) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((buildings[u32(k)].characteristics() & Building::small_wonder) && buildings[u32(k)].spaceship_part() == -1)
			add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (buildings[u32(k)].spaceship_part() != -1) add(k);
	// Attached to the screen where its part is placed; nothing chosen.
	direct_at<list_box_attach>(c, depth, ListBoxBase(c, box.addr + ListBox::base_at), self.addr, part.x().get(),
	                           part.y().get(), 0x20u);
	direct_at<list_box_select_row>(c, depth, box, -1, 1);
	list_form(list).window().flags() |= production_list_flag;
	virtual_at(c, depth, list_form(list).addr, Window::open, {0});
}

void city_form_draw_stock(rc::Cpu& c, CityForm self, int32_t kind, UiRect box, int32_t cols, int32_t rows, int32_t amount,
                          int32_t mark) {
	const Sprite icon = self.icons()[u32(kind)];
	// The icon of what the stock lacks: an empty food or shield.
	const uint32_t empty = kind == 6   ? self.icons()[CityForm::empty_food_icon].addr
	                       : kind == 4 ? self.icons()[CityForm::empty_shield_icon].addr
	                                   : 0;
	const bool food = kind == 6;
	const uint32_t surface = self.addr ? self.form().surface().addr : 0;
	// The grid's steps: the icon's size, or squeezed to fit the box, and the
	// columns centred where they fit.
	int32_t dx = icon.trimmed_width(), dy = icon.trimmed_height();
	int32_t indent = 0;
	const int32_t width = box.right() - box.left();
	if (width >= dx * cols)
		indent = (box.right() - dx * cols - box.left()) / 2;
	else if (cols > 1)
		dx = (box.right() - box.left() - dx) / (cols - 1);
	if (rows > 1) dy = (box.bottom() - box.top() - dy) / (rows - 1);
	const auto at_x = [&](int32_t x) { return box.left() - icon.origin_x() + x + indent; };
	const auto at_y = [&](int32_t y) { return box.top() - icon.origin_y() + y; };
	const auto draw = [&](uint32_t sprite, int32_t x, int32_t y) {
		call_method(c, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
	};
	if (mark == -1) {
		// Row by row: the amount's icons, then the empty ones; a starving
		// city's food beyond what it keeps (its surplus is negative) lost.
		for (int32_t r = 0, first = 0, y = 0; r < rows; ++r, y += dy, first += cols) {
			for (int32_t k = 0, n = first, x = 0; k < cols; ++k, ++n, x += dx) {
				const int32_t px = at_x(x), py = at_y(y);
				if (n < amount) {
					if (food && n >= City(c, self.city()).yields()[City::food_surplus] + amount)
						call_method(c, civ3_sprite_draw, self.icons()[CityForm::lost_food_icon].addr,
						            {self.form().surface().addr, u32(px), u32(py), 0});
					else
						draw(icon.addr, px, py);
				} else if (empty) {
					draw(empty, px, py);
				}
			}
		}
		return;
	}
	// The mark's icons in all, a column more where the grid holds fewer: the
	// amount's, then the empty ones.
	if (cols * rows < mark) ++cols;
	for (int32_t r = 0, n = 0, y = 0; r < rows; ++r, y += dy) {
		for (int32_t k = 0, x = 0; k < cols; ++k, x += dx) {
			if (n >= mark) continue;
			const int32_t px = at_x(x), py = at_y(y);
			if (n < amount)
				draw(icon.addr, px, py);
			else if (empty)
				draw(empty, px, py);
			++n;
		}
	}
}

void city_form_draw_header(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The treasury's and the population's digits, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x274;
	const uint32_t gold_digits = c.esp - 0x250, population_digits = c.esp - 0x204;
	const uint32_t temp = globals::temp_str;
	const Surface surface = self.form().surface();
	const auto city = [&] { return City(c, self.city()); };
	const auto owner = [&] { return player(c, city().owner()); };
	const int32_t cost_factor = static_cast<int32_t>(method_at(c, depth, civ3_player_food_cost_factor, owner().addr, {0}));
	// The right column's and the far right's places.
	const int32_t left = x + 0x1a9, right = x + 0x20c;
	const auto font = [&](uint32_t size) {
		method_at(c, depth, civ3_surface_set_font, surface.addr, {call_at(c, depth, civ3_font_get, {size, 0, 0}), 0, 0, 0});
	};
	const auto mode = [&] { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565); };
	const auto style = [&](uint32_t color) { method_at(c, depth, civ3_surface_set_style0, surface.addr, {color, ~0u, 2, 2}); };
	const auto len = [&](uint32_t text) { return u32(std::strlen(ptr(c, text))); };
	const auto append = [&](uint32_t text) { copy_str(c, temp + len(temp), text); };
	const auto centred = [&](uint32_t text, int32_t at) {
		method_at(c, depth, civ3_surface_draw_text_centered, surface.addr,
		          {text, 0, u32(at), rc::rd32(c.mem, globals::screen_width), len(text)});
	};
	const auto text = [&](int32_t at_x, int32_t at_y) {
		method_at(c, depth, civ3_surface_draw_text, surface.addr, {temp, u32(at_x), u32(at_y), len(temp)});
	};
	// The city's name, across the screen.
	font(0x18);
	mode();
	style(0x80000000);
	if (const uint32_t name = city().addr + offsetof(CityLayout, name)) centred(name, y);
	// Its founding.
	font(0xc);
	style(mode() == 1 ? 0x80004208u : 0x80002108u);
	rc::wr8(c.mem, temp, 0);
	append(self.city_name_texts()[0]);
	append(globals::str_space);
	call_at(c, depth, civ3_date_format, {temp, city().founded().addr});
	centred(temp, y + 0x1b);
	// Its owner's treasury.
	rc::wr8(c.mem, temp, 0);
	mode();
	style(0x80000000);
	crt::write_decimal(c, gold_digits, owner().gold_key() + owner().gold_rest());
	append(gold_digits);
	append(globals::str_space);
	append(self.city_name_texts()[2]);
	crt::upper_case(c, temp);
	text(left, y + 0x2b);
	// Its population: of each of its sizes a city's ten thousand times the
	// size, and its food's share of the next, with commas between the
	// thousands.
	rc::wr8(c.mem, temp, 0);
	append(self.city_name_texts()[1]);
	append(globals::str_space);
	append(globals::str_space);
	const int32_t size = city().population().size();
	const int32_t food = city().food() * 10000;
	if (cost_factor == 0 || (cost_factor == -1 && food == INT32_MIN)) divide_error(c, "city_form_draw_header");
	const uint32_t people = u32(size * (size + 1) / 2 * 10000) + u32(food / cost_factor);
	civ3::crt::format(c, population_digits, globals::str_unsigned, static_cast<unsigned long>(people));
	std::string digits = ptr(c, population_digits);
	for (size_t k = digits.size(), n = 0; k > 0; --k, ++n)
		if (n == 3) {
			digits.insert(k, 1, ',');
			n = 0;
		}
	std::strcpy(ptr(c, temp) + len(temp), digits.c_str());
	crt::upper_case(c, temp);
	text(left, y + 0x3c);
	// Its owner's government and the date.
	rc::wr8(c.mem, temp, 0);
	const biq::Government government = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(owner().government())];
	append(government.name().addr);
	crt::upper_case(c, temp);
	text(right, y + 0x2b);
	rc::wr8(c.mem, temp, 0);
	call_at(c, depth, civ3_date_append_text);
	crt::upper_case(c, temp);
	text(right, y + 0x3c);
}

void luxury_entry_set(rc::Cpu& c, LuxuryEntry self, int32_t good) {
	self.good() = good;
	self.icon() = Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(good)].icon();
}

void luxury_list_sort(rc::Cpu& c, LuxuryList self) {
	bool swapped = true;
	for (int32_t pass = 0; self.first().get() && pass < self.size() && swapped; ++pass) {
		swapped = false;
		for (int32_t k = 0; k < self.size() - 1; ++k) {
			const LuxuryEntry a = self.first()[u32(k)], b = self.first()[u32(k + 1)];
			if (a.icon() <= b.icon()) continue;
			swapped = true;
			const int32_t good = a.good(), icon = a.icon();
			a.good() = b.good().get();
			a.icon() = b.icon().get();
			b.good() = good;
			b.icon() = icon;
		}
	}
	(void)c;
}

void city_form_draw_luxuries(rc::Cpu& c, CityForm self) {
	// The digits of a spare count, where the original's frame has them; the
	// calls go below it.
	constexpr uint32_t depth = 0x98;
	const uint32_t digits = c.esp - 0x50;
	const uint32_t temp = globals::temp_str;
	const Surface surface = self.form().surface();
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.background().width()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.background().height()) / 2;
	// The luxuries' column: their icons and counts from its left, their faces
	// from the middle to its right; a row each, of a ninth of its height.
	const int32_t column = left + 0x9e, faces_left = left + 0xce, right = left + 0x118;
	method_at(c, depth, civ3_surface_set_font, surface.addr, {call_at(c, depth, civ3_font_get, {0xc, 0, 0}), 0, 0, 0});
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565);
	method_at(c, depth, civ3_surface_set_style0, surface.addr, {0x80000000u, ~0u, 2, 2});
	if (const uint32_t heading = self.section_labels()[CityForm::luxuries_label])
		method_at(c, depth, civ3_surface_draw_text, surface.addr,
		          {heading, u32(left + 0xa2), u32(top + 0x202), u32(std::strlen(ptr(c, heading)))});
	const int32_t row_height = (0xbe) / 8;
	int32_t y = top + 0x20c + 3;
	const bool marketplace =
	    static_cast<int32_t>(method_at(c, depth, civ3_city_count_improvements_with_flag, self.city(), {0x400})) > 0;
	// The luxuries of the scenario, by their icons.
	const LuxuryList list(c, globals::luxury_list);
	const auto goods = [&] { return Field<int32_t>(c.mem, globals::scenario_good_count).get(); };
	const auto good = [&](int32_t g) { return Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(g)]; };
	const auto luxury = [&](int32_t g) { return yes(method_at(c, depth, civ3_resource_is_luxury, good(g).addr)); };
	method_at(c, depth, civ3_luxury_list_reset, list.addr, {u32(goods() + 1)});
	for (int32_t g = 0, n = 0; g < goods(); ++g) {
		if (!luxury(g)) continue;
		const int32_t k = n++;
		if (static_cast<int32_t>(method_at(c, depth, civ3_lava_size, list.addr)) <= k)
			method_at(c, depth, civ3_vector_out_of_range, list.addr);
		direct_at<luxury_entry_set>(c, depth, list.first()[u32(k)], g);
	}
	direct_at<luxury_list_sort>(c, depth, list);
	uint32_t faces = globals::marketplace_luxury_faces;
	const uint32_t faces_end = globals::marketplace_luxury_faces + 4 * 11;
	const City city(c, self.city());
	for (int32_t g = 0; g < goods(); ++g) {
		luxury(g);
		if (!direct_at<cities::has_resource>(c, depth, city, g) || !luxury(g) || faces >= faces_end) continue;
		faces += 4;
		// Its place among the sorted ones, its icon's.
		int32_t index = -1;
		for (int32_t k = 0; list.first().get() && k < list.size(); ++k) {
			if (LuxuryEntry(c, method_at(c, depth, civ3_luxury_list_at, list.addr, {u32(k)})).good() == g) {
				index = k;
				break;
			}
		}
		call_method(c, civ3_sprite_draw, self.luxury_icons() + Sprite::size * u32(index),
		            {surface.addr, u32(column + 0xc), u32(y), 0});
		// "(n)": the owner's spare copies, plus one.
		rc::wr8(c.mem, temp, 0);
		const uint8_t spare = player(c, city.owner()).spare_resources()[u32(g)];
		copy_str(c, temp, globals::str_open_paren);
		crt::write_decimal(c, digits, spare + 1);
		copy_str(c, temp + u32(std::strlen(ptr(c, temp))), digits);
		copy_str(c, temp + u32(std::strlen(ptr(c, temp))), globals::str_close_paren);
		method_at(c, depth, civ3_surface_draw_text, surface.addr,
		          {temp, u32(column), u32(y + 8), u32(std::strlen(ptr(c, temp)))});
		const Sprite face = self.icons()[CityForm::luxury_icon];
		if (marketplace) {
			// The marketplace's faces of this luxury, the table's step.
			const int32_t n = Field<int32_t>(c.mem, faces) - Field<int32_t>(c.mem, faces - 4);
			const int32_t room = (right - column) / 2, w = face.width() / 2;
			int32_t step = w;
			if (n > 1 && w * n > room) {
				step = (room - w) / (n - 1);
				step = w < 1 || step < 1 ? 1 : step > w ? w : step;
			}
			for (int32_t k = n, x = faces_left; k > 0; --k, x += step)
				call_method(c, civ3_sprite_draw, face.addr, {surface.addr, u32(x), u32(y), 0});
		} else {
			call_method(c, civ3_sprite_draw, face.addr, {surface.addr, u32(faces_left), u32(y), 0});
		}
		y += row_height;
	}
}

void city_form_draw_unit_art(rc::Cpu& c, CityForm self, uint32_t, uint32_t, uint32_t surface_addr, int32_t type) {
	// The colours of the owner's palette, where the original's frame has
	// them; the calls go below it.
	constexpr uint32_t depth = 0x318;
	const uint32_t colours = c.esp - 0x304;
	const Animation animation = self.unit_animation();
	if (!animation.unknown_111()) return;
	method_at(c, depth, civ3_animation_advance, animation.addr, {3, 0});
	// Its art's dword at 0x134 (an Animation_Info's, a structure no view
	// declares yet), without which nothing is drawn.
	if (!rc::rd32(c.mem, animation.info().get() + 0x134)) return;
	const Surface surface(c, surface_addr);
	// The surface's rectangle (its jgl surface's), read without a test for
	// none as the original reads it.
	const auto bounds = [&] {
		const uint32_t jgl = surface.jgl_surface();
		return UiRect(c, jgl ? virtual_at(c, depth, jgl, jgl_surface::bounds) : 0);
	};
	const uint32_t shades = rc::rd32(c.mem, globals::explosion_shade_tables);
	// The six planes of planes.pcx (types 41 to 46) as their sprites, with
	// their shadows, in the owner's colours, but in a game of the setup's
	// kind 2.
	if (!yes(method_at(c, depth, civ3_game_has_setup_kind, globals::game, {2})) && type > 0x28 && type < 0x2f) {
		const Sprite shadow(c, globals::small_plane_sprites + Sprite::size * u32(type - 0x29));
		const Sprite plane(c, globals::plane_sprites + Sprite::size * u32(type - 0x29));
		const UiRect a = bounds(), b = bounds();
		const int32_t x = (b.right() - b.left()) / 2 - plane.origin_x() - plane.trimmed_width() / 2 + a.left();
		const UiRect d = bounds(), e = bounds();
		const int32_t y = (e.bottom() - e.top()) / 2 - plane.origin_y() - plane.trimmed_height() / 2 + d.top() - 5;
		const City city(c, self.city());
		recolour_icon(c, depth, player_palette(c, player(c, city.owner()).colour()), plane, colours);
		method_at(c, depth, civ3_sprite_draw_filtered, shadow.addr, {surface.addr, u32(x), u32(y), shades, 0});
		method_at(c, depth, civ3_sprite_draw, plane.addr, {surface.addr, u32(x), u32(y), 0});
		return;
	}
	// The animation's frame in the owner's colours, centred, three pixels
	// down.
	const uint32_t palette =
	    method_at(c, depth, civ3_animation_player_palette, animation.addr, {uint32_t{City(c, self.city()).owner()}});
	const Sprite sprite(c, method_at(c, depth, civ3_flc_player_sprite, animation.addr + animation_flc_at));
	const UiRect a = bounds();
	const int32_t x = (a.right() - sprite.width() - a.left()) / 2;
	const UiRect b = bounds();
	const int32_t y = (b.bottom() - b.top() - sprite.height()) / 2 + 3;
	method_at(c, depth, civ3_sprite_draw_blended, sprite.addr, {surface.addr, surface.addr, u32(x), u32(y), shades, palette});
}

void city_form_draw_production_art(rc::Cpu& c, CityForm self, int32_t type, int32_t id, uint32_t form) {
	// Three surfaces of the original's frame, made and destroyed unused.
	constexpr uint32_t depth = 0x838;
	const uint32_t surfaces = c.esp - 0x834;
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(surfaces), Surface::size, 3,
	                                               entries::surface_construct, entries::surface_destruct);
	if (type == City::improvement) {
		// The improvement's large icon, centred on the form, 0x13 pixels up.
		direct_at<city_form_load_improvement_art>(c, depth, CityForm(c, globals::city_form));
		const Sprite icon(c, CityForm(c, globals::city_form).improvement_icons_large() + Sprite::size * u32(id));
		const Surface surface = Form(c, form).surface();
		const uint32_t jgl = surface.jgl_surface();
		icon.origin_x() = ((jgl ? static_cast<int32_t>(virtual_at(c, depth, jgl, jgl_surface::width)) : 0) - icon.trimmed_width()) / 2;
		const uint32_t jgl2 = surface.jgl_surface();
		icon.origin_y() =
		    ((jgl2 ? static_cast<int32_t>(virtual_at(c, depth, jgl2, jgl_surface::height)) : 0) - icon.trimmed_height()) / 2 - 0x13;
		method_at(c, depth, civ3_sprite_draw, icon.addr, {form ? surface.addr : 0, 0, 0, 0});
	} else if (type == City::unit) {
		direct_at<city_form_draw_unit_art>(c, depth, self, 0u, 4u, form ? form + Form::surface_at : 0, id);
	}
	direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(surfaces), Surface::size, 3, entries::surface_destruct);
}

} // namespace civ3::ui

// The production list's choice (its on_select, cdecl), of the global screen.
CIV3_CDECL(city_form_production_choose) {
	civ3::direct<civ3::ui::city_form_choose_order>(c, civ3::CityForm(c, civ3::globals::city_form),
	                                               static_cast<int32_t>(A(0)));
	return c.eax;
}

CIV3_ADAPTER(city_form_center, civ3::ui::city_form_center);
CIV3_ADAPTER(city_form_close_queue, civ3::ui::city_form_close_queue);
CIV3_ADAPTER(city_form_close_production, civ3::ui::city_form_close_production);
CIV3_ADAPTER(city_form_close, civ3::ui::city_form_close);
CIV3_ADAPTER(city_form_next_city, civ3::ui::city_form_next_city);
CIV3_ADAPTER(city_form_previous_city, civ3::ui::city_form_previous_city);
CIV3_ADAPTER(city_form_queue_set, civ3::ui::city_form_queue_set);
CIV3_ADAPTER(city_form_queue_changed, civ3::ui::city_form_queue_changed);
CIV3_ADAPTER(city_form_lay_out_production, civ3::ui::city_form_lay_out_production);
CIV3_ADAPTER(city_form_choose_order, civ3::ui::city_form_choose_order);
CIV3_ADAPTER(city_form_after_draft, civ3::ui::city_form_after_draft);
CIV3_ADAPTER(city_form_citizen_place, civ3::ui::city_form_citizen_place);
CIV3_ADAPTER(city_form_citizen_tip, civ3::ui::city_form_citizen_tip);
CIV3_ADAPTER(city_form_draw_highlighted_yields, civ3::ui::city_form_draw_highlighted_yields);
CIV3_ADAPTER(city_form_hover_tile, civ3::ui::city_form_hover_tile);
CIV3_ADAPTER(city_form_unit_row_at, civ3::ui::city_form_unit_row_at);
CIV3_ADAPTER(city_form_list_refresh, civ3::ui::city_form_list_refresh);
CIV3_ADAPTER(tagged_list_box_set_rect, civ3::ui::tagged_list_box_set_rect);
CIV3_ADAPTER(city_form_building_icon, civ3::ui::city_form_building_icon);
CIV3_ADAPTER(city_form_load_improvement_art, civ3::ui::city_form_load_improvement_art);
CIV3_ADAPTER(city_form_draw_improvement_text, civ3::ui::city_form_draw_improvement_text);
CIV3_ADAPTER(city_form_fill_improvements, civ3::ui::city_form_fill_improvements);
CIV3_ADAPTER(city_form_draw_stock, civ3::ui::city_form_draw_stock);
CIV3_ADAPTER(city_form_draw_header, civ3::ui::city_form_draw_header);
CIV3_ADAPTER(luxury_entry_set, civ3::ui::luxury_entry_set);
CIV3_ADAPTER(luxury_list_sort, civ3::ui::luxury_list_sort);
CIV3_ADAPTER(city_form_draw_luxuries, civ3::ui::city_form_draw_luxuries);
CIV3_ADAPTER(city_form_draw_unit_art, civ3::ui::city_form_draw_unit_art);
CIV3_ADAPTER(city_form_draw_production_art, civ3::ui::city_form_draw_production_art);

// The luxuries' list's static constructor, entry 0x00680010 of the C
// runtime's table of initialisers, and the destructor it gives atexit.
CIV3_CDECL(luxury_list_static_initialize) {
	civ3::call_method(c, civ3_luxury_list_construct, civ3::globals::luxury_list);
	return civ3::call(c, civ3_atexit, {civ3::entries::luxury_list_static_destroy});
}
CIV3_CDECL(luxury_list_static_destroy) {
	return civ3::call_method(c, civ3_luxury_list_destruct, civ3::globals::luxury_list);
}

// The luxuries' list's own methods, the C++ library's vector of pairs as
// MSVC 6 instantiates it: its constructor (100 reset entries), destructor,
// reset (to `n` reset entries) and checked subscript. The vector's insert
// and erase are the lava's (civ3/game/int_vector.cpp), with the pair's
// copy and construction (0x0041c7b0, 0x00426cd0) inlined, as the original
// inlines them elsewhere. A reset entry is no good and the icon 1000.
namespace {

using civ3::biq::IntVector;
constexpr int32_t reset_good = -1, reset_icon = 1000;

// Every entry from first to last reset.
void reset_all(rc::Cpu& c, IntVector v) {
	for (uint32_t at = v.first().get(); at != v.last().get(); at += sizeof(civ3::LuxuryEntryLayout)) {
		const civ3::LuxuryEntry e(c, at);
		e.good() = reset_good;
		e.icon() = reset_icon;
	}
}

// The vector made `n` long by the original's resize: the reset entry at
// `value` (a local of the caller's frame, its calls `depth` below c.esp)
// added at the end, or the entries past `n` erased.
void resize(rc::Cpu& c, IntVector v, uint32_t n, uint32_t value, uint32_t depth) {
	const civ3::LuxuryEntry entry(c, value);
	entry.good() = reset_good;
	entry.icon() = reset_icon;
	const uint32_t size = civ3::int_vector::pairs_count(c, v);
	if (size < n) {
		civ3::int_vector::pairs_insert(c, v, v.last().get(), n - size, value, depth);
	} else if (v.first().get() && n < size) {
		civ3::int_vector::pairs_erase(c, v, v.first().get() + n * sizeof(civ3::LuxuryEntryLayout), v.last().get());
	}
}

} // namespace

// The allocator's byte, an empty class's, which the original copies from
// its frame where nothing set it ([esp+3] at 0x0041c868), is the empty
// allocator's 0 (#350, dead-copies.toml).
CIV3_THISCALL(luxury_list_construct, 0) {
	constexpr uint32_t depth = 0x24, value = 0x14;
	const IntVector v(c, c.ecx);
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().addr, 1);
	v.first() = nullptr;
	v.last() = nullptr;
	v.end() = nullptr;
	resize(c, v, 100, c.esp - value, depth);
	reset_all(c, v);
	return v.addr;
}

// Its entries' destruction (none to do), its storage freed and the vector
// emptied.
CIV3_THISCALL(luxury_list_destruct, 0) {
	const IntVector v(c, c.ecx);
	v.last().set(v.first().get());
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(v.first().get()));
	v.first() = nullptr;
	v.last() = nullptr;
	v.end() = nullptr;
	return 0;
}

// The vector emptied, then made `n` reset entries long. Its one caller
// reads nothing of eax.
CIV3_THISCALL(luxury_list_reset, 1) {
	constexpr uint32_t depth = 0x18, value = 8;
	const IntVector v(c, c.ecx);
	v.last().set(v.first().get());
	resize(c, v, A(0), c.esp - value, depth);
	reset_all(c, v);
	return c.eax;
}

// The checked subscript: the place of entry `i`, after the vectors' range
// error (which the original's copy of it, 0x00425ee0, throws alike) for one
// past the end.
CIV3_THISCALL(luxury_list_at, 1) {
	const IntVector v(c, c.ecx);
	const uint32_t i = A(0);
	if (!v.first().get() || civ3::int_vector::pairs_count(c, v) <= i) civ3::call_method(c, civ3_vector_out_of_range, v.addr);
	return v.first().get() + i * sizeof(civ3::LuxuryEntryLayout);
}
