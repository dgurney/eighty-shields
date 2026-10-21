// The scenario's TFRM records (docs/re/bic.md, "The other sections"): their
// constructor and reader, the same code in both releases. GOG's strncpy
// keeps the ebx it saves (kept.json), the caller's here.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/override.h"

using civ3::Holding;
using rc::Cpu;

// The constructor: no names, one turn, nothing required. Returns the record.
CIV3_THISCALL(biq_worker_job_construct, 0) {
	constexpr uint32_t depth = 4;
	const civ3::biq::WorkerJob r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr);
	r.unread() = 0;
	civ3::direct<civ3::crt::strncpy>(c, depth, r.name().addr, civ3::globals::ansi_empty, 0x1f);
	r.name().bytes()[0x1f] = 0;
	// Each call below the arguments of those before, which the original pops
	// after the third.
	civ3::direct<civ3::crt::strncpy>(c, depth + 12, r.civilopedia_entry().addr, civ3::globals::ansi_empty, 0x1f);
	r.civilopedia_entry().bytes()[0x1f] = 0;
	r.turns() = 1;
	r.required_tech() = -1;
	r.required_resources()[0] = -1;
	r.required_resources()[1] = -1;
	civ3::direct<civ3::crt::strncpy>(c, depth + 24, r.order().addr, civ3::globals::ansi_empty, 0x1f);
	r.order().bytes()[0x1f] = 0;
	return r.addr;
}

// The record reader (civ3/include/civ3/game/biq/reader.h), the same code in
// both releases: the name and the entry as one group, the turns and the tech
// as another, then the resources and the order. Returns fseek's result.
CIV3_THISCALL(biq_worker_job_read, 1) {
	const civ3::biq::WorkerJob r(c, c.ecx);
	const uint32_t f = A(0);
	const Holding esi(c, &Cpu::esi, r.addr), edi(c, &Cpu::edi, f);
	civ3::biq::RecordReader in(c, 8, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.group({{r.name().addr, 0x20}, {r.civilopedia_entry().addr, 0x20}});
	in.group({{r.turns().addr, 4}, {r.required_tech().addr, 4}});
	in.field(r.required_resources().addr, 8);
	in.field(r.order().addr, 0x20);
	return in.finish();
}
