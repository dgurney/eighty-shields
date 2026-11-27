// Espionage (civ3/game/espionage_missions.cpp, espionage_outcomes.cpp): the
// missions of the scenario's ESPN records, which a player's two espionage
// objects (the diplomat's and the spy's, Espionage in player.h) run against
// another player or a city of its.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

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
namespace mission {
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
} // namespace mission

// The cost of a mission against a city: by its ESPN record's base cost and
// the city or its owner, plus the distance from e's owner's nearest city by
// the city's level, scaled down by the city's citizens of e's owner's race.
// 0 for no city.
int32_t cost(Espionage e, int32_t mission, int32_t city);
// The level of cost and safety of a mission against a city: a person on
// the screen picks one from a popup, `choice` gives the screen's, an AI
// takes the middle one; the cost at that level and the chance (60 for a
// diplomat, 75 for a spy, with the level's) are written. -1 for a person
// who is not the screen's, or a choice cancelled.
int32_t choose_level(Espionage e, int32_t mission, int32_t city, gaddr<int32_t> cost, gaddr<int32_t> chance, gaddr<EspionageChoice> choice);
// The mission's record: the chance with its government's level of
// diplomats or spies, the city and its owner, the cost and the mission.
void set_up(Espionage e, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost, int32_t mission);
// The mission paid for ("NOTENOUGHGOLD" to a person on the screen who
// can't) and carried out.
void carry_out(Espionage e);
// A mission started against player `target`: the start of mission's own,
// which a person on the screen may answer with popups, and which an AI and
// the espionage screen (`choice`) go through too. Whether it went ahead.
bool start(Espionage e, int32_t mission, int32_t target, gaddr<EspionageChoice> choice);
bool start_embassy(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_investigation(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_tech_theft(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_map_theft(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_planting(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_plans_theft(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_propaganda(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_sabotage(Espionage e, int32_t target, gaddr<EspionageChoice> choice);
bool start_exposure(Espionage e, int32_t target, gaddr<EspionageChoice> choice);

// The missions' outcomes, which carry_out runs: each draws against the
// mission's chance, then most draw for the result or for the spy being
// exposed, and tell the two players.
void establish_embassy(Espionage e);
void investigate_city(Espionage e);
void steal_tech(Espionage e);
void steal_world_map(Espionage e);
void plant_spy(Espionage e);
void steal_plans(Espionage e);
void spread_propaganda(Espionage e);
void sabotage_production(Espionage e);
void expose_spy(Espionage e);
// The diplomat's and the spy's slot 0x14 (Espionage::can_act): 1 where
// it can act, else 0.
int32_t diplomat_can_act(Espionage e);
int32_t spy_can_act(Espionage e);
// Whether e may run mission m against player q (the espionage screen's
// buttons and the AI's choice).
bool can_run(Espionage e, int32_t m, int32_t q);

} // namespace espionage

namespace players {

// The AI's mission against player q with its espionage object e: a draw by
// its mood toward q chooses one, which runs where e's kind may perform it
// and q's government is not immune.
void choose_espionage(Player p, Espionage e, int32_t q);
// Its embassy with q (the embassy mission's, and the new game's set-up):
// the tiles around q's capital revealed to it. False without the capital.
bool establish_embassy(Player p, int32_t q);
// A spy of `spy`'s caught by it: its count of spies caught, the spy's spy
// in it lost (`by_spy`, a mission of the spy's kind), and an AI's war where
// its roll says.
void spy_caught(Player victim, int32_t spy, bool by_spy);

} // namespace players

} // namespace civ3

