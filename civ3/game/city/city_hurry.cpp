// A city's draft and hurry (civ3/include/civ3/game/city.h): whether it can
// draft a citizen and the draft itself, and the rush of its order, which
// asks the player first and pays in citizens or gold as the government's
// hurrying says.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/globals.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {
namespace source_literals {

CIV3_STRING(str_hurry_cannot, "HURRY_CANNOT");
CIV3_STRING(str_hurry_civil_disorder, "HURRY_CIVIL_DISORDER");
CIV3_STRING(str_hurry_gold, "HURRY_GOLD");
CIV3_STRING(str_hurry_not_enough_gold, "HURRY_NOT_ENOUGH_GOLD");
CIV3_STRING(str_hurry_not_enough_people, "HURRY_NOT_ENOUGH_PEOPLE");
CIV3_STRING(str_hurry_not_necessary, "HURRY_NOT_NECESSARY");
CIV3_STRING(str_hurry_people, "HURRY_PEOPLE");
CIV3_STRING(str_hurry_resistance, "HURRY_RESISTANCE");
CIV3_STRING(str_hurry_unavailable, "HURRY_UNAVAILABLE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Citizen;
using civ3::IdList;
using civ3::biq::Government;
constexpr uint32_t none = 0xFFFFFFFFu;
// The tech flag that allows the draft [what: not known], and the flag of a
// popup's text in a network game [guess: not modal].
constexpr uint32_t allows_draft = 0x10, network_text = 0x4000;
// What city_hurry_price prices: gold or citizens.
constexpr uint32_t price_gold = 0, price_citizens = 1;
// popup_show's answer to the question of the rush's price that declines it.
constexpr int32_t declined = 1;
// The status bit that a rush paid sets [what reads it: not known].
constexpr uint32_t hurried = 0x10;

int32_t race_of(civ3::GameState& rules_state, City* city) { return civ3::player(rules_state, city->owner)->race; }
Government* government(civ3::GameState& rules_state, City* city) {
	return &rules_state.scenario.governments[
		civ3::player(rules_state, city->owner)->government];
}
bool on_screen(City* city) {
	return int32_t{city->owner} == civ3::game::the_interface().screen_player();
}

// The citizens that `shields` take, rounded up.
int32_t citizens_for(civ3::GameState& rules_state, int32_t shields, const char* fn) {
	const int32_t per = rules_state.scenario.rules.citizen_value_in_shields;
	const int32_t n = civ3::checked_div(shields, per, fn);
	return n * per < shields ? n + 1 : n;
}

int32_t resisting(City* city) {
	IdList* zs = &city->citizens;
	int32_t n = 0;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z = civ3::find_citizen(zs, i);
		if (z && z->status) ++n;
	}
	return n;
}

int32_t best_draftee(civ3::GameState& rules_state, City* city) {
	return static_cast<int32_t>(city->best_defender(rules_state, 1, 0));
}

// The order's name as the hurry's messages' first text parameter: an
// improvement's or a unit type's, none for another type.
void name_order(civ3::GameState& rules_state, int32_t type, int32_t id) {
	char* name = nullptr;
	if (type == City::improvement)
		name = rules_state.scenario.buildings[id].name.ptr();
	else if (type == City::unit)
		name = rules_state.scenario.unit_types[id].name.ptr();
	else
		return;
	civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

} // namespace

// Not in disorder, with no citizen resisting, a tech of the draft's flag
// known, past a town's size, with a citizen of the owner's race and a
// draftable unit it can build; `citizen` (or none) of the owner's race; the
// government's draft limit above the citizens drafted.
bool civ3::City::can_draft(civ3::GameState& rules_state, Citizen* citizen) {
	City* city = this;
	if ((city->status & City::civil_disorder) == City::civil_disorder) return false;
	if (resisting(city) != 0) return false;
	if (!player(rules_state, city->owner)->knows_tech_with_flags(rules_state, allows_draft)) return false;
	const int32_t size = city->population.size;
	const auto levels = rules_state.scenario.rules.city_level_max_size;
	if (size <= levels[1] && size <= levels[0]) return false;
	const int32_t race = race_of(rules_state, city);
	IdList* zs = &city->citizens;
	int32_t ours = 0;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z = civ3::find_citizen(zs, i);
		if (z && z->race == race) ++ours;
	}
	if (ours <= 0) return false;
	if (best_draftee(rules_state, city) == -1) return false;
	if (citizen && citizen->race != race_of(rules_state, city)) return false;
	const int32_t limit = government(rules_state, city)->draft_limit;
	return limit != 0 && city->draft_count < limit;
}

