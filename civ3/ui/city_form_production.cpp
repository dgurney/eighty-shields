// The city screen's buttons, its production list and its production queue
// (civ3/include/civ3/ui/city_form.h): the button handler, the list of what
// the city can build that the production button opens, the queue's window
// beside it and its rows, Shift's other texts of the list's rows, and the
// mouse's wheel over the units in the city.

#include "civ3/ui/interface_art.h"
#include "civ3/net/screen_views.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/window_routing.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/list_box.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/city_form_production.h"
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

#include "platform/guest_rect.h"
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
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/popup.h"

#include <charconv>
#include <cstring>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(city_hurry);
CIV3_HAND_WRITTEN(city_can_draft);
CIV3_HAND_WRITTEN(city_draft);
CIV3_HAND_WRITTEN(governor_open);
CIV3_HAND_WRITTEN(popup_clear_choices);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(resource_is_strategic);
CIV3_HAND_WRITTEN(popup_picture_set);
CIV3_HAND_WRITTEN(unit_icon_index);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(list_part_set_fonts);
CIV3_HAND_WRITTEN(list_set_normal_text_style);
CIV3_HAND_WRITTEN(list_set_selected_text_style);
CIV3_HAND_WRITTEN(list_set_alternate_text_style);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(tutorial_key_check);
CIV3_HAND_WRITTEN(window_route_key);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_draw_wrapped_text);

