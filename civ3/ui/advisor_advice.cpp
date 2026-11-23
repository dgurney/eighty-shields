// The advisors' words on their screens (advisor_advice's, civ3/ui/advisors.cpp):
// each advisor's next word by its count of words said, from the script's
// sections, with the parameters its screen's helpers set.

#include "civ3/ui/advisors.h"

#include "civ3/game/game.h"
#include "civ3/game/scenario.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(clamp_int);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The frame of the words' functions: the line's parse position and
// advisors_evaluate's two results, below the entry esp; the calls go
// below them.
constexpr uint32_t depth = 0xc;
struct Frame {
	uint32_t line_at, value_at, other_at;
};
Frame frame(const rc::Cpu& c) { return {c.esp - 0xc, c.esp - 8, c.esp - 4}; }

// A section said, its lines' conditions walked; whether it opened.
bool say(rc::Cpu& c, const Frame& f, uint32_t name, uint32_t text) {
	return advisor_say_script(c, depth, name, text, f.line_at, f.other_at, f.value_at);
}

} // namespace

// The domestic advisor's word (0x004292f0), by its count: 0 the player's
// rank (DOMESTICADVICERANK), not where a city of the domestic advisor's
// list has its word; 1 that city's growth (DOMESTICADVICECITYSIZE); 2 a
// city's mood (DOMESTICADVICEHAPPINESS, its lines skipped as
// script_line_skip says); 3 the anarchy's turns left (DOMESTICADVICEANARCHY).
// Whether a word was said: the rank's where the section is missing too.
bool domestic_advisor_advice(rc::Cpu& c, AdvisorWords self, uint32_t text) {
	const Frame f = frame(c);
	const Form domestic(c, globals::domestic_advisor);
	switch (self.said()[0]) {
	case 0:
		if (direct_at<domestic_advisor_city_advice>(c, depth, domestic)) return false;
		say(c, f, globals::str_domesticadvicerank, text);
		return true;
	case 1: {
		const bool city = direct_at<domestic_advisor_city_advice>(c, depth, domestic);
		if (city) say(c, f, globals::str_domesticadvicecitysize, text);
		return city;
	}
	case 2: {
		const bool city = direct_at<domestic_advisor_happiness_advice>(c, depth, domestic);
		if (city) advisor_say_skipping(c, depth, self.addr, globals::str_domesticadvicehappiness, text);
		return city;
	}
	case 3: {
		const int32_t turns = player(c, rc::rd32(c.mem, globals::screen_player)).anarchy_turns();
		if (turns < 1) return false;
		call_at(c, depth, civ3_text_param_int, {0, u32(turns)});
		say(c, f, globals::str_domesticadviceanarchy, text);
		return true;
	}
	default: return false;
	}
}

// The trade advisor's word (0x004295f0), by its count: 1 a good the
// player has none of to spare (TRADEADVICEMORE), 2 a civilization to make
// a route to (TRADEADVICEROUTE), 3 one to ask for an embargo
// (TRADEADVICEEMBARGO), 4 that the player has no goods
// (TRADEADVICEWEHAVENOTHING), each where its helper finds one; 5 always
// TRADEADVICEACQUIREMORE, its lines skipped as script_line_skip says.
// Whether a word was said.
bool trade_advisor_advice(rc::Cpu& c, AdvisorWords self, uint32_t text) {
	const Frame f = frame(c);
	const uint32_t trade = globals::trade_advisor;
	const auto word = [&](bool found, uint32_t name) {
		if (found) say(c, f, name, text);
		return found;
	};
	switch (self.said()[1]) {
	case 1: return word(direct_at<trade_advisor_more_advice>(c, depth, trade), globals::str_tradeadvicemore);
	case 2: return word(direct_at<trade_advisor_route_advice>(c, depth, trade), globals::str_tradeadviceroute);
	case 3: return word(direct_at<trade_advisor_embargo_advice>(c, depth, trade), globals::str_tradeadviceembargo);
	case 4: return word(direct_at<trade_advisor_has_nothing>(c, depth, trade), globals::str_tradeadvicewehavenothing);
	case 5:
		advisor_say_skipping(c, depth, self.addr, globals::str_tradeadviceacquiremore, text);
		return true;
	default: return false;
	}
}

