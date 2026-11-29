// Science advisor screen paging slots.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/controls.h"

namespace civ3 {

struct ScienceAdvisorLayout {
	static constexpr bool partial = true;

	embed<Advisor> advisor;
	FixedString<0x104> player_texts[14]; // 0x05b8
	FixedString<0x104> arrow_texts[4]; // 0x13f0, text and tooltip per arrow
	embed<Button> arrows[2];           // 0x1800, next and back
	gaddr<DrawingFont> font;           // 0x25a8
	gaddr<DrawingFont> small_font;     // 0x25ac
	gaddr<DrawingFont> bold_font;      // 0x25b0
	uint32_t colors[6];                // 0x25b4
	int32_t arrow_places[4];           // 0x25cc, x and y per arrow
	int16_t first;                     // 0x25dc, first visible player
	int16_t count;                     // 0x25de
	int32_t players[16];               // 0x25e0, -1 when empty
};
struct ScienceAdvisor : View<ScienceAdvisor, ScienceAdvisorLayout> {
	using View::View;
	Form form() const { return advisor().form(); }
	CIV3_FIELDS(advisor, player_texts, arrow_texts, arrows, font, small_font, bold_font, colors, arrow_places, first, count,
	            players)

	Button next_arrow() const { return arrows()[0]; }
	Button back_arrow() const { return arrows()[1]; }
};

namespace ui {

void science_advisor_click(Advisor self, int32_t x, int32_t y);
int32_t science_advisor_key(ScienceAdvisor self, int32_t character, int32_t key);
void science_advisor_button(ScienceAdvisor self, int32_t id);
void science_advisor_reset(ScienceAdvisor self);
ScienceAdvisor science_advisor_construct(ScienceAdvisor self);
void science_advisor_destruct(ScienceAdvisor self);
ScienceAdvisor science_advisor_delete(ScienceAdvisor self, uint32_t flags);
ScienceAdvisor science_advisor_surface_delete(Surface surface, uint32_t flags);
void science_advisor_draw(ScienceAdvisor self);

} // namespace ui
} // namespace civ3

