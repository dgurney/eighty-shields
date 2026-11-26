// A city's production menu (civ3/include/civ3/ui/city_citizens.h).

#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/ui/native/picker.h"
#include "civ3/source_literals.h"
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

void append(rc::Cpu& c, gaddr<const char> text) { civ3::bytes_of(temp_str(c)).strcat(Bytes(c, text)); }

int32_t unit_count(const rc::Cpu& c) { return s32(static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get())); }
int32_t building_count(const rc::Cpu& c) { return s32(static_cast<uint32_t>(civ3::the_scenario(c).building_count().get())); }

// An item's text: its name, then its turns where the city makes shields:
// " (3turns)", or " (3 turns)" with a space after the digits, which the
// picker has in its order's unit's item and its improvements' (not in its
// order's improvement's or its units').
void item_text(rc::Cpu& c, gaddr<char> name) {
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, name);
}
void item_turns(rc::Cpu& c, uint32_t depth, int32_t turns, bool spaced) {
	if (turns == never) return;
	append(c, ::civ3::source_literals::str_space.ptr());
	append(c, ::civ3::source_literals::str_open_paren.ptr());
	char digits[16];
	*std::to_chars(digits, digits + sizeof digits - 1, turns).ptr = 0;
	civ3::bytes_of(temp_str(c)).strcat(digits);
	if (spaced) append(c, ::civ3::source_literals::str_space.ptr());
	const uint32_t label = turns != 1 ? labels::turns : labels::turn;
	append(c, direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c),
		text_labels(c)[label / sizeof(uint32_t)].get()).as<const char>());
	append(c, ::civ3::source_literals::str_close_paren.ptr());
}

// The improvements in the menus' order: the plain ones, those of the
// capitalization's kind, the wonders, the small wonders and the spaceship's
// parts, each offered to `offer`.
template <typename Offer>
void each_improvement(rc::Cpu& c, Offer offer) {
	using Building = biq::Building;
	const civ3::gaddr<Building> buildings = civ3::the_scenario(c).buildings().get();
	const auto plain = [&](const Building b) {
		return !(b.characteristics() & Building::wonder) && !(b.characteristics() & Building::small_wonder) &&
		       b.spaceship_part() == -1;
	};
	for (int32_t b = 0; b < building_count(c); ++b)
		if (plain(Building(c, buildings.plus(b))) && !(Building(c, buildings.plus(b)).flags() & Building::capitalization)) offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if (plain(Building(c, buildings.plus(b))) && (Building(c, buildings.plus(b)).flags() & Building::capitalization)) offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if ((Building(c, buildings.plus(b)).characteristics() & Building::wonder) && Building(c, buildings.plus(b)).spaceship_part() == -1)
			offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if ((Building(c, buildings.plus(b)).characteristics() & Building::small_wonder) && Building(c, buildings.plus(b)).spaceship_part() == -1)
			offer(b);
	for (int32_t b = 0; b < building_count(c); ++b)
		if (Building(c, buildings.plus(b)).spaceship_part() != -1) offer(b);
}

// The unit types in the menus' order: by era (of their tech; none's the
// first), land, sea and air in each, each offered to `offer`.
template <typename Offer>
void each_unit_type(rc::Cpu& c, Offer offer) {
	const civ3::gaddr<biq::UnitType> types = civ3::the_scenario(c).unit_types().get();
	const civ3::gaddr<biq::Tech> techs = civ3::the_scenario(c).techs().get();
	for (int32_t era = 0; era < 4; ++era) {
		for (const int32_t kind : {biq::UnitType::land, biq::UnitType::sea, biq::UnitType::air}) {
			for (int32_t t = 0; t < unit_count(c); ++t) {
				const biq::UnitType type = biq::UnitType(c, types.plus(t));
				if (type.unit_class() != kind) continue;
				const int32_t tech = type.required_tech();
				if (tech == -1 ? era != 0 : biq::Tech(c, techs.plus(tech)).era() != era) continue;
				offer(t);
			}
		}
	}
}

struct Menu {
	rc::Cpu& c;
	City city;
	ContextMenu menu;
	Frame frame;

