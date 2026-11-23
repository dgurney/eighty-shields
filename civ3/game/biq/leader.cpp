// The scenario's LEAD records: their
// constructor, reset, destructor, reader, write and the setters of their
// starting units and techs.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(biq_leader_reset);
CIV3_HAND_WRITTEN(biq_leader_set_start_tech_count);
CIV3_HAND_WRITTEN(biq_leader_set_start_unit_count);
CIV3_HAND_WRITTEN(biq_leader_set_start_unit);
CIV3_HAND_WRITTEN(clamp_int);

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

// set_start_unit(i, type, count): its i-th kind of start unit, `count`
// (1 to 25) of `type`. Returns what the original leaves: the array.
CIV3_THISCALL(biq_leader_set_start_unit, 3) {
	const Leader r(c, c.ecx);
	const auto count = static_cast<int32_t>(A(2));
	const civ3::biq::StartUnit u = r.start_units()[A(0)];
	u.count() = count < 1 ? 1 : count > 25 ? 25 : count;
	u.unit_type() = static_cast<int32_t>(A(1));
	return r.start_units().get();
}

// assign(other): its fields copied from other's but unknown_64 (the name at
// most 39 characters, NUL-ended; the start cash clamped to 0 to 1000000
// and the colour to 0 to 32, as clamp_int and the setters do) and its
// arrays made anew of other's counts: the units' counts clamped to 1 to 25.
// Returns this.
CIV3_THISCALL(biq_leader_assign, 1) {
	constexpr uint32_t depth = 0xc;
	const Leader r(c, c.ecx), o(c, A(0));
	r.unread() = o.unread().get();
	r.custom_civ_data() = o.custom_civ_data().get();
	r.human() = o.human().get();
	r.name().set(o.name().get());
	const int32_t units = o.start_unit_count();
	if (const uint32_t old = r.start_units().get()) civ3::direct_at<civ3::crt::operator_delete>(c, depth, old);
	r.start_units() = nullptr;
	r.start_unit_count() = units;
	if (units) {
		r.start_units().set(civ3::direct_at<civ3::crt::operator_new>(c, depth, static_cast<uint32_t>(units) * 8).addr);
		for (int32_t i = 0; i < r.start_unit_count(); ++i)
			civ3::method_at(c, depth, civ3_biq_leader_set_start_unit, r.addr, {static_cast<uint32_t>(i), 0xffffffff, 1});
	}
	for (int32_t i = 0; i < r.start_unit_count(); ++i) {
		const civ3::biq::StartUnit from = o.start_units()[static_cast<uint32_t>(i)];
		const int32_t type = from.unit_type();
		const auto count = civ3::call_at(c, depth + 4, civ3_clamp_int, {static_cast<uint32_t>(from.count().get()), 1, 25});
		r.start_units()[static_cast<uint32_t>(i)].count() = static_cast<int32_t>(count);
		r.start_units()[static_cast<uint32_t>(i)].unit_type() = type;
	}
	r.gender() = o.gender().get();
	const int32_t techs = o.start_tech_count();
	if (const uint32_t old = r.start_techs().get()) civ3::direct_at<civ3::crt::operator_delete>(c, depth, old);
	r.start_techs() = nullptr;
	r.start_tech_count() = techs;
	if (techs) {
		r.start_techs().set(civ3::direct_at<civ3::crt::operator_new>(c, depth, static_cast<uint32_t>(techs) * 4).addr);
		for (int32_t i = 0; i < r.start_tech_count(); ++i) r.start_techs()[static_cast<uint32_t>(i)] = -1;
	}
	for (int32_t i = 0; i < r.start_tech_count(); ++i)
		r.start_techs()[static_cast<uint32_t>(i)] = o.start_techs()[static_cast<uint32_t>(i)].get();
	r.difficulty() = o.difficulty().get();
	r.initial_era() = o.initial_era().get();
	r.start_cash() = static_cast<int32_t>(civ3::call_at(c, depth, civ3_clamp_int, {static_cast<uint32_t>(o.start_cash().get()), 0, 1000000}));
	r.government() = o.government().get();
	r.civ() = o.civ().get();
	const int32_t color = o.color();
	r.color() = color < 0 ? 0 : color > 32 ? 32 : color;
	r.skip_first_turn() = o.skip_first_turn().get();
	r.start_embassies() = o.start_embassies().get();
	return r.addr;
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