namespace civ3::ui {

namespace {

CIV3_GLOBAL(turns_never, turns_never, int32_t);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
bool yes(uint32_t al) { return static_cast<uint8_t>(al) != 0; }

bool multiplayer(rc::Cpu& c) { return yes(static_cast<uint32_t>(civ3::direct<civ3::net::is_multiplayer>(c))); }

// The surface of a form, or none for none, as the casts compile to.
uint32_t surface_of(rc::Cpu& c, uint32_t form) { return form ? Form(c, form).surface().addr : 0; }

// The jgl surface of a form's surface, which its size is asked of.
uint32_t jgl_of(rc::Cpu& c, uint32_t surface) { return Surface(c, surface).jgl_surface(); }

// A list's virtual bases, by its vbtable from its vbptr: its form and its
// list part.
Form list_form(TaggedListBox list) { return list.box().window(); }
ListBoxBase list_part(TaggedListBox list) { return list.box().base(); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears (the inline test of the
// keys and the slots).
bool controls_inline(rc::Cpu& c, CityForm self) {
	if (City(c, self.city()).owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) return true;
	if (multiplayer(c)) return false;
	Game game = the_game(c);
	if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

void append(rc::Cpu& c, uint32_t dst, uint32_t src) { Bytes(c, dst).strcat(Bytes(c, src)); }
void append_decimal(rc::Cpu& c, uint32_t dst, int32_t value) {
	char text[16];
	*std::to_chars(text, text + sizeof text - 1, value).ptr = 0;
	Bytes(c, dst).strcat(text);
}

// The three fonts of a list's text, each the interface's 10 of style 0.
void set_list_fonts(rc::Cpu& c, uint32_t depth, ListBoxBase part) {
	const uint32_t a = civ3::ui::font_get_at(c, depth, 0xa, 0, 0).addr;
	const uint32_t b = civ3::ui::font_get_at(c, depth, 0xa, 0, 0).addr;
	const uint32_t f = civ3::ui::font_get_at(c, depth, 0xa, 0, 0).addr;
	civ3::direct_at<civ3::ui::list_part_set_fonts>(c, depth, civ3::ListBoxBase(c, part.addr), civ3::DrawingFont(c, f),
		b, a);
}

// The chosen row's text colour.
constexpr uint32_t chosen_color = 0x800001d7u;

// The production queue's window's surface.
uint32_t queue_surface(CityForm self) { return self.queue_window().surface().addr; }

// A text of the queue's title drawn centred into its window's surface.
void draw_queue_title(rc::Cpu& c, CityForm self, uint32_t font, uint32_t title) {
	const Surface surface = self.queue_window().surface();
	const uint32_t jgl = surface.jgl_surface();
	// The original reads the rectangle without a test, as the queue's window
	// always has a jgl surface.
	const UiRect rect(c, jgl ? civ3::engine::WindowSurface(c, jgl).bounds(c).addr : 0);
	if (!title) return;
	const int32_t width = rect.right() - rect.left();
	civ3::direct<civ3::engine::surface_draw_text_centered_in>(c, civ3::Surface(c, surface.addr),
		civ3::DrawingFont(c, font), title, 5, 0xb, u32(width), Bytes(c, title).str().size());
}

// The queue's bar drawn below its list.
void draw_queue_bar(rc::Cpu& c, CityForm self) {
	const int32_t bottom = list_form(self.queue_list()).window().area_bottom();
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.queue_bar().addr),
		civ3::Surface(c, queue_surface(self)), 3, u32(bottom + 0xa), civ3::Palette(c, 0));
}

// The production list's and the queue's window's flags (Window::flags)
// that their filling adds, of which 0x80000 is not known.
constexpr uint32_t list_flag_80000 = 0x80000;

// A row's height in the production queue, which it is as high as.
constexpr int32_t queue_row_height = 0x11;

// The key's bit of Shift held (city_form_key_down strips it with Ctrl's).
constexpr uint32_t shift_key = 0x10000;

} // namespace

void city_form_button(rc::Cpu& c, CityForm self, int32_t id) {
	const auto city = [&] { return City(c, self.city()); };
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()) &&
	    (multiplayer(c) || !yes(static_cast<uint32_t>(civ3::direct<civ3::game::has_debug_bit>(c, the_game(c), 4)))) &&
	    id != CityForm::close_id && id != CityForm::city_view_id)
		return;
	const auto redraw = [&] { ::civ3::Window(c, self.addr).refresh(c); };
	switch (id) {
	case CityForm::production_id:
		if (self.list_shown()) {
			civ3::direct<civ3::game::play_sound_effect>(c, 8);
			::civ3::Window(c, self.queue_window().addr).close(c);
			direct<city_form_close_production>(c, self);
			direct<city_form_close_queue>(c, self);
		} else {
			civ3::direct<civ3::game::play_sound_effect>(c, 9);
			direct<city_form_queue_open>(c, self);
		}
		return;
	case CityForm::city_view_id:
		if (civ3::the_scenario(c).game_setup().unknown_1a72()) return;
		civ3::direct<civ3::game::play_sound_effect>(c, 7);
		direct<aerial_view_open>(c, the_aerial_view(c), gaddr<City>(self.city().get()));
		map_city_shown(c).set(self.city().get());
		civ3::direct<civ3::ui::main_screen_center_on>(c, civ3::the_main_screen(c), city().x(),
			city().y() + 2, 0, 1, 0);
		redraw();
		return;
	case CityForm::close_id:
		civ3::direct<civ3::engine::tooltip_hide>(c);
		civ3::direct<civ3::game::play_sound_effect>(c, 1);
		direct<city_form_close>(c, self);
		return;
	case CityForm::next_id:
		civ3::direct<civ3::game::play_sound_effect>(c, 0x20);
		direct<city_form_next_city>(c, self);
		return;
	case CityForm::previous_id:
		civ3::direct<civ3::game::play_sound_effect>(c, 0x1f);
		direct<city_form_previous_city>(c, self);
		return;
	case CityForm::hurry_id:
		(civ3::direct<civ3::cities::hurry>(c, civ3::City(c, self.city()), 0), civ3::previous_result(c));
		redraw();
		return;
	case CityForm::draft_id:
		if (!yes(static_cast<uint32_t>(civ3::direct<civ3::cities::can_draft>(c, civ3::City(c, self.city()), civ3::Citizen(c, 0))))) return;
		if (multiplayer(c))
			direct<net::send_city_citizens>(c, the_mp_object(c), city().id(), ~0u, ~0u, ~0u, 0);
		else
			civ3::direct<civ3::cities::draft>(c, civ3::City(c, self.city()));
		return;
	case CityForm::governor_id:
		net::screens::governor(c).city() = city().id();
		civ3::direct<civ3::ui::governor_open>(c, net::screens::governor(c));
		redraw();
		return;
	case CityForm::resources_id: {
		// The strategic resources the city has, with the player's count of
		// each (its spare copies and this one), as a popup of pictures, ten
		// rows a column.
		const Popup popup = Popup(c, direct<get_popup_form>(c).addr);
		civ3::direct<civ3::ui::popup_clear_choices>(c, civ3::Popup(c, popup.addr), 0, 0);
		civ3::direct<civ3::ui::popup_set_position>(c, civ3::Popup(c, popup.addr), Popup::keep, 0x28);
		civ3::direct<civ3::ui::popup_set_title>(c, civ3::Popup(c, popup.addr),
			self.section_labels()[CityForm::resources_label].get());
		popup.choices_part().most_column_rows() = 10;
		for (int32_t g = s32(static_cast<uint32_t>(civ3::the_scenario(c).resource_count().get())) - 1; g >= 0; --g) {
			if (!direct<cities::has_resource>(c, city(), g)) continue;
			const biq::Resource good = civ3::the_scenario(c).resources()[u32(g)];
			if (!yes(static_cast<uint32_t>(civ3::direct<civ3::biq::resource::is_strategic>(c, civ3::biq::Resource(c, good.addr))))) continue;
			civ3::temp_str(c).bytes()[0] = 0;
			append(c, civ3::temp_str(c).addr, good.name().addr);
			append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_colon.ptr().addr);
			const uint8_t spare = player(c, city().owner()).spare_resources()[g];
			append_decimal(c, civ3::temp_str(c).addr, spare + 1);
			const uint32_t sprite =
				direct<map_renderer_resource_sprite>(c, the_map_renderer(c), good.icon().get(), false);
			popup.unknown_13d8() = s32(popup.picture_grid().pictures().count() ? 0 : sprite);
			civ3::direct<civ3::ui::popup_picture_set>(c, popup.picture_grid(), sprite,
				civ3::temp_str(c).addr, g);
		}
		direct<popup_show>(c, popup, 0, 0);
		return;
	}
	default:
		return;
	}
}


