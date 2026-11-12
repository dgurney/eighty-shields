// A city's draft and hurry (civ3/include/civ3/game/city.h): whether it can
// draft a citizen and the draft itself, and the rush of its order, which
// asks the player first and pays in citizens or gold as the government's
// hurrying says.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_set_text_key);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(window_shown);
CIV3_RECOMPILED(player_spawn_unit);
CIV3_RECOMPILED(city_hurry_price);
CIV3_RECOMPILED(city_pay_hurry);
CIV3_RECOMPILED(mp_send_hurry);

namespace {

using civ3::City;
using civ3::Citizen;
using civ3::Field;
using civ3::IdList;
using civ3::biq::Government;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The tech flag that allows the draft [what: not known], and the flag of a
// popup's text in a network game [guess: not modal].
constexpr uint32_t allows_draft = 0x10, network_text = 0x4000;
// What city_hurry_price prices: gold or citizens.
constexpr uint32_t price_gold = 0, price_citizens = 1;
// popup_show's answer to the question of the rush's price that declines it.
constexpr int32_t declined = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }

template <class T> Field<T> of(const Cpu& c, uint32_t global, int32_t player) {
	return {c.mem, global + u32(player) * player_size};
}
int32_t race_of(const Cpu& c, const City& city) { return of<int32_t>(c, civ3::globals::players_race, city.owner()); }
Government government(const Cpu& c, const City& city) {
	return civ3::Ptr<Government>(c.mem, civ3::globals::scenario_governments)[u32(
		of<int32_t>(c, civ3::globals::players_government, city.owner()))];
}
bool on_screen(const Cpu& c, const City& city) {
	return int32_t{city.owner()} == Field<int32_t>(c.mem, civ3::globals::screen_player);
}
int32_t rule(const Cpu& c, uint32_t global) { return Field<int32_t>(c.mem, global); }

int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
// The citizens that `shields` take, rounded up.
int32_t citizens_for(Cpu& c, int32_t shields, const char* fn) {
	const int32_t per = rule(c, civ3::globals::scenario_citizen_value_in_shields);
	const int32_t n = quotient(c, shields, per, fn);
	return times(n, per) < shields ? n + 1 : n;
}

int32_t resisting(Cpu& c, const City& city) {
	const IdList zs = city.citizens();
	int32_t n = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const uint32_t z = zs.object(i);
		if (z && Citizen(c, z).status()) ++n;
	}
	return n;
}

int32_t best_draftee(Cpu& c, uint32_t depth, const City& city) {
	return static_cast<int32_t>(civ3::virtual_at(c, depth, city.addr, City::best_defender, {1, 0}));
}

// The order's name as the hurry's messages' first text parameter: an
// improvement's or a unit type's, none for another type.
void name_order(Cpu& c, uint32_t depth, int32_t type, int32_t id) {
	uint32_t name = 0;
	if (type == City::improvement)
		name = civ3::Ptr<civ3::biq::Building>(c.mem, civ3::globals::scenario_buildings)[u32(id)].name().addr;
	else if (type == City::unit)
		name = civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(id)].name().addr;
	else
		return;
	civ3::call_at(c, depth, civ3_text_param_string, {0, name, none, none});
}

} // namespace

namespace civ3::cities {

// Not in disorder, with no citizen resisting, a tech of the draft's flag
// known, past a town's size, with a citizen of the owner's race and a
// draftable unit it can build; `citizen` (or none) of the owner's race; the
// government's draft limit above the citizens drafted.
bool can_draft(rc::Cpu& c, City city, Citizen citizen) {
	constexpr uint32_t depth = 0x14;
	if ((city.status() & City::civil_disorder) == City::civil_disorder) return false;
	if (resisting(c, city) != 0) return false;
	if (!direct_at<players::knows_tech_with_flags>(c, depth, player(c, city.owner()), allows_draft)) return false;
	const int32_t size = city.population().size();
	const Field<int32_t> levels(c.mem, globals::scenario_city_level_max_size);
	if (size <= Field<int32_t>(c.mem, levels.addr + 4) && size <= levels) return false;
	const int32_t race = race_of(c, city);
	const IdList zs = city.citizens();
	int32_t ours = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const uint32_t z = zs.object(i);
		if (z && Citizen(c, z).race() == race) ++ours;
	}
	if (ours <= 0) return false;
	if (best_draftee(c, depth, city) == -1) return false;
	if (citizen && citizen.race() != race_of(c, city)) return false;
	const int32_t limit = government(c, city).draft_limit();
	return limit != 0 && city.draft_count() < limit;
}

