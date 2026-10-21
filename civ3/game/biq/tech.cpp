// The scenario's techs, its TECH section (docs/re/bic.md, "BLDG, TECH, GOVT,
// RACE and CTZN"): a record's init and reader, and the array's resize. The
// section's reader is inline in the scenario's loader, which stays
// recompiled. The code is the same in both releases.

#include "civ3/game/scenario.h"
#include "records.h"

CIV3_HAND_WRITTEN(biq_tech_init);
CIV3_HAND_WRITTEN(biq_tech_read);

namespace {

using civ3::Holding;
using civ3::Scenario;
using civ3::biq::Tech;
using rc::Cpu;

} // namespace

// The init, which the resize calls for each record of a new array: the name
// "Tech Name", no key, no era and no prerequisites. The icon, flavours and
// format are left as they are. Returns the address of the prerequisites,
// which the original's stores leave in eax.
CIV3_THISCALL(biq_tech_init, 0) {
	const Tech t(c, c.ecx);
	const Holding esi(c, &Cpu::esi, t.addr), ebx(c, &Cpu::ebx, 0);
	t.unread() = 0;
	civ3::biq::copy_text(c, 8, t.name().addr, civ3::globals::str_tech_name, 0x1f);
	t.name().bytes()[0x1f] = 0;
	civ3::biq::copy_text(c, 0x14, t.civilopedia().addr, civ3::globals::ansi_empty, 0x1f);
	t.civilopedia().bytes()[0x1f] = 0;
	t.cost() = 0;
	t.era() = -1;
	t.x() = 0;
	t.y() = 0;
	t.flags() = 0;
	for (uint32_t k = 0; k < 4; ++k) t.prerequisites()[k] = -1;
	c.edx = 0xFFFFFFFFu;
	return t.prerequisites().addr;
}

// read(file): the record, a format of 0 converted (its flavours were in bits
// 10 to 16), and the rest skipped. Flavours that are not read are 0, and so
// is a format. Returns fseek's result.
CIV3_THISCALL(biq_tech_read, 1) {
	const Tech t(c, c.ecx);
	const uint32_t file = A(0);
	const Holding esi(c, &Cpu::esi, t.addr), edi(c, &Cpu::edi, file), ebx(c, &Cpu::ebx, c.ebx),
		ebp(c, &Cpu::ebp, c.ebp);
	civ3::biq::RecordReader r(c, 0x10, file, t.unread().addr);
	r.read_length();
	r.field(t.name().addr, 0x20) && r.field(t.civilopedia().addr, 0x20);
	r.field(t.cost().addr, 4) && r.field(t.era().addr, 4) && r.field(t.icon().addr, 4) && r.field(t.x().addr, 4) &&
		r.field(t.y().addr, 4);
	r.field(t.prerequisites().addr, 0x10);
	// ebx points at the flavours from their read on, or where they are not
	// read, and ebp at the format.
	bool flavours = false;
	if (r.field(t.flags().addr, 4)) {
		c.ebx = t.flavours().addr;
		flavours = r.field(t.flavours().addr, 4);
	}
	c.ebx = t.flavours().addr;
	if (!flavours) t.flavours() = 0;
	c.ebp = t.format().addr;
	if (!r.field(t.format().addr, 4)) t.format() = 0;
	if (t.format() == 0) {
		const uint32_t old = t.flavours();
		// The original keeps them in its argument's slot.
		rc::wr32(c.mem, c.esp + 4, old);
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
CIV3_THISCALL(scenario_resize_techs, 1) {
	const Scenario s(c, c.ecx);
	return civ3::biq::resize_records(c, s.addr, s.techs().addr, s.tech_count().addr, static_cast<int32_t>(A(0)),
	                                 civ3::elem_size<Tech>, civ3_biq_tech_init,
	                                 civ3::entries::scenario_resize_techs_unwind);
}
