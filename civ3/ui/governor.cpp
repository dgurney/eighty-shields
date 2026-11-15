// The city governor's dialog (civ3/include/civ3/ui/governor.h).

#include "civ3/ui/governor.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/list_part.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(picker_open);
CIV3_HAND_WRITTEN(picker_field_close);
CIV3_HAND_WRITTEN(picker_field_refresh);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_area_with_font);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(picker_destruct);
CIV3_HAND_WRITTEN(picker_close);
CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(close_popups);
CIV3_RECOMPILED(mp_send_governor);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The dialog's surface, which it draws on.
uint32_t surface_of(Governor self) { return self.addr + Form::surface_at; }

// The frame of the popups (Art\popupborders.pcx's pieces) drawn around a
// surface's jgl surface, whose slot 0xd4 gives its rectangle; none without
// one.
void draw_popup_frame(rc::Cpu& c, uint32_t surface) {
	const uint32_t jgl_surface = Surface(c, surface).jgl_surface();
	const uint32_t rect = jgl_surface ? call_virtual(c, jgl_surface, jgl_surface::bounds) : 0;
	call_method(c, civ3_surface_draw_sprite_frame, surface, {rect, globals::popup_frame});
}

// jgl's pixel format, which the colours of the text are of.
bool rgb565(rc::Cpu& c, uint32_t depth = 0) {
	return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1;
}
void set_style(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t colour) {
	method_at(c, depth, civ3_surface_set_style0, surface, {colour, ~0u, 2, 2});
}
// Black, which the original sets after asking jgl's format, as it does for
// the other colours.
void black(rc::Cpu& c, uint32_t depth, uint32_t surface) {
	rgb565(c, depth);
	set_style(c, depth, surface, 0x80000000u);
}
// The tab shown's colour, and the one under the pointer's.
void tab_shown_colour(rc::Cpu& c, uint32_t surface) { set_style(c, 0, surface, rgb565(c) ? 0x80000397u : 0x800001d7u); }
void tab_hovered_colour(rc::Cpu& c, uint32_t surface) { set_style(c, 0, surface, rgb565(c) ? 0x8000b2e0u : 0x80005960u); }

uint32_t font(rc::Cpu& c, uint32_t depth, uint32_t size) { return call_at(c, depth, civ3_font_get, {size, 0, 0}); }
void set_font(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t with) {
	method_at(c, depth, civ3_surface_set_font, surface, {with, 0, 0, 0});
}

uint32_t text_width(rc::Cpu& c, uint32_t surface, uint32_t text) {
	return call_method(c, civ3_surface_text_width, surface, {text});
}

uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

// temp_str emptied and given a text (the original's inline strcat), whose
// address it is.
uint32_t temp_text(rc::Cpu& c, uint32_t text) {
	copy_str(c, globals::temp_str, text);
	return globals::temp_str;
}

// lstrcpynA's (the HLE's): at most n - 1 bytes of `from` and a NUL.
void copy_at_most(rc::Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = rc::rd8(c.mem, from + k);
		if (!b) break;
		rc::wr8(c.mem, to + k, b);
	}
	rc::wr8(c.mem, to + k, 0);
}

// A label (labels.h) as its readers check it in the text buffer.
uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

// Whether (x, y) is in the rectangle, its right and bottom edges too.
bool inside(UiRect r, int32_t x, int32_t y) { return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top(); }

uint32_t text_of(Governor self, uint32_t line) { return self.texts()[line].addr; }

// A sub-object's virtual base, by its vbtable's entry (4 the form, 8 the
// list's part): the picker's drop list's.
uint32_t vbase(rc::Cpu& c, uint32_t vbptr, uint32_t entry) {
	return vbptr + rc::rd32(c.mem, rc::rd32(c.mem, vbptr) + entry);
}
uint32_t drop_list_form(rc::Cpu& c, Picker p) { return vbase(c, p.addr + Picker::drop_list_vbptr, 4); }
// The rows of a picker's drop list, which it holds its choices in without a
// parent: none before the first set-up adds them.
int32_t drop_list_rows(rc::Cpu& c, Picker p) {
	return NameList(c, vbase(c, p.addr + Picker::drop_list_vbptr, 8) + Picker::part_rows).count();
}

