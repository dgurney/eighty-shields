// The advisors' words on their screens (advisor_advice's, civ3/ui/advisors.cpp):
// each advisor's next word by its count of words said, from the script's
// sections, with the parameters its screen's helpers set.

#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_culturaladvicearts, "CULTURALADVICEARTS");
CIV3_STRING(str_culturaladviceimprovement, "CULTURALADVICEIMPROVEMENT");
CIV3_STRING(str_culturaladviceopinion, "CULTURALADVICEOPINION");
CIV3_STRING(str_culturaladvicewonder, "CULTURALADVICEWONDER");
CIV3_STRING(str_domesticadviceanarchy, "DOMESTICADVICEANARCHY");
CIV3_STRING(str_domesticadvicecitysize, "DOMESTICADVICECITYSIZE");
CIV3_STRING(str_domesticadvicehappiness, "DOMESTICADVICEHAPPINESS");
CIV3_STRING(str_domesticadvicerank, "DOMESTICADVICERANK");
CIV3_STRING(str_militaryadvicebarbarians, "MILITARYADVICEBARBARIANS");
CIV3_STRING(str_militaryadvicemole, "MILITARYADVICEMOLE");
CIV3_STRING(str_militaryadvicerank_average, "MILITARYADVICERANK_AVERAGE");
CIV3_STRING(str_militaryadvicerank_strong, "MILITARYADVICERANK_STRONG");
CIV3_STRING(str_militaryadvicerank_weak, "MILITARYADVICERANK_WEAK");
CIV3_STRING(str_militaryadvicesupport_notenoughunits, "MILITARYADVICESUPPORT_NOTENOUGHUNITS");
CIV3_STRING(str_militaryadvicesupport_notenoughunits_bestunit, "MILITARYADVICESUPPORT_NOTENOUGHUNITS_BESTUNIT");
CIV3_STRING(str_militaryadvicesupport_too_costly, "MILITARYADVICESUPPORT_TOO_COSTLY");
CIV3_STRING(str_scienceadvicerank_average, "SCIENCEADVICERANK_AVERAGE");
CIV3_STRING(str_scienceadvicerank_average_funding, "SCIENCEADVICERANK_AVERAGE_FUNDING");
CIV3_STRING(str_scienceadvicerank_strong, "SCIENCEADVICERANK_STRONG");
CIV3_STRING(str_scienceadvicerank_strong_funding, "SCIENCEADVICERANK_STRONG_FUNDING");
CIV3_STRING(str_scienceadvicerank_weak, "SCIENCEADVICERANK_WEAK");
CIV3_STRING(str_scienceadvicerank_weak_funding, "SCIENCEADVICERANK_WEAK_FUNDING");
CIV3_STRING(str_scienceadvicetechrecommend, "SCIENCEADVICETECHRECOMMEND");
CIV3_STRING(str_tradeadviceacquiremore, "TRADEADVICEACQUIREMORE");
CIV3_STRING(str_tradeadviceembargo, "TRADEADVICEEMBARGO");
CIV3_STRING(str_tradeadvicemore, "TRADEADVICEMORE");
CIV3_STRING(str_tradeadviceroute, "TRADEADVICEROUTE");
CIV3_STRING(str_tradeadvicewehavenothing, "TRADEADVICEWEHAVENOTHING");

} // namespace source_literals
} // namespace

#include "civ3/ui/advisors.h"
#include "civ3/net/screen_views.h"

#include "civ3/game/game.h"
#include "civ3/game/scenario.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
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
// A section said, its lines' conditions walked; whether it opened.
bool say(rc::Cpu& c, gaddr<const char> name, gaddr<char> text) {
	civ3::storage_t<gaddr<char>> line_storage{};
	civ3::storage_t<int32_t> value_storage{};
	civ3::storage_t<int32_t> other_storage{};
	const Ptr<Field<char>> line = civ3::local_view<gaddr<char>>(line_storage);
	const Local<int32_t> value = civ3::local_view<int32_t>(value_storage), other = civ3::local_view<int32_t>(other_storage);
	return advisor_say_script(c, depth, name, text, line.ptr(), other.ptr(), value.ptr());
}

} // namespace

