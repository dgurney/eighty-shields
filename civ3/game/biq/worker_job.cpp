// The scenario's TFRM records: their
// constructor, reader and write.

#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/guest/override.h"

// The constructor: no names, one turn, nothing required. Returns the record.
civ3::biq::WorkerJob civ3::biq::worker_job::construct(rc::Cpu&, WorkerJob r) {
	r.unread() = 0;
	r.name() = "";
	r.civilopedia_entry() = "";
	r.turns() = 1;
	r.required_tech() = -1;
	r.required_resources()[0] = -1;
	r.required_resources()[1] = -1;
	r.order() = "";
	return r;
}

CIV3_ADAPTER(biq_worker_job_construct, civ3::biq::worker_job::construct);

// The record reader (civ3/include/civ3/game/biq/reader.h): the name and the
// entry as one group, the turns and the tech
// as another, then the resources and the order. Returns fseek's result.
int32_t civ3::biq::worker_job::read(rc::Cpu& c, WorkerJob r, gaddr<CrtFile> file) {
	RecordReader in(c, file, r.unread().ptr());
	in.read_length();
	in.fields(r.name(), r.civilopedia_entry());
	in.fields(r.turns(), r.required_tech());
	in.field(r.required_resources());
	in.field(r.order());
	return in.finish();
}

CIV3_ADAPTER(biq_worker_job_read, civ3::biq::worker_job::read);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::worker_job::write(rc::Cpu& c, WorkerJob r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.civilopedia_entry(), r.turns(), r.required_tech(), r.required_resources(), r.order());
	return w.finish();
}

CIV3_ADAPTER(biq_worker_job_write, civ3::biq::worker_job::write);