void city_form_draw_production_row(rc::Cpu& c, uint32_t form, int32_t id, int32_t, int32_t x, int32_t y) {
	// The palette's 0x40 colours that the unit's icon takes from its
	// owner's colours, a local whose address the original passes on.
	constexpr uint32_t depth = 0x308;
	const Array<Field<uint8_t>, 0x300> colours = Frame(c).local<uint8_t[0x300]>(0x300);
	const CityForm screen = civ3::the_city_form(c);
	// The row the list draws is its rows' cursor's, whose item's tag is the
	// order's type.
	const NameList rows = list_part(screen.production_list()).rows();
	const uint32_t type = rows.first() ? rows.current().unknown_8().get() : 0;
	Sprite sprite(c, 0);
	if (type == City::unit) {
		const auto owner = [&] { return City(c, civ3::the_city_form(c).city().get()).owner().get(); };
		const uint32_t icon = static_cast<uint32_t>(civ3::direct_at<civ3::units::icon_index>(c, depth, id, static_cast<int32_t>(owner()),
			0));
		sprite = the_unit_icons(c)[icon];
		recolour_icon(c, depth, player_palette(c, player(c, owner()).colour()), sprite, colours.addr);
		if (!sprite) return;
	} else if (type == City::improvement) {
		direct_at<city_form_load_improvement_art>(c, depth, civ3::the_city_form(c));
		sprite = building_icons(c)[u32(id)];
	} else {
		return;
	}
	if (!sprite) return;
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, sprite.addr),
		civ3::Surface(c, surface_of(c, form)), u32(x), u32(y), civ3::Palette(c, 0));
}

