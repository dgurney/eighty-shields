// A city's production menu (civ3/include/civ3/ui/city_citizens.h).

#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"

#include <charconv>
#include <cstring>

CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(city_get_order);
CIV3_HAND_WRITTEN(unit_icon_index);
CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_select);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The city's order's type and id, and the palette's 0x40 colours of a
// unit's icon, locals whose addresses the original passes on.
constexpr uint32_t depth = 0x428;
constexpr uint32_t order_type_at = 0x400, order_id_at = 0x404, colours_at = 0x300;
// The picker's: its frame, and the order's type and id.
constexpr uint32_t picker_depth = 0x118, picker_type_at = 0xf4, picker_id_at = 0xf8;

// The Civilopedia's link kind of a unit's entry.
constexpr uint32_t unit_link = 9;
// What a city that makes no shields takes to build anything.
constexpr int32_t never = 9999;

const char* temp(rc::Cpu& c) { return ptr<char>(c, globals::temp_str); }
void append(rc::Cpu& c, uint32_t text) { copy_str(c, globals::temp_str + u32(std::strlen(temp(c))), text); }

int32_t unit_count(const rc::Cpu& c) { return s32(rc::rd32(c.mem, globals::scenario_unit_type_count)); }
int32_t building_count(const rc::Cpu& c) { return s32(rc::rd32(c.mem, globals::scenario_building_count)); }

// An item's text: its name, then its turns where the city makes shields:
// " (3turns)", or " (3 turns)" with a space after the digits, which the
// picker has in its order's unit's item and its improvements' (not in its
// order's improvement's or its units').
void item_text(rc::Cpu& c, uint32_t name) {
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, name);
}
void item_turns(rc::Cpu& c, uint32_t depth, int32_t turns, bool spaced) {
	if (turns == never) return;
	append(c, globals::str_space);
	append(c, globals::str_open_paren);
	char digits[16];
	*std::to_chars(digits, digits + sizeof digits - 1, turns).ptr = 0;
	civ3::guest_strcat(c, globals::temp_str, digits);
	if (spaced) append(c, globals::str_space);
	const uint32_t label = turns != 1 ? labels::turns : labels::turn;
	append(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                    {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + label)}));
	append(c, globals::str_close_paren);
}

// The improvements in the menus' order: the plain ones, those of the
// capitalization's kind, the wonders, the small wonders and the spaceship's
// parts, each offered to `offer`.
template <typename Offer>
void each_improvement(rc::Cpu& c, Offer offer) {
	using Building = biq::Building;
	const Ptr<Building> buildings(c.mem, globals::scenario_buildings);
	const auto plain = [&](const Building b) {
		return !(b.characteristics() & Building::wonder) && !(b.characteristics() & Building::small_wonder) &&
		       b.spaceship_part() == -1;
	};
	for (int32_t b = 0; b < building_count(c); ++b)
		if (plain(buildings[u32(b)]) && !(buildings[u32(b)].flags() & Building::capitalization)) offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if (plain(buildings[u32(b)]) && (buildings[u32(b)].flags() & Building::capitalization)) offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if ((buildings[u32(b)].characteristics() & Building::wonder) && buildings[u32(b)].spaceship_part() == -1)
			offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if ((buildings[u32(b)].characteristics() & Building::small_wonder) && buildings[u32(b)].spaceship_part() == -1)
			offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if (buildings[u32(b)].spaceship_part() != -1) offer(b);
}

// The unit types in the menus' order: by era (of their tech; none's the
// first), land, sea and air in each, each offered to `offer`.
template <typename Offer>
void each_unit_type(rc::Cpu& c, Offer offer) {
	const Ptr<biq::UnitType> types(c.mem, globals::scenario_unit_types);
	const Ptr<biq::Tech> techs(c.mem, globals::scenario_techs);
	for (int32_t era = 0; era < 4; ++era) {
		for (const int32_t kind : {biq::UnitType::land, biq::UnitType::sea, biq::UnitType::air}) {
			for (int32_t t = 0; t < unit_count(c); ++t) {
				const biq::UnitType type = types[u32(t)];
				if (type.unit_class() != kind) continue;
				const int32_t tech = type.required_tech();
				if (tech == -1 ? era != 0 : techs[u32(tech)].era() != era) continue;
				offer(t);
			}
		}
	}
}

struct Menu {
	rc::Cpu& c;
	City city;
	ContextMenu menu;
	uint32_t entry;

	int32_t order_type() const { return s32(rc::rd32(c.mem, entry - order_type_at)); }
	int32_t order_id() const { return s32(rc::rd32(c.mem, entry - order_id_at)); }

	void text(uint32_t name) { item_text(c, name); }
	void turns(int32_t turns) { item_turns(c, depth, turns, false); }

