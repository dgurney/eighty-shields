// The scenario's ESPN records: their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h).

#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

// The texts alone, then the numbers as one group. Returns fseek's result.
int32_t civ3::biq::Espionage::read(CrtFile* file) {
	biq::Espionage* r = this;
	biq::RecordReader in(file, &r->unread);
	in.read_length();
	in.field(r->description);
	in.field(r->name);
	in.field(r->civilopedia_entry);
	in.fields(r->performed_by, r->base_cost);
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::Espionage::write(CrtFile* file) {
	biq::Espionage* r = this;
	biq::RecordWriter w(file);
	w.fields(r->description, r->name, r->civilopedia_entry, r->performed_by, r->base_cost);
	return w.finish();
}

