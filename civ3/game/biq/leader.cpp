// The scenario's LEAD records (docs/re/bic.md, "The other sections"): their
// constructor, reset, destructor, reader and the setters of their starting
// units and techs. The code is the same in both releases but for the
// destructor's scheduling and the reader's registers. GOG's strncpy keeps the
// ebx it saves (kept.json).

#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/reader.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(biq_leader_reset);
CIV3_HAND_WRITTEN(biq_leader_set_start_tech_count);
CIV3_HAND_WRITTEN(biq_leader_set_start_unit_count);

using civ3::Holding;
using civ3::biq::Leader;
using rc::Cpu;

// reset(human): nothing set up but whether it is human, the arrays freed.
// Returns what the original leaves: the start units' delete's result, or 0
// without them.
CIV3_THISCALL(biq_leader_reset, 1) {
	constexpr uint32_t depth = 8;
	const Leader r(c, c.ecx);
	const uint32_t human = A(0);
	const Holding esi(c, &Cpu::esi, r.addr), ebx(c, &Cpu::ebx, 0);
	r.custom_civ_data() = 0;
	r.human() = static_cast<int32_t>(human);
	civ3::call_at(c, depth, civ3_strncpy, {r.name().addr, civ3::globals::ansi_empty, 0x27});
	r.name().bytes()[0x27] = 0;
	r.gender() = 0;
	r.difficulty() = Leader::default_difficulty;
	r.initial_era() = 0;
	r.start_cash() = 0;
	r.government() = -1;
	if (const uint32_t techs = r.start_techs().get()) civ3::call_at(c, depth, civ3_operator_delete, {techs});
	r.start_techs() = nullptr;
	r.start_tech_count() = 0;
	uint32_t result = r.start_units().get();
	if (result) result = civ3::call_at(c, depth, civ3_operator_delete, {result});
	r.start_units() = nullptr;
	r.start_unit_count() = 0;
	r.civ() = Leader::default_civ;
	r.color() = 0;
	r.skip_first_turn() = 0;
	r.start_embassies() = 0;
	r.unknown_64() = 1;
	return result;
}

// set_start_tech_count(n): the techs freed, and n allocated, each -1.
// Returns what the original leaves: n for a positive n, else 0.
CIV3_THISCALL(biq_leader_set_start_tech_count, 1) {
	const Leader r(c, c.ecx);
	const uint32_t n = A(0);
	const Holding esi(c, &Cpu::esi, r.addr);
	if (const uint32_t techs = r.start_techs().get()) civ3::call_at(c, 4, civ3_operator_delete, {techs});
	r.start_techs() = nullptr;
	r.start_tech_count() = static_cast<int32_t>(n);
	if (!n) return 0;
	r.start_techs().set(civ3::call_at(c, 4, civ3_operator_new, {n << 2}));
	int32_t i = 0;
	while (i < r.start_tech_count()) r.start_techs()[static_cast<uint32_t>(i++)] = -1;
	return static_cast<uint32_t>(i);
}

// set_start_unit_count(n): the units freed, and n kinds allocated, each one
// unit of no type. Returns what the original leaves: n for a positive n,
// else 0.
CIV3_THISCALL(biq_leader_set_start_unit_count, 1) {
	const Leader r(c, c.ecx);
	const uint32_t n = A(0);
	const Holding esi(c, &Cpu::esi, r.addr);
	if (const uint32_t units = r.start_units().get()) civ3::call_at(c, 4, civ3_operator_delete, {units});
	r.start_units() = nullptr;
	r.start_unit_count() = static_cast<int32_t>(n);
	if (!n) return 0;
	r.start_units().set(civ3::call_at(c, 4, civ3_operator_new, {n << 3}));
	int32_t i = 0;
	while (i < r.start_unit_count()) {
		r.start_units()[static_cast<uint32_t>(i)].count() = 1;
		r.start_units()[static_cast<uint32_t>(i)].unit_type() = -1;
		++i;
	}
	return static_cast<uint32_t>(i);
}

CIV3_THISCALL(biq_leader_construct, 0) {
	const Leader r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr);
	r.start_units() = nullptr;
	r.start_techs() = nullptr;
	civ3::method_at(c, 4, civ3_biq_leader_reset, r.addr, {0});
	return r.addr;
}

