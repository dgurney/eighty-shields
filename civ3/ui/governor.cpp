// The city governor's dialog (civ3/include/civ3/ui/governor.h).

#include "platform/lifetime.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/image_strings.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/governor.h"
#include "civ3/ui/native/picker.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_governor_background, "art\\City Screen\\governorBack.pcx");
CIV3_STRING(str_governor_win, "GOVERNOR_WIN");

} // namespace source_literals
} // namespace

#include "civ3/net/senders.h"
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
#include "civ3/ui/list_part.h"

#include "civ3/crt/host.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/front_end.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The frame of the popups (Art\popupborders.pcx's pieces) drawn around a
// surface's jgl surface, whose slot 0xd4 gives its rectangle; none without
// one.
void draw_popup_frame(Surface surface) {
	const JglSurface jgl = drawing_surface(surface);
	const Clip bounds = jgl ? jgl.bounds() : Clip(0);
	engine::surface_draw_sprite_frame(surface, bounds, the_popup_frame());
}

// The text's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
void set_style(Surface surface, uint32_t colour) {
	engine::surface_set_style0(surface, colour, ~0u, 2, 2);
}
void black(Surface surface) { set_style(surface, 0x80000000u); }
// The tab shown's colour, and the one under the pointer's.
void tab_shown_colour(Surface surface) { set_style(surface, 0x800001d7u); }
void tab_hovered_colour(Surface surface) { set_style(surface, 0x80005960u); }

DrawingFont font(int32_t size) { return civ3::ui::font_get(size, 0); }
void set_font(Surface surface, DrawingFont with) {
	engine::surface_set_font(surface, with, DrawingFont(0), DrawingFont(0), DrawingFont(0));
}

int32_t text_width(Surface surface, Bytes text) {
	return static_cast<int32_t>(engine::surface_text_width(surface, text.ptr<const char>()));
}

// temp_str emptied and given a text (the original's inline strcat).
Bytes temp_text(Bytes text) {
	const Bytes buffer = civ3::bytes_of(civ3::temp_str());
	buffer.strcpy(text);
	return buffer;
}

// lstrcpynA's (the HLE's): at most n - 1 bytes of `from` and a NUL.
void copy_at_most(Bytes to, Bytes from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = from.at<uint8_t>(k);
		if (!b) break;
		to.at<uint8_t>(k) = b;
	}
	to.at<uint8_t>(k) = 0;
}

// A label (labels.h) as its readers check it in the text buffer.
Bytes label(uint32_t offset) {
	return Bytes(engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[offset / sizeof(uint32_t)].get()));
}

// Whether (x, y) is in the rectangle, its right and bottom edges too.
bool inside(UiRect r, int32_t x, int32_t y) { return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top(); }

Bytes text_of(Governor self, uint32_t line) { return civ3::bytes_of(self.texts()[line]); }

// The rows of a picker's drop list, which it holds its choices in without a
// parent: none before the first set-up adds them.
int32_t drop_list_rows(Picker p) {
	const ListBoxBase part = p.drop().box().base();
	return part.rows().count();
}

// The fields of every picker, the General tab's and the Production tab's
// by row, closed (picker_field_close) or refreshed (picker_field_refresh):
// in the order the original goes through them, row by row for each of
// the two columns.
template <auto Fn>
void each_field(Governor self) {
	uint32_t production = 0;
	for (uint32_t column = 0; column < 2; ++column) {
		for (uint32_t row = 0; row < Governor::production_rows; ++row) {
			if (row < Governor::general_rows) Fn(self.general_pickers()[7 * column + row].picker());
			Fn(self.production_pickers()[production++].picker());
		}
	}
}

// The settings sent or applied (OK and RETURN), and the dialog closed.
void finish(Governor self, bool apply) {
	each_field<picker_field_refresh>(self);
	const int32_t player = civ3::the_main_screen().screen_player().get();
	const gaddr<int32_t> general = self.general().ptr(), production = self.production().ptr();
	if (civ3::net::is_multiplayer()) {
		// A network game's settings go to the host, which applies them.
		if (apply)
			net::send_governor(the_mp_object(), self.city(), player, general, production);
	} else if (apply) {
		governor_apply(self, self.city().get(), player, gaddr<int32_t>(general), gaddr<int32_t>(production));
	}
	self.as<::civ3::Window>().end_modal();
	self.as<::civ3::Window>().close();
	engine::form_reset(self.form());
	civ3::the_animator().map_redraw() = 1;
}