uint32_t city_form_draw_production_text(rc::Cpu& c, uint32_t form, int32_t, int32_t, UiRect box,
                                        gaddr<const char> text) {
	// The row's box and its text, locals whose addresses the original
	// passes on: the text is two, a name and the turns, apart at its `|`.
	constexpr uint32_t depth = 0x120;
	const UiRect rect = Frame(c).local<UiRect>(0x110);
	const Text<0x100> line = Frame(c).local<char[0x100]>(0x100);
	rect.left() = box.left().get();
	rect.top() = box.top().get();
	rect.right() = box.right().get();
	rect.bottom() = box.bottom().get();
	const Bytes copy(c, line.addr);
	copy.strcpy(Bytes(c, text));
	const size_t bar = copy.str().find('|');
	if (bar == std::string_view::npos) return 0;
	line.bytes()[static_cast<uint32_t>(bar)] = 0;
	const uint32_t second = line.addr + static_cast<uint32_t>(bar) + 1;
	// The name's box ends at half the box's width (as a right edge, from
	// the screen's left, whatever the box's left): what the name has of it
	// past the left.
	const int32_t half = (box.right() - box.left()) / 2;
	rect.right() = half;
	const uint32_t surface = Form(c, form).surface().addr;
	const int32_t width = s32(civ3::direct_at<civ3::engine::surface_text_width>(c, depth, civ3::Surface(c, surface),
		line.addr));
	if (width < half - rect.left())
		civ3::platform_at<platform::rect::inflate>(c, depth, rect.addr, 0, u32(-12));
	else
		civ3::platform_at<platform::rect::offset>(c, depth, rect.addr, 0, 6);
	rect.left() = rect.left() + 0x26;
	rect.right() = rect.right() + 0x26;
	civ3::direct_at<civ3::engine::surface_draw_wrapped_text>(c, depth, civ3::Surface(c, surface), line.addr,
		civ3::Clip(c, rect.addr), 0, 0);
	rect.left() = rect.right() + 4;
	rect.right() = box.right().get();
	civ3::direct_at<civ3::engine::surface_draw_wrapped_text>(c, depth, civ3::Surface(c, surface), second,
		civ3::Clip(c, rect.addr), 0, 0);
	return 1;
}

