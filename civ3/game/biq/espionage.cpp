// The scenario's ESPN records: their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h).

#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

// The texts alone, then the numbers as one group. Returns fseek's result.
int32_t civ3::biq::espionage::read(rc::Cpu& c, Espionage r, gaddr<CrtFile> file) {
	RecordReader in(c, file, r.unread().ptr());
	in.read_length();
	in.field(r.description());
	in.field(r.name());
	in.field(r.civilopedia_entry());
	in.fields(r.performed_by(), r.base_cost());
	return in.finish();
}

CIV3_ADAPTER(biq_espionage_read, civ3::biq::espionage::read);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::espionage::write(rc::Cpu& c, Espionage r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.description(), r.name(), r.civilopedia_entry(), r.performed_by(), r.base_cost());
	return w.finish();
}

CIV3_ADAPTER(biq_espionage_write, civ3::biq::espionage::write);
