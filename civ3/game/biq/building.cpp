// The scenario's buildings, its BLDG section: a record's init, reader and
// write, the array's resize and the section's reader.

#include "platform/process.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "records.h"
#include "version.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"

CIV3_HAND_WRITTEN(biq_building_init);
CIV3_HAND_WRITTEN(biq_building_read);
CIV3_HAND_WRITTEN(scenario_resize_buildings);

namespace {

using civ3::Scenario;
using civ3::biq::Building;

// The editor's limits of the fields that the init gives with clamp_int (the
// value, the least, the most), in the order of their calls.
struct Clamp {
	int32_t value, least, most;
};
constexpr Clamp clamps[15] = {
	{0, 0, 1000}, {0, -100, 100}, {0, 0, 1000}, {0, 0, 1000}, {0, 0, 1000}, // cost to defence_bonus
	{0, 0, 100}, {0, 0, 255}, {0, 0, 255}, {0, 0, 255}, {0, 0, 255},       // maintenance to unhappy
	{1, 1, 25}, {0, 0, 1000}, {0, 0, 1000}, {0, -100, 100}, {0, 0, 100},   // required_building_count to production
};

// The scenario versions (major + minor / 100) before which the section's
// reader converts what a version added or removed.
constexpr float added_in = 2.08f, removed_in = 11.18f;

} // namespace

// The init, which the resize calls for each record of a new array: the name
// "New Building", no key, no building, tech or resource it depends on, the
// editor's least values, which its limits give through clamp_int, and the
// current format's defaults. The description and flavours are left as they
// are. Returns the last limit's value, 0.
CIV3_THISCALL(biq_building_init, 0) {
	const Building b(c, c.ecx);
	b.unread() = 0;
	b.name() = civ3::ptr(c, civ3::globals::str_new_building);
	b.civilopedia() = civ3::ptr(c, civ3::globals::ansi_empty);
	b.required_resources()[0] = -1;
	b.required_resources()[1] = -1;
	b.required_building() = -1;
	civ3::Field<int32_t> limited[15] = {
		b.cost(), b.culture(), b.bombard_defence(), b.naval_bombard_defence(), b.defence_bonus(), b.maintenance(),
		b.happy_all_cities(), b.happy(), b.unhappy_all_cities(), b.unhappy(), b.required_building_count(),
		b.air_power(), b.naval_power(), b.pollution(), b.production(),
	};
	int32_t result = 0;
	for (uint32_t k = 0; k < 15; ++k) {
		result = civ3::biq::clamped(c, clamps[k].value, clamps[k].least, clamps[k].most);
		limited[k] = result;
		// naval_defence_bonus, which has no limit, is set with defence_bonus.
		if (k == 4) b.naval_defence_bonus() = 0;
	}
	b.required_government() = -1;
	b.spaceship_part() = -1;
	b.required_tech() = -1;
	b.gain_in_every_city() = -1;
	b.gain_on_continent() = -1;
	b.doubles_happiness_of() = -1;
	b.obsolete_by() = -1;
	b.unit_produced() = -1;
	b.flags() = 0;
	b.characteristics() = 0;
	b.small_wonder_flags() = 0;
	b.wonder_flags() = 0;
	b.unit_frequency() = 1;
	b.armies_required() = 0;
	return static_cast<uint32_t>(result);
}

// read(file): the record, then the conversion of an older format (a format
// of 0 kept the flavours in the characteristics; one below 3 a flag in the
// wonders', below 4 one in the small wonders'), and the rest skipped.
// Returns fseek's result.
CIV3_THISCALL(biq_building_read, 1) {
	const Building b(c, c.ecx);
	const uint32_t file = A(0);
	civ3::biq::RecordReader r(c, file, b.unread().addr);
	r.read_length();
	r.field(b.description().addr, 0x40);
	r.field(b.name().addr, 0x20) && r.field(b.civilopedia().addr, 0x20);
	for (uint32_t at = b.doubles_happiness_of().addr; at <= b.obsolete_by().addr; at += 4)
		if (!r.field(at, 4)) break;
	r.field(b.required_resources().addr, 8);
	bool all = true;
	for (uint32_t at = b.flags().addr; at <= b.format().addr && all; at += 4) all = r.field(at, 4);
	if (!all) b.format() = 0;
	if (!r.field(b.unit_produced().addr, 4)) b.unit_produced() = -1;
	if (!r.field(b.unit_frequency().addr, 4)) b.unit_frequency() = 1;
	if (b.format() == 0 && b.characteristics() & Building::old_flavours) {
		const uint32_t old = b.characteristics();
		for (uint32_t bit = 10; bit <= 16; ++bit)
			if (old & 1u << bit) b.flavours() |= 1u << (bit - 10);
		b.characteristics() = old & ~Building::old_flavours;
	}
	const int32_t format = b.format();
	if (format < 3) {
		const uint32_t wonders = b.wonder_flags();
		if (wonders & 0x8000) b.flags() |= Building::produces_unit;
		b.wonder_flags() = wonders & ~0x8000u;
	}
	if (format < 4) {
		const uint32_t small = b.small_wonder_flags();
		if (small & 0x200) b.flags() |= Building::required_resources_in_radius;
		b.small_wonder_flags() = small & ~0x200u;
	}
	b.format() = Building::current_format;
	return r.finish();
}

