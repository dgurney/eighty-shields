// The scenario's TFRM records: their
// constructor, reader and write.

#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/guest/override.h"

// The constructor: no names, one turn, nothing required. Returns the record.
civ3::biq::WorkerJob civ3::biq::worker_job::construct(WorkerJob r) {
	r.unread() = 0;
	r.name().assign_padded("");
	r.civilopedia_entry().assign_padded("");
	r.turns() = 1;
	r.required_tech() = -1;
	r.required_resources()[0] = -1;
	r.required_resources()[1] = -1;
	r.order().assign_padded("");
	return r;
}

// The record reader (civ3/include/civ3/game/biq/reader.h): the name and the
// entry as one group, the turns and the tech
// as another, then the resources and the order. Returns fseek's result.
int32_t civ3::biq::worker_job::read(WorkerJob r, gaddr<CrtFile> file) {
	RecordReader in(file, r.unread().ptr());
	in.read_length();
	in.fields(r.name(), r.civilopedia_entry());
	in.fields(r.turns(), r.required_tech());
	in.field(r.required_resources());
	in.field(r.order());
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::worker_job::write(WorkerJob r, gaddr<CrtFile> file) {
	RecordWriter w(file);
	w.fields(r.name(), r.civilopedia_entry(), r.turns(), r.required_tech(), r.required_resources(), r.order());
	return w.finish();
}

