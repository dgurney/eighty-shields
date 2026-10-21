// The terrains' records (docs/re/bic.md, "PRTO, TERR and GOOD"): their
// constructor and destructor, the bits of the resources they can have, the
// methods of their flags that the TERR section's reader calls, the
// scenario's resize of their array, the reader of a record and the TERR
// section's reader, which converts a file of 12 terrains to 14 and sets up
// what files of older versions lack. The code is the same in both releases.

#include "records.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(terrain_construct);
CIV3_HAND_WRITTEN(terrain_destruct);
CIV3_HAND_WRITTEN(terrain_set_resource_count);
CIV3_HAND_WRITTEN(terrain_share_resource_count);
CIV3_HAND_WRITTEN(terrain_default_landmark);
CIV3_HAND_WRITTEN(terrain_set_causes_disease);
CIV3_HAND_WRITTEN(terrain_set_disease_strength);
CIV3_HAND_WRITTEN(terrain_set_disease_cured);
CIV3_HAND_WRITTEN(terrain_read);
CIV3_HAND_WRITTEN(terrains_resize);
CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(error_message);

namespace {

using civ3::Holding;
using civ3::biq::clamped;
using civ3::biq::Terrain;
using rc::Cpu;

constexpr uint32_t record_size = sizeof(Terrain::Layout);
constexpr uint32_t name_size = sizeof(Terrain::Layout::name);

// The bytes of `count` bits, as the original rounds them (`sar`).
uint32_t bit_bytes(int32_t count) {
	return static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(count) + 7) >> 3);
}

// The new bits zeroed as the original's `rep stosd` and `rep stosb` zero
// them; returns where they leave edi, their end.
uint32_t zero(Cpu& c, uint32_t at, uint32_t n) {
	uint32_t eax = 0, ecx = n >> 2, esi = 0, edi = at;
	rc::rep_stos<uint32_t>(c, c.mem, eax, ecx, esi, edi);
	ecx = n & 3;
	rc::rep_stos<uint8_t>(c, c.mem, eax, ecx, esi, edi);
	return edi;
}

// The bits a terrain owns are freed; borrowed ones are not.
void free_bits(Cpu& c, uint32_t depth, const Terrain& t) {
	if (t.resource_bits() && !t.resource_bits_borrowed())
		civ3::direct<civ3::crt::operator_delete>(c, depth, t.resource_bits().get());
}

// Of the 13 first terrains, those with a landmark (Terrain::Index).
constexpr bool has_landmark(uint32_t index) {
	return index == Terrain::desert || index == Terrain::plains || index == Terrain::grassland ||
	       index == Terrain::hills || index == Terrain::mountains || index == Terrain::forest ||
	       index == Terrain::sea;
}

} // namespace

// The constructor: no name, no bonuses or yields, no resources, no job or
// pollution, every building allowed but no impassability, the default
// disease strength and the low four flags cleared, and 3 in unknown_80. The
// landmark's fields and the other flags it leaves as they are.
CIV3_THISCALL(terrain_construct, 0) {
	constexpr uint32_t depth = 0x10;
	const Terrain t(c, c.ecx);
	const Holding esi(c, &Cpu::esi, t.addr), ebx(c, &Cpu::ebx, 0);
	t.resource_bits_borrowed() = 0;
	t.unread() = 0;
	t.resource_bits().set(0);
	// The calls' arguments stay on the stack, two strncpys' and four
	// clamps', then one clamp's.
	civ3::direct<civ3::crt::strncpy>(c, depth, t.name().addr, civ3::globals::ansi_empty, name_size - 1);
	t.name().bytes()[name_size - 1] = 0;
	civ3::direct<civ3::crt::strncpy>(c, depth + 0xc, t.civilopedia_entry().addr, civ3::globals::ansi_empty,
	                                 name_size - 1);
	t.civilopedia_entry().bytes()[name_size - 1] = 0;
	t.irrigation_bonus() = clamped(c, depth + 0x18, 0, 0, 25);
	t.mining_bonus() = clamped(c, depth + 0x24, 0, 0, 25);
	t.road_bonus() = clamped(c, depth + 0x30, 0, 0, 25);
	t.defence_bonus() = clamped(c, depth + 0x3c, 0, -100, 1000);
	t.movement_cost() = clamped(c, depth, 0, 0, 1000);
	free_bits(c, depth, t);
	t.resource_bits().set(0);
	t.resource_count() = 0;
	// The yields in a loop, edi at the yield and ebp counting down.
	const uint32_t yields[3] = {t.food().addr, t.shields().addr, t.commerce().addr};
	for (uint32_t k = 0; k < 3; ++k) {
		const Holding edi(c, &Cpu::edi, yields[k]), ebp(c, &Cpu::ebp, 3 - k);
		rc::wr32(c.mem, yields[k], static_cast<uint32_t>(clamped(c, depth, 0, 0, 25)));
	}
	t.impassable() = 0;
	t.worker_job() = -1;
	t.pollution_effect() = -1;
	t.impassable_by_wheeled() = 0;
	t.allow_cities() = 1;
	t.allow_colonies() = 1;
	t.allow_airfields() = 1;
	t.allow_forts() = 1;
	t.allow_outposts() = 1;
	t.allow_radar_towers() = 1;
	t.disease_strength() = Terrain::default_disease_strength;
	t.flags() &= ~0xFu;
	t.unknown_80() = 3;
	return t.addr;
}

