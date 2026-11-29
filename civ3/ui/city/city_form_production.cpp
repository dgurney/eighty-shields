// The city screen's buttons, its production list and its production queue
// (civ3/include/civ3/ui/city_form.h): the button handler, the list of what
// the city can build that the production button opens, the queue's window
// beside it and its rows, Shift's other texts of the list's rows, and the
// mouse's wheel over the units in the city.

#include "civ3/ui/tutorial_popup.h"
#include "civ3/ui/interface_art.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/screen_views.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/ui/list_box.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/city_form.h"
#include "civ3/game/city.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_bar, "|");

} // namespace source_literals
} // namespace

#include "civ3/engine/rectangle.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <charconv>
#include <cstring>

namespace civ3::ui {

namespace {

CIV3_LITERAL(turns_never, int32_t, 9999);

// The surface of a form, or none for none, as the casts compile to.
Surface surface_of(Form form) { return form ? Surface(form.surface()) : Surface::none(); }

// The jgl surface of a form's surface, which its size is asked of.
JglSurface jgl_of(Surface surface) { return JglSurface(surface.jgl_surface()); }

// A list's virtual bases, by its vbtable from its vbptr: its form and its
// list part.
Form list_form(TaggedListBox list) { return list.box().window(); }
ListBoxBase list_part(TaggedListBox list) { return list.box().base(); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears (the inline test of the
// keys and the slots).
bool controls_inline(CityForm self) {
	if (City(self.city()).owner() == static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) return true;
	if (civ3::net::is_multiplayer()) return false;
	Game game = the_game();
	if (civ3::net::is_multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

void append_decimal(gaddr<char> dst, int32_t value) {
	char text[16];
	*std::to_chars(text, text + sizeof text - 1, value).ptr = 0;
	Bytes(dst).strcat(text);
}

// The three fonts of a list's text, each the interface's 10 of style 0.
void set_list_fonts(ListBoxBase part) {
	const DrawingFont a = civ3::ui::font_get(0xa, 0);
	const DrawingFont b = civ3::ui::font_get(0xa, 0);
	const DrawingFont f = civ3::ui::font_get(0xa, 0);
	civ3::ui::list_part_set_fonts(part, f, b, a);
}

// The chosen row's text colour.
constexpr uint32_t chosen_color = 0x800001d7u;

// The production queue's window's surface.
Surface queue_surface(CityForm self) { return self.queue_window().surface(); }

// A text of the queue's title drawn centred into its window's surface.
void draw_queue_title(CityForm self, DrawingFont font, gaddr<char> title) {
	const Surface surface = self.queue_window().surface();
	const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>();
	// The original reads the rectangle without a test, as the queue's window
	// always has a jgl surface.
	const UiRect rect = jgl ? jgl.bounds() : UiRect::none();
	if (!title) return;
	const int32_t width = rect.right() - rect.left();
	civ3::engine::surface_draw_text_centered_in(surface, font, title, 5, 0xb, static_cast<uint32_t>(width), Bytes(title).str().size());
}

// The queue's bar drawn below its list.
void draw_queue_bar(CityForm self) {
	const int32_t bottom = list_form(self.queue_list()).window().area_bottom();
	civ3::engine::sprite_draw(self.queue_bar(), queue_surface(self), 3, static_cast<uint32_t>(bottom + 0xa), civ3::Palette(0));
}

// The production list's and the queue's window's flags (Window::flags)
// that their filling adds, of which 0x80000 is not known.
constexpr uint32_t list_flag_80000 = 0x80000;

// A row's height in the production queue, which it is as high as.
constexpr int32_t queue_row_height = 0x11;

// The key's bit of Shift held (city_form_key_down strips it with Ctrl's).
constexpr uint32_t shift_key = 0x10000;

} // namespace

void city_form_button(CityForm self, int32_t id) {
	const auto city = [&] { return City(self.city()); };
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()) &&
	    (civ3::net::is_multiplayer() || !(static_cast<uint8_t>(static_cast<uint32_t>(civ3::game::has_debug_bit(the_game(), 4))) != 0)) &&
	    id != CityForm::close_id && id != CityForm::city_view_id)
		return;
	const auto redraw = [&] { self.as<::civ3::Window>().refresh(); };
	switch (id) {
	case CityForm::production_id:
		if (self.list_shown()) {
			civ3::game::play_sound_effect(8);
			self.queue_window().as<::civ3::Window>().close();
			city_form_close_production(self);
			city_form_close_queue(self);
		} else {
			civ3::game::play_sound_effect(9);
			city_form_queue_open(self);
		}
		return;
	case CityForm::city_view_id:
		if (civ3::the_scenario().game_setup().unknown_1a72()) return;
		civ3::game::play_sound_effect(7);
		aerial_view_open(the_aerial_view(), gaddr<City>(self.city().get()));
		map_city_shown().set(self.city().get());
		civ3::ui::main_screen_center_on(civ3::the_main_screen(), city().x(), city().y() + 2, 0, 1, 0);
		redraw();
		return;
	case CityForm::close_id:
		civ3::engine::tooltip_hide();
		civ3::game::play_sound_effect(1);
		city_form_close(self);
		return;
	case CityForm::next_id:
		civ3::game::play_sound_effect(0x20);
		city_form_next_city(self);
		return;
	case CityForm::previous_id:
		civ3::game::play_sound_effect(0x1f);
		city_form_previous_city(self);
		return;
	case CityForm::hurry_id:
		civ3::cities::hurry(civ3::City(self.city()), 0);
		redraw();
		return;
	case CityForm::draft_id:
		if (!(static_cast<uint8_t>(static_cast<uint32_t>(civ3::cities::can_draft(civ3::City(self.city()), civ3::Citizen(0)))) != 0)) return;
		if (civ3::net::is_multiplayer())
			net::send_city_citizens(the_mp_object(), city().id(), ~0u, ~0u, ~0u, 0);
		else
			civ3::cities::draft(civ3::City(self.city()));
		return;
	case CityForm::governor_id:
		the_governor().city() = city().id();
		civ3::ui::governor_open(the_governor());
		redraw();
		return;
	case CityForm::resources_id: {
		// The strategic resources the city has, with the player's count of
		// each (its spare copies and this one), as a popup of pictures, ten
		// rows a column.
		const Popup popup = Popup(get_popup_form());
		civ3::ui::popup_clear_choices(popup, 0, 0);
		civ3::ui::popup_set_position(popup, Popup::keep, 0x28);
		civ3::ui::popup_set_title(popup, self.section_labels()[CityForm::resources_label].get());
		popup.choices_part().most_column_rows() = 10;
		for (int32_t g = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().resource_count().get())) - 1; g >= 0; --g) {
			if (!cities::has_resource(city(), g)) continue;
			const biq::Resource good = civ3::the_scenario().resources()[g];
			if (!(static_cast<uint8_t>(static_cast<uint32_t>(civ3::biq::resource::is_strategic(good))) != 0)) continue;
			civ3::temp_str().bytes()[0] = 0;
			civ3::Bytes(civ3::temp_str().ptr()).strcat(civ3::Bytes(good.name().ptr()));
			civ3::Bytes(civ3::temp_str().ptr()).strcat(civ3::Bytes(::civ3::source_literals::str_colon.ptr()));
			const uint8_t spare = player(city().owner()).spare_resources()[g];
			append_decimal(civ3::temp_str().ptr(), spare + 1);
			const Sprite sprite =
				map_renderer_resource_sprite(the_map_renderer(), good.icon().get(), false);
			popup.unknown_13d8() = popup.picture_grid().pictures().count() ? Sprite::none() : sprite;
			civ3::ui::popup_picture_set(popup.picture_grid(), sprite.ptr(), civ3::temp_str().ptr(), g);
		}
		popup_show(popup, 0, 0);
		return;
	}
	default:
		return;
	}
}

void city_form_draw_production_row(Form form, int32_t id, int32_t, int32_t x, int32_t y) {
	// The palette's 0x40 colours that the unit's icon takes from its
	// owner's colours, a local whose address the original passes on.
	civ3::storage_t<uint8_t[0x300]> colours_storage{};
	const Array<Field<uint8_t>, 0x300> colours = civ3::local_view<uint8_t[0x300]>(colours_storage);
	const CityForm screen = the_city_form();
	// The row the list draws is its rows' cursor's, whose item's tag is the
	// order's type.
	const NameList rows = list_part(screen.production_list()).rows();
	const uint32_t type = rows.first() ? rows.current().unknown_8().get() : 0;
	Sprite sprite(0);
	if (type == City::unit) {
		const auto owner = [&] { return City(the_city_form().city().get()).owner().get(); };
		const uint32_t icon = static_cast<uint32_t>(civ3::units::icon_index(id, static_cast<int32_t>(owner()), 0));
		sprite = the_unit_icons()[icon];
		recolour_icon(player_palette(player(owner()).colour()), sprite, colours.ptr());
		if (!sprite) return;
	} else if (type == City::improvement) {
		city_form_load_improvement_art(the_city_form());
		sprite = building_icons()[id];
	} else {
		return;
	}
	if (!sprite) return;
	civ3::engine::sprite_draw(sprite, surface_of(form), static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette(0));
}

uint32_t city_form_draw_production_text(Form form, int32_t, int32_t, UiRect box, gaddr<const char> text) {
	civ3::storage_t<UiRect> rect_value{};
	// The row's box and its text, locals whose addresses the original
	// passes on: the text is two, a name and the turns, apart at its `|`.
	const UiRect rect = civ3::local_view<UiRect>(rect_value);
	civ3::storage_t<char[0x100]> line_storage{};
	const Text<0x100> line = civ3::local_view<char[0x100]>(line_storage);
	rect.left() = box.left().get();
	rect.top() = box.top().get();
	rect.right() = box.right().get();
	rect.bottom() = box.bottom().get();
	const Bytes copy = civ3::bytes_of(line);
	copy.strcpy(Bytes(text));
	const size_t bar = copy.str().find('|');
	if (bar == std::string_view::npos) return 0;
	line.bytes()[static_cast<uint32_t>(bar)] = 0;
	const gaddr<char> second = line.ptr() + static_cast<uint32_t>(bar) + 1;
	// The name's box ends at half the box's width (as a right edge, from
	// the screen's left, whatever the box's left): what the name has of it
	// past the left.
	const int32_t half = (box.right() - box.left()) / 2;
	rect.right() = half;
	const Surface surface = form.surface();
	const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(surface, line.ptr()));
	if (width < half - rect.left())
		civ3::set_rect(rect, civ3::get_rect(rect).inflated(0, static_cast<uint32_t>(-12)));
	else
		civ3::set_rect(rect, civ3::get_rect(rect).offset(0, 6));
	rect.left() = rect.left() + 0x26;
	rect.right() = rect.right() + 0x26;
	civ3::engine::surface_draw_wrapped_text(surface, line.ptr(), rect.as<civ3::Clip>(), nullptr, nullptr);
	rect.left() = rect.right() + 4;
	rect.right() = box.right().get();
	civ3::engine::surface_draw_wrapped_text(surface, second, rect.as<civ3::Clip>(), nullptr, nullptr);
	return 1;
}