// The landmass of a city's tile.
int16_t landmass_of(City city) {
	const int32_t half = the_map().width().get() >> 1;
	const uint32_t index =
	    (u32(half) * static_cast<uint16_t>(city.y().get()) + (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
	return civ3::map::tile(the_map(), static_cast<int32_t>(index)).get_landmass();
}

// One of the person's cities' settings changed by `change`: every city of
// `player` for all_cities, those on `landmass` for continental_cities.
template <class Change>
void each_city(int32_t player, int32_t scope, int32_t landmass, Change change) {
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City other = find_city(cities, id);
		if (!other || other.owner() != player) continue;
		if (scope == Governor::continental_cities && landmass_of(other) != landmass) continue;
		change(other);
	}
}

} // namespace

Governor governor_construct(Governor self) {
	engine::form_construct(self.form());
	check_box_construct(self.defaults_box(), 1u);
	engine::sprite_construct(self.sprite_c08());
	crt::eh_vector_constructor_iterator(self.general_pickers()[0].ptr(), GovernorPicker::size, 2 * Governor::general_rows, code_of<&governor_picker_construct>(), code_of<&picker_destruct_thunk>());
	crt::eh_vector_constructor_iterator(self.production_pickers()[0].ptr(), GovernorPicker::size, 2 * Governor::production_rows, code_of<&governor_picker_construct>(), code_of<&picker_destruct_thunk>());
	self.form().window().vfptr() = CIV3_VTABLE(governor_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(governor_surface_vtable);
	return self;
}

void governor_destruct(Governor self) {
	self.form().window().vfptr() = CIV3_VTABLE(governor_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(governor_surface_vtable);
	crt::eh_vector_destructor_iterator(self.production_pickers()[0].ptr(), GovernorPicker::size, 2 * Governor::production_rows, code_of<&picker_destruct_thunk>());
	crt::eh_vector_destructor_iterator(self.general_pickers()[0].ptr(), GovernorPicker::size, 2 * Governor::general_rows, code_of<&picker_destruct_thunk>());
	// The sprite's and the check box's destructors, inlined: the sprite's
	// vtable and its release, then the box's form's part, its list's part
	// and its form.
	self.sprite_c08().vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(self.sprite_c08());
	const CheckBox box = self.defaults_box();
	check_box_destruct(box.complete_form());
	list_part_destruct(box.complete_list());
	engine::form_destruct(box.complete_form());
	engine::form_destruct(self.form());
}

void governor_close_picker(Governor self) {
	// The ids follow the arrays, as governor_picker_chosen's do (the
	// original finds the column and row of each tab's and puts them back
	// together).
	const int32_t id = self.open_picker();
	const GovernorPicker p = id < 2 * Governor::general_rows ? self.general_pickers()[u32(id)]
	                                                         : self.production_pickers()[u32(id - 2 * Governor::general_rows)];
	civ3::ui::picker_close(p.as<civ3::Picker>());
	self.open_picker() = -1;
}

GovernorPicker governor_picker_construct(GovernorPicker self) {
	civ3::ui::picker_construct(self.as<civ3::Picker>());
	self.picker().vtable() = CIV3_VTABLE(governor_picker_vtable);
	self.id() = 0;
	return self;
}

void governor_open(Governor self) {
	governor_setup(self);
	window_open(self.as<Window>(), 0u);
	close_popups(false);
	self.as<::civ3::Window>().run(0, 0, 0);
}

void governor_setup(Governor self) {
	// The text reader and the surface the background is read into, where
	// the original's frame has them; the calls go below them.
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	engine::surface_construct(surface);
	engine::text_reader_construct(reader);
	self.open_picker() = -1;
	// The background, read and let go at once: nothing draws it.
	const gaddr<char> background = paths::scenario_resolve(the_scenario(), ::source_literals::str_governor_background.ptr().as<const char>(), true);
	engine::pcx_read(surface, background, civ3::Palette::none(), 0, 0x100, 2);
	engine::surface_release(surface);
	engine::window_create(self.form(), 0xac, 0x53, 0x2a5, 0x26c, gaddr<const char>(nullptr), 0, Window(0), Window(0), engine::WindowFrameMetrics(0));
	self.tab() = 0;
	self.hover_tab() = Governor::no_tab;
	self.hover_tab_shown() = Governor::no_tab;
	for (uint32_t line = 0; line < Governor::text_count; ++line) text_of(self, line).at<uint8_t>(0) = 0;
	engine::text_reader_init(reader, 0x104);
	const gaddr<char> labels = paths::scenario_resolve(the_scenario(), gaddr<const char>(::civ3::image_strings::labels_file().get()), true);
	if (!engine::text_reader_open(reader, labels.as<const char>(), ::source_literals::str_governor_win.ptr())) {
		// read_line is called below lstrcpynA's count, which the original
		// pushes first.
		for (uint32_t line = 0; line < Governor::text_count; ++line)
			copy_at_most(text_of(self, line), Bytes(engine::text_reader_read_line(reader)), 0x104);
	}
	self.ok_rect().left() = 0x26d;
	self.ok_rect().top() = 0x24e;
	self.ok_rect().right() = 0x281;
	self.ok_rect().bottom() = 0x262;
	self.close_rect().top() = 0x24e;
	self.close_rect().left() = 0x28b;
	self.close_rect().right() = 0x29b;
	self.close_rect().bottom() = 0x262;
	governor_read_city(self);

	// A picker's choices (where it has none yet), each copied to temp_str
	// as it is added, with their index as the id.
	const auto add_choices = [&](Picker p, std::initializer_list<uint32_t> lines) {
		if (drop_list_rows(p)) return;
		int32_t id = 0;
		for (const uint32_t line : lines) picker_add(p, temp_text(text_of(self, line)).ptr<const char>(), id++);
	};
	// Its fonts and colours: its field's and its drop list's.
	const auto style = [&](Picker p) {
		const Surface field = p.field().form().surface();
		set_font(field, font(0xe));
		const DrawingFont field_font = font(0xc);
		set_font(p.drop().box().window().surface(), field_font);
		black(field);
		black(p.drop().box().window().surface());
	};
	for (uint32_t column = 0; column < 2; ++column) {
		const int32_t x = column ? 0x1bd : 0xb9;
		for (uint32_t row = 0; row < Governor::production_rows; ++row) {
			const int32_t y = 0x5b + 0x1e * row;
			if (row < Governor::general_rows) {
				const uint32_t at = 7 * column + row;
				const GovernorPicker g = self.general_pickers()[at];
				if (column == 0)
					add_choices(g.picker(), {Governor::no_text, Governor::yes_text});
				else
					add_choices(g.picker(), {Governor::this_city_text, Governor::all_cities_text, Governor::continental_text});
				picker_create(g.picker(), x, y, 200, 0x6e, self.form().window(), 0);
				g.id() = static_cast<int32_t>(at);
				civ3::ui::picker_reset(g.as<civ3::Picker>());
				civ3::ui::picker_select(g.as<civ3::Picker>(), self.general()[at]);
				style(g.picker());
			}
			const uint32_t at = Governor::production_rows * column + row;
			const GovernorPicker p = self.production_pickers()[at];
			if (column == 0)
				add_choices(p.picker(), {Governor::never_text, Governor::sometimes_text, Governor::often_text});
			else
				add_choices(p.picker(), {Governor::this_city_text, Governor::all_cities_text, Governor::continental_text});
			picker_create(p.picker(), x, y, 200, 0x6e, self.form().window(), 0);
			p.id() = static_cast<int32_t>(2 * Governor::general_rows + at);
			civ3::ui::picker_select(p.as<civ3::Picker>(), self.production()[at]);
			style(p.picker());
		}
	}

	// The check box of the new game's defaults.
	const CheckBox box = self.defaults_box();
	check_box_reset(box);
	list_part_set_bounds(box.base(), 0x1e, 0x23a, 0x10, 0x10, 0);
	check_box_set_text(box, ::civ3::source_literals::str_none.ptr().as<const char>(), 0, 0u);
	box.base().attach_to(self.form().window(), 0x1e, 0x23a, 0x1000120);
	box.window().as<::civ3::Window>().open(0);
	box.window().as<::civ3::Window>().refresh();
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	engine::text_reader_base_destruct(reader);
	engine::surface_destruct(surface);
}

void governor_read_city(Governor self) {
	const City city = find_city(the_city_list(), self.city());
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

void governor_apply(Governor self, int32_t city_id, int32_t player, gaddr<int32_t> general, gaddr<int32_t> production) {
	const City city = find_city(the_city_list(), city_id);
	if (!city || city.owner() != player) return;
	const int32_t landmass = landmass_of(city);
	const auto setting = [&](uint32_t k) { return static_cast<int32_t>(Bytes(general).at<int32_t>(k * sizeof(int32_t))); };
	const auto build = [&](uint32_t k) { return static_cast<int32_t>(Bytes(production).at<int32_t>(k * sizeof(int32_t))); };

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
			each_city(player, scope, landmass, change);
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
				each_city(player, scope, landmass, change);
			else
				change(city);
		}
	};
	builds_of([](City of) -> civ3::Field<uint32_t> { return of.build_never(); }, Governor::never);
	builds_of([](City of) -> civ3::Field<uint32_t> { return of.build_often(); }, Governor::often);

	// Each of the player's cities arranged anew.
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City other = find_city(cities, id);
		if (other && other.owner() == player) other.assign_citizens(0);
	}
	if (self.defaults_box().base().selected() == 1 && player == civ3::the_main_screen().screen_player().get()) {
		const NewGame defaults = the_new_game();
		defaults.governor() = city.governor().get();
		defaults.governor_never() = city.build_never().get();
		defaults.governor_often() = city.build_often().get();
		prefs::write_setup();
	}
}

