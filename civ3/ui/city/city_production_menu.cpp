// A city's production menu (civ3/include/civ3/ui/city_citizens.h).

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/globals.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/ui/picker.h"
#include "civ3/source_literals.h"
#include "civ3/text.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/exe_names.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <charconv>
#include <cstring>

namespace civ3::ui {

namespace {

// The city's order's type and id, and the palette's 0x40 colours of a
// unit's icon, locals whose addresses the original passes on.
// The picker's: its frame, and the order's type and id.

// The Civilopedia's link kind of a unit's entry.
constexpr uint32_t unit_link = 9;
// What a city that makes no shields takes to build anything.
constexpr int32_t never = 9999;

int32_t unit_count() { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count)); }

// An item's text: its name, then its turns where the city makes shields:
// " (3turns)", or " (3 turns)" with a space after the digits, which the
// picker has in its order's unit's item and its improvements' (not in its
// order's improvement's or its units').
void item_text(char* name) {
	civ3::temp_str()[0] = 0;
	civ3::temp_append(name);
}
void item_turns(int32_t turns, bool spaced) {
	if (turns == never) return;
	civ3::temp_append(::civ3::source_literals::str_space.ptr());
	civ3::temp_append(::civ3::source_literals::str_open_paren.ptr());
	char digits[16];
	*std::to_chars(digits, digits + sizeof digits - 1, turns).ptr = 0;
	temp_str().append(digits);
	if (spaced) civ3::temp_append(::civ3::source_literals::str_space.ptr());
	const uint32_t label = turns != 1 ? labels::turns : labels::turn;
	civ3::temp_append(static_cast<const char*>(the_text_buffer().check_ptr(text_labels()[label / sizeof(uint32_t)])));
	civ3::temp_append(::civ3::source_literals::str_close_paren.ptr());
}

// The improvements in the menus' order: the plain ones, those of the
// capitalization's kind, the wonders, the small wonders and the spaceship's
// parts, each offered to `offer`.
template <typename Offer>
void each_improvement(Offer offer) {
	using Building = biq::Building;
	Building* buildings = civ3::the_scenario().buildings;
	const auto plain = [&](Building* b) {
		return !(b->characteristics & Building::wonder) && !(b->characteristics & Building::small_wonder) &&
		       b->spaceship_part == -1;
	};
	for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
		if (plain(buildings + b) && !(buildings[b].flags & Building::capitalization)) offer(b);
	for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
		if (plain(buildings + b) && (buildings[b].flags & Building::capitalization)) offer(b);
	for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
		if ((buildings[b].characteristics & Building::wonder) && buildings[b].spaceship_part == -1)
			offer(b);
	for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
		if ((buildings[b].characteristics & Building::small_wonder) && buildings[b].spaceship_part == -1)
			offer(b);
	for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
		if (buildings[b].spaceship_part != -1) offer(b);
}

// The unit types in the menus' order: by era (of their tech; none's the
// first), land, sea and air in each, each offered to `offer`.
template <typename Offer>
void each_unit_type(Offer offer) {
	civ3::biq::UnitType* types = civ3::the_scenario().unit_types;
	civ3::biq::Tech* techs = civ3::the_scenario().techs;
	for (int32_t era = 0; era < 4; ++era) {
		for (const int32_t kind : {biq::UnitType::land, biq::UnitType::sea, biq::UnitType::air}) {
			for (int32_t t = 0; t < unit_count(); ++t) {
				biq::UnitType* type = (types + t);
				if (type->unit_class != kind) continue;
				const int32_t tech = type->required_tech;
				if (tech == -1 ? era != 0 : techs[tech].era != era) continue;
				offer(t);
			}
		}
	}
}

struct Menu {
		City* city;
	ContextMenu* menu;
	int32_t order_type{};
	int32_t order_id{};

	void text(char* name) { item_text(name); }
	void turns(int32_t turns) { item_turns(turns, false); }

	void add(int32_t link, Sprite* icon) {
		menu->add_item(link, reinterpret_cast<int8_t*>(civ3::temp_str().ptr()), false, icon);
	}

