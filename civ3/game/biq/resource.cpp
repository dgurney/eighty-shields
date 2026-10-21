// The resources' records (docs/re/bic.md, "PRTO, TERR and GOOD"): their
// constructor, the scenario's resize of their array and their reader. The
// loader reads the GOOD section itself, with this reader for each record:
// its code for the section is the loader's, which stays recompiled. The
// code is the same in both releases.

#include "records.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(resource_construct);

namespace {

using civ3::Holding;
using civ3::biq::Resource;
using rc::Cpu;

constexpr uint32_t record_size = sizeof(Resource::Layout);

} // namespace

// The constructor: the default name and an empty entry, no tech, the rest 0.
// Returns what the original leaves in eax, the yields' address.
CIV3_THISCALL(resource_construct, 0) {
	constexpr uint32_t depth = 8;
	const Resource r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr), ebx(c, &Cpu::ebx, 0);
	r.unread() = 0;
	// The calls' arguments stay on the stack until both are made.
	civ3::direct<civ3::crt::strncpy>(c, depth, r.name().addr, civ3::globals::str_good_name,
	                                 sizeof(Resource::Layout::name) - 1);
	r.name().bytes()[sizeof(Resource::Layout::name) - 1] = 0;
	civ3::direct<civ3::crt::strncpy>(c, depth + 0xc, r.civilopedia_entry().addr, civ3::globals::ansi_empty,
	                                 sizeof(Resource::Layout::civilopedia_entry) - 1);
	r.civilopedia_entry().bytes()[sizeof(Resource::Layout::civilopedia_entry) - 1] = 0;
	r.type() = 0;
	r.appearance_ratio() = 0;
	r.disappearance_probability() = 0;
	r.icon() = 0;
	r.required_tech() = -1;
	r.food() = 0;
	r.shields() = 0;
	r.commerce() = 0;
	return r.food().addr;
}

// resize(count): the array freed as one block, without destructors, and a
// new one of `count` constructed records (none for 0 or less, or if the
// allocation fails). The count is set whatever happens. Returns what the
// original leaves in eax: the last constructor's, or what the allocation or
// the free left.
CIV3_THISCALL(resources_resize, 1) {
	const civ3::Scenario s(c, c.ecx);
	const int32_t count = static_cast<int32_t>(A(0));
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::resources_resize_unwind);
	const Holding ebp(c, &Cpu::ebp, s.addr), esi(c, &Cpu::esi, 0);
	uint32_t result = s.resources().get();
	if (result) {
		civ3::direct<civ3::crt::operator_delete>(c, 0x1c, s.resources().get());
		result = c.eax;
	}
	s.resources().set(0);
	if (count > 0) {
		const Holding edi(c, &Cpu::edi, static_cast<uint32_t>(count));
		const uint32_t records = civ3::direct<civ3::crt::operator_new>(c, 0x20,
		                                                               static_cast<uint32_t>(count) * record_size).addr;
		// The original keeps the block in its argument's slot.
		rc::wr32(c.mem, c.esp + 4, records);
		registration.state(0);
		result = records;
		if (records) {
			const Holding ebx(c, &Cpu::ebx, records);
			for (int32_t k = 0; k < count; ++k) {
				const Holding esi_k(c, &Cpu::esi, records + static_cast<uint32_t>(k) * record_size),
					ebp_k(c, &Cpu::ebp, static_cast<uint32_t>(count - k));
				result = civ3::method_at(c, 0x20, civ3_resource_construct, records + static_cast<uint32_t>(k) * record_size);
			}
		}
		s.resources().set(records);
	}
	s.resource_count() = count;
	return result;
}

// read(stream): the record from its length on (docs/re/bic.md). Returns
// fseek's result.
CIV3_THISCALL(resource_read, 1) {
	const Resource r(c, c.ecx);
	civ3::biq::RecordReader in(c, 8, A(0), r.unread().addr);
	const Holding esi(c, &Cpu::esi, r.addr), edi(c, &Cpu::edi, in.file());
	in.read_length();
	in.field(r.name().addr, sizeof(Resource::Layout::name));
	in.field(r.civilopedia_entry().addr, sizeof(Resource::Layout::civilopedia_entry));
	in.group({{r.type().addr, 4},
	        {r.appearance_ratio().addr, 4},
	        {r.disappearance_probability().addr, 4},
	        {r.icon().addr, 4},
	        {r.required_tech().addr, 4}});
	// The yields as one read.
	in.field(r.food().addr, 0xc);
	return in.finish();
}