void city_form_production_open(CityForm self, uint32_t) {
	// The list's box (left, top, right, bottom), a local whose address the
	// original passes on.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const auto jgl = [&] { return jgl_of(queue_surface(self)); };
	const int32_t height = jgl() ? static_cast<int32_t>(jgl().as<civ3::engine::WindowSurface>().height()) : 0;
	const int32_t bottom = height - list_form(self.queue_list()).window().area_bottom() - 0x1e;
	const int32_t width = jgl() ? static_cast<int32_t>(jgl().as<civ3::engine::WindowSurface>().width()) : 0;
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = width - 10;
	rect.bottom() = bottom;
	civ3::ui::scroll_bar_defaults_small();
	const auto city = [&] { return City(self.city()); };
	const auto unit_count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count().get())); };
	const auto building_count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().building_count().get())); };
	const auto can_build_unit = [&](int32_t t) { return cities::can_build_unit(city(), t, true, 0, 0u); };
	const auto can_build = [&](int32_t b, uint32_t strict) {
		return cities::can_build_improvement(city(), b, strict);
	};
	int32_t rows = 0;
	for (int32_t t = 0; t < unit_count(); ++t)
		if (can_build_unit(t)) ++rows;
	for (int32_t b = 0; b < building_count(); ++b)
		if (can_build(b, 0)) ++rows;
	const TaggedListBox list = self.production_list();
	list.parent() = self;
	list.capacity() = rows;
	if (!list.values()) list.values() = crt::operator_new(4 * static_cast<uint32_t>(rows)).as<uint32_t>();
	list.count() = 0;
	tagged_list_box_set_rect(list, rect.ptr(), 0u);
	const ListBox box = list.box();
	box.selecting() = 1;
	box.row_draw() = ::civ3::code_of<&civ3::ui::city_form_draw_production_row>().as<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)>();
	box.draw_entire_row() = ::civ3::code_of<&civ3::ui::city_form_draw_production_text>();
	const ListBoxBase part = list_part(list);
	part.unknown_4c() = 0x2a;
	set_list_fonts(part);
	civ3::ui::list_set_normal_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	const uint32_t chosen = 0x80004210u;
	civ3::ui::list_set_selected_text_style(part, static_cast<int32_t>(chosen), -1, 1, 1);
	civ3::ui::list_set_alternate_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	box.unknown_18() = static_cast<int32_t>(chosen_color);
	box.unknown_40() = 0;
	box.row_color() = ~0u;
	box.unknown_20() = 0;
	part.unknown_b8() = 0;
	part.text_indent() = 0x20;
	part.gap() = 0;
	part.height() = rect.bottom() - rect.top();
	box.on_select() = ::civ3::code_of<&civ3::ui::city_form_production_choose>();
	list_form(list).window().flags() |= list_flag_80000 | ListBox::scrolls_down;
	const auto add = [&](int32_t id, uint32_t type, uint32_t value) {
		const gaddr<char> text = city_form_order_text(self, id, 1, static_cast<int32_t>(type));
		if (!text) return;
		tagged_list_box_add(list, text, id, value, type);
		crt::free(text);
	};
	// The units, by era (that of the advance each needs, the first's for
	// none), and in each by land, sea and air.
	const civ3::gaddr<biq::UnitType> types = civ3::the_scenario().unit_types().get();
	const civ3::gaddr<biq::Tech> techs = civ3::the_scenario().techs().get();
	for (int32_t era = 0; era < 4; ++era) {
		for (const int32_t kind : {biq::UnitType::land, biq::UnitType::sea, biq::UnitType::air}) {
			for (int32_t t = 0; t < unit_count(); ++t) {
				const biq::UnitType type = biq::UnitType(types.plus(t));
				if (type.unit_class() != kind) continue;
				const int32_t tech = type.required_tech();
				if (tech == -1 ? era != 0 : biq::Tech(techs.plus(tech)).era() != era) continue;
				if (!can_build_unit(t)) continue;
				add(t, City::unit, 0);
			}
		}
	}
	// The improvements: the plain ones, the capitalization's kind, the
	// wonders and the small wonders, and the spaceship's parts. A row's
	// value is 1 where the city has it queued or builds it, or could build
	// it only once another goes.
	const civ3::gaddr<biq::Building> buildings = civ3::the_scenario().buildings().get();
	const auto add_building = [&](int32_t b) {
		if (!can_build(b, 0)) return;
		const City cy = city();
		bool queued = false;
		for (int32_t k = 0; k < cy.queue_count(); ++k)
			if (cy.queue()[k].id() == b && cy.queue()[k].type() == City::improvement) queued = true;
		if (cy.order().type() == City::improvement && cy.order().id() == b) queued = true;
		uint32_t value = 1;
		if (!queued && can_build(b, 1)) value = 0;
		add(b, City::improvement, value);
	};
	using Building = biq::Building;
	const auto plain = [&](const Building b) {
		return !(b.characteristics() & Building::wonder) && !(b.characteristics() & Building::small_wonder) &&
		       b.spaceship_part() == -1;
	};
	for (int32_t b = 0; b < building_count(); ++b)
		if (plain(biq::Building(buildings.plus(b))) && !(biq::Building(buildings.plus(b)).flags() & Building::capitalization)) add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if (plain(biq::Building(buildings.plus(b))) && (biq::Building(buildings.plus(b)).flags() & Building::capitalization)) add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if ((biq::Building(buildings.plus(b)).characteristics() & Building::wonder) && biq::Building(buildings.plus(b)).spaceship_part() == -1)
			add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if ((biq::Building(buildings.plus(b)).characteristics() & Building::small_wonder) && biq::Building(buildings.plus(b)).spaceship_part() == -1)
			add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if (biq::Building(buildings.plus(b)).spaceship_part() != -1) add_building(b);
	// Attached to the queue's window, beside the queue; nothing chosen.
	const int32_t top = list_form(self.queue_list()).window().area_bottom() + 0x14;
	part.attach_to(self.queue_window().window(), 5, top, 0x20);
	list_box_select_row(list.box(), -1, 1);
	list_form(list).window().flags() |= list_flag_80000;
	list_form(list).as<::civ3::Window>().open(0);
	self.list_shown() = 1;
}

