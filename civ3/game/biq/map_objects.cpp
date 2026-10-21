// The constructors, resets, destructors and readers of the scenario's CITY,
// CLNY, SLOC and UNIT records (docs/re/bic.md, "The other sections"), which
// the sections' resize functions construct in arrays, and the city's setter
// of its buildings. The code is the same in both releases but for
// scheduling.
//
// They call at the originals' depths with the registers that their callees
// save there as the originals hold them: GOG's strncpy keeps the ebx it saves
// (tools/recomp/data/kept.json). The readers
// (civ3/include/civ3/game/biq/reader.h) keep what is left of the length in
// their argument's slot, which the length is read into.

#include "civ3/game/biq/map_objects.h"
#include "civ3/game/biq/reader.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(biq_city_reset);
CIV3_HAND_WRITTEN(biq_city_set_building_count);
CIV3_HAND_WRITTEN(biq_colony_reset);
CIV3_HAND_WRITTEN(biq_start_location_reset);
CIV3_HAND_WRITTEN(biq_unit_reset);

namespace {

using civ3::Holding;
using rc::Cpu;

// The largest city reset's size takes.
constexpr uint32_t max_city_size = 0xff;

} // namespace

// reset(): no walls, palace, name or buildings, the owner and the
// coordinates cleared, size 1. Returns -1, what the original leaves.
CIV3_THISCALL(biq_city_reset, 0) {
	constexpr uint32_t depth = 8;
	const civ3::biq::City r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr), ebx(c, &Cpu::ebx, 0);
	r.has_palace() = 0;
	r.has_walls() = 0;
	civ3::call_at(c, depth, civ3_strncpy, {r.name().addr, civ3::globals::ansi_empty, 0x17});
	r.name().bytes()[0x17] = 0;
	r.owner_type() = 2;
	r.owner() = 0;
	if (const uint32_t buildings = r.buildings().get()) civ3::call_at(c, depth, civ3_operator_delete, {buildings});
	r.buildings() = nullptr;
	r.building_count() = 0;
	r.culture() = 0;
	r.size() = static_cast<int32_t>(civ3::call_at(c, depth, civ3_clamp_int, {1, 1, max_city_size}));
	r.city_level() = 0;
	r.x() = -1;
	r.y() = -1;
	r.border_level() = 1;
	r.use_auto_name() = 0;
	return 0xFFFFFFFFu;
}

// set_building_count(n): the buildings freed, and n of them allocated, each
// -1 (no check that the allocation worked, as in the original). Returns what
// the original leaves: -1 if it allocates, else 0.
CIV3_THISCALL(biq_city_set_building_count, 1) {
	const civ3::biq::City r(c, c.ecx);
	const uint32_t n = A(0);
	const Holding esi(c, &Cpu::esi, r.addr);
	if (const uint32_t buildings = r.buildings().get()) civ3::call_at(c, 4, civ3_operator_delete, {buildings});
	r.buildings() = nullptr;
	r.building_count() = static_cast<int32_t>(n);
	if (!n) return n;
	uint32_t edi = civ3::call_at(c, 8, civ3_operator_new, {n << 2});
	r.buildings().set(edi);
	// `rep stosd` of the count's bytes, as the original fills them.
	uint32_t eax = 0xFFFFFFFFu, count = (n << 2) >> 2, esi_unused = 0;
	rc::rep_stos<uint32_t>(c, c.mem, eax, count, esi_unused, edi);
	return eax;
}

CIV3_THISCALL(biq_city_construct, 0) {
	const civ3::biq::City r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr);
	r.buildings() = nullptr;
	civ3::method_at(c, 4, civ3_biq_city_reset, r.addr);
	return r.addr;
}

// The destructor, which the arrays' destructor iterator calls: the buildings
// freed. Returns what that leaves.
CIV3_THISCALL(biq_city_destruct, 0) {
	return civ3::method_at(c, 0, civ3_biq_city_set_building_count, c.ecx, {0});
}

// reset(): a civilization's (owner_type 2) without coordinates. Returns -1,
// what the original leaves, with 0 in edx.
CIV3_THISCALL(biq_colony_reset, 0) {
	const civ3::biq::Colony r(c, c.ecx);
	r.owner_type() = 2;
	r.owner() = 0;
	r.x() = -1;
	r.y() = -1;
	r.improvement() = 0;
	c.edx = 0;
	return 0xFFFFFFFFu;
}

CIV3_THISCALL(biq_colony_construct, 0) {
	const Holding esi(c, &Cpu::esi, c.ecx);
	civ3::method_at(c, 4, civ3_biq_colony_reset, c.ecx);
	return c.esi;
}

// reset(): no owner and no coordinates. Returns -1, what the original leaves.
CIV3_THISCALL(biq_start_location_reset, 0) {
	const civ3::biq::StartLocation r(c, c.ecx);
	r.owner_type() = 0;
	r.owner() = 0;
	r.x() = -1;
	r.y() = -1;
	return 0xFFFFFFFFu;
}

CIV3_THISCALL(biq_start_location_construct, 0) {
	const Holding esi(c, &Cpu::esi, c.ecx);
	civ3::method_at(c, 4, civ3_biq_start_location_reset, c.ecx);
	return c.esi;
}

