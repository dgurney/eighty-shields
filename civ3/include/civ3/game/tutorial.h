// The tutorial: a static object whose DataIO record (TUTR) a saved game
// holds after the history's, and four texts of text\tutorial.txt that it
// loads while it runs (tutorial_load, 0x005b0b50). Declared as far as the
// save's body reads and writes it.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/ui/popup.h"
#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/popup.h"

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
	uint8_t lesson_state[0xc4 - 0x78];
	// Set while the lesson of the production button, the shields or the
	// citizens shows [guess: what the city screen highlights].
	uint32_t showing[3];               // 0x00c4
	embed<GamePopup> lesson_popup;    // 0x00d0, its lessons' popup (tutorial_construct, 0x005b05d0)
	gaddr<char> texts[4];              // 0x2784, operator new's blocks of the four texts, or null
};
// Original TutorialLayout.on = 0x1c.
// Original TutorialLayout.city_lessons_given = 0x1d.
// Original TutorialLayout.given = 0x20.
// Original TutorialLayout.showing = 0xc4.
// Original TutorialLayout.lesson_popup = 0xd0.
// Original TutorialLayout.texts = 0x2784.
struct Tutorial : View<Tutorial, TutorialLayout> {
	using View::View;
	CIV3_FIELDS(io, on, city_lessons_given, given, lesson_state, showing, lesson_popup, texts)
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
	// Its popup (a Popup), which its lessons show.
	static constexpr uint32_t popup_at = offsetof(TutorialLayout, lesson_popup);
};

inline constexpr SavedRange<Tutorial> tutorial_block = CIV3_SAVED(Tutorial, on, given);

CIV3_GLOBAL(the_tutorial, tutorial, Tutorial);
CIV3_GLOBAL_ALIAS(achievement_city_tries, tutorial, the_tutorial(GlobalMemory{}).native().given[5]);
CIV3_GLOBAL_ALIAS(tutorial_on, tutorial, the_tutorial(::civ3::GlobalMemory{}).native().on);

namespace tutorial {

// Where it runs: its texts freed (null after) and it stopped, as
// set_on(false) does; nothing where it does not.
void unload(rc::Cpu& c, Tutorial self);

// (0x005b0b50) Its texts loaded where it does not run yet: the four lines
// after text\tutorial.txt's #VARIABLES (as the scenario's folders resolve
// the name), each in a block of its own, and it running; 1 where the file
// or the key is missing, which leaves it as it was, else 0.
uint32_t load(rc::Cpu& c, Tutorial self);

// It started (its texts loaded, load's result) where it does not
// run yet, or stopped (unload), as the preferences' check box and the
// game's start and load ask (0x005b0b00); 0 but for the load.
uint32_t set_on(rc::Cpu& c, Tutorial self, bool on);

// Its lesson of a city in disorder (0x005b1830, civ3/game/city_disorder.cpp).
bool disorder_lesson(rc::Cpu& c, Tutorial self, City city);

// The city screen's lessons, the first time it shows (0x005b18c0,
// civ3/game/city_disorder.cpp): whether it was the first time.
bool city_screen_lessons(rc::Cpu& c, Tutorial self);

// The lessons of the selected unit and their helpers, the popup's slots and
// the pointers at the city screen (civ3/game/tutorial_lessons.cpp).
void show_lesson(rc::Cpu& c, Tutorial self, gaddr<const char> lesson_key, uint32_t flags);
void key_check(rc::Cpu& c, Tutorial self);
void unit_lessons(rc::Cpu& c, Tutorial self);
bool city_site_lesson(rc::Cpu& c, Tutorial self, Unit u);
bool irrigate_lesson(rc::Cpu& c, Tutorial self, Unit u);
bool mine_lesson(rc::Cpu& c, Tutorial self, Unit u);
bool road_lesson(rc::Cpu& c, Tutorial self, Unit u);
bool luxury_lesson(rc::Cpu& c, Tutorial self, Unit u);
bool one_city_lesson(rc::Cpu& c, Tutorial self, Unit u);
void draw_pointer(rc::Cpu& c, Tutorial self, int32_t x1, int32_t y1, int32_t x2, int32_t y2, Window window, Clip box);
int32_t unit_type_needing(rc::Cpu& c, Tutorial unread, int32_t resource);
int32_t city_site_kind(rc::Cpu& c, Tutorial self, gaddr<int32_t> site, gaddr<int32_t> other);
int32_t strategic_resource_near(rc::Cpu& c, Tutorial unread, Unit u);
int32_t luxury_near(rc::Cpu& c, Tutorial unread, Unit u);
void popup_close(rc::Cpu& c, Window popup);
void popup_paint(rc::Cpu& c, Popup popup);
GamePopup popup_part_delete(rc::Cpu& c, Surface part, uint32_t flags);

} // namespace tutorial
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::tutorial::unload, tutorial_unload);
CIV3_NATIVE(thiscall, civ3::tutorial::set_on, tutorial_set_on);
CIV3_NATIVE(thiscall, civ3::tutorial::load, tutorial_load);
CIV3_NATIVE(thiscall, civ3::tutorial::disorder_lesson, tutorial_disorder_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::city_screen_lessons, tutorial_city_screen_lessons);
CIV3_NATIVE(thiscall, civ3::tutorial::show_lesson, tutorial_show_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::key_check, tutorial_key_check);
CIV3_NATIVE(thiscall, civ3::tutorial::unit_lessons, tutorial_unit_lessons);
CIV3_NATIVE(thiscall, civ3::tutorial::city_site_lesson, tutorial_city_site_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::irrigate_lesson, tutorial_irrigate_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::mine_lesson, tutorial_mine_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::road_lesson, tutorial_road_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::luxury_lesson, tutorial_luxury_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::one_city_lesson, tutorial_one_city_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::draw_pointer, tutorial_draw_pointer);
CIV3_NATIVE(thiscall, civ3::tutorial::unit_type_needing, tutorial_unit_type_needing);
CIV3_NATIVE(thiscall, civ3::tutorial::city_site_kind, tutorial_city_site_kind);
CIV3_NATIVE(thiscall, civ3::tutorial::strategic_resource_near, tutorial_strategic_resource_near);
CIV3_NATIVE(thiscall, civ3::tutorial::luxury_near, tutorial_luxury_near);
CIV3_NATIVE(thiscall, civ3::tutorial::popup_close, tutorial_popup_close);
CIV3_NATIVE(thiscall, civ3::tutorial::popup_paint, tutorial_popup_paint);
CIV3_NATIVE(thiscall, civ3::tutorial::popup_part_delete, tutorial_popup_part_delete);