// A conscript of the best draftable type made on the city, a citizen of the
// owner's race taken for it, the draft counted and its unhappiness added.
bool civ3::City::draft(civ3::GameState& rules_state) {
	City* city = this;
	if (!city->can_draft(rules_state, nullptr)) return false;
	const int32_t type = best_draftee(rules_state, city);
	if (type == -1) return false;
	Unit* u = player(rules_state, city->owner)->spawn_unit(rules_state, type, int32_t{city->x}, int32_t{city->y}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (!u) return false;
	u->experience = 0;
	city->draft_count = city->draft_count + 1;
	city->draft_unhappy_turns = city->draft_unhappy_turns + rules_state.scenario.rules.draft_turn_penalty;
	city->remove_population(rules_state, 1, race_of(rules_state, city), false);
	civ3::game::the_interface().city_drafted();
	return true;
}

// The AI's price of a rush: `n` (gold for kind 0, citizens for 1), as it
// is for a person's player and for less than 2 gold or 1 citizen; else
// scaled by `reason`'s factor (2 for 1, 1 for 2, 4 for 3 and 7, 5 for 4 and
// 5, 3 otherwise) over the game's difficulty plus 3, toward 0, but never
// above `n`, and at least a citizen of a positive `n`.
int32_t civ3::City::hurry_price(civ3::GameState& rules_state, int32_t n, int32_t kind, int32_t reason) {
	City* city = this;
	const int32_t id = civ3::player(rules_state, city->owner)->id;
	if (rules_state.game.human_players & (1u << (static_cast<uint32_t>(id) & 31))) return n;
	if (kind == static_cast<int32_t>(price_citizens)) {
		if (n < 1) return n;
	} else if (kind == static_cast<int32_t>(price_gold) && n < 2) {
		return n;
	}
	int32_t factor = 3;
	switch (reason) {
	case 1: factor = 2; break;
	case 2: factor = 1; break;
	case 3:
	case 7: factor = 4; break;
	case 4:
	case 5: factor = 5; break;
	default: break;
	}
	const int32_t scaled = civ3::checked_div(factor * n, rules_state.game.difficulty + 3, "City::hurry_price");
	if (scaled >= n) return n;
	if (scaled < 1 && kind == static_cast<int32_t>(price_citizens)) return n > 0 ? 1 : 0;
	return scaled;
}

// The citizens that rushing its order takes, the AI's price by `reason`
// (city_hurry_price): of the shields left, a citizen each
// citizen_value_in_shields of them, twice for an order with none yet. The
// cost of an order of no known type, which nothing sets, is `reason`, the
// original's slot there.
int32_t civ3::City::hurry_citizens(civ3::GameState& rules_state, int32_t reason) {
	City* city = this;
	const int32_t type = city->order.type, id = city->order.id;
	Player* owner = player(rules_state, city->owner);
	int32_t cost = reason;
	if (type == City::nothing) cost = 0;
	else if (type == City::improvement) cost = owner->improvement_cost(rules_state, id, false);
	else if (type == City::unit) cost = owner->unit_cost(rules_state, id, false);
	const auto toward = [&] {
		return std::max<int32_t>((city->order.type == City::improvement ? city->extra_shields : 0) + city->shields, 0);
	};
	const int32_t left = cost - toward();
	if (left < 1) return 0;
	int32_t n = citizens_for(rules_state, left, "city_hurry_citizens");
	if (toward() == 0) n = n * 2;
	return city->hurry_price(rules_state, n, price_citizens, reason);
}

// Whether the city can rush its order, and for the screen's player whether
// it will: not in disorder, with no citizen resisting, and no improvement
// that is not plain (a wonder [likely]); then by the government's hurrying,
// a price of the shields left (twice for an order with none yet, the AI's
// by `reason`: city_hurry_price) that the city's half size or the treasury
// covers. The screen's player is told why not, or asked to pay. Its two
// questions are game popups on its frame, as the original's.
bool civ3::City::can_hurry(civ3::GameState& rules_state, int32_t reason) {
	City* city = this;

	int32_t id_storage{};
	int32_t type_storage{};
	int32_t& type = type_storage, &id = id_storage;
	int32_t shown_id_storage{};
	int32_t shown_type_storage{};
	int32_t& shown_type = shown_type_storage, &shown_id = shown_id_storage;
	civ3::game::Popup form(civ3::game::PopupKind::shared);
	const auto flags = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) ? network_text : 0u; };
	const auto show = [&](civ3::game::Popup& popup) { return popup.show(); };
	// A message on the game's popup form.
	const auto tell = [&](const char* key) {
		form.text(key, static_cast<int32_t>(none), nullptr, flags());
		show(form);
	};
	const auto param = [&](int32_t n) { civ3::engine::text_param_int(0, n); };
	const auto shields = [&] {
		return std::max<int32_t>(city->order_extra_shields() + city->shields, 0);
	};
	if ((city->status & City::civil_disorder) == City::civil_disorder) {
		if (on_screen(city)) tell(::source_literals::str_hurry_civil_disorder.ptr());
		return false;
	}
	if (resisting(city) > 0) {
		if (on_screen(city)) tell(::source_literals::str_hurry_resistance.ptr());
		return false;
	}
	city->get_order(&type, &id);
	if (type == City::improvement &&
	    !player(rules_state, city->owner)->improvement_is_plain(rules_state, id)) {
		if (!on_screen(city)) return false;
		city->get_order(&shown_type, &shown_id);
		name_order(rules_state, shown_type, shown_id);
		tell(::source_literals::str_hurry_cannot.ptr());
		return false;
	}
	// Asks the screen's player to pay `price`: true unless declined.
	const auto ask = [&](const char* key, int32_t price, civ3::game::PopupEnd end) {
		name_order(rules_state, city->order.type, city->order.id);
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		param(price);
		popup.text(key, static_cast<int32_t>(none), nullptr, 0);
		const bool yes = show(popup) != declined;
		popup.end(end);
		return yes;
	};
	switch (government(rules_state, city)->hurrying) {
	case Government::no_hurrying:
		if (on_screen(city)) tell(::source_literals::str_hurry_unavailable.ptr());
		return false;
	case Government::forced_labor: {
		const int32_t toward = shields();
		const int32_t left = city->order_cost(rules_state) - toward;
		int32_t n = 0;
		if (left >= 1) {
			n = citizens_for(rules_state, left, "city_can_hurry");
			if (city->shields_toward_order() == 0) n = n * 2;
			n = city->hurry_price(rules_state, n, price_citizens, reason);
		}
		if (n == 0) {
			if (on_screen(city)) tell(::source_literals::str_hurry_not_necessary.ptr());
			return false;
		}
		if (n > city->population.size / 2) {
			if (!on_screen(city)) return false;
			param(n);
			tell(::source_literals::str_hurry_not_enough_people.ptr());
			return false;
		}
		if (!on_screen(city)) return true;
		return ask(::source_literals::str_hurry_people.ptr(), n, civ3::game::PopupEnd::destroy);
	}
	case Government::paid: {
		const int32_t toward = shields();
		const int32_t left = city->order_cost(rules_state) - toward;
		int32_t gold = 0;
		if (left >= 1) {
			gold = rules_state.scenario.rules.shield_value_in_gold * left;
			if (city->shields_toward_order() == 0) gold = gold * 2;
			gold = city->hurry_price(rules_state, gold, price_gold, reason);
		}
		if (gold == 0) {
			if (on_screen(city)) tell(::source_literals::str_hurry_not_necessary.ptr());
			return false;
		}
		const int32_t treasury = civ3::player(rules_state, city->owner)->gold_rest + civ3::player(rules_state, city->owner)->gold_key;
		if (gold > treasury) {
			if (!on_screen(city)) return false;
			param(gold);
			form.text(::source_literals::str_hurry_not_enough_gold.ptr(), -1, nullptr, flags());
			show(form);
			return false;
		}
		if (!on_screen(city)) return true;
		return ask(::source_literals::str_hurry_gold.ptr(), gold, civ3::game::PopupEnd::destruct);
	}
	default: return false;
	}
}

