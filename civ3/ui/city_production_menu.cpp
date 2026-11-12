// A city's production menu (civ3/include/civ3/ui/city_citizens.h).

#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"

#include <charconv>
#include <cstring>

CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(city_get_order);
CIV3_RECOMPILED(unit_icon_index);
CIV3_RECOMPILED(building_text_kind);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The city's order's type and id, and the palette's 0x40 colours of a
// unit's icon, locals whose addresses the original passes on.
constexpr uint32_t depth = 0x428;
constexpr uint32_t order_type_at = 0x400, order_id_at = 0x404, colours_at = 0x300;

// The Civilopedia's link kind of a unit's entry.
constexpr uint32_t unit_link = 9;
// What a city that makes no shields takes to build anything.
constexpr int32_t never = 9999;

char* temp(rc::Cpu& c) { return ptr<char>(c, globals::temp_str); }
void append(rc::Cpu& c, uint32_t text) { copy_str(c, globals::temp_str + u32(std::strlen(temp(c))), text); }

int32_t unit_count(const rc::Cpu& c) { return s32(rc::rd32(c.mem, globals::scenario_unit_type_count)); }
int32_t building_count(const rc::Cpu& c) { return s32(rc::rd32(c.mem, globals::scenario_building_count)); }

struct Menu {
	rc::Cpu& c;
	City city;
	ContextMenu menu;
	uint32_t entry;

	int32_t order_type() const { return s32(rc::rd32(c.mem, entry - order_type_at)); }
	int32_t order_id() const { return s32(rc::rd32(c.mem, entry - order_id_at)); }

	// The item's text: its name, then its turns where the city makes
	// shields: " (3 turns)".
	void text(uint32_t name) {
		temp(c)[0] = 0;
		append(c, name);
	}
	void turns(int32_t turns) {
		if (turns == never) return;
		append(c, globals::str_space);
		append(c, globals::str_open_paren);
		char digits[16];
		*std::to_chars(digits, digits + sizeof digits - 1, turns).ptr = 0;
		std::strcpy(temp(c) + std::strlen(temp(c)), digits);
		const uint32_t label = turns != 1 ? labels::turns : labels::turn;
		append(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                    {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + label)}));
		append(c, globals::str_close_paren);
	}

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
		const uint32_t kind = call_at(c, depth, civ3_building_text_kind, {u32(b)});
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
	const Ptr<biq::UnitType> types(c.mem, globals::scenario_unit_types);
	const Ptr<biq::Tech> techs(c.mem, globals::scenario_techs);
	for (int32_t era = 0; era < 4; ++era) {
		for (const int32_t kind : {biq::UnitType::land, biq::UnitType::sea, biq::UnitType::air}) {
			for (int32_t t = 0; t < unit_count(c); ++t) {
				const biq::UnitType type = types[u32(t)];
				if (type.unit_class() != kind) continue;
				const int32_t tech = type.required_tech();
				if (tech == -1 ? era != 0 : techs[u32(tech)].era() != era) continue;
				if (m.is_order(City::unit, t)) continue;
				if (!direct_at<cities::can_build_unit>(c, depth, m.city, t, true, 0, 0u)) continue;
				m.unit(t);
			}
		}
	}
	using Building = biq::Building;
	const Ptr<Building> buildings(c.mem, globals::scenario_buildings);
	const auto offer = [&](int32_t b) {
		if (m.is_order(City::improvement, b)) return;
		if (!direct_at<cities::can_build_improvement>(c, depth, m.city, b, 1u)) return;
		m.building(b);
	};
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

} // namespace civ3::ui

CIV3_ADAPTER(city_production_menu, civ3::ui::city_production_menu);