// The domestic advisor's word (0x004292f0), by its count: 0 the player's
// rank (DOMESTICADVICERANK), not where a city of the domestic advisor's
// list has its word; 1 that city's growth (DOMESTICADVICECITYSIZE); 2 a
// city's mood (DOMESTICADVICEHAPPINESS, its lines skipped as
// script_line_skip says); 3 the anarchy's turns left (DOMESTICADVICEANARCHY).
// Whether a word was said: the rank's where the section is missing too.
bool domestic_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text) {

	const Form domestic = civ3::net::screens::domestic_advisor(c);
	switch (self.said()[0]) {
	case 0:
		if (direct_at<domestic_advisor_city_advice>(c, depth, domestic)) return false;
		say(c, ::source_literals::str_domesticadvicerank.ptr(), text);
		return true;
	case 1: {
		const bool city = direct_at<domestic_advisor_city_advice>(c, depth, domestic);
		if (city) say(c, ::source_literals::str_domesticadvicecitysize.ptr(), text);
		return city;
	}
	case 2: {
		const bool city = direct_at<domestic_advisor_happiness_advice>(c, depth, domestic);
		if (city) advisor_say_skipping(c, depth, self.ptr(), ::source_literals::str_domesticadvicehappiness.ptr(), text);
		return city;
	}
	case 3: {
		const int32_t turns = player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())).anarchy_turns();
		if (turns < 1) return false;
		civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, turns);
		say(c, ::source_literals::str_domesticadviceanarchy.ptr(), text);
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
bool trade_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text) {

	const TradeAdvisor trade = the_trade_advisor(c);
	const auto word = [&](bool found, gaddr<const char> name) {
		if (found) say(c, name, text);
		return found;
	};
	switch (self.said()[1]) {
	case 1: return word(direct_at<trade_advisor_more_advice>(c, depth, trade), ::source_literals::str_tradeadvicemore.ptr());
	case 2: return word(direct_at<trade_advisor_route_advice>(c, depth, trade), ::source_literals::str_tradeadviceroute.ptr());
	case 3: return word(direct_at<trade_advisor_embargo_advice>(c, depth, trade), ::source_literals::str_tradeadviceembargo.ptr());
	case 4: return word(direct_at<trade_advisor_has_nothing>(c, depth, trade), ::source_literals::str_tradeadvicewehavenothing.ptr());
	case 5:
		advisor_say_skipping(c, depth, self.ptr(), ::source_literals::str_tradeadviceacquiremore.ptr(), text);
		return true;
	default: return false;
	}
}