// The rush paid, by the government's hurrying: in citizens (the AI's price
// by `reason`, city_hurry_price), unless they are more than half its size,
// which the screen's player is told; or in gold, the treasury no lower than
// 0 and split anew. Either way its status bit 4 is set, its shields become
// its order's cost, and the screen's player's map is redrawn. Citizens
// leave the city's turns of unhappiness from rushing a penalty each.
// get_order writes the order's id over the argument, as the original's.
void civ3::City::pay_hurry(civ3::GameState& rules_state, int32_t reason) {
	City* city = this;
	int32_t type_storage{};
	int32_t arg = reason;

	const int32_t hurrying = government(rules_state, city)->hurrying;
	if (hurrying != Government::forced_labor && hurrying != Government::paid) return;
	// The order's type into the local at `type_at` and its id into the
	// argument; the shields become its cost by its type (its id for a type
	// of no cost) or the order's cost, the lower.
	const auto finish = [&](uint32_t ) {
		city->status = city->status | hurried;
		city->get_order(&type_storage, &arg);
		const int32_t type = type_storage, id = arg;
		civ3::Player* owner = player(rules_state, city->owner);
		int32_t cost = id;
		if (type == City::nothing) cost = 0;
		else if (type == City::improvement) cost = owner->improvement_cost(rules_state, id, false);
		else if (type == City::unit) cost = owner->unit_cost(rules_state, id, false);
		city->shields = cost < city->order_cost(rules_state) ? cost : city->order_cost(rules_state);
	};
	if (hurrying == Government::forced_labor) {
		const int32_t cost = city->order_cost(rules_state);
		const int32_t left = cost - city->shields_toward_order();
		int32_t n = 0;
		if (left >= 1) {
			n = citizens_for(rules_state, left, "city_pay_hurry");
			if (city->shields_toward_order() == 0) n = n * 2;
			n = city->hurry_price(rules_state, n, price_citizens, reason);
		}
		if (n > city->population.size / 2) {
			if (!on_screen(city)) return;
			civ3::game::Popup form(civ3::game::PopupKind::shared);
			civ3::engine::text_param_int(0, n);
			const uint32_t flags = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? network_text : 0u;
			form.text(::source_literals::str_hurry_not_enough_people.ptr(), static_cast<int32_t>(none), nullptr, flags);
			form.show();
			return;
		}
		finish(4);
		city->rush_unhappy_turns = city->rush_unhappy_turns + rules_state.scenario.rules.hurry_turn_penalty * n;
		city->remove_population(rules_state, n, -1, true);
	} else {
		const int32_t toward = std::max<int32_t>(city->order_extra_shields() + city->shields, 0);
		const int32_t left = city->order_cost(rules_state) - toward;
		int32_t gold = 0;
		if (left >= 1) {
			gold = rules_state.scenario.rules.shield_value_in_gold * left;
			if (city->shields_toward_order() == 0) gold = gold * 2;
			gold = city->hurry_price(rules_state, gold, price_gold, reason);
		}
		finish(8);
		int32_t& key = civ3::player(rules_state, city->owner)->gold_key;
		int32_t& rest = civ3::player(rules_state, city->owner)->gold_rest;
		players::split_treasury(key, rest, rest + key - gold);
	}
	if (on_screen(city)) civ3::game::the_interface().redraw_map();
}

// The rush where the city can: sent to the other players in a network
// game, else paid (city_pay_hurry).
void civ3::City::hurry(civ3::GameState& rules_state, int32_t reason) {
	City* city = this;
	if (!city->can_hurry(rules_state, reason)) return;
	if (civ3::net::is_multiplayer())
		the_mp_object().MpObject::send_hurry(city->id, reason);
	else
		city->pay_hurry(rules_state, reason);
}

