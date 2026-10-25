// The scenario's LEAD records (docs/re/bic.md, "The other sections"): their
// constructor, reset, destructor, reader, write and the setters of their
// starting units and techs. The code is the same in both releases but for
// the destructor's and the write's scheduling.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(biq_leader_reset);
CIV3_HAND_WRITTEN(biq_leader_set_start_tech_count);
CIV3_HAND_WRITTEN(biq_leader_set_start_unit_count);

using civ3::biq::Leader;

// reset(human): nothing set up but whether it is human, the arrays freed.
// Returns what the original leaves: the start units' delete's result, or 0
// without them.
CIV3_THISCALL(biq_leader_reset, 1) {
	const Leader r(c, c.ecx);
	const uint32_t human = A(0);
	r.custom_civ_data() = 0;
	r.human() = static_cast<int32_t>(human);
	r.name() = civ3::ptr(c, civ3::globals::ansi_empty);
	r.gender() = 0;
	r.difficulty() = Leader::default_difficulty;
	r.initial_era() = 0;
	r.start_cash() = 0;
	r.government() = -1;
	if (const uint32_t techs = r.start_techs().get()) civ3::direct<civ3::crt::operator_delete>(c, techs);
	r.start_techs() = nullptr;
	r.start_tech_count() = 0;
	uint32_t result = r.start_units().get();
	if (result) {
		civ3::direct<civ3::crt::operator_delete>(c, result);
		result = c.eax;
	}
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
	if (const uint32_t techs = r.start_techs().get()) civ3::direct<civ3::crt::operator_delete>(c, techs);
	r.start_techs() = nullptr;
	r.start_tech_count() = static_cast<int32_t>(n);
	if (!n) return 0;
	r.start_techs().set(civ3::direct<civ3::crt::operator_new>(c, n << 2).addr);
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
	if (const uint32_t units = r.start_units().get()) civ3::direct<civ3::crt::operator_delete>(c, units);
	r.start_units() = nullptr;
	r.start_unit_count() = static_cast<int32_t>(n);
	if (!n) return 0;
	r.start_units().set(civ3::direct<civ3::crt::operator_new>(c, n << 3).addr);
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
	r.start_units() = nullptr;
	r.start_techs() = nullptr;
	civ3::call_method(c, civ3_biq_leader_reset, r.addr, {0});
	return r.addr;
}

// The destructor, which the arrays' destructor iterator calls: both arrays
// freed. Returns what the last setter leaves.
CIV3_THISCALL(biq_leader_destruct, 0) {
	const uint32_t r = c.ecx;
	civ3::call_method(c, civ3_biq_leader_set_start_tech_count, r, {0});
	return civ3::call_method(c, civ3_biq_leader_set_start_unit_count, r, {0});
}

// The reader (civ3/include/civ3/game/biq/reader.h): the arrays of starting
// units and techs reallocated from their counts in the file as the setters
// do, the group from the difficulty to skip_first_turn, which clears the
// latter if it stops early, and start_embassies, cleared where the record
// ends before it. A record whose unknown_64 is below 1, as the reader clears
// it before reading, gets the default difficulty for 6. Returns fseek's
// result.
CIV3_THISCALL(biq_leader_read, 1) {
	const Leader r(c, c.ecx);
	const uint32_t f = A(0);
	r.unknown_64() = 0;
	civ3::biq::RecordReader in(c, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.group({{r.custom_civ_data().addr, 4}, {r.human().addr, 4}});
	in.field(r.name().addr, 0x28);
	{
		// A count read, and its array reallocated as the setter does, with
		// `init` for each element.
		auto counted = [&](uint32_t count_at, uint32_t array_at, uint32_t shift, auto init) {
			in.field(count_at, 4);
			const uint32_t n = rc::rd32(c.mem, count_at);
			if (const uint32_t old = rc::rd32(c.mem, array_at)) civ3::direct<civ3::crt::operator_delete>(c, old);
			rc::wr32(c.mem, array_at, 0);
			rc::wr32(c.mem, count_at, n);
			if (!n) return;
			rc::wr32(c.mem, array_at, civ3::direct<civ3::crt::operator_new>(c, n << shift).addr);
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

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, each array as one after its count where the record
// has both a count that is not 0 and the array, whatever the count. unread
// is not written: the length goes from the file's slot. Returns fseek's
// result.
int32_t civ3::biq::leader::write(rc::Cpu& c, Leader r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.custom_civ_data(), r.human(), r.name(), r.start_unit_count());
	if (const uint32_t n = static_cast<uint32_t>(r.start_unit_count().get()); n && r.start_units())
		w.field(r.start_units().get(), n << 3);
	w.fields(r.gender(), r.start_tech_count());
	if (const uint32_t n = static_cast<uint32_t>(r.start_tech_count().get()); n && r.start_techs())
		w.field(r.start_techs().get(), n << 2);
	w.fields(r.difficulty(), r.initial_era(), r.start_cash(), r.government(), r.civ(), r.color(),
	         r.skip_first_turn(), r.unknown_64(), r.start_embassies());
	return w.finish();
}

CIV3_ADAPTER(biq_leader_write, civ3::biq::leader::write);
