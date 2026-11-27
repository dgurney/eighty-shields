// Espionage missions (ESPN records) run by a player's diplomat or spy object.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3 {

struct EspionageChoiceLayout {
	int32_t city;                      // 0x00, city id
	int32_t level;                     // 0x04, 0..2: 100%, 150%, or 200% cost
};
static_assert(offsetof(EspionageChoiceLayout, level) == 0x04);
static_assert(sizeof(EspionageChoiceLayout) == 0x08);

struct EspionageChoice : View<EspionageChoice, EspionageChoiceLayout> {
	using View::View;
	CIV3_FIELDS(city, level)
};

namespace espionage {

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

int32_t cost(Espionage e, int32_t mission, int32_t city);
// Choose cost/safety level (0..2, or -1 if cancelled) and write resulting cost and chance.
int32_t choose_level(Espionage e, int32_t mission, int32_t city, gaddr<int32_t> cost, gaddr<int32_t> chance, gaddr<EspionageChoice> choice);
void set_up(Espionage e, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost, int32_t mission);
void carry_out(Espionage e);

// Mission starters (return whether the mission proceeded).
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

// Mission outcomes invoked by carry_out.
void establish_embassy(Espionage e);
void investigate_city(Espionage e);
void steal_tech(Espionage e);
void steal_world_map(Espionage e);
void plant_spy(Espionage e);
void steal_plans(Espionage e);
void spread_propaganda(Espionage e);
void sabotage_production(Espionage e);
void expose_spy(Espionage e);

int32_t diplomat_can_act(Espionage e);
int32_t spy_can_act(Espionage e);
bool can_run(Espionage e, int32_t m, int32_t q);

} // namespace espionage

namespace players {

void choose_espionage(Player p, Espionage e, int32_t q);
bool establish_embassy(Player p, int32_t q);
void spy_caught(Player victim, int32_t spy, bool by_spy);

} // namespace players

} // namespace civ3