// The fields of every picker, the General tab's and the Production tab's
// by row, closed (picker_field_close) or refreshed (picker_field_refresh):
// in the order the original goes through them, row by row for each of
// the two columns.
void each_field(rc::Cpu& c, Governor self, void (*fn)(rc::Cpu&)) {
	uint32_t production = 0;
	for (uint32_t column = 0; column < 2; ++column) {
		for (uint32_t row = 0; row < Governor::production_rows; ++row) {
			if (row < Governor::general_rows) call_method(c, fn, self.general_pickers()[7 * column + row].addr);
			call_method(c, fn, self.production_pickers()[production++].addr);
		}
	}
}

// The settings sent or applied (OK and RETURN), and the dialog closed.
void finish(rc::Cpu& c, Governor self, bool apply) {
	each_field(c, self, civ3_picker_field_refresh);
	const int32_t player = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	const uint32_t general = self.general().addr, production = self.production().addr;
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer))) {
		// A network game's settings go to the host, which applies them.
		if (apply)
			call_method(c, civ3_mp_send_governor, globals::mp_object,
			            {u32(self.city()), u32(player), general, production});
	} else if (apply) {
		direct<governor_apply>(c, self, self.city().get(), player, gaddr<int32_t>(general), gaddr<int32_t>(production));
	}
	call_virtual(c, self.addr, Window::end_modal);
	call_virtual(c, self.addr, Window::close);
	call_method(c, civ3_form_reset, self.addr);
	Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

// The landmass of a city's tile.
int16_t landmass_of(rc::Cpu& c, City city) {
	const int32_t half = the_map(c).width().get() >> 1;
	const uint32_t index =
	    (u32(half) * static_cast<uint16_t>(city.y().get()) + (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
	return direct<civ3::map::tile>(c, the_map(c), static_cast<int32_t>(index)).landmass_of(c);
}

// One of the person's cities' settings changed by `change`: every city of
// `player` for all_cities, those on `landmass` for continental_cities.
template <class Change>
void each_city(rc::Cpu& c, int32_t player, int32_t scope, int32_t landmass, Change change) {
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City other = find_city(cities, id);
		if (!other || other.owner() != player) continue;
		if (scope == Governor::continental_cities && landmass_of(c, other) != landmass) continue;
		change(other);
	}
}

} // namespace

Governor governor_construct(rc::Cpu& c, Governor self) {
	call_method(c, civ3_form_construct, self.addr);
	direct<check_box_construct>(c, self.defaults_box(), 1u);
	call_method(c, civ3_sprite_construct, self.sprite_c08().addr);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.general_pickers()[0].addr), GovernorPicker::size,
	                                            2 * Governor::general_rows, entries::governor_picker_construct,
	                                            entries::picker_destruct_thunk);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.production_pickers()[0].addr), GovernorPicker::size,
	                                            2 * Governor::production_rows, entries::governor_picker_construct,
	                                            entries::picker_destruct_thunk);
	self.form().window().vtable() = globals::governor_vtable;
	self.form().surface().vtable() = globals::governor_surface_vtable;
	return self;
}

void governor_destruct(rc::Cpu& c, Governor self) {
	self.form().window().vtable() = globals::governor_vtable;
	self.form().surface().vtable() = globals::governor_surface_vtable;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.production_pickers()[0].addr), GovernorPicker::size,
	                                           2 * Governor::production_rows, entries::picker_destruct_thunk);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.general_pickers()[0].addr), GovernorPicker::size,
	                                           2 * Governor::general_rows, entries::picker_destruct_thunk);
	// The sprite's and the check box's destructors, inlined: the sprite's
	// vtable and its release, then the box's form's part, its list's part
	// and its form.
	self.sprite_c08().vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, self.sprite_c08().addr);
	const uint32_t box = self.defaults_box().addr;
	direct<check_box_destruct>(c, Form(c, box + CheckBox::form_at));
	direct<list_part_destruct>(c, ListBoxBase(c, box + CheckBox::base_at));
	call_method(c, civ3_form_destruct, box + CheckBox::form_at);
	call_method(c, civ3_form_destruct, self.addr);
}

