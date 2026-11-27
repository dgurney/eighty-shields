// The scenario's EXPR records: their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h).

#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

// The name, then the numbers as one group. Returns fseek's result.
int32_t civ3::biq::experience::read(Experience r, gaddr<CrtFile> file) {
	RecordReader in(file, r.unread().ptr());
	in.read_length();
	in.field(r.name());
	in.fields(r.base_hit_points(), r.retreat_bonus());
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::experience::write(Experience r, gaddr<CrtFile> file) {
	RecordWriter w(file);
	w.fields(r.name(), r.base_hit_points(), r.retreat_bonus());
	return w.finish();
}