void city_form_production_open(rc::Cpu& c, CityForm self, uint32_t) {
	// The list's box (left, top, right, bottom), a local whose address the
	// original passes on.
	constexpr uint32_t depth = 0x28;
	const UiRect rect = Frame(c).local<UiRect>(0x10);
	const auto jgl = [&] { return jgl_of(c, queue_surface(self)); };
	const int32_t height = jgl() ? s32(civ3::engine::WindowSurface(c, jgl()).height_at(c, depth)) : 0;
	const int32_t bottom = height - list_form(self.queue_list()).window().area_bottom() - 0x1e;
	const int32_t width = jgl() ? s32(civ3::engine::WindowSurface(c, jgl()).width_at(c, depth)) : 0;
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = width - 10;
	rect.bottom() = bottom;
	civ3::direct_at<civ3::ui::scroll_bar_defaults_small>(c, depth);
	const auto city = [&] { return City(c, self.city()); };
	const auto unit_count = [&] { return s32(static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get())); };
	const auto building_count = [&] { return s32(static_cast<uint32_t>(civ3::the_scenario(c).building_count().get())); };
	const auto can_build_unit = [&](int32_t t) { return direct_at<cities::can_build_unit>(c, depth, city(), t, true, 0, 0u); };
	const auto can_build = [&](int32_t b, uint32_t strict) {
		return direct_at<cities::can_build_improvement>(c, depth, city(), b, strict);
	};
	int32_t rows = 0;
	for (int32_t t = 0; t < unit_count(); ++t)
		if (can_build_unit(t)) ++rows;
	for (int32_t b = 0; b < building_count(); ++b)
		if (can_build(b, 0)) ++rows;
	const TaggedListBox list = self.production_list();
	list.parent() = self.addr;
	list.capacity() = rows;
	if (!list.values()) list.values() = direct_at<crt::operator_new>(c, depth, 4 * u32(rows)).addr;
	list.count() = 0;
	direct_at<tagged_list_box_set_rect>(c, depth, list, gaddr<void>(rect.addr), 0u);
	const ListBox box = list.box();
	box.selecting() = 1;
	box.row_draw() = ::civ3::code_of<&civ3::ui::city_form_draw_production_row>().addr;
	box.draw_entire_row() = ::civ3::code_of<&civ3::ui::city_form_draw_production_text>().addr;
	const ListBoxBase part = list_part(list);
	part.unknown_4c() = 0x2a;
	set_list_fonts(c, depth, part);
	civ3::direct_at<civ3::ui::list_set_normal_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	const uint32_t chosen = 0x80004210u;
	civ3::direct_at<civ3::ui::list_set_selected_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(chosen), -1, 1, 1);
	civ3::direct_at<civ3::ui::list_set_alternate_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	box.unknown_18() = s32(chosen_color);
	box.unknown_40() = 0;
	box.row_color() = ~0u;
	box.unknown_20() = 0;
	part.unknown_b8() = 0;
	part.text_indent() = 0x20;
	part.gap() = 0;
	part.height() = rect.bottom() - rect.top();
	box.on_select() = ::civ3::code_of<&civ3::ui::city_form_production_choose>().addr;
	list_form(list).window().flags() |= list_flag_80000 | ListBox::scrolls_down;
	const auto add = [&](int32_t id, uint32_t type, uint32_t value) {
		const uint32_t text = direct_at<city_form_order_text>(c, depth, self, id, 1, s32(type));
		if (!text) return;
		direct_at<tagged_list_box_add>(c, depth, list, gaddr<const char>(text), id, value, type);
		direct_at<crt::free>(c, depth, gaddr<void>(text));
	};
	// The units, by era (that of the advance each needs, the first's for
	// none), and in each by land, sea and air.
	const Ptr<biq::UnitType> types = civ3::the_scenario(c).unit_types();
	const Ptr<biq::Tech> techs = civ3::the_scenario(c).techs();
	for (int32_t era = 0; era < 4; ++era) {
		for (const int32_t kind : {biq::UnitType::land, biq::UnitType::sea, biq::UnitType::air}) {
			for (int32_t t = 0; t < unit_count(); ++t) {
				const biq::UnitType type = types[u32(t)];
				if (type.unit_class() != kind) continue;
				const int32_t tech = type.required_tech();
				if (tech == -1 ? era != 0 : techs[u32(tech)].era() != era) continue;
				if (!can_build_unit(t)) continue;
				add(t, City::unit, 0);
			}
		}
	}
	// The improvements: the plain ones, the capitalization's kind, the
	// wonders and the small wonders, and the spaceship's parts. A row's
	// value is 1 where the city has it queued or builds it, or could build
	// it only once another goes.
	const Ptr<biq::Building> buildings = civ3::the_scenario(c).buildings();
	const auto add_building = [&](int32_t b) {
		if (!can_build(b, 0)) return;
		const City cy = city();
		bool queued = false;
		for (int32_t k = 0; k < cy.queue_count(); ++k)
			if (cy.queue()[u32(k)].id() == b && cy.queue()[u32(k)].type() == City::improvement) queued = true;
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
		if (plain(buildings[u32(b)]) && !(buildings[u32(b)].flags() & Building::capitalization)) add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if (plain(buildings[u32(b)]) && (buildings[u32(b)].flags() & Building::capitalization)) add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if ((buildings[u32(b)].characteristics() & Building::wonder) && buildings[u32(b)].spaceship_part() == -1)
			add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if ((buildings[u32(b)].characteristics() & Building::small_wonder) && buildings[u32(b)].spaceship_part() == -1)
			add_building(b);
	for (int32_t b = 0; b < building_count(); ++b)
		if (buildings[u32(b)].spaceship_part() != -1) add_building(b);
	// Attached to the queue's window, beside the queue; nothing chosen.
	const int32_t top = list_form(self.queue_list()).window().area_bottom() + 0x14;
	part.attach_to_at(c, depth, self.queue_window().window(), 5, top, 0x20);
	direct_at<list_box_select_row>(c, depth, list.box(), -1, 1);
	list_form(list).window().flags() |= list_flag_80000;
	::civ3::Window(c, list_form(list).addr).open_at(c, depth, 0);
	self.list_shown() = 1;
}