// The cultural advisor's word (0x0042a200), by its count: 2 an
// improvement that gives culture (CULTURALADVICEIMPROVEMENT), 3 how a
// civilization's culture compares (CULTURALADVICEOPINION), 4 a wonder
// (CULTURALADVICEWONDER), each where its helper finds one; 5 always the
// arts (CULTURALADVICEARTS). Whether a word was said.
bool culture_advisor_advice(rc::Cpu& c, AdvisorWords self, uint32_t text) {
	const Frame f = frame(c);
	const uint32_t culture = globals::culture_advisor;
	const auto word = [&](bool found, uint32_t name) {
		if (found) say(c, f, name, text);
		return found;
	};
	switch (self.said()[4]) {
	case 2: return word(direct_at<culture_advisor_improvement_advice>(c, depth, culture), globals::str_culturaladviceimprovement);
	case 3: return word(direct_at<culture_advisor_opinion_advice>(c, depth, culture), globals::str_culturaladviceopinion);
	case 4: return word(direct_at<culture_advisor_wonder_advice>(c, depth, culture), globals::str_culturaladvicewonder);
	case 5:
		say(c, f, globals::str_culturaladvicearts, text);
		return true;
	default: return false;
	}
}

// The science advisor's word (0x0042a4f0), by its count: 0 the player's
// rank in techs among the civilizations in the game it has met (the
// player itself among them), the more ahead of it than not
// SCIENCEADVICERANK_WEAK, as many AVERAGE, fewer STRONG; 1 its science
// rate, below 3 WEAK_FUNDING, below 7 AVERAGE_FUNDING, else
// STRONG_FUNDING, each with its lines skipped as script_line_skip says;
// 2 where it researches nothing, the tech it would choose
// (SCIENCEADVICETECHRECOMMEND), where that is a tech. Whether a word was
// said: the ranks' where their section is missing too.
bool science_advisor_advice(rc::Cpu& c, AdvisorWords self, uint32_t text) {
	const Frame f = frame(c);
	const auto me = [&] { return player(c, rc::rd32(c.mem, globals::screen_player)); };
	const auto skipping = [&](uint32_t name) {
		advisor_say_skipping(c, depth, self.addr, name, text);
		return true;
	};
	switch (self.said()[5]) {
	case 0: {
		int32_t ahead = 0, behind = 0;
		for (uint32_t p = 1; p < 32; ++p) {
			const Player them = player(c, p);
			if (!(the_game(c).player_bits() & (1u << (u32(them.id()) & 31)))) continue;
			if (!(me().contact()[p] & Player::has_contact)) continue;
			if (me().tech_count() < them.tech_count()) ++ahead;
			else ++behind;
		}
		return skipping(behind < ahead    ? globals::str_scienceadvicerank_weak
		                : ahead == behind ? globals::str_scienceadvicerank_average
		                                  : globals::str_scienceadvicerank_strong);
	}
	case 1: {
		const int32_t rate = me().science_rate();
		return skipping(rate < 3   ? globals::str_scienceadvicerank_weak_funding
		                : rate < 7 ? globals::str_scienceadvicerank_average_funding
		                           : globals::str_scienceadvicerank_strong_funding);
	}
	case 2: {
		if (me().research() != -1) return false;
		const int32_t tech = direct_at<players::suggest_research>(c, depth, me(), 0u);
		if (tech == -1 || tech == static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_tech_count))) return false;
		call_at(c, depth, civ3_text_param_string,
		        {0, rc::rd32(c.mem, globals::scenario_techs) + 4 + u32(tech) * 0x74, ~0u, ~0u});
		say(c, f, globals::str_scienceadvicetechrecommend, text);
		return true;
	}
	default: return false;
	}
}

namespace {
// A unit's weight in the military advisor's rank: its attack by its hit
// points left, thrice, its type's bombard strength, and twice its defence
// with its fortification's bonus by its hit points left.
int32_t military_weight(rc::Cpu& c, Unit u) {
	const auto left = [&] {
		const int32_t most = direct_at<units::max_hit_points>(c, depth, u);
		return static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(most - u.damage()), 0, 9999}));
	};
	const int32_t attack_hp = left(), defence_hp = left();
	const int32_t bonus = direct_at<units::fortification_bonus>(c, depth, u);
	const int32_t defence = direct_at<units::defence_strength>(c, depth, u);
	const int32_t bombard = the_scenario(c).unit_types()[u32(u.type())].bombard_strength();
	const int32_t attack = direct_at<units::attack_strength>(c, depth, u);
	// The products and sums wrap, as the original's imul and add do.
	const int32_t fortified = s32((u32(bonus) + 100u) * u32(defence) * u32(defence_hp)) / 100;
	return s32(u32(attack) * u32(attack_hp) * 3u + u32(bombard) + u32(fortified) * 2u);
}
} // namespace