void governor_close_picker(rc::Cpu& c, Governor self) {
	// The ids follow the arrays, as governor_picker_chosen's do (the
	// original finds the column and row of each tab's and puts them back
	// together).
	const int32_t id = self.open_picker();
	const GovernorPicker p = id < 2 * Governor::general_rows ? self.general_pickers()[u32(id)]
	                                                         : self.production_pickers()[u32(id - 2 * Governor::general_rows)];
	call_method(c, civ3_picker_close, p.addr);
	self.open_picker() = -1;
}

GovernorPicker governor_picker_construct(rc::Cpu& c, GovernorPicker self) {
	call_method(c, civ3_picker_construct, self.addr);
	self.picker().vtable() = globals::governor_picker_vtable;
	self.id() = 0;
	return self;
}

void governor_open(rc::Cpu& c, Governor self) {
	direct<governor_setup>(c, self);
	direct<window_open>(c, Window(c, self.addr), 0u);
	call(c, civ3_close_popups, {0});
	call_virtual(c, self.addr, Window::run, {0, 0, 0});
}

void governor_setup(rc::Cpu& c, Governor self) {
	// The text reader and the surface the background is read into, where
	// the original's frame has them; the calls go below them.
	constexpr uint32_t depth = 0x50c;
	const uint32_t reader = c.esp - 0x4e0, surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	self.open_picker() = -1;
	// The background, read and let go at once: nothing draws it.
	const gaddr<char> background = direct_at<paths::scenario_resolve>(
	    c, depth, the_scenario(c), gaddr<const char>(globals::str_governor_background), true);
	method_at(c, depth, civ3_pcx_read, surface, {background.addr, 0, 0, 0x100, 2});
	method_at(c, depth, civ3_surface_release, surface);
	method_at(c, depth, civ3_window_create, self.addr, {0xac, 0x53, 0x2a5, 0x26c, 0, 0, 0, 0, 0});
	self.tab() = 0;
	self.hover_tab() = Governor::no_tab;
	self.hover_tab_shown() = Governor::no_tab;
	for (uint32_t line = 0; line < Governor::text_count; ++line) rc::wr8(c.mem, text_of(self, line), 0);
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	const gaddr<char> labels = direct_at<paths::scenario_resolve>(
	    c, depth, the_scenario(c), gaddr<const char>(rc::rd32(c.mem, globals::labels_file)), true);
	if (!method_at(c, depth, civ3_text_reader_open, reader, {labels.addr, globals::str_governor_win})) {
		// read_line is called below lstrcpynA's count, which the original
		// pushes first.
		for (uint32_t line = 0; line < Governor::text_count; ++line)
			copy_at_most(c, text_of(self, line), method_at(c, depth + 4, civ3_text_reader_read_line, reader), 0x104);
	}
	self.ok_rect().left() = 0x26d;
	self.ok_rect().top() = 0x24e;
	self.ok_rect().right() = 0x281;
	self.ok_rect().bottom() = 0x262;
	self.close_rect().top() = 0x24e;
	self.close_rect().left() = 0x28b;
	self.close_rect().right() = 0x29b;
	self.close_rect().bottom() = 0x262;
	direct_at<governor_read_city>(c, depth, self);

	// A picker's choices (where it has none yet), each copied to temp_str
	// as it is added, with their index as the id.
	const auto add_choices = [&](Picker p, std::initializer_list<uint32_t> lines) {
		if (drop_list_rows(c, p)) return;
		uint32_t id = 0;
		for (const uint32_t line : lines) method_at(c, depth, civ3_picker_add, p.addr, {temp_text(c, text_of(self, line)), id++});
	};
	// Its fonts and colours: its field's and its drop list's.
	const auto style = [&](Picker p) {
		const uint32_t field = p.field().form().surface().addr;
		set_font(c, depth, field, font(c, depth, 0xe));
		const uint32_t field_font = font(c, depth, 0xc);
		set_font(c, depth, drop_list_form(c, p) + Form::surface_at, field_font);
		black(c, depth, field);
		black(c, depth, drop_list_form(c, p) + Form::surface_at);
	};
	for (uint32_t column = 0; column < 2; ++column) {
		const uint32_t x = column ? 0x1bd : 0xb9;
		for (uint32_t row = 0; row < Governor::production_rows; ++row) {
			const uint32_t y = 0x5b + 0x1e * row;
			if (row < Governor::general_rows) {
				const uint32_t at = 7 * column + row;
				const GovernorPicker g = self.general_pickers()[at];
				if (column == 0)
					add_choices(g.picker(), {Governor::no_text, Governor::yes_text});
				else
					add_choices(g.picker(), {Governor::this_city_text, Governor::all_cities_text, Governor::continental_text});
				method_at(c, depth, civ3_picker_create, g.addr, {x, y, 200, 0x6e, self.addr, 0});
				g.id() = static_cast<int32_t>(at);
				method_at(c, depth, civ3_picker_reset, g.addr);
				method_at(c, depth, civ3_picker_select, g.addr, {u32(self.general()[at])});
				style(g.picker());
			}
			const uint32_t at = Governor::production_rows * column + row;
			const GovernorPicker p = self.production_pickers()[at];
			if (column == 0)
				add_choices(p.picker(), {Governor::never_text, Governor::sometimes_text, Governor::often_text});
			else
				add_choices(p.picker(), {Governor::this_city_text, Governor::all_cities_text, Governor::continental_text});
			method_at(c, depth, civ3_picker_create, p.addr, {x, y, 200, 0x6e, self.addr, 0});
			p.id() = static_cast<int32_t>(2 * Governor::general_rows + at);
			method_at(c, depth, civ3_picker_select, p.addr, {u32(self.production()[at])});
			style(p.picker());
		}
	}

	// The check box of the new game's defaults.
	const CheckBox box = self.defaults_box();
	direct_at<check_box_reset>(c, depth, box);
	direct_at<window_set_bounds>(c, depth, box.base(), 0x1e, 0x23a, 0x10, 0x10, 0);
	direct_at<check_box_set_text>(c, depth, box, gaddr<const char>(globals::str_none), 0, 0u);
	virtual_at(c, depth, box.base().addr, ListBoxBase::attach, {self.addr, 0x1e, 0x23a, 0x1000120});
	virtual_at(c, depth, box.window().addr, Window::open, {0});
	virtual_at(c, depth, box.window().addr, Window::refresh);
	rc::wr32(c.mem, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void governor_read_city(rc::Cpu& c, Governor self) {
	const City city = find_city(the_city_list(c), self.city());
	const uint32_t bits = city.governor();
	for (uint32_t k = 0; k < Governor::general_rows; ++k) {
		self.general()[k] = static_cast<int32_t>(bits >> k & 1);
		self.general()[Governor::general_rows + k] = Governor::this_city;
	}
	for (uint32_t k = 0; k < Governor::production_rows; ++k) {
		const uint32_t bit = 1u << k;
		self.production()[k] = (city.build_never() & bit) == bit ? Governor::never
		                     : (city.build_often() & bit) == bit ? Governor::often
		                                                         : Governor::sometimes;
		self.production()[Governor::production_rows + k] = Governor::this_city;
	}
	self.ok_sprite() = 0;
	self.close_sprite() = 0;
	self.hover_button() = Governor::no_button;
}

void governor_apply(rc::Cpu& c, Governor self, int32_t city_id, int32_t player, gaddr<int32_t> general,
                    gaddr<int32_t> production) {
	const City city = find_city(the_city_list(c), city_id);
	if (!city || city.owner() != player) return;
	const int32_t landmass = landmass_of(c, city);
	const auto setting = [&](uint32_t k) { return Field<int32_t>(c.mem, general.addr + 4 * k).get(); };
	const auto build = [&](uint32_t k) { return Field<int32_t>(c.mem, production.addr + 4 * k).get(); };

	// The governor's bits: the city's own first, then those of the cities
	// the row names (this city among them).
	for (uint32_t k = 0; k < Governor::general_rows; ++k) {
		const uint32_t bit = 1u << k;
		const bool on = setting(k) == 1;
		const auto change = [&](City of) {
			if (on)
				of.governor() |= bit;
			else
				of.governor() &= ~bit;
		};
		change(city);
		const int32_t scope = setting(Governor::general_rows + k);
		if (scope == Governor::all_cities || scope == Governor::continental_cities)
			each_city(c, player, scope, landmass, change);
	}
	// The builds it never makes, then those it makes often: those of the
	// cities the row names, or the city's alone.
	const auto builds_of = [&](auto field, int32_t wanted) {
		for (uint32_t k = 0; k < Governor::production_rows; ++k) {
			const uint32_t bit = 1u << k;
			const bool on = build(k) == wanted;
			const auto change = [&](City of) {
				if (on)
					field(of) |= bit;
				else
					field(of) &= ~bit;
			};
			const int32_t scope = build(Governor::production_rows + k);
			if (scope == Governor::all_cities || scope == Governor::continental_cities)
				each_city(c, player, scope, landmass, change);
			else
				change(city);
		}
	};
	builds_of([](City of) -> civ3::Field<uint32_t> { return of.build_never(); }, Governor::never);
	builds_of([](City of) -> civ3::Field<uint32_t> { return of.build_often(); }, Governor::often);

	// Each of the player's cities arranged anew.
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City other = find_city(cities, id);
		if (other && other.owner() == player) call_virtual(c, other.addr, City::assign_citizens, {0});
	}
	if (self.defaults_box().base().selected() == 1 && player == static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player))) {
		const NewGame defaults = the_new_game(c);
		defaults.governor() = city.governor().get();
		defaults.governor_never() = city.build_never().get();
		defaults.governor_often() = city.build_often().get();
		direct<prefs::write_setup>(c);
	}
}