void city_form_queue_fill(rc::Cpu& c, CityForm self) {
	// The queue's box, a local whose address the original passes on.
	constexpr uint32_t depth = 0x74;
	const UiRect rect = Frame(c).local<UiRect>(0x60);
	const auto city = [&] { return City(c, self.city()); };
	const int32_t count = city().queue_count();
	const int32_t more = count != City::queue_capacity ? 1 : 0;
	const uint32_t jgl = jgl_of(c, queue_surface(self));
	const int32_t width = jgl ? s32(::civ3::JglSurface(c, jgl).width_at(c, depth)) : 0;
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = width - 10;
	rect.bottom() = (count + more) * queue_row_height;
	civ3::direct_at<civ3::ui::scroll_bar_defaults_small>(c, depth);
	const TaggedListBox list = self.queue_list();
	list.parent() = self.addr;
	list.capacity() = City::queue_capacity;
	if (!list.values()) list.values() = direct_at<crt::operator_new>(c, depth, 4u * City::queue_capacity).addr;
	list.count() = 0;
	direct_at<tagged_list_box_set_rect>(c, depth, list, gaddr<void>(rect.addr), 0u);
	const ListBox box = list.box();
	box.selecting() = 1;
	const ListBoxBase part = list_part(list);
	part.unknown_4c() = queue_row_height;
	set_list_fonts(c, depth, part);
	civ3::direct_at<civ3::ui::list_set_normal_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::direct_at<civ3::ui::list_set_selected_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::direct_at<civ3::ui::list_set_alternate_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	part.height() = rect.bottom() - rect.top();
	const uint32_t chosen = chosen_color;
	box.unknown_40() = 0;
	box.unknown_18() = s32(chosen);
	box.row_color() = ~0u;
	box.unknown_20() = 0;
	part.unknown_b8() = 0;
	part.text_indent() = 8;
	part.gap() = 0;
	// A row of each order queued, numbered from 2 (the first is the city's
	// order), and an empty row where there is room.
	for (int32_t k = 0; k < city().queue_count() + 1; ++k) {
		civ3::temp_str(c).bytes()[0] = 0;
		append_decimal(c, civ3::temp_str(c).addr, k + 2);
		append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_period_spaces.ptr().addr);
		if (k < city().queue_count()) {
			const CityOrder order = city().queue()[u32(k)];
			if (order.type() == City::improvement)
				append(c, civ3::temp_str(c).addr, civ3::the_scenario(c).buildings()[u32(order.id())].name().addr);
			else if (order.type() == City::unit)
				append(c, civ3::temp_str(c).addr, civ3::the_scenario(c).unit_types()[u32(order.id())].name().addr);
		} else if (city().queue_count() < City::queue_capacity) {
			append(c, civ3::temp_str(c).addr, self.queue_texts()[2]);
		} else {
			continue;
		}
		direct_at<tagged_list_box_add>(c, depth, list, gaddr<const char>(civ3::temp_str(c).addr), k, 0u, 0u);
	}
	part.attach_to_at(c, depth, self.queue_window().window(), 5, 0x20, 0x20);
	if (city().queue_count() == 0) city().queue_row() = 0;
	const int32_t rows = part.rows().count();
	if (city().queue_row() > rows) {
		direct_at<list_box_select_row>(c, depth, list.box(), rows - 1, 1);
		city().queue_row() = part.rows().count() - 1;
	} else {
		direct_at<list_box_select_row>(c, depth, list.box(), city().queue_row().get(), 1);
	}
	box.on_select() = ::civ3::code_of<&civ3::ui::city_form_queue_choose>().addr;
	list_form(list).window().flags() |= list_flag_80000;
	self.queue_shown() = 1;
	::civ3::Window(c, list_form(list).addr).open_at(c, depth, 0);
	::civ3::Window(c, self.addr).refresh_at(c, depth);
}