void city_form_queue_fill(CityForm self) {
	// The queue's box, a local whose address the original passes on.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const auto city = [&] { return City(self.city()); };
	const int32_t count = city().queue_count();
	const int32_t more = count != City::queue_capacity ? 1 : 0;
	const JglSurface jgl = jgl_of(queue_surface(self));
	const int32_t width = jgl ? static_cast<int32_t>(jgl.width()) : 0;
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = width - 10;
	rect.bottom() = (count + more) * queue_row_height;
	civ3::ui::scroll_bar_defaults_small();
	const TaggedListBox list = self.queue_list();
	list.parent() = self;
	list.capacity() = City::queue_capacity;
	if (!list.values()) list.values() = crt::operator_new(4u * City::queue_capacity).as<uint32_t>();
	list.count() = 0;
	tagged_list_box_set_rect(list, rect.ptr(), 0u);
	const ListBox box = list.box();
	box.selecting() = 1;
	const ListBoxBase part = list_part(list);
	part.unknown_4c() = queue_row_height;
	set_list_fonts(part);
	civ3::ui::list_set_normal_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::ui::list_set_selected_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::ui::list_set_alternate_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	part.height() = rect.bottom() - rect.top();
	const uint32_t chosen = chosen_color;
	box.unknown_40() = 0;
	box.unknown_18() = static_cast<int32_t>(chosen);
	box.row_color() = ~0u;
	box.unknown_20() = 0;
	part.unknown_b8() = 0;
	part.text_indent() = 8;
	part.gap() = 0;
	// A row of each order queued, numbered from 2 (the first is the city's
	// order), and an empty row where there is room.
	for (int32_t k = 0; k < city().queue_count() + 1; ++k) {
		civ3::temp_str().bytes()[0] = 0;
		append_decimal(civ3::temp_str().ptr(), k + 2);
		civ3::Bytes(civ3::temp_str().ptr()).strcat(civ3::Bytes(::civ3::source_literals::str_period_spaces.ptr()));
		if (k < city().queue_count()) {
			const CityOrder order = city().queue()[k];
			if (order.type() == City::improvement)
				civ3::Bytes(civ3::temp_str().ptr()).strcat(civ3::Bytes(civ3::the_scenario().buildings()[order.id()].name().ptr()));
			else if (order.type() == City::unit)
				civ3::Bytes(civ3::temp_str().ptr()).strcat(civ3::Bytes(civ3::the_scenario().unit_types()[order.id()].name().ptr()));
		} else if (city().queue_count() < City::queue_capacity) {
			civ3::Bytes(civ3::temp_str().ptr()).strcat(civ3::Bytes(self.queue_texts()[2].get()));
		} else {
			continue;
		}
		tagged_list_box_add(list, civ3::temp_str().ptr().as<const char>(), k, 0u, 0u);
	}
	part.attach_to(self.queue_window().window(), 5, 0x20, 0x20);
	if (city().queue_count() == 0) city().queue_row() = 0;
	const int32_t rows = part.rows().count();
	if (city().queue_row() > rows) {
		list_box_select_row(list.box(), rows - 1, 1);
		city().queue_row() = part.rows().count() - 1;
	} else {
		list_box_select_row(list.box(), city().queue_row().get(), 1);
	}
	box.on_select() = ::civ3::code_of<&civ3::ui::city_form_queue_choose>().as<void(int32_t)>();
	list_form(list).window().flags() |= list_flag_80000;
	self.queue_shown() = 1;
	list_form(list).as<::civ3::Window>().open(0);
	self.as<::civ3::Window>().refresh();
}