void governor_draw(rc::Cpu& c, Governor self) {
	const uint32_t surface = surface_of(self);
	draw_popup_frame(c, surface);
	direct<governor_draw_tabs>(c, self);
	black(c, 0, surface);
	direct<governor_draw_labels>(c, self);
	call_method(c, civ3_sprite_draw, globals::ok_button_sprites + Sprite::size * u32(self.ok_sprite()),
	            {surface, 0x26d, 0x24e, 0});
	call_method(c, civ3_sprite_draw, globals::close_button_sprites + Sprite::size * u32(self.close_sprite()),
	            {surface, 0x28b, 0x24e, 0});
	direct<governor_show_pickers>(c, self);
}

void governor_draw_tabs(rc::Cpu& c, Governor self) {
	const uint32_t surface = surface_of(self);
	black(c, 0, surface);
	const uint32_t title_font = font(c, 0, 0x18);
	const uint32_t title = temp_text(c, text_of(self, Governor::title));
	call_method(c, civ3_surface_draw_text_area_with_font, surface, {title_font, title, 0, 5, 0x2a5, 0x10, length(c, title)});
	// Two of the tabs' font, which the tab shown and the other each take one of.
	const uint32_t font_a = font(c, 0, 0x10), font_b = font(c, 0, 0x10);
	set_font(c, 0, surface, font_b);
	const bool general_shown = self.tab() == 0;
	const uint32_t general = temp_text(c, text_of(self, Governor::general_title));
	set_font(c, 0, surface, font_a);
	if (general_shown)
		tab_shown_colour(c, surface);
	else if (self.hover_tab() == Governor::general_tab)
		tab_hovered_colour(c, surface);
	else
		black(c, 0, surface);
	call_method(c, civ3_surface_draw_wrapped_at, surface, {general, 5, 0x2c, text_width(c, surface, general)});
	const int32_t general_right = static_cast<int32_t>(text_width(c, surface, general)) + 5;
	self.general_tab_rect().left() = 5;
	self.general_tab_rect().top() = 0x2c;
	self.general_tab_rect().right() = general_right;
	self.general_tab_rect().bottom() = 0x3a;
	const int32_t x = static_cast<int32_t>(text_width(c, surface, general)) + 0x19;
	const uint32_t production = temp_text(c, text_of(self, Governor::production_title));
	set_font(c, 0, surface, general_shown ? font_a : font_b);
	if (!general_shown)
		tab_shown_colour(c, surface);
	else if (self.hover_tab() == Governor::production_tab)
		tab_hovered_colour(c, surface);
	else
		black(c, 0, surface);
	call_method(c, civ3_surface_draw_wrapped_at, surface, {production, u32(x), 0x2c, text_width(c, surface, production)});
	const int32_t width = static_cast<int32_t>(text_width(c, surface, production));
	self.production_tab_rect().left() = x;
	self.production_tab_rect().top() = 0x2c;
	self.production_tab_rect().right() = x + width;
	self.production_tab_rect().bottom() = 0x3a;
}

