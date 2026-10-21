// The scenario's DIFF records (docs/re/bic.md, "The other sections"): their
// reader (civ3/include/civ3/game/biq/reader.h), the same code in both
// releases. The section's reader is in civ3/game/biq/sections.cpp.

#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/reader.h"
#include "civ3/override.h"

// The name, then the rest as one group. Returns fseek's result.
CIV3_THISCALL(biq_difficulty_read, 1) {
	const civ3::biq::Difficulty r(c, c.ecx);
	const uint32_t f = A(0);
	const civ3::Holding esi(c, &rc::Cpu::esi, r.addr), edi(c, &rc::Cpu::edi, f);
	civ3::biq::RecordReader in(c, 8, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.field(r.name().addr, 0x40);
	in.group({{r.content_citizens().addr, 4}, {r.max_government_transition().addr, 4},
	          {r.ai_defensive_start_units().addr, 4}, {r.ai_offensive_start_units().addr, 4},
	          {r.extra_start_unit_1().addr, 4}, {r.extra_start_unit_2().addr, 4},
	          {r.additional_free_support().addr, 4}, {r.bonus_per_city().addr, 4},
	          {r.barbarian_attack_bonus().addr, 4}, {r.cost_factor().addr, 4}, {r.optimal_cities_percent().addr, 4},
	          {r.ai_trade_rate().addr, 4}, {r.corruption_percent().addr, 4}, {r.quelled_citizens().addr, 4}});
	return in.finish();
}
