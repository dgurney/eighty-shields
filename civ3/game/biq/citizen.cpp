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
civ3::biq::Citizen civ3::biq::citizen::construct(Citizen z) {
	z.unread() = 0;
	z.is_default() = 0;
	z.name().assign_padded("");
	z.civilopedia().assign_padded("");
	z.plural().assign_padded("");
	z.luxury() = 0;
	z.research() = 0;
	z.tax() = 0;
	z.required_tech() = -1;
	z.corruption() = 0;
	z.construction() = 0;
	return z;
}

// read(file): the record, and the rest skipped. Returns fseek's result.
int32_t civ3::biq::citizen::read(Citizen z, gaddr<CrtFile> file) {
	civ3::biq::RecordReader r(file, z.unread().ptr());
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
void civ3::biq::resize_citizens(Scenario s, int32_t count) {
	civ3::biq::resize_records<citizen::construct>(s.citizens(), s.citizen_count(), count);
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, the rates as one as it reads them. Returns fseek's
// result.
int32_t civ3::biq::citizen::write(Citizen z, gaddr<CrtFile> file) {
	RecordWriter w(file);
	w.fields(z.is_default(), z.name(), z.civilopedia(), z.plural(), z.required_tech());
	w.field(z.luxury().ptr(), 0xc);
	w.fields(z.corruption(), z.construction());
	return w.finish();
}