// The destructor, which the arrays' destructor iterator calls: both arrays
// freed. Returns what the last setter leaves.
CIV3_THISCALL(biq_leader_destruct, 0) {
	const Holding esi(c, &Cpu::esi, c.ecx);
	civ3::method_at(c, 4, civ3_biq_leader_set_start_tech_count, c.esi, {0});
	return civ3::method_at(c, 4, civ3_biq_leader_set_start_unit_count, c.esi, {0});
}

// The reader (civ3/include/civ3/game/biq/reader.h): the arrays of starting
// units and techs reallocated from their counts in the file as the setters
// do, the group from the difficulty to skip_first_turn, which clears the
// latter if it stops early, and start_embassies, cleared where the record
// ends before it. A record whose unknown_64 is below 1, as the reader clears
// it before reading, gets the default difficulty for 6. Returns fseek's
// result.
//
// Steam keeps the file in ebp and the counts' addresses in edi while it reads
// them, GOG the other way round; ebx holds each count once read. Both save
// the two below their frame from the units' count to the techs' arrays.
CIV3_THISCALL(biq_leader_read, 1) {
	const Leader r(c, c.ecx);
	const uint32_t f = A(0);
	constexpr auto file_reg = civ3::release_is_gog ? &Cpu::edi : &Cpu::ebp;
	constexpr auto temp_reg = civ3::release_is_gog ? &Cpu::ebp : &Cpu::edi;
	const Holding esi(c, &Cpu::esi, r.addr), file(c, file_reg, f);
	r.unknown_64() = 0;
	civ3::biq::RecordReader in(c, 8, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.group({{r.custom_civ_data().addr, 4}, {r.human().addr, 4}});
	in.field(r.name().addr, 0x28);
	{
		in.set_depth(0x10);
		const Holding ebx(c, &Cpu::ebx, c.ebx), temp(c, temp_reg, c.*temp_reg);
		// A count read, and its array reallocated as the setter does, with
		// `init` for each element.
		auto counted = [&](uint32_t count_at, uint32_t array_at, uint32_t shift, auto init) {
			c.*temp_reg = count_at;
			in.field(count_at, 4);
			const uint32_t n = rc::rd32(c.mem, count_at);
			c.ebx = n;
			if (const uint32_t old = rc::rd32(c.mem, array_at)) civ3::call_at(c, 0x10, civ3_operator_delete, {old});
			rc::wr32(c.mem, array_at, 0);
			rc::wr32(c.mem, count_at, n);
			if (!n) return;
			rc::wr32(c.mem, array_at, civ3::call_at(c, 0x10, civ3_operator_new, {n << shift}));
			for (int32_t i = 0; i < static_cast<int32_t>(rc::rd32(c.mem, count_at)); ++i)
				init(rc::rd32(c.mem, array_at), static_cast<uint32_t>(i));
		};
		if (in.left() >= 4)
			counted(r.start_unit_count().addr, r.start_units().addr, 3, [&](uint32_t a, uint32_t i) {
				rc::wr32(c.mem, a + 8 * i, 1);
				rc::wr32(c.mem, a + 8 * i + 4, 0xFFFFFFFFu);
			});
		if (const uint32_t n = static_cast<uint32_t>(r.start_unit_count().get()); n && r.start_units())
			in.field(r.start_units().get(), n << 3);
		if (in.field(r.gender().addr, 4) && in.left() >= 4)
			counted(r.start_tech_count().addr, r.start_techs().addr, 2,
			        [&](uint32_t a, uint32_t i) { rc::wr32(c.mem, a + 4 * i, 0xFFFFFFFFu); });
	}
	in.set_depth(8);
	if (const uint32_t n = static_cast<uint32_t>(r.start_tech_count().get()); n && r.start_techs())
		in.field(r.start_techs().get(), n << 2);
	if (!in.group({{r.difficulty().addr, 4}, {r.initial_era().addr, 4}, {r.start_cash().addr, 4},
	               {r.government().addr, 4}, {r.civ().addr, 4}, {r.color().addr, 4}, {r.skip_first_turn().addr, 4}}))
		r.skip_first_turn() = 0;
	in.field(r.unknown_64().addr, 4);
	if (!in.field(r.start_embassies().addr, 1)) r.start_embassies() = 0;
	if (r.unknown_64() < 1 && r.difficulty() == Leader::old_default_difficulty)
		r.difficulty() = Leader::default_difficulty;
	return in.finish();
}
