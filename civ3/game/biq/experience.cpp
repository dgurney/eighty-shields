// The scenario's EXPR records: their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h).

#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

// The name, then the numbers as one group. Returns fseek's result.
int32_t civ3::biq::experience::read(rc::Cpu& c, Experience r, gaddr<CrtFile> file) {
	RecordReader in(c, file, r.unread().ptr());
	in.read_length();
	in.field(r.name());
	in.fields(r.base_hit_points(), r.retreat_bonus());
	return in.finish();
}

CIV3_ADAPTER(biq_experience_read, civ3::biq::experience::read);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::experience::write(rc::Cpu& c, Experience r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.base_hit_points(), r.retreat_bonus());
	return w.finish();
}

CIV3_ADAPTER(biq_experience_write, civ3::biq::experience::write);
