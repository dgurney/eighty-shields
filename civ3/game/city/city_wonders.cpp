// Production popups and wonders: the confirmation of a switch of
// production, the popup of production done with the choice of what comes
// next, and a player's golden age once its great wonders cover every trait
// of its civilization.
//
// The original reads the players' fields at their players_ globals, indexed
// by the player, as the tester keeps them.

#include "civ3/engine/snippets.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/globals.h"
#include "civ3/game/city.h"
#include "civ3/engine/files.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_confirmswitch, "CONFIRMSWITCH");

} // namespace source_literals
} // namespace

namespace {

constexpr uint32_t none = 0xFFFFFFFFu;
// The civilization's traits (its vtable's slot 0 asks of each) and the
// great wonders' characteristic each needs.
constexpr uint32_t trait_count = 8;
constexpr uint32_t trait_wonder_kind[trait_count] = {2, 0x40, 0x80, 0x20, 0x100, 0x200, 0x400, 0x800};

} // namespace

// Whether the city switches its production to (type, id): not to what it
// builds, nor to what it cannot build; for another than the screen's
// player, or with no more shields toward its order than the new one costs,
// yes; else as the screen's player answers the popup of the shields it
// loses (CONFIRMSWITCH), a game popup on the frame (the unit's with its
// destructor inlined).
bool civ3::City::confirm_production_switch(civ3::GameState& rules_state, int32_t type, int32_t id) {
	City* city = this;
	int32_t first_id_storage{};
	int32_t first_type_storage{};
	int32_t& first_type = first_type_storage, &first_id = first_id_storage;
	int32_t unit_id_at_storage{};
	int32_t unit_type_at_storage{};
	int32_t& unit_type_at = unit_type_at_storage, &unit_id_at = unit_id_at_storage;
	if (type == city->order.type && id == city->order.id) return false;
	if (int32_t{city->owner} != civ3::game::the_interface().screen_player()) return true;
	Player* owner = player(rules_state, city->owner);
	const auto toward = [&](int32_t& t, int32_t& i) {
		const int32_t shields = city->shields;
		city->get_order(&t, &i);
		const int32_t extra = t == City::improvement ? city->extra_shields : 0;
		const int32_t sum = static_cast<int32_t>(static_cast<uint32_t>(extra) + static_cast<uint32_t>(shields));
		return sum < 0 ? 0 : sum;
	};
	const auto ask = [&](char* name, int32_t& t, int32_t& i, auto cost, civ3::game::PopupEnd end) {
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
		const int32_t lost = static_cast<int32_t>(static_cast<uint32_t>(toward(t, i)) - static_cast<uint32_t>(cost()));
		civ3::engine::text_param_int(0, lost);
		popup.text(::source_literals::str_confirmswitch.ptr(), -1, nullptr, 0);
		const bool yes = static_cast<uint32_t>(popup.show()) == 0;
		popup.end(end);
		return yes;
	};
	if (type == City::unit) {
		if (!city->can_build_unit(rules_state, id, true, 1, false)) return false;
		const auto cost = [&] { return owner->unit_cost(rules_state, id, false); };
		if (toward(first_type, first_id) <= cost()) return true;
		char* const name = rules_state.scenario.unit_types[id].name.ptr();
		return ask(name, unit_type_at, unit_id_at, cost, civ3::game::PopupEnd::destruct);
	}
	if (type == City::improvement) {
		if (!city->can_build_improvement(rules_state, id, 1u)) return false;
		const auto cost = [&] { return owner->improvement_cost(rules_state, id, false); };
		if (toward(first_type, first_id) <= cost()) return true;
		return ask(civ3::scenario::building(rules_state, id)->name.ptr(), first_type, first_id, cost, civ3::game::PopupEnd::destroy);
	}
	return false;
}

// The popup of the city's (type, id) done and the choice of what it builds
// next, which the city takes as the person leaves it; closed by OK, the map
// zooms to the city.
void civ3::City::show_production_done(civ3::GameState& rules_state, int32_t type, int32_t id) {
	City* city = this;
	const civ3::game::BuildChoice choice = civ3::game::the_interface().choose_build(city, type, id);
	city->set_production(rules_state, choice.type, choice.id, 1u);
	if (choice.answer == 0) rules_state.zoom_to_city = 1;
	civ3::game::the_interface().choose_build_end();
}

// Without a golden age begun: one begun where each trait of its civilization
// has a great wonder of its kind in one of its cities.
void civ3::Player::wonder_golden_age(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->golden_age_end != -1) return;
	biq::Civilization* civ = &rules_state.scenario.civilizations[p->race];
	int32_t traits = 0, met = 0;
	for (uint32_t t = 0; t < trait_count; ++t) {
		if (!static_cast<uint8_t>(civ->has_trait(static_cast<int32_t>(t)))) continue;
		++traits;
		const int32_t count = rules_state.scenario.building_count;
		for (int32_t b = 0; b < count; ++b) {
			const uint32_t kinds = civ3::scenario::building(rules_state, b)->characteristics;
			if ((kinds & biq::Building::wonder) != biq::Building::wonder) continue;
			City* city = find_city(&rules_state.city_list, rules_state.game.wonder_city(b));
			if (!city || static_cast<uint32_t>(int32_t{city->owner}) != static_cast<uint32_t>(p->id)) continue;
			if ((kinds & trait_wonder_kind[t]) == trait_wonder_kind[t]) {
				++met;
				break;
			}
		}
	}
	if (met == traits) p->start_golden_age(rules_state);
}

