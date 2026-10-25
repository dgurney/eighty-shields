// The scenario's DIFF records (docs/re/bic.md, "The other sections"): their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h), the
// same code in both releases. The section's reader is in civ3/game/biq/sections.cpp.

#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/override.h"

// The name, then the rest as one group. Returns fseek's result.
CIV3_THISCALL(biq_difficulty_read, 1) {
	const civ3::biq::Difficulty r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f, r.unread().addr);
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

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::difficulty::write(rc::Cpu& c, Difficulty r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.content_citizens(), r.max_government_transition(), r.ai_defensive_start_units(),
	         r.ai_offensive_start_units(), r.extra_start_unit_1(), r.extra_start_unit_2(),
	         r.additional_free_support(), r.bonus_per_city(), r.barbarian_attack_bonus(), r.cost_factor(),
	         r.optimal_cities_percent(), r.ai_trade_rate(), r.corruption_percent(), r.quelled_citizens());
	return w.finish();
}

CIV3_ADAPTER(biq_difficulty_write, civ3::biq::difficulty::write);