// The military advisor's word (0x00429970), by its count, each section's
// lines skipped as script_line_skip says but the last's:
// 0 the player's military against the civilization the screen shows, which
//   must be in the game and not the barbarians: MILITARYADVICERANK_WEAK
//   under four fifths of it, STRONG over five fourths, else AVERAGE;
// 1 its units' support: TOO_COSTLY where its income is within its cities
//   and its units cost upkeep, else NOTENOUGHUNITS, with its best unit
//   where it has one;
// 2 a barbarian tribe's city (MILITARYADVICEBARBARIANS);
// 3 where its spy can act, the spy's kind may plant a spy (ESPN record 4),
//   and a civilization in the game it has met has a capital and none of
//   its spies (MILITARYADVICEMOLE).
// Whether a word was said: where its section is missing too.
bool military_advisor_advice(rc::Cpu& c, AdvisorWords self, uint32_t text) {
	const auto me = [&] { return player(c, rc::rd32(c.mem, globals::screen_player)); };
	const uint32_t military = globals::military_advisor;
	const auto shown = [&] { return direct_at<military_advisor_shown_player>(c, depth, military); };
	const auto skipping = [&](uint32_t name) {
		advisor_say_skipping(c, depth, self.addr, name, text);
		return true;
	};
	switch (self.said()[2]) {
	case 0: {
		if (!player(c, u32(shown())).id()) return false;
		if (!(the_game(c).player_bits() & (1u << (u32(player(c, u32(shown())).id()) & 31)))) return false;
		int32_t mine = 0, theirs = 0;
		const IdList units = the_unit_list(c);
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u) continue;
			if (u.owner() == shown()) theirs = s32(u32(theirs) + u32(military_weight(c, u)));
			else if (u.owner() == static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)))
				mine = s32(u32(mine) + u32(military_weight(c, u)));
		}
		const auto four_fifths = [](int32_t v) { return s32(u32(v) * 4u) / 5; };
		return skipping(mine < four_fifths(theirs)   ? globals::str_militaryadvicerank_weak
		                : theirs < four_fifths(mine) ? globals::str_militaryadvicerank_strong
		                                             : globals::str_militaryadvicerank_average);
	}
	case 1: {
		const int32_t cities = me().city_count();
		if (direct_at<players::compute_income>(c, depth, me()) <= cities &&
		    direct_at<players::units_maintenance>(c, depth, me(), me().government()) > 0)
			return skipping(globals::str_militaryadvicesupport_too_costly);
		const int32_t best = direct_at<players::best_unit>(c, depth, me());
		if (best == -1) return skipping(globals::str_militaryadvicesupport_notenoughunits);
		call_at(c, depth, civ3_text_param_string, {0, the_scenario(c).unit_types()[u32(best)].name().addr, ~0u, ~0u});
		return skipping(globals::str_militaryadvicesupport_notenoughunits_bestunit);
	}
	case 2: {
		// The tribe, which the city's search writes 4 below the entry esp.
		const uint32_t tribe_at = c.esp - 4;
		const City city = direct_at<players::city_for_message>(c, 0x18, me(), -1, gaddr<int32_t>(tribe_at));
		if (!city) return false;
		// A tribe's name is a city name of the barbarians' civilization.
		const uint32_t tribe = the_scenario(c).civilizations()[0].city_names()[rc::rd32(c.mem, tribe_at)].addr;
		call_at(c, depth, civ3_text_param_string, {0, tribe, ~0u, ~0u});
		call_at(c, depth, civ3_text_param_string, {1, city.addr + u32(offsetof(CityLayout, name)), ~0u, ~0u});
		return skipping(globals::str_militaryadvicebarbarians);
	}
	case 3: {
		const Espionage spy = me().espionage()[1];
		if (!static_cast<uint8_t>(call_virtual(c, spy.addr, 0x14))) return false;
		// The ESPN record of the spy's planting (4): whether the spy's kind performs it.
		if (!(the_scenario(c).espionage()[4].performed_by() & spy.kind())) return false;
		uint32_t p = 1;
		for (; p < 32; ++p) {
			const Player them = player(c, p);
			if (!(the_game(c).player_bits() & (1u << (u32(them.id()) & 31)))) continue;
			if (!(me().contact()[p] & Player::has_contact)) continue;
			if (me().spy()[p]) continue;
			if (them.capital() != -1) break;
		}
		if (p == 32) return false;
		// The line's parse position and advisors_evaluate's results, deeper
		// in this frame than the other words'.
		advisor_say_script(c, 0x28, globals::str_militaryadvicemole, text, c.esp - 8, c.esp - 0x10, c.esp - 0xc);
		return true;
	}
	default: return false;
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(domestic_advisor_advice, civ3::ui::domestic_advisor_advice);
CIV3_ADAPTER(trade_advisor_advice, civ3::ui::trade_advisor_advice);
CIV3_ADAPTER(culture_advisor_advice, civ3::ui::culture_advisor_advice);
CIV3_ADAPTER(science_advisor_advice, civ3::ui::science_advisor_advice);
CIV3_ADAPTER(military_advisor_advice, civ3::ui::military_advisor_advice);
