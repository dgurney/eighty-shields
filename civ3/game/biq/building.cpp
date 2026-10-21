// The scenario's buildings, its BLDG section (docs/re/bic.md, "BLDG, TECH,
// GOVT, RACE and CTZN"): a record's init and reader, the array's resize and
// the section's reader. The code is the same in both releases but for the
// test of the section reader's version compares, which differs for a NaN.
//
// They run as the scenario loads, inside the loader's frame, so they call at
// the original's depths with the callee-saved registers the original holds
// there, which their callees save.

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "records.h"
#include "version.h"

CIV3_HAND_WRITTEN(biq_building_init);
CIV3_HAND_WRITTEN(biq_building_read);
CIV3_HAND_WRITTEN(scenario_resize_buildings);

namespace {

using civ3::Holding;
using civ3::Scenario;
using civ3::biq::Building;
using rc::Cpu;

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
// The calls after which the original pops the arguments that piled up.
constexpr bool pops_after[15] = {false, false, false, true, false, false, false, false, false, true};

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
	const Holding esi(c, &Cpu::esi, b.addr), ebx(c, &Cpu::ebx, 0);
	b.unread() = 0;
	// The calls' arguments pile up on the stack, popped after the first six,
	// the next six and the last five.
	civ3::biq::copy_text(c, 0xc, b.name().addr, civ3::globals::str_new_building, 0x1f);
	b.name().bytes()[0x1f] = 0;
	civ3::biq::copy_text(c, 0x18, b.civilopedia().addr, civ3::globals::ansi_empty, 0x1f);
	b.civilopedia().bytes()[0x1f] = 0;
	const Holding edi(c, &Cpu::edi, 0xFFFFFFFFu);
	b.required_resources()[0] = -1;
	b.required_resources()[1] = -1;
	b.required_building() = -1;
	civ3::Field<int32_t> limited[15] = {
		b.cost(), b.culture(), b.bombard_defence(), b.naval_bombard_defence(), b.defence_bonus(), b.maintenance(),
		b.happy_all_cities(), b.happy(), b.unhappy_all_cities(), b.unhappy(), b.required_building_count(),
		b.air_power(), b.naval_power(), b.pollution(), b.production(),
	};
	uint32_t depth = 0x24, result = 0;
	for (uint32_t k = 0; k < 15; ++k) {
		result = civ3::call_at(c, depth, civ3_clamp_int, {static_cast<uint32_t>(clamps[k].value),
		                                                  static_cast<uint32_t>(clamps[k].least),
		                                                  static_cast<uint32_t>(clamps[k].most)});
		limited[k] = static_cast<int32_t>(result);
		// naval_defence_bonus, which has no limit, is set with defence_bonus.
		if (k == 4) b.naval_defence_bonus() = 0;
		depth = pops_after[k] ? 0xc : depth + 0xc;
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
	return result;
}

// read(file): the record, then the conversion of an older format (a format
// of 0 kept the flavours in the characteristics; one below 3 a flag in the
// wonders', below 4 one in the small wonders'), and the rest skipped.
// Returns fseek's result.
CIV3_THISCALL(biq_building_read, 1) {
	const Building b(c, c.ecx);
	const uint32_t file = A(0);
	const Holding esi(c, &Cpu::esi, b.addr), edi(c, &Cpu::edi, file), ebx(c, &Cpu::ebx, c.ebx);
	civ3::biq::RecordReader r(c, 0xc, file, b.unread().addr);
	r.read_length();
	r.field(b.description().addr, 0x40);
	r.field(b.name().addr, 0x20) && r.field(b.civilopedia().addr, 0x20);
	for (uint32_t at = b.doubles_happiness_of().addr; at <= b.obsolete_by().addr; at += 4)
		if (!r.field(at, 4)) break;
	r.field(b.required_resources().addr, 8);
	bool all = true;
	for (uint32_t at = b.flags().addr; at <= b.format().addr && all; at += 4) {
		// ebx points at `format` from its read on, and where one fails.
		if (at == b.format().addr || r.left() < 4) c.ebx = b.format().addr;
		all = r.field(at, 4);
	}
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
		if (wonders & 0x8000) b.flags() |= Building::from_wonder_bit_15;
		b.wonder_flags() = wonders & ~0x8000u;
	}
	if (format < 4) {
		const uint32_t small = b.small_wonder_flags();
		if (small & 0x200) b.flags() |= Building::from_small_wonder_bit_9;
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
	return civ3::biq::resize_records(c, s.addr, s.buildings().addr, s.building_count().addr, static_cast<int32_t>(A(0)),
	                                 civ3::elem_size<Building>, civ3_biq_building_init,
	                                 civ3::entries::scenario_resize_buildings_unwind);
}

// The section's reader(file): the tag and count, the array resized, each
// record read; only the first building keeps center_of_empire, and a
// spaceship part below -1 is -1. Then what a scenario before 2.08 lacks and
// one before 11.18 has, with the debugger told. The version is a float the
// x87 makes, compared as the original's (unrounded with 2.08, rounded to a
// float with 11.18). Returns what the original leaves in eax: the count
// after the second conversion, else the status word over the first's.
CIV3_THISCALL(scenario_read_buildings, 1) {
	constexpr uint32_t depth = 0x20;
	const Scenario s(c, c.ecx);
	const uint32_t file = A(0), arg = c.esp + 4, tag = c.esp - 0xc, count = c.esp - 0x10;
	const Holding esi(c, &Cpu::esi, s.addr), ebp(c, &Cpu::ebp, file), ebx(c, &Cpu::ebx, c.ebx),
		edi(c, &Cpu::edi, c.edi);
	// The two reads' arguments pile up.
	civ3::direct<civ3::crt::fread>(c, depth, tag, 4, 1, file);
	civ3::direct<civ3::crt::fread>(c, depth + 0x10, count, 4, 1, file);
	civ3::method_at(c, depth, civ3_scenario_resize_buildings, s.addr, {rc::rd32(c.mem, count)});
	c.ebx = 0;
	// Whether a building has kept center_of_empire: a byte of the argument's
	// slot.
	rc::wr8(c.mem, arg, 0);
	for (int32_t k = 0; k < s.building_count(); ++k) {
		c.ebx = static_cast<uint32_t>(k);
		c.edi = static_cast<uint32_t>(k) * civ3::elem_size<Building>;
		civ3::method_at(c, depth, civ3_biq_building_read, s.buildings()[c.ebx].addr, {file});
		const Building b = s.buildings()[c.ebx];
		if (b.flags() & Building::center_of_empire) {
			if (rc::rd8(c.mem, arg)) b.flags() &= ~Building::center_of_empire;
			else rc::wr8(c.mem, arg, 1);
		}
		if (b.spaceship_part() < -1) b.spaceship_part() = -1;
	}
	if (s.building_count() > 0) c.ebx = static_cast<uint32_t>(s.building_count().get());
	civ3::biq::Version version(c, s);
	version.keep(arg);
	uint32_t eax = 0;
	if (version.unrounded_below(eax, added_in)) {
		civ3::import_at(c, depth, civ3::imports::OutputDebugStringA, {civ3::globals::str_buildings_added_2_08});
		const int32_t n = s.building_count();
		eax = static_cast<uint32_t>(n);
		for (int32_t k = 0; k < n; ++k) {
			const Building b = s.buildings()[static_cast<uint32_t>(k)];
			if (b.small_wonder_flags() & 1) b.small_wonder_flags() |= Building::requires_victorious_army;
			if (b.small_wonder_flags() & 2) b.small_wonder_flags() |= Building::requires_victorious_army;
			if (b.small_wonder_flags() & Building::builds_larger_armies) b.armies_required() = 3;
			eax = static_cast<uint32_t>(k + 1) * civ3::elem_size<Building>;
		}
		c.edi = n > 0 ? Building::requires_victorious_army : c.edi;
		c.ebx = n > 0 ? (c.ebx & ~0xFFu) | 2 : c.ebx;
	}
	if (version.below(eax, removed_in)) {
		civ3::import_at(c, depth, civ3::imports::OutputDebugStringA, {civ3::globals::str_buildings_removed_11_18});
		eax = static_cast<uint32_t>(s.building_count().get());
		for (int32_t k = 0; k < s.building_count(); ++k)
			s.buildings()[static_cast<uint32_t>(k)].flags() &= ~Building::removed_in_11_18;
	}
	return eax;
}