void governor_draw_labels(rc::Cpu& c, Governor self) {
	const uint32_t surface = surface_of(self);
	set_font(c, 0, surface, font(c, 0, 0xe));
	const bool general = self.tab() == 0;
	const uint32_t first = general ? Governor::first_setting : Governor::first_kind;
	const uint32_t rows = general ? Governor::general_rows : Governor::production_rows;
	for (uint32_t row = 0; row < rows; ++row) {
		const uint32_t y = 0x5e + 0x1e * row;
		call_method(c, civ3_surface_draw_wrapped_at, surface, {temp_text(c, text_of(self, first + row)), 5, y, 0xb4});
		const uint32_t in = temp_text(c, text_of(self, Governor::in_text));
		call_method(c, civ3_surface_draw_text, surface, {in, 0x195, y, length(c, in)});
	}
	virtual_at(c, 0, self.defaults_box().window().addr, Window::refresh);
	const uint32_t text = temp_text(c, label(c, 0, labels::default_setting_for_new_cities));
	call_method(c, civ3_surface_draw_text, surface, {text, 0x30, 0x23d, length(c, text)});
}

void governor_show_pickers(rc::Cpu& c, Governor self) {
	each_field(c, self, civ3_picker_field_close);
	for (uint32_t column = 0; column < 2; ++column) {
		for (uint32_t row = 0; row < Governor::production_rows; ++row) {
			const bool general = self.tab() == 0;
			if (general && row < Governor::general_rows) {
				const uint32_t at = 7 * column + row;
				const GovernorPicker g = self.general_pickers()[at];
				method_at(c, 0, civ3_picker_reset, g.addr);
				method_at(c, 0, civ3_picker_select, g.addr, {u32(self.general()[at])});
			}
			if (self.tab() != 0) {
				const uint32_t at = Governor::production_rows * column + row;
				const GovernorPicker p = self.production_pickers()[at];
				method_at(c, 0, civ3_picker_reset, p.addr);
				method_at(c, 0, civ3_picker_select, p.addr, {u32(self.production()[at])});
			}
		}
	}
}