void city_form_queue_open(CityForm self) {
	const Form window = self.queue_window();
	civ3::engine::sprite_draw(self.queue_box(), queue_surface(self), 0, 0, civ3::Palette(0));
	const DrawingFont font = civ3::ui::font_get(0xa, 1);
	draw_queue_title(self, font, self.queue_texts()[0].get());
	window.as<::civ3::Window>().open(0);
	if (!self.queue_shown()) city_form_queue_fill(self);
	city_form_production_open(self, 1u);
	draw_queue_bar(self);
	window.as<::civ3::Window>().present();
}

void city_list_relabel(TaggedListBox self, uint32_t alternate) {
	// Each row's text made anew of its order, the shift's other text or not,
	// from the first row on.
	const NameList rows = list_part(self).rows();
	rows.rewind();
	NameItem item = rows.first() ? rows.current() : NameItem::none();
	for (int32_t k = 0; k < list_part(self).rows().count(); ++k) {
		const uint32_t type = rows.first() ? rows.current().unknown_8().get() : 0;
		const int32_t id = rows.first() ? rows.at_cursor().id().get() : 0;
		const gaddr<char> text = city_form_order_text(the_city_form(), id, static_cast<int32_t>(alternate), static_cast<int32_t>(type));
		if (const gaddr<int8_t> old = item.name().get()) crt::free(gaddr<void>(old));
		item.name().set(text.as<int8_t>());
		if (!rows.first()) {
			item = NameItem::none();
		} else {
			rows.advance();
			item = rows.current();
		}
	}
}

