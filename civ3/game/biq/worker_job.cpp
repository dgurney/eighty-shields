// The scenario's TFRM records (docs/re/bic.md, "The other sections"): their
// constructor, reader and write, the same code in both releases.

#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/override.h"

// The constructor: no names, one turn, nothing required. Returns the record.
CIV3_THISCALL(biq_worker_job_construct, 0) {
	const civ3::biq::WorkerJob r(c, c.ecx);
	r.unread() = 0;
	r.name() = civ3::ptr(c, civ3::globals::ansi_empty);
	r.civilopedia_entry() = civ3::ptr(c, civ3::globals::ansi_empty);
	r.turns() = 1;
	r.required_tech() = -1;
	r.required_resources()[0] = -1;
	r.required_resources()[1] = -1;
	r.order() = civ3::ptr(c, civ3::globals::ansi_empty);
	return r.addr;
}

// The record reader (civ3/include/civ3/game/biq/reader.h), the same code in
// both releases: the name and the entry as one group, the turns and the tech
// as another, then the resources and the order. Returns fseek's result.
CIV3_THISCALL(biq_worker_job_read, 1) {
	const civ3::biq::WorkerJob r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.group({{r.name().addr, 0x20}, {r.civilopedia_entry().addr, 0x20}});
	in.group({{r.turns().addr, 4}, {r.required_tech().addr, 4}});
	in.field(r.required_resources().addr, 8);
	in.field(r.order().addr, 0x20);
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::worker_job::write(rc::Cpu& c, WorkerJob r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.civilopedia_entry(), r.turns(), r.required_tech(), r.required_resources(), r.order());
	return w.finish();
}

CIV3_ADAPTER(biq_worker_job_write, civ3::biq::worker_job::write);