	int32_t order_type() const { return frame.local<int32_t>(order_type_at); }
	int32_t order_id() const { return frame.local<int32_t>(order_id_at); }

	void text(gaddr<char> name) { item_text(c, name); }
	void turns(int32_t turns) { item_turns(c, depth, turns, false); }

	void add(int32_t link, Sprite icon) {
		direct_at<context_menu_add_item>(c, depth, menu, link, civ3::temp_str(c).ptr().as<int8_t>(), false, icon);
	}

	// A unit's item: its icon of the city's owner's kind in the screen
	// player's colours.
	void unit(int32_t t) {
		const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(t)];
		text(type.name().ptr());
		const int32_t link = direct_at<civilopedia_link>(c, depth, civ3::the_civilopedia(c), t, s32(unit_link));
		turns(direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::unit}, t, true));
		const uint32_t index = static_cast<uint32_t>(civ3::direct_at<civ3::units::icon_index>(c, depth, t,
			static_cast<int32_t>(city.owner()), 0));
		const Sprite icon = the_unit_icons(c)[index];
		const int32_t scheme = player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())).colour();
		recolour_icon(c, depth, player_palette(c, scheme), icon, frame.local<uint8_t[0x40 * 3]>(colours_at).ptr());
		add(link, icon);
	}

	void building(int32_t b) {
		const biq::Building record = civ3::the_scenario(c).buildings()[u32(b)];
		text(record.name().ptr());
		const uint32_t kind = direct_at<biq::building::civilopedia_kind>(c, depth, u32(b));
		const int32_t link = direct_at<civilopedia_link>(c, depth, civ3::the_civilopedia(c), b, s32(kind));
		turns(direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::improvement}, b, true));
		add(link, direct_at<city_form_building_icon>(c, depth, civ3::the_city_form(c), b, false));
	}

	// Whether `id` of `type` is the city's order, which comes first.
	bool is_order(int32_t type, int32_t id) const { return order_type() == type && id == order_id(); }
};

} // namespace

void city_production_menu(rc::Cpu& c, City city, ContextMenu menu) {
	Menu m{c, city, menu, Frame(c)};
	direct_at<context_menu_create>(c, depth, m.menu, nullptr);
	civ3::direct_at<civ3::cities::get_order>(c, depth, m.city, m.frame.local<int32_t>(order_type_at).ptr(),
		m.frame.local<int32_t>(order_id_at).ptr());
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
	const Frame frame(c);
	const Local<int32_t> order_type = frame.local<int32_t>(picker_type_at);
	const Local<int32_t> order_id = frame.local<int32_t>(picker_id_at);
	direct_at<cities::get_order>(c, depth, city, order_type.ptr(), order_id.ptr());
	const int32_t type = order_type, id = order_id;
	const Civilopedia pedia = civ3::the_civilopedia(c);
	const auto add = [&](int32_t link) { direct_at<picker_add>(c, depth, picker, temp_str(c).ptr(), link); };
	const auto unit = [&](int32_t t, bool spaced) {
		item_text(c, civ3::the_scenario(c).unit_types()[u32(t)].name().ptr());
		const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, t, s32(unit_link));
		item_turns(c, depth, direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::unit}, t, true), spaced);
		add(link);
		return link;
	};
	const auto building = [&](int32_t b, bool spaced) {
		item_text(c, civ3::the_scenario(c).buildings()[u32(b)].name().ptr());
		const uint32_t kind = direct_at<biq::building::civilopedia_kind>(c, depth, u32(b));
		const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, b, s32(kind));
		item_turns(c, depth, direct_at<cities::turns_to_build>(c, depth, city, int32_t{City::improvement}, b, true), spaced);
		add(link);
		return link;
	};
	// The order's item first, and chosen; no order chooses none.
	int32_t chosen = -1;
	if (type == City::unit) chosen = unit(id, true);
	else if (type == City::improvement) chosen = building(id, false);
	civ3::direct_at<civ3::ui::picker_select>(c, depth, picker, chosen);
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
