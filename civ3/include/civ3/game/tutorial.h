// The tutorial: a static object whose DataIO record (TUTR) a saved game
// holds after the history's, and four texts of text\tutorial.txt that it
// loads while it runs (tutorial_load, 0x005b0b50). Declared as far as the
// save's body reads and writes it.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

struct TutorialLayout {
	static constexpr bool partial = true;

	embed<DataIO> io;                  // 0x0000, "TUTR"
	uint8_t on;                        // 0x001c, it runs, its texts loaded (the globals tutorial_enabled and achievements_on)
	uint8_t pad0[0x2784 - 0x1d];
	uint32_t texts[4];                 // 0x2784, operator new's blocks of the four texts, or null
};
static_assert(offsetof(TutorialLayout, on) == 0x1c);
static_assert(offsetof(TutorialLayout, texts) == 0x2784);

struct Tutorial : View<Tutorial, TutorialLayout> {
	using View::View;
	CIV3_FIELDS(io, on, texts)
};

inline Tutorial the_tutorial(const rc::Cpu& c) { return {c, globals::tutorial}; }

namespace tutorial {

// Where it runs: its texts freed (null after) and it stopped, as
// main_menu_reset_tutorial(0) inlines it; nothing where it does not.
void unload(rc::Cpu& c, Tutorial self);

} // namespace tutorial
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::tutorial::unload, tutorial_unload);