void governor_draw(Governor self) {
	const Surface surface = self.form().surface();
	draw_popup_frame(surface);
	governor_draw_tabs(self);
	black(surface);
	governor_draw_labels(self);
	engine::sprite_draw(ok_button_sprites()[u32(self.ok_sprite())], surface, 0x26d, 0x24e, Palette(0));
	engine::sprite_draw(close_button_sprites()[u32(self.close_sprite())], surface, 0x28b, 0x24e, Palette(0));
	governor_show_pickers(self);
}

void governor_draw_tabs(Governor self) {
	const Surface surface = self.form().surface();
	black(surface);
	const DrawingFont title_font = font(0x18);
	const Bytes title = temp_text(text_of(self, Governor::title));
	engine::surface_draw_text_area_with_font(surface, title_font, title.ptr<const char>(), 0, 5, 0x2a5, 0x10, static_cast<int32_t>(title.str().size()));
	// Two of the tabs' font, which the tab shown and the other each take one of.
	const DrawingFont font_a = font(0x10), font_b = font(0x10);
	set_font(surface, font_b);
	const bool general_shown = self.tab() == 0;
	const Bytes general = temp_text(text_of(self, Governor::general_title));
	set_font(surface, font_a);
	if (general_shown)
		tab_shown_colour(surface);
	else if (self.hover_tab() == Governor::general_tab)
		tab_hovered_colour(surface);
	else
		black(surface);
	engine::surface_draw_wrapped_at(surface, general.ptr<const char>(), 5, 0x2c, text_width(surface, general));
	const int32_t general_right = text_width(surface, general) + 5;
	self.general_tab_rect().left() = 5;
	self.general_tab_rect().top() = 0x2c;
	self.general_tab_rect().right() = general_right;
	self.general_tab_rect().bottom() = 0x3a;
	const int32_t x = text_width(surface, general) + 0x19;
	const Bytes production = temp_text(text_of(self, Governor::production_title));
	set_font(surface, general_shown ? font_a : font_b);
	if (!general_shown)
		tab_shown_colour(surface);
	else if (self.hover_tab() == Governor::production_tab)
		tab_hovered_colour(surface);
	else
		black(surface);
	engine::surface_draw_wrapped_at(surface, production.ptr<const char>(), x, 0x2c, text_width(surface, production));
	const int32_t width = text_width(surface, production);
	self.production_tab_rect().left() = x;
	self.production_tab_rect().top() = 0x2c;
	self.production_tab_rect().right() = x + width;
	self.production_tab_rect().bottom() = 0x3a;
}