void city_form_queue_open(rc::Cpu& c, CityForm self) {
	const Form window = self.queue_window();
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.queue_box().addr),
		civ3::Surface(c, queue_surface(self)), 0, 0, civ3::Palette(c, 0));
	const uint32_t font = civ3::ui::font_get_at(c, 0, 0xa, 1, 0).addr;
	draw_queue_title(c, self, font, self.queue_texts()[0]);
	::civ3::Window(c, window.addr).open(c, 0);
	if (!self.queue_shown()) direct<city_form_queue_fill>(c, self);
	direct<city_form_production_open>(c, self, 1u);
	draw_queue_bar(c, self);
	::civ3::Window(c, window.addr).present(c);
}

void city_list_relabel(rc::Cpu& c, TaggedListBox self, uint32_t alternate) {
	// Each row's text made anew of its order, the shift's other text or not,
	// from the first row on.
	const NameList rows = list_part(self).rows();
	rows.rewind();
	NameItem item(c, rows.first() ? rows.current().addr : 0);
	for (int32_t k = 0; k < list_part(self).rows().count(); ++k) {
		const uint32_t type = rows.first() ? rows.current().unknown_8().get() : 0;
		const int32_t id = rows.first() ? rows.at_cursor().id().get() : 0;
		const uint32_t text = direct<city_form_order_text>(c, civ3::the_city_form(c), id, s32(alternate), s32(type));
		if (const uint32_t old = item.name().get()) direct<crt::free>(c, gaddr<void>(old));
		item.name().set(text);
		if (!rows.first()) {
			item = NameItem(c, 0);
		} else {
			rows.advance();
			item = rows.current();
		}
	}
}

uint32_t city_form_key_up_down(rc::Cpu& c, CityForm self, uint32_t key, uint32_t down) {
	if (controls_inline(c, self)) {
		Field<uint8_t> shift = civ3::city_form_shift_held(c);
		const Form window = self.queue_window();
		const auto relabel = [&](bool held, uint32_t alternate, uint32_t color_held, uint32_t title) {
			shift = held;
			direct<city_list_relabel>(c, self.production_list(), alternate);
			direct<city_form_list_refresh>(c, self.production_list());
			::civ3::Window(c, list_form(self.production_list()).addr).close(c);
			::civ3::Window(c, list_form(self.queue_list()).addr).close(c);
			civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.queue_box().addr),
				civ3::Surface(c, queue_surface(self)), 0, 0, civ3::Palette(c, 0));
			const uint32_t font = civ3::ui::font_get_at(c, 0, 0xa, 1, 0).addr;
			const uint32_t color = color_held ? 0x80007c00u : 0x80000000u;
			civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, queue_surface(self)), color, ~0u, 2,
				2);
			draw_queue_title(c, self, font, title);
			::civ3::Window(c, list_form(self.production_list()).addr).open(c, 0);
			::civ3::Window(c, list_form(self.queue_list()).addr).open(c, 0);
			draw_queue_bar(c, self);
		};
		if ((key & shift_key) && civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, window.addr)) && !shift) {
			if (down) relabel(true, 0, 1, self.queue_texts()[1]);
		} else if (!down && shift && civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, window.addr))) {
			relabel(false, 1, 0, self.queue_texts()[0]);
		}
		if (!multiplayer(c) && the_tutorial(c).on())
			(civ3::direct<civ3::tutorial::key_check>(c, the_tutorial(c)), civ3::previous_result(c));
	}
	return civ3::direct<civ3::engine::window_route_key>(c, civ3::Window(c, self.addr), key, down);
}

void city_form_wheel(rc::Cpu& c, CityForm self, int32_t delta, int32_t x, int32_t y) {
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
	::civ3::Window(c, self.addr).refresh(c);
}

