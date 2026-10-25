// The scenario's EXPR records (docs/re/bic.md, "The other sections"): their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h), the
// same code in both releases.

#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/override.h"

// The name, then the numbers as one group. Returns fseek's result.
CIV3_THISCALL(biq_experience_read, 1) {
	const civ3::biq::Experience r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.field(r.name().addr, 0x20);
	in.group({{r.base_hit_points().addr, 4}, {r.retreat_bonus().addr, 4}});
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::experience::write(rc::Cpu& c, Experience r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.base_hit_points(), r.retreat_bonus());
	return w.finish();
}

CIV3_ADAPTER(biq_experience_write, civ3::biq::experience::write);