	// A unit's item: its icon of the city's owner's kind in the screen
	// player's colours.
	void unit(int32_t t) {
		biq::UnitType* type = &civ3::the_scenario().unit_types[t];
		text(type->name.ptr());
		const int32_t link = the_civilopedia().linked_entry(t, static_cast<int32_t>(unit_link));
		turns(city->turns_to_build(civ3::game_state, int32_t{City::unit}, t, true));
		const uint32_t index = static_cast<uint32_t>(civ3::units::icon_index(civ3::game_state, t, static_cast<int32_t>(city->owner), 0));
		Sprite* icon = &the_unit_icons()[static_cast<int32_t>(index)];
		const int32_t scheme = player(civ3::game_state, static_cast<uint32_t>(civ3::the_main_screen().screen_player))->colour;
		uint8_t colours[0x40 * 3]{};
		recolour_icon(player_palette(scheme), icon, colours);
		add(link, icon);
	}

	void building(int32_t b) {
		biq::Building* record = &civ3::the_scenario().buildings[b];
		text(record->name.ptr());
		const uint32_t kind = biq::building::civilopedia_kind(civ3::game_state, static_cast<uint32_t>(b));
		const int32_t link = the_civilopedia().linked_entry(b, static_cast<int32_t>(kind));
		turns(city->turns_to_build(civ3::game_state, int32_t{City::improvement}, b, true));
		add(link, the_city_form().building_icon(b, false));
	}

	// Whether `id` of `type` is the city's order, which comes first.
	bool is_order(int32_t type, int32_t id) const { return order_type == type && id == order_id; }
};

} // namespace

void city_production_menu(City* city, ContextMenu* menu) {
	Menu m{city, menu};
	m.menu->create_menu(nullptr);
	m.city->get_order(&m.order_type, &m.order_id);
	if (m.order_type == City::unit) m.unit(m.order_id);
	else if (m.order_type == City::improvement) m.building(m.order_id);
	each_unit_type([&](int32_t t) {
		if (m.is_order(City::unit, t)) return;
		if (!m.city->can_build_unit(civ3::game_state, t, true, 0, 0u)) return;
		m.unit(t);
	});
	each_improvement([&](int32_t b) {
		if (m.is_order(City::improvement, b)) return;
		if (!m.city->can_build_improvement(civ3::game_state, b, 1u)) return;
		m.building(b);
	});
}

void city_production_picker(City* city, Picker* picker) {

	int32_t order_type{};
	int32_t order_id{};
	city->get_order(&order_type, &order_id);
	const int32_t type = order_type, id = order_id;
	Civilopedia* pedia = &the_civilopedia();
	const auto add = [&](int32_t link) { picker->add(temp_str().ptr(), link); };
	const auto unit = [&](int32_t t, bool spaced) {
		item_text(civ3::the_scenario().unit_types[t].name.ptr());
		const int32_t link = pedia->linked_entry(t, static_cast<int32_t>(unit_link));
		item_turns(city->turns_to_build(civ3::game_state, int32_t{City::unit}, t, true), spaced);
		add(link);
		return link;
	};
	const auto building = [&](int32_t b, bool spaced) {
		item_text(civ3::the_scenario().buildings[b].name.ptr());
		const uint32_t kind = biq::building::civilopedia_kind(civ3::game_state, static_cast<uint32_t>(b));
		const int32_t link = pedia->linked_entry(b, static_cast<int32_t>(kind));
		item_turns(city->turns_to_build(civ3::game_state, int32_t{City::improvement}, b, true), spaced);
		add(link);
		return link;
	};
	// The order's item first, and chosen; no order chooses none.
	int32_t chosen = -1;
	if (type == City::unit) chosen = unit(id, true);
	else if (type == City::improvement) chosen = building(id, false);
	picker->select(chosen);
	each_unit_type([&](int32_t t) {
		if (type == City::unit && t == id) return;
		if (!city->can_build_unit(civ3::game_state, t, true, 0, 0u)) return;
		unit(t, false);
	});
	each_improvement([&](int32_t b) {
		if (type == City::improvement && b == id) return;
		if (!city->can_build_improvement(civ3::game_state, b, 1u)) return;
		building(b, true);
	});
}

} // namespace civ3::ui

