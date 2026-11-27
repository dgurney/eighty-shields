// The scenario's techs, its TECH section: a record's init, reader and write,
// and the array's resize. The section's reader is inline in the scenario's
// loader.

#include "civ3/guest/override.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/writer.h"
#include "records.h"

namespace {
namespace source_literals {

CIV3_STRING(str_tech_name, "Tech Name");

} // namespace source_literals
} // namespace


namespace {

using civ3::Scenario;
using civ3::biq::Tech;

} // namespace

// The init, which the resize calls for each record of a new array: the name
// "Tech Name", no key, no era and no prerequisites. The icon, flavours and
// format are left as they are. Returns the address of the prerequisites,
// which the original's stores leave in eax.
civ3::gaddr<int32_t> civ3::biq::tech::init(rc::Cpu&, Tech t) {
	t.unread() = 0;
	t.name() = ::source_literals::str_tech_name.get();
	t.civilopedia() = "";
	t.cost() = 0;
	t.era() = -1;
	t.x() = 0;
	t.y() = 0;
	t.flags() = 0;
	for (uint32_t k = 0; k < 4; ++k) t.prerequisites()[k] = -1;
	return t.prerequisites().ptr();
}

// read(file): the record, a format of 0 converted (its flavours were in bits
// 10 to 16), and the rest skipped. Flavours that are not read are 0, and so
// is a format. Returns fseek's result.
int32_t civ3::biq::tech::read(rc::Cpu& c, Tech t, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	civ3::biq::RecordReader r(c, file, t.unread().ptr());
	r.read_length();
	r.field(t.name().ptr(), 0x20) && r.field(t.civilopedia().ptr(), 0x20);
	r.field(t.cost().ptr(), 4) && r.field(t.era().ptr(), 4) && r.field(t.icon().ptr(), 4) && r.field(t.x().ptr(), 4) &&
		r.field(t.y().ptr(), 4);
	r.field(t.prerequisites().ptr(), 0x10);
	if (!(r.field(t.flags().ptr(), 4) && r.field(t.flavours().ptr(), 4))) t.flavours() = 0;
	if (!r.field(t.format().ptr(), 4)) t.format() = 0;
	if (t.format() == 0) {
		const uint32_t old = t.flavours();
		// The original keeps them in its argument's slot.
		civ3::local_view<uint32_t>(result_storage) = old;
		if (old & Tech::old_flavours) {
			t.flavours() = 0;
			for (uint32_t bit = 10; bit <= 16; ++bit)
				if (old & 1u << bit) t.flavours() |= 1u << (bit - 10);
		}
		t.format() = Tech::current_format;
	}
	return r.finish();
}

// resize(count): the array freed and a new one of `count` records, each
// init'ed; none for a count of 0 or less, or if the allocation fails. The
// count is stored anyway. Returns the last init's result, or what the
// original's path leaves in eax.
void civ3::biq::resize_techs(rc::Cpu& c, Scenario s, int32_t count) {
	civ3::biq::resize_records<tech::init>(c, s.techs(), s.tech_count(), count);
}

CIV3_ADAPTER(scenario_resize_techs, civ3::biq::resize_techs);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order. Returns fseek's result.
int32_t civ3::biq::tech::write(rc::Cpu& c, Tech t, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(t.name(), t.civilopedia(), t.cost(), t.era(), t.icon(), t.x(), t.y(), t.prerequisites(), t.flags(),
	         t.flavours(), t.format());
	return w.finish();
}

CIV3_ADAPTER(biq_tech_write, civ3::biq::tech::write);

CIV3_ADAPTER(biq_tech_init, civ3::biq::tech::init);
CIV3_ADAPTER(biq_tech_read, civ3::biq::tech::read);
