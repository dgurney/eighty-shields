// The scenario's ESPN records (docs/re/bic.md, "The other sections"): their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h), the
// same code in both releases.

#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/override.h"

// The texts alone, then the numbers as one group. Returns fseek's result.
CIV3_THISCALL(biq_espionage_read, 1) {
	const civ3::biq::Espionage r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.field(r.description().addr, 0x80);
	in.field(r.name().addr, 0x40);
	in.field(r.civilopedia_entry().addr, 0x20);
	in.group({{r.performed_by().addr, 4}, {r.base_cost().addr, 4}});
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::espionage::write(rc::Cpu& c, Espionage r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.description(), r.name(), r.civilopedia_entry(), r.performed_by(), r.base_cost());
	return w.finish();
}

CIV3_ADAPTER(biq_espionage_write, civ3::biq::espionage::write);
