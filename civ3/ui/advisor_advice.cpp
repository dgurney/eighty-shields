// The advisors' words on their screens (advisor_advice's, civ3/ui/advisors.cpp):
// each advisor's next word by its count of words said, from the script's
// sections, with the parameters its screen's helpers set.

#include "civ3/ui/advisors.h"

#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/controls.h"

CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(text_param_string);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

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

} // namespace civ3::ui

CIV3_ADAPTER(domestic_advisor_advice, civ3::ui::domestic_advisor_advice);
CIV3_ADAPTER(trade_advisor_advice, civ3::ui::trade_advisor_advice);
CIV3_ADAPTER(culture_advisor_advice, civ3::ui::culture_advisor_advice);
CIV3_ADAPTER(science_advisor_advice, civ3::ui::science_advisor_advice);
