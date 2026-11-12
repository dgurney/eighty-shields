// The military advisor's screen (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/ui/advisor_military.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(int_vector_destruct);
CIV3_RECOMPILED(military_advisor_destruct);
CIV3_HAND_WRITTEN(surface_draw_text_rect_with_font);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t row_size = 0x1c;

// The strlen of what guest memory holds there.
uint32_t text_length(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

} // namespace

void advisor_say_snippet(rc::Cpu& c, AdvisorWords self, int32_t advisor, uint32_t snippet) {
	if (advisor == 6) return;
	const uint32_t text = self.addr + 0x108 + 0x100 * u32(advisor);
	rc::wr8(c.mem, text, 0);
	call(c, civ3_process_text_snippet, {snippet, text});
}

void military_advisor_lay_out_rows(rc::Cpu& c, uint32_t self) {
	const auto put = [&](uint32_t at, uint32_t v) { rc::wr32(c.mem, self + at, v); };
	for (uint32_t k = 0; k < 6; ++k) {
		const uint32_t y = 0x190 + 0x2d * k;
		for (const auto& [at, x] : {std::pair{0x6640u, 0x1e8u}, std::pair{0x8f68u, 0x3bfu}, std::pair{0xb890u, 0xbcu}, std::pair{0xe1b8u, 0x27fu}}) {
			put(at + 8 * k, x);
			put(at + 8 * k + 4, y);
		}
	}
	put(0xef90, 0x4a);
	put(0xef94, 0x162);
	put(0xef98, 0x4a);
	put(0xef9c, 0x280);
	put(0xfd48, 0x3cc);
	put(0xfd4c, 0x162);
	put(0xfd50, 0x3cc);
	put(0xfd54, 0x280);
}

bool military_unit_captured(rc::Cpu& c, uint32_t, int32_t p, Unit unit) {
	return unit.owner() == p && unit.race() != player(c, p).race();
}

void military_draw_text_in(rc::Cpu& c, uint32_t surface, uint32_t font, uint32_t text, uint32_t rect) {
	if (text) call_method(c, civ3_surface_draw_text_rect_with_font, surface, {font, text, rect, text_length(c, text)});
}

void unit_rows_clear(rc::Cpu& c, uint32_t rows) {
	const uint32_t first = rc::rd32(c.mem, rows + 4), end = rc::rd32(c.mem, rows + 8);
	for (uint32_t row = first; row != end; row += row_size) call_method(c, civ3_int_vector_destruct, row);
	rc::wr32(c.mem, rows + 8, first);
}

int32_t military_advisor_kind(rc::Cpu&, uint32_t) { return 2; }

bool military_advisor_closing(rc::Cpu& c, uint32_t self) { return rc::rd8(c.mem, self + 0x28d35) != 0; }

uint32_t military_advisor_delete(rc::Cpu& c, uint32_t self, int32_t flags) {
	call_method(c, civ3_military_advisor_destruct, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self));
	return self;
}

uint32_t military_advisor_surface_delete(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<military_advisor_delete>(c, surface - Form::surface_at, flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(advisor_say_snippet, civ3::ui::advisor_say_snippet);
CIV3_ADAPTER(military_advisor_lay_out_rows, civ3::ui::military_advisor_lay_out_rows);
CIV3_ADAPTER(military_unit_captured, civ3::ui::military_unit_captured);
CIV3_ADAPTER(military_draw_text_in, civ3::ui::military_draw_text_in);
CIV3_ADAPTER(unit_rows_clear, civ3::ui::unit_rows_clear);
CIV3_ADAPTER(military_advisor_kind, civ3::ui::military_advisor_kind);
CIV3_ADAPTER(military_advisor_closing, civ3::ui::military_advisor_closing);
CIV3_ADAPTER(military_advisor_delete, civ3::ui::military_advisor_delete);
CIV3_ADAPTER(military_advisor_surface_delete, civ3::ui::military_advisor_surface_delete);
