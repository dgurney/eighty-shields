// The scenario's DIFF records: their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h). The
// section's reader is in civ3/game/biq/sections.cpp.

#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

// The name, then the rest as one group. Returns fseek's result.
int32_t civ3::biq::difficulty::read(rc::Cpu& c, Difficulty r, gaddr<CrtFile> file) {
	RecordReader in(c, file, r.unread().ptr());
	in.read_length();
	in.field(r.name());
	in.fields(r.content_citizens(), r.max_government_transition(), r.ai_defensive_start_units(),
	          r.ai_offensive_start_units(), r.extra_start_unit_1(), r.extra_start_unit_2(),
	          r.additional_free_support(), r.bonus_per_city(), r.barbarian_attack_bonus(), r.cost_factor(),
	          r.optimal_cities_percent(), r.ai_trade_rate(), r.corruption_percent(), r.quelled_citizens());
	return in.finish();
}

CIV3_ADAPTER(biq_difficulty_read, civ3::biq::difficulty::read);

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