	void add(int32_t link, uint32_t icon) {
		direct_at<context_menu_add_item>(c, depth, menu, link, gaddr<int8_t>(globals::temp_str), false, s32(icon));
	}

	// A unit's item: its icon of the city's owner's kind in the screen
	// player's colours.
	void unit(int32_t t) {
		const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(t)];
		text(type.name().addr);
		const int32_t link = direct_at<civilopedia_link>(c, depth, Civilopedia(c, globals::civilopedia), t, s32(unit_link));
		turns(direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::unit}, t, true));
		const uint32_t index = call_at(c, depth, civ3_unit_icon_index, {u32(t), city.owner(), 0});
		const Sprite icon = Ptr<Sprite>(c.mem, globals::unit_icons)[index];
		const int32_t scheme = player(c, rc::rd32(c.mem, globals::screen_player)).colour();
		recolour_icon(c, depth, player_palette(c, scheme), icon, entry - colours_at);
		add(link, icon.addr);
	}

	void building(int32_t b) {
		const biq::Building record = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)];
		text(record.name().addr);
		const uint32_t kind = call_at(c, depth, civ3_building_civilopedia_kind, {u32(b)});
		const int32_t link = direct_at<civilopedia_link>(c, depth, Civilopedia(c, globals::civilopedia), b, s32(kind));
		turns(direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::improvement}, b, true));
		add(link, direct_at<city_form_building_icon>(c, depth, CityForm(c, globals::city_form), b, false).addr);
	}

	// Whether `id` of `type` is the city's order, which comes first.
	bool is_order(int32_t type, int32_t id) const { return order_type() == type && id == order_id(); }
};

} // namespace

void city_production_menu(rc::Cpu& c, City city, ContextMenu menu) {
	Menu m{c, city, menu, c.esp};
	direct_at<context_menu_create>(c, depth, m.menu, 0u);
	method_at(c, depth, civ3_city_get_order, m.city.addr, {c.esp - order_type_at, c.esp - order_id_at});
	if (m.order_type() == City::unit) m.unit(m.order_id());
	else if (m.order_type() == City::improvement) m.building(m.order_id());
	each_unit_type(c, [&](int32_t t) {
		if (m.is_order(City::unit, t)) return;
		if (!direct_at<cities::can_build_unit>(c, depth, m.city, t, true, 0, 0u)) return;
		m.unit(t);
	});
	each_improvement(c, [&](int32_t b) {
		if (m.is_order(City::improvement, b)) return;
		if (!direct_at<cities::can_build_improvement>(c, depth, m.city, b, 1u)) return;
		m.building(b);
	});
}

void city_production_picker(rc::Cpu& c, City city, Picker picker) {
	constexpr uint32_t depth = picker_depth;
	const uint32_t entry = c.esp;
	method_at(c, depth, civ3_city_get_order, city.addr, {entry - picker_type_at, entry - picker_id_at});
	const int32_t type = s32(rc::rd32(c.mem, entry - picker_type_at)), id = s32(rc::rd32(c.mem, entry - picker_id_at));
	const Civilopedia pedia(c, globals::civilopedia);
	const auto add = [&](int32_t link) { method_at(c, depth, civ3_picker_add, picker.addr, {globals::temp_str, u32(link)}); };
	const auto unit = [&](int32_t t, bool spaced) {
		item_text(c, Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(t)].name().addr);
		const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, t, s32(unit_link));
		item_turns(c, depth, direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::unit}, t, true), spaced);
		add(link);
		return link;
	};
	const auto building = [&](int32_t b, bool spaced) {
		item_text(c, Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)].name().addr);
		const uint32_t kind = call_at(c, depth, civ3_building_civilopedia_kind, {u32(b)});
		const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, b, s32(kind));
		item_turns(c, depth, direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::improvement}, b, true), spaced);
		add(link);
		return link;
	};
	// The order's item first, and chosen; no order chooses none.
	int32_t chosen = -1;
	if (type == City::unit) chosen = unit(id, true);
	else if (type == City::improvement) chosen = building(id, false);
	method_at(c, depth, civ3_picker_select, picker.addr, {u32(chosen)});
	each_unit_type(c, [&](int32_t t) {
		if (type == City::unit && t == id) return;
		if (!direct_at<cities::can_build_unit>(c, depth, city, t, true, 0, 0u)) return;
		unit(t, false);
	});
	each_improvement(c, [&](int32_t b) {
		if (type == City::improvement && b == id) return;
		if (!direct_at<cities::can_build_improvement>(c, depth, city, b, 1u)) return;
		building(b, true);
	});
}

} // namespace civ3::ui

CIV3_ADAPTER(city_production_menu, civ3::ui::city_production_menu);
CIV3_ADAPTER(city_production_picker, civ3::ui::city_production_picker);
