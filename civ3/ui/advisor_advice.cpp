// The advisors' words on their screens (advisor_advice's, civ3/ui/advisors.cpp):
// each advisor's next word by its count of words said, from the script's
// sections, with the parameters its screen's helpers set.

#include "civ3/ui/advisors.h"

#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/controls.h"

CIV3_RECOMPILED(text_param_int);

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

} // namespace civ3::ui

CIV3_ADAPTER(domestic_advisor_advice, civ3::ui::domestic_advisor_advice);
CIV3_ADAPTER(trade_advisor_advice, civ3::ui::trade_advisor_advice);
CIV3_ADAPTER(culture_advisor_advice, civ3::ui::culture_advisor_advice);
