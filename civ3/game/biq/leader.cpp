// The scenario's LEAD records: their
// constructor, reset, destructor, reader, write and the setters of their
// starting units and techs.

#include "civ3/game/biq/leader.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/clamp.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

using civ3::biq::Leader;

// reset(human): nothing set up but whether it is human, the arrays freed.
// Returns what the original leaves: the start units' delete's result, or 0
// without them.
uint32_t civ3::game::biq_leader_reset(civ3::biq::Leader* r, const uint32_t human) {
	r->custom_civ_data = 0;
	r->human = static_cast<int32_t>(human);
	r->name.assign_padded("");
	r->gender = 0;
	r->difficulty = Leader::default_difficulty;
	r->initial_era = 0;
	r->start_cash = 0;
	r->government = -1;
	if (const gaddr<int32_t> techs = r->start_techs) civ3::crt::operator_delete(techs);
	r->start_techs = nullptr;
	r->start_tech_count = 0;
	// The units' pointer, which is null where none is freed, or the
	// delete's result.
	uint32_t result = 0;
	if (civ3::biq::StartUnit* units = r->start_units) {
		civ3::crt::operator_delete(units);
		result = 0u;
	}
	r->start_units = nullptr;
	r->start_unit_count = 0;
	r->civ = Leader::default_civ;
	r->color = 0;
	r->skip_first_turn = 0;
	r->start_embassies = 0;
	r->unknown_64 = 1;
	return result;
}
// set_start_tech_count(n): the techs freed, and n allocated, each -1.
// Returns what the original leaves: n for a positive n, else 0.
uint32_t civ3::game::biq_leader_set_start_tech_count(civ3::biq::Leader* r, const uint32_t n) {
	if (const gaddr<int32_t> techs = r->start_techs) civ3::crt::operator_delete(techs);
	r->start_techs = nullptr;
	r->start_tech_count = static_cast<int32_t>(n);
	if (!n) return 0;
	r->start_techs = civ3::crt::operator_new(n << 2).as<int32_t>();
	int32_t i = 0;
	while (i < r->start_tech_count) r->start_techs[i++] = -1;
	return static_cast<uint32_t>(i);
}
// set_start_unit_count(n): the units freed, and n kinds allocated, each one
// unit of no type. Returns what the original leaves: n for a positive n,
// else 0.
uint32_t civ3::game::biq_leader_set_start_unit_count(civ3::biq::Leader* r, const uint32_t n) {
	if (civ3::biq::StartUnit* units = r->start_units) civ3::crt::operator_delete(units);
	r->start_units = nullptr;
	r->start_unit_count = static_cast<int32_t>(n);
	if (!n) return 0;
	r->start_units = static_cast<civ3::biq::StartUnit*>(civ3::crt::operator_new(n << 3));
	int32_t i = 0;
	while (i < r->start_unit_count) {
		r->start_units[static_cast<uint32_t>(i)].count = 1;
		r->start_units[static_cast<uint32_t>(i)].unit_type = -1;
		++i;
	}
	return static_cast<uint32_t>(i);
}
// set_start_unit(i, type, count): its i-th kind of start unit, `count`
// (1 to 25) of `type`. Returns what the original leaves: the array.
civ3::biq::StartUnit* civ3::game::biq_leader_set_start_unit(civ3::biq::Leader* r, uint32_t index, int32_t type, int32_t count) {
	civ3::biq::StartUnit* u = &r->start_units[index];
	u->count = count < 1 ? 1 : count > 25 ? 25 : count;
	u->unit_type = type;
	return r->start_units;
}
// assign(other): its fields copied from other's but unknown_64 (the name at
// most 39 characters, NUL-ended; the start cash clamped to 0 to 1000000
// and the colour to 0 to 32, as clamp_int and the setters do) and its
// arrays made anew of other's counts: the units' counts clamped to 1 to 25.
// Returns this.
civ3::biq::Leader* civ3::game::biq_leader_assign(civ3::biq::Leader* r, civ3::biq::Leader* o) {
	r->unread = o->unread;
	r->custom_civ_data = o->custom_civ_data;
	r->human = o->human;
	r->name.assign_padded(o->name.view());
	const int32_t units = o->start_unit_count;
	if (civ3::biq::StartUnit* old = r->start_units) civ3::crt::operator_delete(old);
	r->start_units = nullptr;
	r->start_unit_count = units;
	if (units) {
		r->start_units = static_cast<civ3::biq::StartUnit*>(civ3::crt::operator_new(static_cast<uint32_t>(units) * 8));
		for (int32_t i = 0; i < r->start_unit_count; ++i)
			civ3::game::biq_leader_set_start_unit(r, static_cast<uint32_t>(i), static_cast<int32_t>(0xffffffff), 1);
	}
	for (int32_t i = 0; i < r->start_unit_count; ++i) {
		civ3::biq::StartUnit* from = &o->start_units[static_cast<uint32_t>(i)];
		const int32_t type = from->unit_type;
		const auto count = static_cast<uint32_t>(civ3::clamp_int(from->count, 1, 25));
		r->start_units[static_cast<uint32_t>(i)].count = static_cast<int32_t>(count);
		r->start_units[static_cast<uint32_t>(i)].unit_type = type;
	}
	r->gender = o->gender;
	const int32_t techs = o->start_tech_count;
	if (const gaddr<int32_t> old = r->start_techs) civ3::crt::operator_delete(old);
	r->start_techs = nullptr;
	r->start_tech_count = techs;
	if (techs) {
		r->start_techs = civ3::crt::operator_new(static_cast<uint32_t>(techs) * 4).as<int32_t>();
		for (int32_t i = 0; i < r->start_tech_count; ++i) r->start_techs[i] = -1;
	}
	for (int32_t i = 0; i < r->start_tech_count; ++i)
		r->start_techs[i] = o->start_techs[i];
	r->difficulty = o->difficulty;
	r->initial_era = o->initial_era;
	r->start_cash = civ3::clamp_int(o->start_cash, 0, 1000000);
	r->government = o->government;
	r->civ = o->civ;
	const int32_t color = o->color;
	r->color = color < 0 ? 0 : color > 32 ? 32 : color;
	r->skip_first_turn = o->skip_first_turn;
	r->start_embassies = o->start_embassies;
	return r;
}
civ3::biq::Leader* civ3::game::biq_leader_construct(civ3::biq::Leader* r) {
	r->start_units = nullptr;
	r->start_techs = nullptr;
	civ3::game::biq_leader_reset(r, 0);
	return r;
}
// The destructor, which the arrays' destructor iterator calls: both arrays
// freed. Returns what the last setter leaves.
uint32_t civ3::game::biq_leader_destruct(civ3::biq::Leader* r) {
	civ3::game::biq_leader_set_start_tech_count(r, 0);
	return civ3::game::biq_leader_set_start_unit_count(r, 0);
}
// The reader (civ3/include/civ3/game/biq/reader.h): the arrays of starting
// units and techs reallocated from their counts in the file as the setters
// do, the group from the difficulty to skip_first_turn, which clears the
// latter if it stops early, and start_embassies, cleared where the record
// ends before it. A record whose unknown_64 is below 1, as the reader clears
// it before reading, gets the default difficulty for 6. Returns fseek's
// result.
int32_t civ3::biq::leader::read(Leader* r, gaddr<CrtFile> f) {
	r->unknown_64 = 0;
	civ3::biq::RecordReader in(f, &r->unread);
	in.read_length(&r->unread);
	in.group({{&r->custom_civ_data, 4}, {&r->human, 4}});
	in.field(r->name.ptr(), 0x28);
	{
		// A count read, and its array reallocated as the setter does, with
		// `init` for each element.
		auto counted = [&]<class P, class Init>(int32_t& count, P& array, uint32_t shift, Init init) {
			in.field(count);
			const uint32_t n = static_cast<uint32_t>(count);
			if (const P old = array) crt::operator_delete(old);
			array = nullptr;
			count = static_cast<int32_t>(n);
			if (!n) return;
			array = static_cast<decltype(&array[0])>(crt::operator_new(n << shift));
			for (int32_t i = 0; i < count; ++i)
				init(&array[i]);
		};
		if (in.left() >= 4)
			counted(r->start_unit_count, r->start_units, 3, [](StartUnit* unit) {
				unit->count = 1;
				unit->unit_type = -1;
			});
		if (const uint32_t n = static_cast<uint32_t>(r->start_unit_count); n && r->start_units)
			in.field(r->start_units, n << 3);
		if (in.field(&r->gender, 4) && in.left() >= 4)
			counted(r->start_tech_count, r->start_techs, 2, [](int32_t* tech) { *tech = -1; });
	}
	if (const uint32_t n = static_cast<uint32_t>(r->start_tech_count); n && r->start_techs)
		in.field(r->start_techs, n << 2);
	if (!in.group({{&r->difficulty, 4}, {&r->initial_era, 4}, {&r->start_cash, 4},
	               {&r->government, 4}, {&r->civ, 4}, {&r->color, 4}, {&r->skip_first_turn, 4}}))
		r->skip_first_turn = 0;
	in.field(&r->unknown_64, 4);
	if (!in.field(&r->start_embassies, 1)) r->start_embassies = 0;
	if (r->unknown_64 < 1 && r->difficulty == Leader::old_default_difficulty)
		r->difficulty = Leader::default_difficulty;
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, each array as one after its count where the record
// has both a count that is not 0 and the array, whatever the count. unread
// is not written: the length goes from the file's slot. Returns fseek's
// result.
int32_t civ3::biq::leader::write(Leader* r, gaddr<CrtFile> file) {
	RecordWriter w(file);
	w.fields(r->custom_civ_data, r->human, r->name, r->start_unit_count);
	if (const uint32_t n = static_cast<uint32_t>(r->start_unit_count); n && r->start_units)
		w.field(r->start_units, n << 3);
	w.fields(r->gender, r->start_tech_count);
	if (const uint32_t n = static_cast<uint32_t>(r->start_tech_count); n && r->start_techs)
		w.field(r->start_techs, n << 2);
	w.fields(r->difficulty, r->initial_era, r->start_cash, r->government, r->civ, r->color,
	         r->skip_first_turn, r->unknown_64, r->start_embassies);
	return w.finish();
}

