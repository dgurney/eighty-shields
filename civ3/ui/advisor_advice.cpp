// The advisors' words on their screens (advisor_advice's, civ3/ui/advisors.cpp):
// each advisor's next word by its count of words said, from the script's
// sections, with the parameters its screen's helpers set.

#include "civ3/ui/advisors.h"

#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/advisor_domestic.h"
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

} // namespace civ3::ui

CIV3_ADAPTER(domestic_advisor_advice, civ3::ui::domestic_advisor_advice);
