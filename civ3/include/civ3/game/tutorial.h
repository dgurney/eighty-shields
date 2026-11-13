// The tutorial: a static object whose DataIO record (TUTR) a saved game
// holds after the history's, and four texts of text\tutorial.txt that it
// loads while it runs (tutorial_load, 0x005b0b50). Declared as far as the
// save's body reads and writes it.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

struct TutorialLayout {
	static constexpr bool partial = true;

	embed<DataIO> io;                  // 0x0000, "TUTR"
	uint8_t on;                        // 0x001c, it runs, its texts loaded (the global tutorial_on)
	uint8_t city_lessons_given;        // 0x001d, set by the city screen's lessons
	uint8_t pad0[0x5c - 0x1e];
	int32_t disorder_lessons;          // 0x005c, the times its lesson of disorder was given
	uint8_t pad1[0x68 - 0x60];
	// The times the city screen's four lessons were given: managing the
	// first city, its production button, its shields and its citizens.
	int32_t city_lessons[4];           // 0x0068
	uint8_t pad2[0xc4 - 0x78];
	// Set while the lesson of the production button, the shields or the
	// citizens shows [guess: what the city screen highlights].
	uint32_t showing[3];               // 0x00c4
	uint8_t pad3[0x2784 - 0xd0];
	uint32_t texts[4];                 // 0x2784, operator new's blocks of the four texts, or null
};
static_assert(offsetof(TutorialLayout, on) == 0x1c);
static_assert(offsetof(TutorialLayout, city_lessons_given) == 0x1d);
static_assert(offsetof(TutorialLayout, disorder_lessons) == 0x5c);
static_assert(offsetof(TutorialLayout, city_lessons) == 0x68);
static_assert(offsetof(TutorialLayout, showing) == 0xc4);
static_assert(offsetof(TutorialLayout, texts) == 0x2784);

struct Tutorial : View<Tutorial, TutorialLayout> {
	using View::View;
	CIV3_FIELDS(io, on, city_lessons_given, disorder_lessons, city_lessons, showing, texts)

	// Its popup (a Popup), which its lessons show.
	static constexpr uint32_t popup_at = 0xd0;
};

inline Tutorial the_tutorial(const rc::Cpu& c) { return {c, globals::tutorial}; }

namespace tutorial {

// Where it runs: its texts freed (null after) and it stopped, as
// set_on(false) does; nothing where it does not.
void unload(rc::Cpu& c, Tutorial self);

// It started (its texts loaded, tutorial_load's result) where it does not
// run yet, or stopped (unload), as the preferences' check box and the
// game's start and load ask (0x005b0b00); 0 but for the load.
uint32_t set_on(rc::Cpu& c, Tutorial self, bool on);

// Its lesson of a city in disorder (0x005b1830, civ3/game/city_disorder.cpp).
bool disorder_lesson(rc::Cpu& c, Tutorial self, City city);

// The city screen's lessons, the first time it shows (0x005b18c0,
// civ3/game/city_disorder.cpp): whether it was the first time.
bool city_screen_lessons(rc::Cpu& c, Tutorial self);

} // namespace tutorial
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::tutorial::unload, tutorial_unload);
CIV3_NATIVE(thiscall, civ3::tutorial::set_on, tutorial_set_on);
CIV3_NATIVE(thiscall, civ3::tutorial::disorder_lesson, tutorial_disorder_lesson);
CIV3_NATIVE(thiscall, civ3::tutorial::city_screen_lessons, tutorial_city_screen_lessons);