void city_form_units_scroll(rc::Cpu& c, CityForm self, int32_t, int32_t position) {
	self.first_unit_row() = position;
	::civ3::Window(c, self.addr).refresh(c);
}

uint32_t city_form_order_text(rc::Cpu& c, CityForm self, int32_t id, int32_t use_stored, int32_t type) {
	constexpr uint32_t depth = 0x60;
	const uint32_t text = civ3::temp_str(c).addr;
	civ3::temp_str(c).bytes()[0] = 0;
	const City city(c, self.city());
	if (type == City::unit) {
		const biq::UnitType unit = civ3::the_scenario(c).unit_types()[u32(id)];
		append(c, text, unit.name().addr);
		append(c, text, ::civ3::source_literals::str_space.ptr().addr);
		append(c, text, ::civ3::source_literals::str_space.ptr().addr);
		append_decimal(c, text, unit.attack());
		if (unit.bombard_strength() > 0) {
			append(c, text, ::civ3::source_literals::str_open_paren.ptr().addr);
			append_decimal(c, text, unit.bombard_strength());
			append(c, text, ::civ3::source_literals::str_close_paren.ptr().addr);
		}
		append(c, text, ::civ3::source_literals::str_dot.ptr().addr);
		append_decimal(c, text, unit.defence());
		append(c, text, ::civ3::source_literals::str_dot.ptr().addr);
		const int32_t moves = direct_at<biq::unit_type::max_move_points>(c, depth, unit, int32_t{city.owner()});
		append_decimal(c, text, moves / civ3::the_scenario(c).rules().road_movement_rate().get());
	} else {
		append(c, text, civ3::the_scenario(c).buildings()[u32(id)].name().addr);
	}
	const int32_t turns = direct_at<cities::turns_to_build>(c, depth, city, type == City::unit ? City::unit : City::improvement, id, use_stored != 0);
	if (turns < turns_never(c).get()) {
		append(c, text, ::source_literals::str_bar.ptr().addr);
		append_decimal(c, text, turns);
		append(c, text, ::civ3::source_literals::str_space.ptr().addr);
		append(c, text, self.section_labels()[turns == 1 ? CityForm::turn_label : CityForm::turns_label]);
	}
	const auto length = u32(Bytes(c, text).str().size());
	if (!length) return 0;
	const uint32_t copy = direct_at<crt::malloc>(c, depth, length + 1).addr;
	Bytes(c, copy).copy(Bytes(c, text), length + 1);
	return copy;
}

} // namespace civ3::ui

uint32_t civ3::ui::city_form_queue_choose(rc::Cpu& c) {
	// The queue's chosen row (its list part's) kept as the shown city's.
	const civ3::CityForm form = civ3::the_city_form(c);
	const civ3::City city(c, civ3::the_city_form(c).city().get());
	city.queue_row() = form.queue_list().box().base().selected();
	return city.addr;
}
CIV3_ADAPTER(city_form_queue_choose, civ3::ui::city_form_queue_choose);

CIV3_ADAPTER(city_form_order_text, civ3::ui::city_form_order_text);
CIV3_ADAPTER(city_form_button, civ3::ui::city_form_button);
CIV3_ADAPTER(city_form_draw_production_row, civ3::ui::city_form_draw_production_row);
CIV3_ADAPTER(city_form_draw_production_text, civ3::ui::city_form_draw_production_text);
CIV3_ADAPTER(city_form_production_open, civ3::ui::city_form_production_open);
CIV3_ADAPTER(city_form_queue_fill, civ3::ui::city_form_queue_fill);
CIV3_ADAPTER(city_form_queue_open, civ3::ui::city_form_queue_open);
CIV3_ADAPTER(city_list_relabel, civ3::ui::city_list_relabel);
CIV3_ADAPTER(city_form_key_up_down, civ3::ui::city_form_key_up_down);
CIV3_ADAPTER(city_form_wheel, civ3::ui::city_form_wheel);
CIV3_ADAPTER(city_form_units_scroll, civ3::ui::city_form_units_scroll);
