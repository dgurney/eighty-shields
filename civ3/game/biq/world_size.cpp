// The scenario's WSIZ records: their
// reader (civ3/include/civ3/game/biq/reader.h) and write (writer.h).

#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/guest/override.h"

// The cities and the tech rate as one group, the unknown bytes and the name
// alone, then the map's numbers as one group. Returns fseek's result.
int32_t civ3::biq::WorldSize::read(CrtFile* file) {
	biq::WorldSize* r = this;
	biq::RecordReader in(file, &r->unread);
	in.read_length();
	in.fields(r->optimal_cities, r->tech_rate);
	in.field(r->unknown_0c);
	in.field(r->name);
	in.fields(r->height, r->civ_distance, r->civ_count, r->width);
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::WorldSize::write(CrtFile* file) {
	biq::WorldSize* r = this;
	biq::RecordWriter w(file);
	w.fields(r->optimal_cities, r->tech_rate, r->unknown_0c, r->name, r->height, r->civ_distance, r->civ_count,
	         r->width);
	return w.finish();
}