// set_resource_count(count, allocate): the bits freed if they are the
// terrain's own, and the count set; for a count other than 0, new zeroed
// bits if `allocate`, else none, borrowed. Returns what the original leaves
// in eax: 0, or the count when it does not allocate.
CIV3_THISCALL(terrain_set_resource_count, 2) {
	constexpr uint32_t depth = 8;
	const Terrain t(c, c.ecx);
	const int32_t count = static_cast<int32_t>(A(0));
	const bool allocate = A(1) & 0xFF;
	const Holding esi(c, &Cpu::esi, t.addr);
	free_bits(c, depth, t);
	t.resource_bits().set(0);
	t.resource_count() = count;
	if (!count) return 0;
	if (!allocate) {
		t.resource_bits_borrowed() = 1;
		return static_cast<uint32_t>(count);
	}
	const uint32_t bits = civ3::direct<civ3::crt::operator_new>(c, depth, bit_bytes(count)).addr;
	t.resource_bits_borrowed() = 0;
	t.resource_bits().set(bits);
	zero(c, bits, bit_bytes(count));
	return 0;
}

// share_resource_count(other): for a terrain without bits, the count of
// `other`'s and zeroed bits of its own. Returns what the original leaves in
// eax: the bits it had, or 0.
CIV3_THISCALL(terrain_share_resource_count, 1) {
	constexpr uint32_t depth = 8;
	const Terrain t(c, c.ecx);
	const Terrain other(c, A(0));
	if (t.resource_bits()) return t.resource_bits().get();
	const int32_t count = other.resource_count();
	t.resource_bits().set(0);
	t.resource_count() = count;
	if (!count) return 0;
	const Holding esi(c, &Cpu::esi, t.addr);
	const uint32_t bits = civ3::direct<civ3::crt::operator_new>(c, depth, bit_bytes(count)).addr;
	t.resource_bits_borrowed() = 0;
	t.resource_bits().set(bits);
	zero(c, bits, bit_bytes(count));
	return 0;
}

// The destructor: no bits.
CIV3_THISCALL(terrain_destruct, 0) {
	return civ3::method_at(c, 0, civ3_terrain_set_resource_count, c.ecx, {0, 1});
}

// default_landmark(index): the landmark's yields, bonuses, movement cost and
// names those of the terrain itself, the names copied as a plain strncpy
// would, without their last byte; and whether the terrain at `index` has
// one. Returns the index.
CIV3_THISCALL(terrain_default_landmark, 1) {
	constexpr uint32_t depth = 4;
	const Terrain t(c, c.ecx);
	const uint32_t index = A(0);
	const Holding esi(c, &Cpu::esi, t.addr);
	t.landmark_food() = t.food();
	t.landmark_shields() = t.shields();
	t.landmark_commerce() = t.commerce();
	t.landmark_irrigation_bonus() = t.irrigation_bonus();
	t.landmark_road_bonus() = t.road_bonus();
	t.landmark_movement_cost() = t.movement_cost();
	t.landmark_mining_bonus() = t.mining_bonus();
	t.landmark_defence_bonus() = t.defence_bonus();
	civ3::direct<civ3::crt::strncpy>(c, depth, t.landmark_name().addr, t.name().addr, name_size - 1);
	civ3::direct<civ3::crt::strncpy>(c, depth + 0xc, t.landmark_civilopedia_entry().addr, t.civilopedia_entry().addr,
	                                 name_size - 1);
	t.landmark_enabled() = index < Terrain::ocean && has_landmark(index);
	return index;
}