// The cultural advisor's word (0x0042a200), by its count: 2 an
// improvement that gives culture (CULTURALADVICEIMPROVEMENT), 3 how a
// civilization's culture compares (CULTURALADVICEOPINION), 4 a wonder
// (CULTURALADVICEWONDER), each where its helper finds one; 5 always the
// arts (CULTURALADVICEARTS). Whether a word was said.
bool culture_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text) {

	const CultureAdvisor culture = the_culture_advisor(c);
	const auto word = [&](bool found, gaddr<const char> name) {
		if (found) say(c, name, text);
		return found;
	};
	switch (self.said()[4]) {
	case 2: return word(direct_at<culture_advisor_improvement_advice>(c, depth, culture), ::source_literals::str_culturaladviceimprovement.ptr());
	case 3: return word(direct_at<culture_advisor_opinion_advice>(c, depth, culture), ::source_literals::str_culturaladviceopinion.ptr());
	case 4: return word(direct_at<culture_advisor_wonder_advice>(c, depth, culture), ::source_literals::str_culturaladvicewonder.ptr());
	case 5:
		say(c, ::source_literals::str_culturaladvicearts.ptr(), text);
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
bool science_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text) {

	const auto me = [&] { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())); };
	const auto skipping = [&](gaddr<const char> name) {
		advisor_say_skipping(c, depth, self.ptr(), name, text);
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
		return skipping(behind < ahead    ? ::source_literals::str_scienceadvicerank_weak.ptr()
		                : ahead == behind ? ::source_literals::str_scienceadvicerank_average.ptr()
		                                  : ::source_literals::str_scienceadvicerank_strong.ptr());
	}
	case 1: {
		const int32_t rate = me().science_rate();
		return skipping(rate < 3   ? ::source_literals::str_scienceadvicerank_weak_funding.ptr()
		                : rate < 7 ? ::source_literals::str_scienceadvicerank_average_funding.ptr()
		                           : ::source_literals::str_scienceadvicerank_strong_funding.ptr());
	}
	case 2: {
		if (me().research() != -1) return false;
		const int32_t tech = direct_at<players::suggest_research>(c, depth, me(), 0u);
		if (tech == -1 || tech == static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).tech_count().get()))) return false;
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0,
			civ3::the_scenario(c).techs()[u32(tech)].name().ptr(), -1, -1);
		say(c, ::source_literals::str_scienceadvicetechrecommend.ptr(), text);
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
		return civ3::direct_at<civ3::clamp_int>(c, depth, most - u.damage(), 0, 9999);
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
bool military_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text) {
	civ3::storage_t<gaddr<char>> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	civ3::storage_t<int32_t> result_value_2{};
	const auto me = [&] { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())); };
	const MilitaryAdvisor military = the_military_advisor(c);
	const auto shown = [&] { return direct_at<military_advisor_shown_player>(c, depth, military); };
	const auto skipping = [&](gaddr<const char> name) {
		advisor_say_skipping(c, depth, self.ptr(), name, text);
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
			else if (u.owner() == civ3::the_main_screen(c).screen_player().get())
				mine = s32(u32(mine) + u32(military_weight(c, u)));
		}
		const auto four_fifths = [](int32_t v) { return s32(u32(v) * 4u) / 5; };
		return skipping(mine < four_fifths(theirs)   ? ::source_literals::str_militaryadvicerank_weak.ptr()
		                : theirs < four_fifths(mine) ? ::source_literals::str_militaryadvicerank_strong.ptr()
		                                             : ::source_literals::str_militaryadvicerank_average.ptr());
	}
	case 1: {
		const int32_t cities = me().city_count();
		if (direct_at<players::compute_income>(c, depth, me()) <= cities &&
		    direct_at<players::units_maintenance>(c, depth, me(), me().government()) > 0)
			return skipping(::source_literals::str_militaryadvicesupport_too_costly.ptr());
		const int32_t best = direct_at<players::best_unit>(c, depth, me());
		if (best == -1) return skipping(::source_literals::str_militaryadvicesupport_notenoughunits.ptr());
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0,
			the_scenario(c).unit_types()[u32(best)].name().ptr(), -1, -1);
		return skipping(::source_literals::str_militaryadvicesupport_notenoughunits_bestunit.ptr());
	}
	case 2: {
		// The tribe, which the city's search writes 4 below the entry esp.
		civ3::storage_t<int32_t> tribe_index_storage{};
		const Local<int32_t> tribe_index = civ3::local_view<int32_t>(tribe_index_storage);
		const City city = direct_at<players::city_for_message>(c, 0x18, me(), -1, tribe_index.ptr());
		if (!city) return false;
		// A tribe's name is a city name of the barbarians' civilization.
		const biq::CityName tribe = the_scenario(c).civilizations()[0].city_names()[u32(tribe_index.get())];
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, tribe.text().ptr(), -1, -1);
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, city.name().ptr(),
			-1, -1);
		return skipping(::source_literals::str_militaryadvicebarbarians.ptr());
	}
	case 3: {
		const Espionage spy = me().espionage()[1];
		if (!spy.can_run_mission(c)) return false;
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
		advisor_say_script(c, 0x28, ::source_literals::str_militaryadvicemole.ptr(), text,
		                   civ3::local_view<gaddr<char>>(result_storage).ptr(), civ3::local_view<int32_t>(result_value).ptr(),
		                   civ3::local_view<int32_t>(result_value_2).ptr());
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