// A conscript of the best draftable type made on the city, a citizen of the
// owner's race taken for it, the draft counted and its unhappiness added.
bool draft(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 8;
	if (!direct_at<can_draft>(c, depth, city, Citizen(c, 0))) return false;
	const int32_t type = best_draftee(c, depth, city);
	if (type == -1) return false;
	const Unit u{c.mem, method_at(c, depth + 4, civ3_player_spawn_unit, player(c, city.owner()).addr,
	                              {u32(type), u32(int32_t{city.x()}), u32(int32_t{city.y()}), none, none, 0, 0, none})};
	if (!u) return false;
	u.experience() = 0;
	city.draft_count() = city.draft_count() + 1;
	city.draft_unhappy_turns() = plus(city.draft_unhappy_turns(), rule(c, globals::scenario_draft_turn_penalty));
	direct_at<remove_population>(c, depth, city, 1, race_of(c, city), false);
	if (method_at(c, depth, civ3_window_shown, globals::city_form))
		direct_at<ui::city_form_after_draft>(c, depth, CityForm(c, globals::city_form));
	return true;
}

// The citizens that rushing its order takes, the AI's price by `reason`
// (city_hurry_price): of the shields left, a citizen each
// citizen_value_in_shields of them, twice for an order with none yet. The
// cost of an order of no known type, which nothing sets, is `reason`, the
// original's slot there.
int32_t hurry_citizens(rc::Cpu& c, City city, int32_t reason) {
	constexpr uint32_t depth = 0x10;
	const int32_t type = city.order().type(), id = city.order().id();
	const uint32_t owner = player(c, city.owner()).addr;
	int32_t cost = reason;
	if (type == City::nothing) cost = 0;
	else if (type == City::improvement) cost = static_cast<int32_t>(method_at(c, depth, civ3_player_improvement_cost, owner, {u32(id), 0}));
	else if (type == City::unit) cost = static_cast<int32_t>(method_at(c, depth, civ3_player_unit_cost, owner, {u32(id), 0}));
	const auto toward = [&] {
		return at_least_0(plus(city.order().type() == City::improvement ? city.extra_shields().get() : 0, city.shields()));
	};
	const int32_t left = minus(cost, toward());
	if (left < 1) return 0;
	int32_t n = citizens_for(c, left, "city_hurry_citizens");
	if (toward() == 0) n = times(n, 2);
	return static_cast<int32_t>(method_at(c, depth, civ3_city_hurry_price, city.addr, {u32(n), price_citizens, u32(reason)}));
}