// The flags' setters: whether it causes disease and whether the building
// that cures it does, and its strength. They return the value they set.
CIV3_THISCALL(terrain_set_causes_disease, 1) {
	const Terrain t(c, c.ecx);
	if (A(0) & 0xFF) t.flags() |= Terrain::causes_disease;
	else t.flags() &= ~Terrain::causes_disease;
	return t.flags();
}

CIV3_THISCALL(terrain_set_disease_cured, 1) {
	const Terrain t(c, c.ecx);
	if (A(0) & 0xFF) t.flags() |= Terrain::disease_cured;
	else t.flags() &= ~Terrain::disease_cured;
	return t.flags();
}

CIV3_THISCALL(terrain_set_disease_strength, 1) {
	const Terrain t(c, c.ecx);
	t.disease_strength() = static_cast<int32_t>(A(0));
	return A(0);
}

// read(stream): the record from its length on (docs/re/bic.md), with new
// bits for the resources when the record has their count; the flags of a
// record that lacks them made from its impassability, and the default
// disease strength. Returns fseek's result.
CIV3_THISCALL(terrain_read, 1) {
	constexpr uint32_t depth = 0x10;
	const Terrain t(c, c.ecx);
	const uint32_t stream = A(0);
	// The argument's slot, where the original keeps the count of resources
	// and reads the dword the record has before its flags.
	const uint32_t slot = c.esp + 4;
	civ3::biq::RecordReader in(c, depth, stream, t.unread().addr);
	const Holding ebx(c, &Cpu::ebx, stream), ebp(c, &Cpu::ebp, t.addr), esi(c, &Cpu::esi, t.unread().addr),
		edi(c, &Cpu::edi, c.edi);
	in.read_length();
	if (in.left() >= 4) {
		c.edi = t.resource_count().addr;
		in.field(t.resource_count().addr, 4);
		const int32_t count = t.resource_count();
		rc::wr32(c.mem, slot, static_cast<uint32_t>(count));
		free_bits(c, depth, t);
		t.resource_bits().set(0);
		t.resource_count() = count;
		if (count) {
			const uint32_t bits = civ3::direct<civ3::crt::operator_new>(c, depth, bit_bytes(count)).addr;
			t.resource_bits_borrowed() = 0;
			t.resource_bits().set(bits);
			c.edi = zero(c, bits, bit_bytes(count));
		}
	}
	if (t.resource_count() && t.resource_bits())
		in.field(t.resource_bits().get(), bit_bytes(t.resource_count()));
	if (in.field(t.name().addr, name_size)) in.field(t.civilopedia_entry().addr, name_size);
	in.group({{t.irrigation_bonus().addr, 4},
	        {t.mining_bonus().addr, 4},
	        {t.road_bonus().addr, 4},
	        {t.defence_bonus().addr, 4},
	        {t.movement_cost().addr, 4}});
	// The yields as one read.
	in.field(t.food().addr, 0xc);
	in.group({{t.worker_job().addr, 4}, {t.pollution_effect().addr, 4}});
	in.group({{t.allow_cities().addr, 1},
	        {t.allow_colonies().addr, 1},
	        {t.impassable().addr, 1},
	        {t.impassable_by_wheeled().addr, 1},
	        {t.allow_airfields().addr, 1},
	        {t.allow_forts().addr, 1},
	        {t.allow_outposts().addr, 1},
	        {t.allow_radar_towers().addr, 1}});
	if (!in.field(t.unknown_80().addr, 4)) t.unknown_80() = 0;
	in.field(t.landmark_enabled().addr, 1);
	in.group({{t.landmark_food().addr, 4},
	        {t.landmark_shields().addr, 4},
	        {t.landmark_commerce().addr, 4},
	        {t.landmark_irrigation_bonus().addr, 4},
	        {t.landmark_mining_bonus().addr, 4},
	        {t.landmark_road_bonus().addr, 4},
	        {t.landmark_movement_cost().addr, 4},
	        {t.landmark_defence_bonus().addr, 4}});
	if (in.field(t.landmark_name().addr, name_size)) in.field(t.landmark_civilopedia_entry().addr, name_size);
	// A dword that nothing keeps, then the flags.
	if (!in.group({{slot, 4}, {t.flags().addr, 4}})) {
		uint32_t flags = t.flags();
		flags = t.impassable() ? flags | Terrain::impassable_flag : flags & ~Terrain::impassable_flag;
		flags = t.impassable_by_wheeled() ? flags | Terrain::impassable_by_wheeled_flag
		                                  : flags & ~Terrain::impassable_by_wheeled_flag;
		t.flags() = flags & ~(Terrain::causes_disease | Terrain::disease_cured);
	}
	if (in.left() >= 4) {
		c.ebp = t.disease_strength().addr;
		in.field(t.disease_strength().addr, 4);
	} else {
		t.disease_strength() = Terrain::default_disease_strength;
	}
	return in.finish();
}

