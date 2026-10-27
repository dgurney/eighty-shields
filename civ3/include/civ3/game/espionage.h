// Espionage (civ3/game/espionage_missions.cpp, docs/re/espionage.md): the missions of
// the scenario's ESPN records, which a player's two espionage objects (the
// diplomat's and the spy's, Espionage in player.h) run against another
// player or a city of its.
#pragma once

#include "civ3/game/player.h"
#include "civ3/native.h"

namespace civ3 {

// What the espionage screen chose for a mission it starts: a target city
// (the starts that take one read it), and the level of cost and safety.
struct EspionageChoiceLayout {
	int32_t city;                      // 0x00, an id
	int32_t level;                     // 0x04, 0 to 2: 100, 150 or 200 percent of the cost
};
static_assert(offsetof(EspionageChoiceLayout, level) == 0x04);
static_assert(sizeof(EspionageChoiceLayout) == 0x08);

struct EspionageChoice : View<EspionageChoice, EspionageChoiceLayout> {
	using View::View;
	CIV3_FIELDS(city, level)
};

namespace espionage {

// The missions, in the order of their ESPN records.
enum Mission : int32_t {
	establish_embassy = 0,
	investigate_city = 1,
	steal_tech = 2,
	steal_world_map = 3,
	plant_spy = 4,
	steal_plans = 5,
	propaganda = 6,
	sabotage_production = 7,
	expose_spy = 8,
};

// The cost of a mission against a city: by its ESPN record's base cost and
// the city or its owner, plus the distance from e's owner's nearest city by
// the city's level, scaled down by the city's citizens of e's owner's race.
// 0 for no city.
int32_t cost(rc::Cpu& c, Espionage e, int32_t mission, int32_t city);
// The level of cost and safety of a mission against a city: a person on
// the screen picks one from a popup, `choice` gives the screen's, an AI
// takes the middle one; the cost at that level and the chance (60 for a
// diplomat, 75 for a spy, with the level's) are written. -1 for a person
// who is not the screen's, or a choice cancelled.
int32_t choose_level(rc::Cpu& c, Espionage e, int32_t mission, int32_t city, gaddr<int32_t> cost,
                     gaddr<int32_t> chance, gaddr<EspionageChoice> choice);
// The mission's record: the chance with its government's level of
// diplomats or spies, the city and its owner, the cost and the mission.
void set_up(rc::Cpu& c, Espionage e, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost, int32_t mission);
// The mission paid for ("NOTENOUGHGOLD" to a person on the screen who
// can't) and carried out.
void carry_out(rc::Cpu& c, Espionage e);
// A mission started against player `target`: the start of mission's own,
// which a person on the screen may answer with popups, and which an AI and
// the espionage screen (`choice`) go through too. Whether it went ahead.
bool start(rc::Cpu& c, Espionage e, int32_t mission, int32_t target, gaddr<EspionageChoice> choice);
bool start_embassy(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_investigation(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_tech_theft(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_map_theft(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_planting(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_plans_theft(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_propaganda(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_sabotage(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_exposure(rc::Cpu& c, Espionage e, int32_t target, gaddr<EspionageChoice> choice);

} // namespace espionage

namespace players {

// The AI's mission against player q with its espionage object e: a draw by
// its mood toward q chooses one, which runs where e's kind may perform it
// and q's government is not immune.
void choose_espionage(rc::Cpu& c, Player p, Espionage e, int32_t q);

} // namespace players

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::espionage::cost, espionage_cost);
CIV3_NATIVE(thiscall, civ3::espionage::choose_level, espionage_choose_level);
CIV3_NATIVE(thiscall, civ3::espionage::set_up, espionage_set_up);
CIV3_NATIVE(thiscall, civ3::espionage::carry_out, espionage_carry_out);
CIV3_NATIVE(thiscall, civ3::espionage::start, espionage_start);
CIV3_NATIVE(thiscall, civ3::espionage::start_embassy, espionage_start_embassy);
CIV3_NATIVE(thiscall, civ3::espionage::start_investigation, espionage_start_investigation);
CIV3_NATIVE(thiscall, civ3::espionage::start_tech_theft, espionage_start_tech_theft);
CIV3_NATIVE(thiscall, civ3::espionage::start_map_theft, espionage_start_map_theft);
CIV3_NATIVE(thiscall, civ3::espionage::start_planting, espionage_start_planting);
CIV3_NATIVE(thiscall, civ3::espionage::start_plans_theft, espionage_start_plans_theft);
CIV3_NATIVE(thiscall, civ3::espionage::start_propaganda, espionage_start_propaganda);
CIV3_NATIVE(thiscall, civ3::espionage::start_sabotage, espionage_start_sabotage);
CIV3_NATIVE(thiscall, civ3::espionage::start_exposure, espionage_start_exposure);
CIV3_NATIVE(thiscall, civ3::players::choose_espionage, player_choose_espionage);