// Whether the city can rush its order, and for the screen's player whether
// it will: not in disorder, with no citizen resisting, and no improvement
// that is not plain (a wonder [likely]); then by the government's hurrying,
// a price of the shields left (twice for an order with none yet, the AI's
// by `reason`: city_hurry_price) that the city's half size or the treasury
// covers. The screen's player is told why not, or asked to pay. Its two
// questions are game popups on its frame, as the original's.
bool can_hurry(rc::Cpu& c, City city, int32_t reason) {
	constexpr uint32_t depth = 0x4d98;
	const uint32_t entry = c.esp;
	const gaddr<int32_t> type(entry - 0x4d78), id(entry - 0x4d7c), shown_type(entry - 0x4d80), shown_id(entry - 0x4d84);
	const uint32_t gold_popup = entry - 0x4d74, people_popup = entry - 0x26c0;
	const uint32_t form = direct_at<ui::get_popup_form>(c, depth).addr;
	const auto flags = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) ? network_text : 0u; };
	const auto show = [&](uint32_t popup) { return static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0})); };
	// A message on the game's popup form.
	const auto tell_key = [&](uint32_t key) {
		method_at(c, depth, civ3_popup_set_text_key, form, {globals::script_path, key, none, 0, flags()});
		show(form);
	};
	const auto tell = [&](uint32_t key) {
		method_at(c, depth, civ3_popup_form_set_text, form, {globals::script_path, key, none, 0, flags(), 0});
		show(form);
	};
	const auto param = [&](int32_t n) { call_at(c, depth, civ3_text_param_int, {0, u32(n)}); };
	const auto shields = [&] {
		return at_least_0(plus(direct_at<order_extra_shields>(c, depth, city), city.shields()));
	};
	if ((city.status() & City::civil_disorder) == City::civil_disorder) {
		if (on_screen(c, city)) tell_key(globals::str_hurry_civil_disorder);
		return false;
	}
	if (resisting(c, city) > 0) {
		if (on_screen(c, city)) tell_key(globals::str_hurry_resistance);
		return false;
	}
	direct_at<get_order>(c, depth, city, type, id);
	if (Field<int32_t>(c.mem, type.addr) == City::improvement &&
	    !direct_at<players::improvement_is_plain>(c, depth, player(c, city.owner()), Field<int32_t>(c.mem, id.addr))) {
		if (!on_screen(c, city)) return false;
		direct_at<get_order>(c, depth, city, shown_type, shown_id);
		name_order(c, depth, Field<int32_t>(c.mem, shown_type.addr), Field<int32_t>(c.mem, shown_id.addr));
		tell_key(globals::str_hurry_cannot);
		return false;
	}
	// Asks the screen's player to pay `price`: true unless declined.
	const auto ask = [&](uint32_t popup, uint32_t key, int32_t price, auto destroy) {
		name_order(c, depth, city.order().type(), city.order().id());
		ui::construct_game_popup(c, depth, GamePopup(c, popup));
		param(price);
		virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, key, none, 0, 0, 0});
		const bool yes = show(popup) != declined;
		destroy(GamePopup(c, popup));
		return yes;
	};
	switch (government(c, city).hurrying()) {
	case Government::no_hurrying:
		if (on_screen(c, city)) tell(globals::str_hurry_unavailable);
		return false;
	case Government::forced_labor: {
		const int32_t toward = shields();
		const int32_t left = minus(direct_at<order_cost>(c, depth, city), toward);
		int32_t n = 0;
		if (left >= 1) {
			n = citizens_for(c, left, "city_can_hurry");
			if (direct_at<shields_toward_order>(c, depth, city) == 0) n = times(n, 2);
			n = static_cast<int32_t>(method_at(c, depth, civ3_city_hurry_price, city.addr, {u32(n), price_citizens, u32(reason)}));
		}
		if (n == 0) {
			if (on_screen(c, city)) tell(globals::str_hurry_not_necessary);
			return false;
		}
		if (n > city.population().size() / 2) {
			if (!on_screen(c, city)) return false;
			param(n);
			tell(globals::str_hurry_not_enough_people);
			return false;
		}
		if (!on_screen(c, city)) return true;
		return ask(people_popup, globals::str_hurry_people, n, [&](GamePopup p) { ui::destroy_game_popup(c, depth, p); });
	}
	case Government::paid: {
		const int32_t toward = shields();
		const int32_t left = minus(direct_at<order_cost>(c, depth, city), toward);
		int32_t gold = 0;
		if (left >= 1) {
			gold = times(rule(c, globals::scenario_shield_value_in_gold), left);
			if (direct_at<shields_toward_order>(c, depth, city) == 0) gold = times(gold, 2);
			gold = static_cast<int32_t>(method_at(c, depth, civ3_city_hurry_price, city.addr, {u32(gold), price_gold, u32(reason)}));
		}
		if (gold == 0) {
			if (on_screen(c, city)) tell(globals::str_hurry_not_necessary);
			return false;
		}
		const int32_t treasury = plus(of<int32_t>(c, globals::players_gold_rest, city.owner()),
		                              of<int32_t>(c, globals::players_gold_key, city.owner()));
		if (gold > treasury) {
			if (!on_screen(c, city)) return false;
			param(gold);
			virtual_at(c, depth, form, Popup::text_slot, {globals::script_path, globals::str_hurry_not_enough_gold, none, 0, flags(), 0});
			show(form);
			return false;
		}
		if (!on_screen(c, city)) return true;
		constexpr ui::GamePopupInlines inlines{ui::Inline::once, ui::Inline::once, ui::Inline::once, ui::Inline::once,
		                                       ui::Inline::once};
		return ask(gold_popup, globals::str_hurry_gold, gold, [&](GamePopup p) { ui::destruct_game_popup<inlines>(c, depth, p); });
	}
	default: return false;
	}
}

// The rush where the city can: sent to the other players in a network
// game, else paid (city_pay_hurry).
void hurry(rc::Cpu& c, City city, int32_t reason) {
	constexpr uint32_t depth = 8;
	if (!direct_at<can_hurry>(c, depth, city, reason)) return;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
		method_at(c, depth, civ3_mp_send_hurry, globals::mp_object, {u32(city.id()), u32(reason)});
	else
		method_at(c, depth, civ3_city_pay_hurry, city.addr, {u32(reason)});
}

} // namespace civ3::cities

CIV3_ADAPTER(city_can_draft, civ3::cities::can_draft);
CIV3_ADAPTER(city_draft, civ3::cities::draft);
CIV3_ADAPTER(city_hurry_citizens, civ3::cities::hurry_citizens);
CIV3_ADAPTER(city_can_hurry, civ3::cities::can_hurry);
CIV3_ADAPTER(city_hurry, civ3::cities::hurry);
