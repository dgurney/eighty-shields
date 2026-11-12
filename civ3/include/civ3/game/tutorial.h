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
	uint8_t pad0[0x5c - 0x1d];
	int32_t disorder_lessons;          // 0x005c, the times its lesson of disorder was given
	uint8_t pad1[0x2784 - 0x60];
	uint32_t texts[4];                 // 0x2784, operator new's blocks of the four texts, or null
};
static_assert(offsetof(TutorialLayout, on) == 0x1c);
static_assert(offsetof(TutorialLayout, disorder_lessons) == 0x5c);
static_assert(offsetof(TutorialLayout, texts) == 0x2784);

struct Tutorial : View<Tutorial, TutorialLayout> {
	using View::View;
	CIV3_FIELDS(io, on, disorder_lessons, texts)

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

} // namespace tutorial
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::tutorial::unload, tutorial_unload);
CIV3_NATIVE(thiscall, civ3::tutorial::set_on, tutorial_set_on);
CIV3_NATIVE(thiscall, civ3::tutorial::disorder_lesson, tutorial_disorder_lesson);
