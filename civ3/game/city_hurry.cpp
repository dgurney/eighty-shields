// A city's draft and hurry (civ3/include/civ3/game/city.h): whether it can
// draft a citizen and the draft itself, and the rush of its order, which
// asks the player first and pays in citizens or gold as the government's
// hurrying says.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/guest/frame.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/game_popup.h"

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
using civ3::Field;
using civ3::IdList;
using civ3::biq::Government;
using rc::Cpu;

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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }

int32_t race_of(const Cpu& c, const City& city) { return civ3::player(c, city.owner()).race(); }
Government government(const Cpu& c, const City& city) {
	return civ3::the_scenario(c).governments()[u32(
		civ3::player(c, city.owner()).government())];
}
bool on_screen(const Cpu& c, const City& city) {
	return int32_t{city.owner()} == civ3::the_main_screen(c).screen_player();
}

int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
// The citizens that `shields` take, rounded up.
int32_t citizens_for(Cpu& c, int32_t shields, const char* fn) {
	const int32_t per = civ3::the_scenario(c).rules().citizen_value_in_shields();
	const int32_t n = quotient(c, shields, per, fn);
	return times(n, per) < shields ? n + 1 : n;
}

int32_t resisting(Cpu&, const City& city) {
	const IdList zs = city.citizens();
	int32_t n = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z = civ3::find_citizen(zs, i);
		if (z && z.status()) ++n;
	}
	return n;
}

int32_t best_draftee(Cpu& c, uint32_t depth, const City& city) {
	return static_cast<int32_t>(city.best_defender_at(c, depth, 1, 0));
}

// The order's name as the hurry's messages' first text parameter: an
// improvement's or a unit type's, none for another type.
void name_order(Cpu& c, uint32_t depth, int32_t type, int32_t id) {
	civ3::gaddr<char> name = nullptr;
	if (type == City::improvement)
		name = civ3::the_scenario(c).buildings()[u32(id)].name().ptr();
	else if (type == City::unit)
		name = civ3::the_scenario(c).unit_types()[u32(id)].name().ptr();
	else
		return;
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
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
	const auto levels = civ3::the_scenario(c).rules().city_level_max_size();
	if (size <= levels[1] && size <= levels[0]) return false;
	const int32_t race = race_of(c, city);
	const IdList zs = city.citizens();
	int32_t ours = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z = civ3::find_citizen(zs, i);
		if (z && z.race() == race) ++ours;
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
	const Unit u = civ3::direct_at<civ3::players::spawn_unit>(c, depth + 4,
		player(c, city.owner()), type, int32_t{city.x()}, int32_t{city.y()},
		static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (!u) return false;
	u.experience() = 0;
	city.draft_count() = city.draft_count() + 1;
	city.draft_unhappy_turns() = plus(city.draft_unhappy_turns(), civ3::the_scenario(c).rules().draft_turn_penalty());
	direct_at<remove_population>(c, depth, city, 1, race_of(c, city), false);
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::the_city_form(c).as<civ3::Window>()))
		direct_at<ui::city_form_after_draft>(c, depth, the_city_form(c));
	return true;
}

// The AI's price of a rush: `n` (gold for kind 0, citizens for 1), as it
// is for a person's player and for less than 2 gold or 1 citizen; else
// scaled by `reason`'s factor (2 for 1, 1 for 2, 4 for 3 and 7, 5 for 4 and
// 5, 3 otherwise) over the game's difficulty plus 3, toward 0, but never
// above `n`, and at least a citizen of a positive `n`.
int32_t hurry_price(rc::Cpu& c, City city, int32_t n, int32_t kind, int32_t reason) {
	const int32_t id = civ3::player(c, city.owner()).id();
	if (the_game(c).human_players() & (1u << (u32(id) & 31))) return n;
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
	const int32_t scaled = quotient(c, times(factor, n), plus(the_game(c).difficulty(), 3), "city_hurry_price");
	if (scaled >= n) return n;
	if (scaled < 1 && kind == static_cast<int32_t>(price_citizens)) return n > 0 ? 1 : 0;
	return scaled;
}