void governor_draw_labels(Governor self) {
	const Surface surface = self.form().surface();
	set_font(surface, font(0xe));
	const bool general = self.tab() == 0;
	const uint32_t first = general ? Governor::first_setting : Governor::first_kind;
	const uint32_t rows = general ? Governor::general_rows : Governor::production_rows;
	for (uint32_t row = 0; row < rows; ++row) {
		const uint32_t y = 0x5e + 0x1e * row;
		engine::surface_draw_wrapped_at(surface, temp_text(text_of(self, first + row)).ptr<const char>(), 5, y, 0xb4);
		const Bytes in = temp_text(text_of(self, Governor::in_text));
		engine::surface_draw_text(surface, in.ptr<const char>(), 0x195, y, static_cast<int32_t>(in.str().size()));
	}
	self.defaults_box().window().as<::civ3::Window>().refresh();
	const Bytes text = temp_text(label(labels::default_setting_for_new_cities));
	engine::surface_draw_text(surface, text.ptr<const char>(), 0x30, 0x23d, static_cast<int32_t>(text.str().size()));
}

void governor_show_pickers(Governor self) {
	each_field<picker_field_close>(self);
	for (uint32_t column = 0; column < 2; ++column) {
		for (uint32_t row = 0; row < Governor::production_rows; ++row) {
			const bool general = self.tab() == 0;
			if (general && row < Governor::general_rows) {
				const uint32_t at = 7 * column + row;
				const GovernorPicker g = self.general_pickers()[at];
				civ3::ui::picker_reset(g.as<civ3::Picker>());
				civ3::ui::picker_select(g.as<civ3::Picker>(), self.general()[at]);
			}
			if (self.tab() != 0) {
				const uint32_t at = Governor::production_rows * column + row;
				const GovernorPicker p = self.production_pickers()[at];
				civ3::ui::picker_reset(p.as<civ3::Picker>());
				civ3::ui::picker_select(p.as<civ3::Picker>(), self.production()[at]);
			}
		}
	}
}

