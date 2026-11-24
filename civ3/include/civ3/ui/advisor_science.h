// The science advisor's own slots: the pages of other players it turns.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/controls.h"

namespace civ3 {

// The class, as far as these slots read it, flat from the form: its arrows,
// their tooltips' texts, and what its reset leaves.
struct ScienceAdvisorLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	uint8_t pad0[0x05b8 - 0x0574];
	char player_texts[14][0x104];      // 0x05b8
	char arrow_texts[4][0x104];        // 0x13f0, each arrow's text and tooltip
	embed<Button> arrows[2];           // 0x1800, next and back
	uint32_t font;                     // 0x25a8
	uint32_t small_font;               // 0x25ac
	uint32_t bold_font;                // 0x25b0
	uint32_t colors[6];                // 0x25b4
	int32_t arrow_places[4];           // 0x25cc, each arrow's x and y
	int16_t first;                     // 0x25dc, the first player shown
	int16_t count;                     // 0x25de, of the players listed
	int32_t players[16];               // 0x25e0, -1 when empty
};
static_assert(offsetof(ScienceAdvisorLayout, player_texts) == 0x05b8);
static_assert(offsetof(ScienceAdvisorLayout, arrows) == 0x1800);
static_assert(offsetof(ScienceAdvisorLayout, players) == 0x25e0);
static_assert(offsetof(ScienceAdvisorLayout, arrow_texts) == 0x13f0);
static_assert(offsetof(ScienceAdvisorLayout, font) == 0x25a8);
static_assert(offsetof(ScienceAdvisorLayout, colors) == 0x25b4);
static_assert(offsetof(ScienceAdvisorLayout, arrow_places) == 0x25cc);
static_assert(offsetof(ScienceAdvisorLayout, first) == 0x25dc);
static_assert(offsetof(ScienceAdvisorLayout, count) == 0x25de);

struct ScienceAdvisor : View<ScienceAdvisor, ScienceAdvisorLayout> {
	using View::View;
	CIV3_FIELDS(form, player_texts, arrow_texts, arrows, font, small_font, bold_font, colors, arrow_places, first, count,
	            players)

	Button next_arrow() const { return arrows()[0]; }
	Button back_arrow() const { return arrows()[1]; }
};

namespace ui {

// A click on it (slot 0x74), the base class's.
void science_advisor_click(rc::Cpu& c, Advisor self, int32_t x, int32_t y);

// A key (slot 0x8c): the arrow keys and the keypad's turn the page where its
// arrow shows. Whether it was one of them.
int32_t science_advisor_key(rc::Cpu& c, ScienceAdvisor self, int32_t character, int32_t key);

// An arrow clicked (slot 0xd4): 0 the next page, 1 the one before.
void science_advisor_button(rc::Cpu& c, ScienceAdvisor self, int32_t id);

// Made anew (slot 0x184): the fade cleared, its fonts and colours, and its
// arrows made.
void science_advisor_reset(rc::Cpu& c, ScienceAdvisor self);

// Its constructor and destructor.
ScienceAdvisor science_advisor_construct(rc::Cpu& c, ScienceAdvisor self);
void science_advisor_destruct(rc::Cpu& c, ScienceAdvisor self);
// The deleting destructor (slot 0) and its thunk for the form's surface.
ScienceAdvisor science_advisor_delete(rc::Cpu& c, ScienceAdvisor self, uint32_t flags);
ScienceAdvisor science_advisor_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags);

// Drawn (slot 0x58): the form cleared, the columns' lines, and the word box.
void science_advisor_draw(rc::Cpu& c, ScienceAdvisor self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::science_advisor_click, science_advisor_click);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_key, science_advisor_key);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_button, science_advisor_button);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_reset, science_advisor_reset);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_construct, science_advisor_construct);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_destruct, science_advisor_destruct);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_delete, science_advisor_delete);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_surface_delete, science_advisor_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_draw, science_advisor_draw);