void governor_on_move(rc::Cpu& c, Governor self, int32_t x, int32_t y) {
	const auto hover_tab = [&](int32_t tab) {
		self.hover_tab() = tab;
		if (self.hover_tab_shown() == tab) return;
		call_virtual(c, self.addr, Window::refresh);
		self.hover_tab_shown() = self.hover_tab().get();
	};
	if (inside(self.general_tab_rect(), x, y))
		hover_tab(Governor::general_tab);
	else if (inside(self.production_tab_rect(), x, y))
		hover_tab(Governor::production_tab);
	else
		hover_tab(Governor::no_tab);
	const bool ok = inside(self.ok_rect(), x, y);
	int32_t button = Governor::no_button;
	if (ok || inside(self.close_rect(), x, y)) button = ok ? Governor::ok_button : Governor::close_button;
	self.ok_sprite() = button == Governor::ok_button;
	self.close_sprite() = button == Governor::close_button;
	if (self.hover_button() == button) return;
	self.hover_button() = button;
	call_virtual(c, self.addr, Window::refresh);
}

void governor_on_left(rc::Cpu& c, Governor self, int32_t x, int32_t y) {
	if (self.open_picker() != -1) direct<governor_close_picker>(c, self);
	if (inside(self.general_tab_rect(), x, y)) {
		self.tab() = 0;
		call_virtual(c, self.addr, Window::refresh);
	}
	if (inside(self.production_tab_rect(), x, y)) {
		self.tab() = 1;
		call_virtual(c, self.addr, Window::refresh);
	}
	if (inside(self.ok_rect(), x, y)) finish(c, self, true);
	if (inside(self.close_rect(), x, y)) {
		each_field(c, self, civ3_picker_field_refresh);
		call_virtual(c, self.addr, Window::end_modal);
		call_virtual(c, self.addr, Window::close);
		call_method(c, civ3_form_reset, self.addr);
		Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	}
}