// reset(): no names, a barbarian (owner_type 1) of the default owner, regular
// (1), without coordinates. Returns the custom name's address, as strncpy
// leaves it.
CIV3_THISCALL(biq_unit_reset, 0) {
	constexpr uint32_t depth = 8;
	const civ3::biq::Unit r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr);
	civ3::call_at(c, depth, civ3_strncpy, {r.name().addr, civ3::globals::ansi_empty, 0x1f});
	r.owner_type() = 1;
	r.experience() = 1;
	r.ai_strategy() = -1;
	r.x() = -1;
	r.y() = -1;
	const Holding ebx(c, &Cpu::ebx, 0);
	r.name().bytes()[0x1f] = 0;
	r.owner() = civ3::biq::Unit::default_owner;
	r.unit_type() = 0;
	// Below the first call's arguments, which the original pops after both.
	const uint32_t result =
		civ3::call_at(c, depth + 0xc, civ3_strncpy, {r.custom_name().addr, civ3::globals::ansi_empty, 0x38});
	r.custom_name().bytes()[0x38] = 0;
	r.use_civ_king() = 0;
	return result;
}

CIV3_THISCALL(biq_unit_construct, 0) {
	const Holding esi(c, &Cpu::esi, c.ecx);
	civ3::method_at(c, 4, civ3_biq_unit_reset, c.ecx);
	return c.esi;
}

// The readers: the file in esi, the record in edi, which some step on to
// their last field before reading it. Return fseek's result.

CIV3_THISCALL(biq_city_read, 1) {
	const civ3::biq::City r(c, c.ecx);
	const uint32_t f = A(0);
	const Holding ebx(c, &Cpu::ebx, f), esi(c, &Cpu::esi, r.addr);
	civ3::biq::RecordReader in(c, 0xc, f);
	in.read_length(c.esp + 4);
	in.group({{r.has_walls().addr, 1}, {r.has_palace().addr, 1}});
	in.field(r.name().addr, 0x18);
	// ebp is saved below the frame for the owner type and the buildings'
	// count, and holds the count's address while the count is read; edi
	// holds the count, then the end of the buildings that it fills.
	uint32_t edi = c.edi;
	in.set_depth(0x10);
	if (in.field(r.owner_type().addr, 4) && in.left() >= 4) {
		const Holding ebp(c, &Cpu::ebp, r.building_count().addr), hold_edi(c, &Cpu::edi, edi);
		in.field(r.building_count().addr, 4);
		const uint32_t n = static_cast<uint32_t>(r.building_count().get());
		c.edi = edi = n;
		if (const uint32_t old = r.buildings().get()) civ3::call_at(c, 0x10, civ3_operator_delete, {old});
		r.buildings() = nullptr;
		if (n) {
			edi = civ3::call_at(c, 0x10, civ3_operator_new, {n << 2});
			r.buildings().set(edi);
			uint32_t eax = 0xFFFFFFFFu, count = (n << 2) >> 2, esi_unused = 0;
			rc::rep_stos<uint32_t>(c, c.mem, eax, count, esi_unused, edi);
		}
	}
	in.set_depth(0xc);
	{
		const Holding hold_edi(c, &Cpu::edi, edi);
		const uint32_t n = static_cast<uint32_t>(r.building_count().get());
		if (n && r.buildings()) in.field(r.buildings().get(), n << 2);
	}
	const Holding edi_4(c, &Cpu::edi, 4);
	in.group({{r.culture().addr, 4}, {r.owner().addr, 4}, {r.size().addr, 4}});
	in.field(r.x().addr, 8);
	in.group({{r.city_level().addr, 4}, {r.border_level().addr, 4}, {r.use_auto_name().addr, 4}});
	return in.finish();
}

CIV3_THISCALL(biq_colony_read, 1) {
	const civ3::biq::Colony r(c, c.ecx);
	const uint32_t f = A(0);
	const Holding esi(c, &Cpu::esi, f), edi(c, &Cpu::edi, r.addr);
	civ3::biq::RecordReader in(c, 8, f);
	in.read_length(c.esp + 4);
	in.group({{r.owner_type().addr, 4}, {r.owner().addr, 4}});
	in.field(r.x().addr, 8);
	if (in.left() >= 4) {
		const Holding edi_last(c, &Cpu::edi, r.improvement().addr);
		in.field(r.improvement().addr, 4);
	}
	return in.finish();
}

CIV3_THISCALL(biq_start_location_read, 1) {
	const civ3::biq::StartLocation r(c, c.ecx);
	const uint32_t f = A(0);
	const Holding esi(c, &Cpu::esi, f), edi(c, &Cpu::edi, r.addr);
	civ3::biq::RecordReader in(c, 8, f);
	in.read_length(c.esp + 4);
	in.group({{r.owner_type().addr, 4}, {r.owner().addr, 4}});
	if (in.left() >= 8) {
		const Holding edi_last(c, &Cpu::edi, r.x().addr);
		in.field(r.x().addr, 8);
	}
	return in.finish();
}

CIV3_THISCALL(biq_unit_read, 1) {
	const civ3::biq::Unit r(c, c.ecx);
	const uint32_t f = A(0);
	const Holding esi(c, &Cpu::esi, f), edi(c, &Cpu::edi, r.addr);
	civ3::biq::RecordReader in(c, 8, f);
	in.read_length(c.esp + 4);
	in.field(r.name().addr, 0x20);
	in.group({{r.owner_type().addr, 4}, {r.experience().addr, 4}, {r.owner().addr, 4}, {r.unit_type().addr, 4},
	          {r.ai_strategy().addr, 4}});
	in.field(r.x().addr, 8);
	in.field(r.custom_name().addr, 0x39);
	if (in.left() >= 4) {
		const Holding edi_last(c, &Cpu::edi, r.use_civ_king().addr);
		in.field(r.use_civ_king().addr, 4);
	}
	return in.finish();
}