uint32_t city_form_key_up_down(CityForm self, uint32_t key, uint32_t down) {
	if (controls_inline(self)) {
		Field<uint8_t> shift = civ3::city_form_shift_held();
		const Form window = self.queue_window();
		const auto relabel = [&](bool held, uint32_t alternate, uint32_t color_held, gaddr<char> title) {
			shift = held;
			city_list_relabel(self.production_list(), alternate);
			city_form_list_refresh(self.production_list());
			list_form(self.production_list()).as<::civ3::Window>().close();
			list_form(self.queue_list()).as<::civ3::Window>().close();
			civ3::engine::sprite_draw(self.queue_box(), queue_surface(self), 0, 0, civ3::Palette(0));
			const DrawingFont font = civ3::ui::font_get(0xa, 1);
			const uint32_t color = color_held ? 0x80007c00u : 0x80000000u;
			civ3::engine::surface_set_style0(queue_surface(self), color, ~0u, 2, 2);
			draw_queue_title(self, font, title);
			list_form(self.production_list()).as<::civ3::Window>().open(0);
			list_form(self.queue_list()).as<::civ3::Window>().open(0);
			draw_queue_bar(self);
		};
		if ((key & shift_key) && civ3::engine::window_shown(window.as<civ3::Window>()) && !shift) {
			if (down) relabel(true, 0, 1, self.queue_texts()[1].get());
		} else if (!down && shift && civ3::engine::window_shown(window.as<civ3::Window>())) {
			relabel(false, 1, 0, self.queue_texts()[0].get());
		}
		if (!civ3::net::is_multiplayer() && the_tutorial().on())
			civ3::ui::tutorial_key_check();
	}
	return civ3::engine::window_route_key(self.as<civ3::Window>(), key, down);
}

