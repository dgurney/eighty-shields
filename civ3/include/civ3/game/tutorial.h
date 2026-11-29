// The tutorial: a static object whose DataIO record (TUTR) a saved game
// holds after the history's, and four texts of text\tutorial.txt that it
// loads while it runs (tutorial_load, 0x005b0b50). The original object also
// holds, from 0x78 to 0x2784, its lessons' popup and what the city screen's
// lessons point at, which neither the save nor the value hash reads: the
// interface keeps them (civ3/include/civ3/ui/tutorial_popup.h).
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct TutorialLayout {
	static constexpr bool partial = true;

	embed<DataIO> io;                  // 0x0000, "TUTR"
	uint8_t on;                        // 0x001c, it runs, its texts loaded (the global tutorial_on)
	uint8_t city_lessons_given;        // 0x001d, set by the city screen's lessons
	uint8_t pad0[0x20 - 0x1e];
	// The times each lesson was given, by its index in tutorial_keys
	// (Tutorial::Lesson).
	int32_t given[22];                 // 0x0020
	gaddr<char> texts[4];              // 0x2784 in the original, operator new's blocks of the four texts, or null
};
struct Tutorial : View<Tutorial, TutorialLayout> {
	using View::View;
	CIV3_FIELDS(io, on, city_lessons_given, given, texts)
	CIV3_SAVE_FIELDS((on, 0x1c, 0x1), (city_lessons_given, 0x1d, 0x1), (given, 0x20, 0x58))

	// The lessons, by their keys' order in tutorial_keys (text\tutorial.txt's
	// TUT_ entries): the first message, the five of a good city site, the
	// first move, irrigation, mines, roads, a strategic resource, a strategic
	// luxury, connecting cities, the first military unit, one city, civil
	// disorder, ships, air units, and the city screen's four.
	enum Lesson : int32_t {
		first_message = 0, good_city_site = 1, first_move = 6, irrigate = 7, mine = 8, road = 9,
		strategic_resource = 10, strategic_luxury = 11, connect_cities = 12, first_military_unit = 13,
		one_city = 14, civil_disorder = 15, ship = 16, air_unit = 17, first_city_management = 18,
		production_button = 19, shields = 20, citizens = 21,
	};
};

inline constexpr SavedRange<Tutorial> tutorial_block = CIV3_SAVED(Tutorial, on, given);

CIV3_GLOBAL(the_tutorial, tutorial, Tutorial);
CIV3_GLOBAL_ALIAS(achievement_city_tries, tutorial, the_tutorial().native().given[5]);
CIV3_GLOBAL_ALIAS(tutorial_on, tutorial, the_tutorial().native().on);

namespace tutorial {

// Where it runs: its texts freed (null after) and it stopped, as
// set_on(false) does; nothing where it does not.
void unload(Tutorial self);

// (0x005b0b50) Its texts loaded where it does not run yet: the four lines
// after text\tutorial.txt's #VARIABLES (as the scenario's folders resolve
// the name), each in a block of its own, and it running; 1 where the file
// or the key is missing, which leaves it as it was, else 0.
uint32_t load(Tutorial self);

// It started (its texts loaded, load's result) where it does not
// run yet, or stopped (unload), as the preferences' check box and the
// game's start and load ask (0x005b0b00); 0 but for the load.
uint32_t set_on(Tutorial self, bool on);

// Its lesson of a city in disorder (0x005b1830, civ3/game/city_disorder.cpp).
bool disorder_lesson(Tutorial self, City city);

// The lessons of the selected unit and their helpers
// (civ3/game/tutorial_lessons.cpp).
void show_lesson(Tutorial self, gaddr<const char> lesson_key, uint32_t flags);
void unit_lessons(Tutorial self);
bool city_site_lesson(Tutorial self, Unit u);
bool irrigate_lesson(Tutorial self, Unit u);
bool mine_lesson(Tutorial self, Unit u);
bool road_lesson(Tutorial self, Unit u);
bool luxury_lesson(Tutorial self, Unit u);
bool one_city_lesson(Tutorial self, Unit u);
int32_t unit_type_needing(Tutorial unread, int32_t resource);
int32_t city_site_kind(Tutorial self, gaddr<int32_t> site, gaddr<int32_t> other);
int32_t strategic_resource_near(Tutorial unread, Unit u);
int32_t luxury_near(Tutorial unread, Unit u);

} // namespace tutorial
} // namespace civ3