void governor_on_move(Governor self, int32_t x, int32_t y) {
	const auto hover_tab = [&](int32_t tab) {
		self.hover_tab() = tab;
		if (self.hover_tab_shown() == tab) return;
		self.as<::civ3::Window>().refresh();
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
	self.as<::civ3::Window>().refresh();
}

void governor_on_left(Governor self, int32_t x, int32_t y) {
	if (self.open_picker() != -1) governor_close_picker(self);
	if (inside(self.general_tab_rect(), x, y)) {
		self.tab() = 0;
		self.as<::civ3::Window>().refresh();
	}
	if (inside(self.production_tab_rect(), x, y)) {
		self.tab() = 1;
		self.as<::civ3::Window>().refresh();
	}
	if (inside(self.ok_rect(), x, y)) finish(self, true);
	if (inside(self.close_rect(), x, y)) {
		each_field<picker_field_refresh>(self);
		self.as<::civ3::Window>().end_modal();
		self.as<::civ3::Window>().close();
		engine::form_reset(self.form());
		civ3::the_animator().map_redraw() = 1;
	}
}

int32_t governor_on_key(Governor self, int32_t character, int32_t key) {
	(void)character;
	if (key == 0x1b || key == 0xd) finish(self, key == 0xd);
	return 1;
}

uint32_t governor_picker_open(GovernorPicker self) {
	const Governor governor = net::screens::governor();
	if (governor.open_picker() != -1) governor_close_picker(governor);
	governor.open_picker() = self.id().get();
	draw_popup_frame(self.picker().drop().box().window().surface());
	return civ3::ui::picker_open(self.as<civ3::Picker>());
}

void governor_picker_chosen(GovernorPicker self) {
	const Governor governor = net::screens::governor();
	const int32_t id = self.id();
	const int32_t chosen = self.picker().chosen();
	// The ids follow the arrays: the General tab's 14, then the Production
	// tab's (whose index the original computes apart for each column, to
	// the same place).
	if (id < 2 * Governor::general_rows)
		governor.general()[u32(id)] = chosen;
	else
		governor.production()[u32(id - 2 * Governor::general_rows)] = chosen;
	governor.as<::civ3::Window>().refresh();
	governor.open_picker() = -1;
}

} // namespace civ3::ui

// The deleting destructor (the vtable's slot 0).
civ3::Governor civ3::ui::governor_delete(Governor self, uint32_t flags) {
	governor_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}
// The same from its surface's vtable (0x0066ce78, slot 0xc).
civ3::Governor civ3::ui::governor_base_delete(Surface surface, uint32_t flags) {
	return governor_delete(Form::from_surface(surface).as<Governor>(), flags);
}
// The static constructor of the global `governor` (in the C runtime's table
// of initialisers), and its destructor registered.
uint32_t civ3::ui::governor_static_initialize() {
	civ3::ui::governor_construct(civ3::net::screens::governor());
	return platform::lifetime::on_exit(&civ3::ui::governor_static_destroy);
}
// That destructor, which exit calls.
void civ3::ui::governor_static_destroy() {
	civ3::ui::governor_destruct(civ3::net::screens::governor());
	return;
}
// The picker's destructor as the arrays of pickers of the governor and of
// two other dialogs give it to the array iterators (0x0053abd0, a jump to
// it).
uint32_t civ3::ui::picker_destruct_thunk(Picker p) {
	return civ3::ui::picker_destruct(p);
}