int32_t governor_on_key(rc::Cpu& c, Governor self, int32_t character, int32_t key) {
	(void)character;
	if (key == 0x1b || key == 0xd) finish(c, self, key == 0xd);
	return 1;
}

uint32_t governor_picker_open(rc::Cpu& c, GovernorPicker self) {
	const Governor governor(c, globals::governor);
	if (governor.open_picker() != -1) direct<governor_close_picker>(c, governor);
	governor.open_picker() = self.id().get();
	draw_popup_frame(c, drop_list_form(c, self.picker()) + Form::surface_at);
	return call_method(c, civ3_picker_open, self.addr);
}

void governor_picker_chosen(rc::Cpu& c, GovernorPicker self) {
	const Governor governor(c, globals::governor);
	const int32_t id = self.id();
	const int32_t chosen = self.picker().chosen();
	// The ids follow the arrays: the General tab's 14, then the Production
	// tab's (whose index the original computes apart for each column, to
	// the same place).
	if (id < 2 * Governor::general_rows)
		governor.general()[u32(id)] = chosen;
	else
		governor.production()[u32(id - 2 * Governor::general_rows)] = chosen;
	call_virtual(c, governor.addr, Window::refresh);
	governor.open_picker() = -1;
}

} // namespace civ3::ui

CIV3_ADAPTER(governor_construct, civ3::ui::governor_construct);
CIV3_ADAPTER(governor_destruct, civ3::ui::governor_destruct);
CIV3_ADAPTER(governor_close_picker, civ3::ui::governor_close_picker);
CIV3_ADAPTER(governor_picker_construct, civ3::ui::governor_picker_construct);
CIV3_ADAPTER(governor_open, civ3::ui::governor_open);
CIV3_ADAPTER(governor_setup, civ3::ui::governor_setup);
CIV3_ADAPTER(governor_read_city, civ3::ui::governor_read_city);
CIV3_ADAPTER(governor_apply, civ3::ui::governor_apply);
CIV3_ADAPTER(governor_draw, civ3::ui::governor_draw);
CIV3_ADAPTER(governor_draw_tabs, civ3::ui::governor_draw_tabs);
CIV3_ADAPTER(governor_draw_labels, civ3::ui::governor_draw_labels);
CIV3_ADAPTER(governor_show_pickers, civ3::ui::governor_show_pickers);
CIV3_ADAPTER(governor_on_move, civ3::ui::governor_on_move);
CIV3_ADAPTER(governor_on_left, civ3::ui::governor_on_left);
CIV3_ADAPTER(governor_on_key, civ3::ui::governor_on_key);
CIV3_ADAPTER(governor_picker_open, civ3::ui::governor_picker_open);
CIV3_ADAPTER(governor_picker_chosen, civ3::ui::governor_picker_chosen);

// The deleting destructor (the vtable's slot 0).
CIV3_THISCALL(governor_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::direct<civ3::ui::governor_destruct>(c, civ3::Governor(c, self));
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The same from its surface's vtable (0x0066ce78, slot 0xc).
CIV3_THISCALL(governor_base_delete, 1) {
	const uint32_t flags = A(0);
	c.ecx -= civ3::Form::surface_at;
	const uint32_t self = c.ecx;
	civ3::direct<civ3::ui::governor_destruct>(c, civ3::Governor(c, self));
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The static constructor of the global `governor` (in the C runtime's table
// of initialisers), and its destructor registered.
CIV3_CDECL(governor_static_initialize) {
	civ3::direct<civ3::ui::governor_construct>(c, civ3::Governor(c, civ3::globals::governor));
	return civ3::call(c, civ3_atexit, {civ3::entries::governor_static_destroy});
}

// That destructor, which exit calls.
CIV3_CDECL(governor_static_destroy) {
	civ3::direct<civ3::ui::governor_destruct>(c, civ3::Governor(c, civ3::globals::governor));
	return c.eax;
}

// The picker's destructor as the arrays of pickers of the governor and of
// two other dialogs give it to the array iterators (0x0053abd0, a jump to
// it).
CIV3_THISCALL(picker_destruct_thunk, 0) {
	civ3::call_method(c, civ3_picker_destruct, c.ecx);
	return c.eax;
}