// resize(count), the scenario's (records.h); the TERR section's reader
// always makes 14.
CIV3_THISCALL(terrains_resize, 1) {
	const civ3::Scenario s(c, c.ecx);
	return civ3::biq::resize_array(c, s.addr, s.terrains().addr, s.terrain_count().addr, static_cast<int32_t>(A(0)),
	                               record_size, civ3::entries::terrain_construct, civ3::entries::terrain_destruct,
	                               civ3::entries::terrains_resize_unwind);
}

// read(stream), the TERR section: its tag again and count, the array of 14
// made, and the records read. A file of 12 lacks the marsh and the volcano,
// whose records are left as constructed, and is of the old format; one of
// another count is an error, after which its records are read into the 14
// all the same, as many as it has. Then what files of older versions lack,
// version by version. Returns what the original leaves in eax: what its last
// step leaves, or the status word of its last comparison of the version.
CIV3_THISCALL(terrains_read, 1) {
	constexpr uint32_t depth = 0x20;
	const civ3::Scenario s(c, c.ecx);
	const uint32_t stream = A(0);
	// The tag and the count, which fread fills.
	const uint32_t tag = c.esp - 0xc, count_at = c.esp - 0x10;
	const Holding esi(c, &Cpu::esi, s.addr), edi(c, &Cpu::edi, stream);
	civ3::direct<civ3::crt::fread>(c, depth, tag, 4, 1, stream);
	const Holding ebx(c, &Cpu::ebx, 0), ebp(c, &Cpu::ebp, c.ebp);
	s.old_format() = 0;
	civ3::direct<civ3::crt::fread>(c, depth + 0x10, count_at, 4, 1, stream);
	const int32_t count = static_cast<int32_t>(rc::rd32(c.mem, count_at));
	const auto terrain = [&](uint32_t index) { return s.terrains()[index]; };
	const auto read = [&](uint32_t index) { civ3::method_at(c, depth, civ3_terrain_read, terrain(index).addr, {stream}); };
	uint32_t eax;
	if (count == 12) {
		civ3::method_at(c, depth, civ3_terrains_resize, s.addr, {Terrain::count});
		s.old_format() = 1;
		// ebp holds the record's offset.
		for (uint32_t i = 0; i < 12; ++i) {
			c.ebp = i * record_size;
			read(i < Terrain::marsh ? i : i + 2);
		}
		c.ebp = 12 * record_size;
		eax = 12;
	} else {
		if (count != Terrain::count) {
			civ3::call_at(c, depth, civ3_text_param_int, {0, Terrain::count});
			civ3::call_at(c, depth + 8, civ3_text_param_string, {0, s.load_path().addr, 0xFFFFFFFFu, 0xFFFFFFFFu});
			civ3::call_at(c, depth + 0x18, civ3_error_message, {civ3::globals::str_bic_error_terr, 1});
		}
		civ3::method_at(c, depth, civ3_terrains_resize, s.addr, {Terrain::count});
		// ebp holds the record's index. A count above 14 runs past the
		// array, as the original's does.
		c.ebp = 0;
		for (int32_t i = 0; i < count; ++i) {
			c.ebp = static_cast<uint32_t>(i);
			read(static_cast<uint32_t>(i));
			c.ebp = static_cast<uint32_t>(i + 1);
		}
		eax = static_cast<uint32_t>(count);
	}
	// The version, as a float in the stream's argument slot.
	civ3::biq::Version version(c, s);
	version.keep(c.esp + 4);
	if (version.unrounded_at_most(eax, 12.03f)) {
		const auto disease = [&](uint32_t index, bool cured) {
			civ3::method_at(c, depth, civ3_terrain_set_causes_disease, terrain(index).addr, {1});
			civ3::method_at(c, depth, civ3_terrain_set_disease_strength, terrain(index).addr,
			                {static_cast<uint32_t>(Terrain::default_disease_strength)});
			return civ3::method_at(c, depth, civ3_terrain_set_disease_cured, terrain(index).addr, {cured});
		};
		disease(Terrain::marsh, false);
		disease(Terrain::jungle, false);
		eax = disease(Terrain::flood_plain, true);
	}
	if (version.below(eax, 12.0f)) {
		const Terrain first = terrain(0);
		{
			const Holding edi_first(c, &Cpu::edi, first.addr);
			civ3::method_at(c, depth, civ3_terrain_share_resource_count, terrain(Terrain::marsh).addr, {first.addr});
			civ3::method_at(c, depth, civ3_terrain_share_resource_count, terrain(Terrain::volcano).addr,
			                {first.addr});
		}
		const Terrain marsh = terrain(Terrain::marsh), volcano = terrain(Terrain::volcano);
		volcano.allow_cities() = 0;
		volcano.allow_colonies() = 0;
		volcano.impassable() = 1;
		volcano.impassable_by_wheeled() = 1;
		volcano.allow_airfields() = 0;
		volcano.allow_forts() = 0;
		volcano.allow_outposts() = 0;
		volcano.allow_radar_towers() = 0;
		marsh.allow_cities() = 0;
		marsh.allow_colonies() = 0;
		marsh.impassable() = 0;
		marsh.impassable_by_wheeled() = 1;
		marsh.allow_airfields() = 0;
		marsh.allow_forts() = 1;
		marsh.allow_outposts() = 1;
		marsh.allow_radar_towers() = 0;
		volcano.movement_cost() = 9;
		marsh.movement_cost() = 2;
		// The calls' arguments stay on the stack.
		{
			const Holding edi_volcano(c, &Cpu::edi, volcano.addr);
			civ3::direct<civ3::crt::strncpy>(c, depth, volcano.name().addr, civ3::globals::str_volcano, name_size - 1);
			volcano.name().bytes()[name_size - 1] = 0;
		}
		const Holding edi_marsh(c, &Cpu::edi, marsh.addr);
		eax = civ3::direct<civ3::crt::strncpy>(c, depth + 0xc, marsh.name().addr, civ3::globals::str_marsh,
		                                       name_size - 1).addr;
		marsh.name().bytes()[name_size - 1] = 0;
	}
	if (version.below(eax, 12.02f)) {
		for (uint32_t i = 0; i < Terrain::count; ++i) {
			const Holding ebp_i(c, &Cpu::ebp, i), edi_i(c, &Cpu::edi, i * record_size);
			eax = civ3::method_at(c, depth, civ3_terrain_default_landmark, terrain(i).addr, {i});
		}
	}
	// From here edi holds OutputDebugStringA, which the notes are made with.
	c.edi = rc::rd32(c.mem, civ3::imports::OutputDebugStringA);
	const auto note = [&](uint32_t text) { civ3::import_at(c, depth, civ3::imports::OutputDebugStringA, {text}); };
	if (version.below(eax, 3.09f)) {
		note(civ3::globals::str_terr_v3_09);
		for (const uint32_t i : {Terrain::mountains, Terrain::coast, Terrain::sea, Terrain::ocean})
			terrain(i).allow_cities() = 0;
		eax = s.terrains().get();
	}
	if (version.below(eax, 3.13f)) {
		note(civ3::globals::str_terr_v3_13);
		for (const uint32_t i : {Terrain::coast, Terrain::sea, Terrain::ocean}) terrain(i).allow_colonies() = 0;
		eax = s.terrains().get();
	}
	if (version.below(eax, 11.10f)) {
		note(civ3::globals::str_terr_v11_10);
		terrain(Terrain::mountains).impassable_by_wheeled() = 1;
		terrain(Terrain::jungle).impassable_by_wheeled() = 1;
		eax = s.terrains().get();
	}
	if (version.below(eax, 11.12f)) {
		note(civ3::globals::str_terr_v11_12);
		for (const uint32_t i : {Terrain::coast, Terrain::sea, Terrain::ocean}) {
			const Terrain t = terrain(i);
			t.allow_airfields() = 0;
			t.allow_forts() = 0;
			t.allow_outposts() = 0;
			t.allow_radar_towers() = 0;
		}
		eax = s.terrains().get();
	}
	return eax;
}