// resize(count): the array freed and a new one of `count` records, each
// init'ed; none for a count of 0 or less, or if the allocation fails. The
// count is stored anyway. Returns the last init's result, or what the
// original's path leaves in eax.
CIV3_THISCALL(scenario_resize_buildings, 1) {
	const Scenario s(c, c.ecx);
	return civ3::biq::resize_records(c, s.buildings().addr, s.building_count().addr, static_cast<int32_t>(A(0)),
	                                 civ3::elem_size<Building>, civ3_biq_building_init);
}

// The section's reader: the tag and count, the array resized, each record
// read; only the first building keeps center_of_empire, and a spaceship part
// below -1 is -1. Then what a scenario before 2.08 lacks and one before 11.18
// has, with the debugger told. The version is a float the x87 makes,
// compared as the original's (unrounded with 2.08, rounded to a float with
// 11.18).
void civ3::biq::read_buildings(rc::Cpu& c, Scenario s, gaddr<CrtFile> file) {
	// The tag and the count are read into the frame, and the calls are below
	// them; the version's float goes to the argument's slot.
	constexpr uint32_t depth = 0x10;
	const uint32_t tag = c.esp - 0xc, count = c.esp - depth;
	direct_at<crt::fread>(c, depth, tag, 4u, 1u, file);
	direct_at<crt::fread>(c, depth, count, 4u, 1u, file);
	method_at(c, depth, civ3_scenario_resize_buildings, s.addr, {rc::rd32(c.mem, count)});
	bool center_kept = false;
	for (int32_t k = 0; k < s.building_count(); ++k) {
		const Building b = s.buildings()[static_cast<uint32_t>(k)];
		method_at(c, depth, civ3_biq_building_read, b.addr, {file.addr});
		if (b.flags() & Building::center_of_empire) {
			if (center_kept) b.flags() &= ~Building::center_of_empire;
			center_kept = true;
		}
		if (b.spaceship_part() < -1) b.spaceship_part() = -1;
	}
	Version version(c, s);
	version.keep(c.esp + 4);
	uint32_t eax = 0;
	if (version.unrounded_below(eax, added_in)) {
		civ3::platform_at<platform::process::debug_output>(c, depth, globals::str_buildings_added_2_08);
		for (int32_t k = 0; k < s.building_count(); ++k) {
			const Building b = s.buildings()[static_cast<uint32_t>(k)];
			if (b.small_wonder_flags() & 1) b.small_wonder_flags() |= Building::requires_victorious_army;
			if (b.small_wonder_flags() & 2) b.small_wonder_flags() |= Building::requires_victorious_army;
			if (b.small_wonder_flags() & Building::builds_larger_armies) b.armies_required() = 3;
		}
	}
	if (version.below(eax, removed_in)) {
		civ3::platform_at<platform::process::debug_output>(c, depth, globals::str_buildings_removed_11_18);
		for (int32_t k = 0; k < s.building_count(); ++k)
			s.buildings()[static_cast<uint32_t>(k)].flags() &= ~Building::takes_special_bombard;
	}
}

CIV3_ADAPTER(scenario_read_buildings, civ3::biq::read_buildings);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, the resources as one as it reads them. Returns
// fseek's result.
int32_t civ3::biq::building::write(rc::Cpu& c, Building b, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(b.description(), b.name(), b.civilopedia(), b.doubles_happiness_of(), b.gain_in_every_city(),
	         b.gain_on_continent(), b.required_building(), b.cost(), b.culture(), b.bombard_defence(),
	         b.naval_bombard_defence(), b.defence_bonus(), b.naval_defence_bonus(), b.maintenance(),
	         b.happy_all_cities(), b.happy(), b.unhappy_all_cities(), b.unhappy(), b.required_building_count(),
	         b.air_power(), b.naval_power(), b.pollution(), b.production(), b.required_government(),
	         b.spaceship_part(), b.required_tech(), b.obsolete_by(), b.required_resources(), b.flags(),
	         b.characteristics(), b.small_wonder_flags(), b.wonder_flags(), b.armies_required(), b.flavours(),
	         b.format(), b.unit_produced(), b.unit_frequency());
	return w.finish();
}

CIV3_ADAPTER(biq_building_write, civ3::biq::building::write);

// building_civilopedia_kind(b): the kind of b's Civilopedia entry
// (Civilopedia::Kind), which its links name: a great wonder's, a small
// wonder's, or an improvement's.
CIV3_CDECL(building_civilopedia_kind) {
	const uint32_t traits = civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[A(0)].characteristics();
	if (traits & Building::wonder) return 0xa;
	return (traits & Building::small_wonder) ? 0xb : 5;
}