void city_form_wheel(CityForm self, int32_t delta, int32_t x, int32_t y) {
	// Over the units in the city, its rows scrolled by one.
	const civ3::Array<civ3::Field<int32_t>, 4> box = self.units_box();
	if (x < box[0] || x > box[2] || y > box[3] || y < box[1]) return;
	if (delta > 0) {
		if (self.first_unit_row() <= 0) return;
		--self.first_unit_row();
	} else {
		if (self.first_unit_row() >= self.units_rows()) return;
		++self.first_unit_row();
	}
	self.as<::civ3::Window>().refresh();
}

void city_form_units_scroll(CityForm self, int32_t, int32_t position) {
	self.first_unit_row() = position;
	self.as<::civ3::Window>().refresh();
}

gaddr<char> city_form_order_text(CityForm self, int32_t id, int32_t use_stored, int32_t type) {
	const gaddr<char> text = civ3::temp_str().ptr();
	civ3::temp_str().bytes()[0] = 0;
	const City city(self.city());
	if (type == City::unit) {
		const biq::UnitType unit = civ3::the_scenario().unit_types()[id];
		civ3::Bytes(text).strcat(civ3::Bytes(unit.name().ptr()));
		civ3::Bytes(text).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		civ3::Bytes(text).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		append_decimal(text, unit.attack());
		if (unit.bombard_strength() > 0) {
			civ3::Bytes(text).strcat(civ3::Bytes(::civ3::source_literals::str_open_paren.ptr()));
			append_decimal(text, unit.bombard_strength());
			civ3::Bytes(text).strcat(civ3::Bytes(::civ3::source_literals::str_close_paren.ptr()));
		}
		civ3::Bytes(text).strcat(civ3::Bytes(::civ3::source_literals::str_dot.ptr()));
		append_decimal(text, unit.defence());
		civ3::Bytes(text).strcat(civ3::Bytes(::civ3::source_literals::str_dot.ptr()));
		const int32_t moves = biq::unit_type::max_move_points(unit, int32_t{city.owner()});
		append_decimal(text, moves / civ3::the_scenario().rules().road_movement_rate().get());
	} else {
		civ3::Bytes(text).strcat(civ3::Bytes(civ3::the_scenario().buildings()[id].name().ptr()));
	}
	const int32_t turns = cities::turns_to_build(city, type == City::unit ? City::unit : City::improvement, id, use_stored != 0);
	if (turns < turns_never.get()) {
		civ3::Bytes(text).strcat(civ3::Bytes(::source_literals::str_bar.ptr()));
		append_decimal(text, turns);
		civ3::Bytes(text).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		civ3::Bytes(text).strcat(civ3::Bytes(self.section_labels()[turns == 1 ? CityForm::turn_label : CityForm::turns_label].get()));
	}
	const auto length = static_cast<uint32_t>(Bytes(text).str().size());
	if (!length) return nullptr;
	const gaddr<void> copy = crt::malloc(length + 1);
	Bytes(copy).copy(Bytes(text), length + 1);
	return copy.as<char>();
}

} // namespace civ3::ui

civ3::City civ3::ui::city_form_queue_choose() {
	// The queue's chosen row (its list part's) kept as the shown city's.
	const civ3::CityForm form = civ3::the_city_form();
	const civ3::City city(civ3::the_city_form().city().get());
	city.queue_row() = form.queue_list().box().base().selected();
	return city;
}
