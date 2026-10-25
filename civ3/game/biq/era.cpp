// The scenario's ERAS records (docs/re/bic.md, "The other sections"): the
// clearing of their researchers' names, which the constructor calls (in the
// resize function, civ3/game/biq/resize.cpp), and their reader and write,
// the same code in both releases.

#include "civ3/game/biq/era.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/override.h"

// clear_researchers(): none used, each name empty (its first byte cleared).
// Returns what the original leaves: the address past the last name.
CIV3_THISCALL(biq_era_clear_researchers, 0) {
	const civ3::biq::Era r(c, c.ecx);
	r.researcher_name_count() = 0;
	for (uint32_t k = 0; k < 5; ++k) r.researcher_names()[k].bytes()[0] = 0;
	return r.researcher_names().addr + 5 * 32;
}

// The record reader (civ3/include/civ3/game/biq/reader.h), the same code in
// both releases: the names alone, then the counts as one group. Returns
// fseek's result.
CIV3_THISCALL(biq_era_read, 1) {
	const civ3::biq::Era r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.field(r.name().addr, 0x40);
	in.field(r.civilopedia_entry().addr, 0x20);
	in.field(r.researcher_names().addr, 5 * 0x20);
	in.group({{r.researcher_name_count().addr, 4}, {r.unknown_108().addr, 4}});
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::era::write(rc::Cpu& c, Era r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.civilopedia_entry(), r.researcher_names(), r.researcher_name_count(), r.unknown_108());
	return w.finish();
}

CIV3_ADAPTER(biq_era_write, civ3::biq::era::write);
