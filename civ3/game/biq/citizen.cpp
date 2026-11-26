// The scenario's kinds of citizens, its CTZN section: a record's constructor,
// reader and write, and the array's resize. The section's reader is inline in
// the scenario's loader, its writer in the scenario's writer.

#include "civ3/game/scenario.h"
#include "civ3/game/biq/writer.h"
#include "records.h"


namespace {

using civ3::Scenario;
using civ3::biq::Citizen;

} // namespace

// The constructor: not the default, no names, no tech, no effects.
civ3::biq::Citizen civ3::biq::citizen::construct(rc::Cpu&, Citizen z) {
	z.unread() = 0;
	z.is_default() = 0;
	z.name() = "";
	z.civilopedia() = "";
	z.plural() = "";
	z.luxury() = 0;
	z.research() = 0;
	z.tax() = 0;
	z.required_tech() = -1;
	z.corruption() = 0;
	z.construction() = 0;
	return z;
}

// read(file): the record, and the rest skipped. Returns fseek's result.
int32_t civ3::biq::citizen::read(rc::Cpu& c, Citizen z, gaddr<CrtFile> file) {
	civ3::biq::RecordReader r(c, file, z.unread().ptr());
	r.read_length();
	r.field(z.is_default().ptr(), 4);
	r.field(z.name().ptr(), 0x20) && r.field(z.civilopedia().ptr(), 0x20) && r.field(z.plural().ptr(), 0x20);
	r.field(z.required_tech().ptr(), 4);
	r.field(z.luxury().ptr(), 0xc);
	r.field(z.corruption().ptr(), 4) && r.field(z.construction().ptr(), 4);
	return r.finish();
}

// resize(count): the array freed and a new one of `count` records, each
// constructed; none for a count of 0 or less, or if the allocation fails. The
// count is stored anyway. Returns the last record, or what the original's
// path leaves in eax.
uint32_t civ3::biq::resize_citizens(rc::Cpu& c, Scenario s, int32_t count) {
	return civ3::biq::resize_records<citizen::construct>(c, s.citizens(), s.citizen_count(), count);
}

CIV3_ADAPTER(scenario_resize_citizens, civ3::biq::resize_citizens);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, the rates as one as it reads them. Returns fseek's
// result.
int32_t civ3::biq::citizen::write(rc::Cpu& c, Citizen z, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(z.is_default(), z.name(), z.civilopedia(), z.plural(), z.required_tech());
	w.field(z.luxury().ptr(), 0xc);
	w.fields(z.corruption(), z.construction());
	return w.finish();
}

CIV3_ADAPTER(biq_citizen_write, civ3::biq::citizen::write);

CIV3_ADAPTER(biq_citizen_construct, civ3::biq::citizen::construct);
CIV3_ADAPTER(biq_citizen_read, civ3::biq::citizen::read);