// The citizens that rushing its order takes, the AI's price by `reason`
// (city_hurry_price): of the shields left, a citizen each
// citizen_value_in_shields of them, twice for an order with none yet. The
// cost of an order of no known type, which nothing sets, is `reason`, the
// original's slot there.
int32_t hurry_citizens(rc::Cpu& c, City city, int32_t reason) {
	constexpr uint32_t depth = 0x10;
	const int32_t type = city.order().type(), id = city.order().id();
	const Player owner = player(c, city.owner());
	int32_t cost = reason;
	if (type == City::nothing) cost = 0;
	else if (type == City::improvement) cost = civ3::direct_at<civ3::players::improvement_cost>(c,
		depth, owner, id, false);
	else if (type == City::unit) cost = civ3::direct_at<civ3::players::unit_cost>(c, depth,
		owner, id, false);
	const auto toward = [&] {
		return at_least_0(plus(city.order().type() == City::improvement ? city.extra_shields().get() : 0, city.shields()));
	};
	const int32_t left = minus(cost, toward());
	if (left < 1) return 0;
	int32_t n = citizens_for(c, left, "city_hurry_citizens");
	if (toward() == 0) n = times(n, 2);
	return direct_at<hurry_price>(c, depth, city, n, price_citizens, reason);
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

	civ3::storage_t<int32_t> id_storage{};
	civ3::storage_t<int32_t> type_storage{};
	const auto type = civ3::local_view<int32_t>(type_storage), id = civ3::local_view<int32_t>(id_storage);
	civ3::storage_t<int32_t> shown_id_storage{};
	civ3::storage_t<int32_t> shown_type_storage{};
	const auto shown_type = civ3::local_view<int32_t>(shown_type_storage), shown_id = civ3::local_view<int32_t>(shown_id_storage);
	civ3::storage_t<GamePopup> gold_popup_storage{};
	const GamePopup gold_popup = civ3::local_view<GamePopup>(gold_popup_storage);
	civ3::storage_t<GamePopup> people_popup_storage{};
	const GamePopup people_popup = civ3::local_view<GamePopup>(people_popup_storage);
	const Popup form(c, direct_at<ui::get_popup_form>(c, depth));
	const auto flags = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? network_text : 0u; };
	const auto show = [&](Popup popup) { return civ3::direct_at<civ3::ui::popup_show>(c,
		depth, popup, 0, 0); };
	// A message on the game's popup form.
	const auto tell_key = [&](gaddr<const char> key) {
		civ3::direct_at<civ3::ui::popup_set_text_key>(c, depth, form, civ3::script_path(c).ptr(), key,
			static_cast<int32_t>(none), nullptr, flags());
		show(form);
	};
	const auto tell = [&](gaddr<const char> key) {
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, form, civ3::script_path(c).ptr(), key,
			static_cast<int32_t>(none), nullptr, flags(), nullptr);
		show(form);
	};
	const auto param = [&](int32_t n) { civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, n); };
	const auto shields = [&] {
		return at_least_0(plus(direct_at<order_extra_shields>(c, depth, city), city.shields()));
	};
	if ((city.status() & City::civil_disorder) == City::civil_disorder) {
		if (on_screen(c, city)) tell_key(::source_literals::str_hurry_civil_disorder.ptr());
		return false;
	}
	if (resisting(c, city) > 0) {
		if (on_screen(c, city)) tell_key(::source_literals::str_hurry_resistance.ptr());
		return false;
	}
	direct_at<get_order>(c, depth, city, type.ptr(), id.ptr());
	if (type == City::improvement &&
	    !direct_at<players::improvement_is_plain>(c, depth, player(c, city.owner()), id)) {
		if (!on_screen(c, city)) return false;
		direct_at<get_order>(c, depth, city, shown_type.ptr(), shown_id.ptr());
		name_order(c, depth, shown_type, shown_id);
		tell_key(::source_literals::str_hurry_cannot.ptr());
		return false;
	}
	// Asks the screen's player to pay `price`: true unless declined.
	const auto ask = [&](GamePopup popup, gaddr<const char> key, int32_t price, auto destroy) {
		name_order(c, depth, city.order().type(), city.order().id());
		ui::construct_game_popup(c, depth, popup);
		param(price);
		popup.popup().set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, static_cast<int32_t>(none), 0, 0, 0);
		const bool yes = show(popup.as<Popup>()) != declined;
		destroy(popup);
		return yes;
	};
	switch (government(c, city).hurrying()) {
	case Government::no_hurrying:
		if (on_screen(c, city)) tell(::source_literals::str_hurry_unavailable.ptr());
		return false;
	case Government::forced_labor: {
		const int32_t toward = shields();
		const int32_t left = minus(direct_at<order_cost>(c, depth, city), toward);
		int32_t n = 0;
		if (left >= 1) {
			n = citizens_for(c, left, "city_can_hurry");
			if (direct_at<shields_toward_order>(c, depth, city) == 0) n = times(n, 2);
			n = direct_at<hurry_price>(c, depth, city, n, price_citizens, reason);
		}
		if (n == 0) {
			if (on_screen(c, city)) tell(::source_literals::str_hurry_not_necessary.ptr());
			return false;
		}
		if (n > city.population().size() / 2) {
			if (!on_screen(c, city)) return false;
			param(n);
			tell(::source_literals::str_hurry_not_enough_people.ptr());
			return false;
		}
		if (!on_screen(c, city)) return true;
		return ask(people_popup, ::source_literals::str_hurry_people.ptr(), n, [&](GamePopup p) { ui::destroy_game_popup(c, depth, p); });
	}
	case Government::paid: {
		const int32_t toward = shields();
		const int32_t left = minus(direct_at<order_cost>(c, depth, city), toward);
		int32_t gold = 0;
		if (left >= 1) {
			gold = times(civ3::the_scenario(c).rules().shield_value_in_gold(), left);
			if (direct_at<shields_toward_order>(c, depth, city) == 0) gold = times(gold, 2);
			gold = direct_at<hurry_price>(c, depth, city, gold, price_gold, reason);
		}
		if (gold == 0) {
			if (on_screen(c, city)) tell(::source_literals::str_hurry_not_necessary.ptr());
			return false;
		}
		const int32_t treasury = plus(civ3::player(c, city.owner()).gold_rest(),
		                              civ3::player(c, city.owner()).gold_key());
		if (gold > treasury) {
			if (!on_screen(c, city)) return false;
			param(gold);
			form.set_script_text_at(c, depth, civ3::script_path(c).ptr().as<const char>(), ::source_literals::str_hurry_not_enough_gold.ptr(), -1, 0, flags(), 0);
			show(form);
			return false;
		}
		if (!on_screen(c, city)) return true;
		constexpr ui::GamePopupInlines inlines{ui::Inline::once, ui::Inline::once, ui::Inline::once, ui::Inline::once,
		                                       ui::Inline::once};
		return ask(gold_popup, ::source_literals::str_hurry_gold.ptr(), gold, [&](GamePopup p) { ui::destruct_game_popup<inlines>(c, depth, p); });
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
void pay_hurry(rc::Cpu& c, City city, int32_t reason) {
	civ3::storage_t<int32_t> type_storage{};
	int32_t reason_slot_storage = reason;
	constexpr uint32_t depth = 0x18;

	const auto arg = civ3::local_view<int32_t>(reason_slot_storage);
	const int32_t hurrying = government(c, city).hurrying();
	if (hurrying != Government::forced_labor && hurrying != Government::paid) return;
	// The order's type into the local at `type_at` and its id into the
	// argument; the shields become its cost by its type (its id for a type
	// of no cost) or the order's cost, the lower.
	const auto finish = [&](uint32_t ) {
		city.status() = city.status() | hurried;
		direct_at<get_order>(c, depth, city, civ3::local_view<int32_t>(type_storage).ptr(), arg.ptr());
		const int32_t type = civ3::local_view<int32_t>(type_storage), id = arg;
		const civ3::Player owner = player(c, city.owner());
		int32_t cost = id;
		if (type == City::nothing) cost = 0;
		else if (type == City::improvement) cost = direct_at<players::improvement_cost>(c, depth, owner, id, false);
		else if (type == City::unit) cost = direct_at<players::unit_cost>(c, depth, owner, id, false);
		city.shields() = cost < direct_at<order_cost>(c, depth, city) ? cost : direct_at<order_cost>(c, depth, city);
	};
	if (hurrying == Government::forced_labor) {
		const int32_t cost = direct_at<order_cost>(c, depth, city);
		const int32_t left = minus(cost, direct_at<shields_toward_order>(c, depth, city));
		int32_t n = 0;
		if (left >= 1) {
			n = citizens_for(c, left, "city_pay_hurry");
			if (direct_at<shields_toward_order>(c, depth, city) == 0) n = times(n, 2);
			n = direct_at<hurry_price>(c, depth, city, n, price_citizens, reason);
		}
		if (n > city.population().size() / 2) {
			if (!on_screen(c, city)) return;
			const Popup form(c, direct_at<ui::get_popup_form>(c, depth));
			civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, n);
			const uint32_t flags = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? network_text : 0u;
			civ3::direct_at<civ3::ui::popup_set_text_key>(c, depth, form, civ3::script_path(c).ptr(),
				::source_literals::str_hurry_not_enough_people.ptr(), static_cast<int32_t>(none), nullptr, flags);
			civ3::direct_at<civ3::ui::popup_show>(c, depth, form, 0, 0);
			return;
		}
		finish(4);
		city.rush_unhappy_turns() = plus(city.rush_unhappy_turns(), times(civ3::the_scenario(c).rules().hurry_turn_penalty(), n));
		direct_at<remove_population>(c, depth, city, n, -1, true);
	} else {
		const int32_t toward = at_least_0(plus(direct_at<order_extra_shields>(c, depth, city), city.shields()));
		const int32_t left = minus(direct_at<order_cost>(c, depth, city), toward);
		int32_t gold = 0;
		if (left >= 1) {
			gold = times(civ3::the_scenario(c).rules().shield_value_in_gold(), left);
			if (direct_at<shields_toward_order>(c, depth, city) == 0) gold = times(gold, 2);
			gold = direct_at<hurry_price>(c, depth, city, gold, price_gold, reason);
		}
		finish(8);
		const Field<int32_t> key = civ3::player(c, city.owner()).gold_key();
		const Field<int32_t> rest = civ3::player(c, city.owner()).gold_rest();
		players::split_treasury(c, depth, key, rest, minus(plus(rest, key), gold));
	}
	if (on_screen(c, city)) civ3::the_animator(c).map_redraw() = 1;
}

// The rush where the city can: sent to the other players in a network
// game, else paid (city_pay_hurry).
void hurry(rc::Cpu& c, City city, int32_t reason) {
	constexpr uint32_t depth = 8;
	if (!direct_at<can_hurry>(c, depth, city, reason)) return;
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth))
		direct_at<net::send_hurry>(c, depth, the_mp_object(c), city.id(), reason);
	else
		direct_at<pay_hurry>(c, depth, city, reason);
}

} // namespace civ3::cities

CIV3_ADAPTER(city_can_draft, civ3::cities::can_draft);
CIV3_ADAPTER(city_draft, civ3::cities::draft);
CIV3_ADAPTER(city_hurry_price, civ3::cities::hurry_price);
CIV3_ADAPTER(city_hurry_citizens, civ3::cities::hurry_citizens);
CIV3_ADAPTER(city_can_hurry, civ3::cities::can_hurry);
CIV3_ADAPTER(city_pay_hurry, civ3::cities::pay_hurry);
CIV3_ADAPTER(city_hurry, civ3::cities::hurry);
