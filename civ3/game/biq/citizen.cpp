// The scenario's kinds of citizens, its CTZN section (docs/re/bic.md, "BLDG,
// TECH, GOVT, RACE and CTZN"): a record's constructor and reader, and the
// array's resize. The section's reader is inline in the scenario's loader,
// which stays recompiled. The code is the same in both releases.

#include "civ3/game/scenario.h"
#include "records.h"

CIV3_HAND_WRITTEN(biq_citizen_construct);
CIV3_HAND_WRITTEN(biq_citizen_read);

namespace {

using civ3::Holding;
using civ3::Scenario;
using civ3::biq::Citizen;
using rc::Cpu;

} // namespace

// The constructor: not the default, no names, no tech, no effects.
CIV3_THISCALL(biq_citizen_construct, 0) {
	const Citizen z(c, c.ecx);
	const Holding esi(c, &Cpu::esi, z.addr), ebx(c, &Cpu::ebx, 0);
	z.unread() = 0;
	z.is_default() = 0;
	// The calls' arguments pile up on the stack.
	civ3::biq::copy_text(c, 8, z.name().addr, civ3::globals::ansi_empty, 0x1f);
	z.name().bytes()[0x1f] = 0;
	civ3::biq::copy_text(c, 0x14, z.civilopedia().addr, civ3::globals::ansi_empty, 0x1f);
	z.civilopedia().bytes()[0x1f] = 0;
	civ3::biq::copy_text(c, 0x20, z.plural().addr, civ3::globals::ansi_empty, 0x1f);
	z.plural().bytes()[0x1f] = 0;
	z.luxury() = 0;
	z.research() = 0;
	z.tax() = 0;
	z.required_tech() = -1;
	z.corruption() = 0;
	z.construction() = 0;
	return z.addr;
}

// read(file): the record, and the rest skipped. Returns fseek's result.
CIV3_THISCALL(biq_citizen_read, 1) {
	const Citizen z(c, c.ecx);
	const uint32_t file = A(0);
	const Holding esi(c, &Cpu::esi, z.addr), edi(c, &Cpu::edi, file);
	civ3::biq::RecordReader r(c, 8, file, z.unread().addr);
	r.read_length();
	r.field(z.is_default().addr, 4);
	r.field(z.name().addr, 0x20) && r.field(z.civilopedia().addr, 0x20) && r.field(z.plural().addr, 0x20);
	r.field(z.required_tech().addr, 4);
	r.field(z.luxury().addr, 0xc);
	r.field(z.corruption().addr, 4) && r.field(z.construction().addr, 4);
	return r.finish();
}

// resize(count): the array freed and a new one of `count` records, each
// constructed; none for a count of 0 or less, or if the allocation fails. The
// count is stored anyway. Returns the last record, or what the original's
// path leaves in eax.
CIV3_THISCALL(scenario_resize_citizens, 1) {
	const Scenario s(c, c.ecx);
	return civ3::biq::resize_records(c, s.addr, s.citizens().addr, s.citizen_count().addr, static_cast<int32_t>(A(0)),
	                                 civ3::elem_size<Citizen>, civ3_biq_citizen_construct,
	                                 civ3::entries::scenario_resize_citizens_unwind);
}
