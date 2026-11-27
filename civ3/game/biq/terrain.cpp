#include "civ3/ui/native/error_message.h"
// The terrains' records: their
// constructor and destructor, the bits of the resources they can have, the
// methods of their flags that the TERR section's reader calls, the
// scenario's resize of their array, the reader and write of a record and the
// TERR section's reader, which converts a file of 12 terrains to 14 and sets up
// what files of older versions lack.

#include "civ3/engine/native/snippets.h"
#include "civ3/guest/code.h"
#include "civ3/game/biq/native/terrain.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/terrain.h"
#include "platform/process.h"
#include "records.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/scenario.h"

#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_bic_error_terr, "BIC_ERROR_TERR");
CIV3_STRING(str_marsh, "Marsh");
CIV3_STRING(str_terr_v11_10, "[Scenario::loadTERR()]: Setting up data added in v11.10\n");
CIV3_STRING(str_terr_v11_12, "[Scenario::loadTERR()]: Setting up data added in v11.12\n");
CIV3_STRING(str_terr_v3_09, "[Scenario::loadTERR()]: Setting up data added in v3.09\n");
CIV3_STRING(str_terr_v3_13, "[Scenario::loadTERR()]: Setting up data added in v3.13\n");
CIV3_STRING(str_volcano, "Volcano");

} // namespace source_literals
} // namespace


namespace {

using civ3::biq::clamped;
using civ3::biq::Terrain;
using rc::Cpu;

constexpr uint32_t name_size = sizeof(Terrain::Layout::name);

// The bytes of `count` bits, as the original rounds them (`sar`).
uint32_t bit_bytes(int32_t count) {
	return static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(count) + 7) >> 3);
}

// New bits, zeroed, for `count` resources.
void new_bits(Cpu& c, const Terrain& t, int32_t count) {
	const civ3::gaddr<void> bits = civ3::direct<civ3::crt::operator_new>(c, bit_bytes(count));
	t.resource_bits_borrowed() = 0;
	t.resource_bits().set(bits.as<uint8_t>());
	civ3::Bytes(c, bits).fill(0, bit_bytes(count));
}

// The bits a terrain owns are freed; borrowed ones are not.
void free_bits(Cpu& c, const Terrain& t) {
	if (t.resource_bits() && !t.resource_bits_borrowed())
		civ3::direct<civ3::crt::operator_delete>(c, t.resource_bits().get());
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
civ3::biq::Terrain civ3::game::terrain_construct(rc::Cpu& c, const civ3::biq::Terrain t) {
	t.resource_bits_borrowed() = 0;
	t.unread() = 0;
	t.resource_bits().set(0);
	t.name() = "";
	t.civilopedia_entry() = "";
	t.irrigation_bonus() = clamped(c, 0, 0, 25);
	t.mining_bonus() = clamped(c, 0, 0, 25);
	t.road_bonus() = clamped(c, 0, 0, 25);
	t.defence_bonus() = clamped(c, 0, -100, 1000);
	t.movement_cost() = clamped(c, 0, 0, 1000);
	free_bits(c, t);
	t.resource_bits().set(0);
	t.resource_count() = 0;
	for (const civ3::Field<int32_t>& yield : {t.food(), t.shields(), t.commerce()})
		yield.set(clamped(c, 0, 0, 25));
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
	// The original clears only the low four bits of flags (docs/re/heap.md,
	// "What the game reads") and leaves landmark fields unset until read or
	// defaulted (where strncpy leaves byte 31 untouched). Zero them so
	// legacy .bic reloads and BIQ writes read no unset heap bytes.
	t.landmark_enabled() = 0;
	t.landmark_food() = 0;
	t.landmark_shields() = 0;
	t.landmark_commerce() = 0;
	t.landmark_irrigation_bonus() = 0;
	t.landmark_mining_bonus() = 0;
	t.landmark_road_bonus() = 0;
	t.landmark_movement_cost() = 0;
	t.landmark_defence_bonus() = 0;
	t.landmark_name() = "";
	t.landmark_civilopedia_entry() = "";
	t.flags() = 0;
	t.unknown_80() = 3;
	return t;
}
CIV3_ADAPTER(terrain_construct, civ3::game::terrain_construct);

// set_resource_count(count, allocate): the bits freed if they are the
// terrain's own, and the count set; for a count other than 0, new zeroed
// bits if `allocate`, else none, borrowed. Returns what the original leaves
// in eax: 0, or the count when it does not allocate.
uint32_t civ3::game::terrain_set_resource_count(rc::Cpu& c, civ3::biq::Terrain t, int32_t count, uint32_t allocate_flag) {
	const bool allocate = allocate_flag & 0xFF;
	free_bits(c, t);
	t.resource_bits().set(0);
	t.resource_count() = count;
	if (!count) return 0;
	if (!allocate) {
		t.resource_bits_borrowed() = 1;
		return static_cast<uint32_t>(count);
	}
	new_bits(c, t, count);
	return 0;
}
CIV3_ADAPTER(terrain_set_resource_count, civ3::game::terrain_set_resource_count);

// share_resource_count(other): for a terrain without bits, the count of
// `other`'s and zeroed bits of its own. Returns what the original leaves in
// eax: the bits it had, or 0.
civ3::gaddr<uint8_t> civ3::game::terrain_share_resource_count(rc::Cpu& c, const civ3::biq::Terrain t, const civ3::biq::Terrain other) {
	if (t.resource_bits()) return t.resource_bits().get();
	const int32_t count = other.resource_count();
	t.resource_bits().set(0);
	t.resource_count() = count;
	if (!count) return 0;
	new_bits(c, t, count);
	return 0;
}
CIV3_ADAPTER(terrain_share_resource_count, civ3::game::terrain_share_resource_count);

// The destructor: no bits.
uint32_t civ3::game::terrain_destruct(rc::Cpu& c, civ3::biq::Terrain t) {
	return civ3::direct<terrain_set_resource_count>(c, t, 0, 1u);
}
CIV3_ADAPTER(terrain_destruct, civ3::game::terrain_destruct);

// default_landmark(index): the landmark's yields, bonuses, movement cost and
// names those of the terrain itself, the names copied as a plain strncpy
// would, without their last byte; and whether the terrain at `index` has
// one. Returns the index.
uint32_t civ3::game::terrain_default_landmark(rc::Cpu&, const civ3::biq::Terrain t, const uint32_t index) {
	t.landmark_food() = t.food();
	t.landmark_shields() = t.shields();
	t.landmark_commerce() = t.commerce();
	t.landmark_irrigation_bonus() = t.irrigation_bonus();
	t.landmark_road_bonus() = t.road_bonus();
	t.landmark_movement_cost() = t.movement_cost();
	t.landmark_mining_bonus() = t.mining_bonus();
	t.landmark_defence_bonus() = t.defence_bonus();
	t.landmark_name().strncpy<name_size - 1>(t.name());
	t.landmark_civilopedia_entry().strncpy<name_size - 1>(t.civilopedia_entry());
	t.landmark_enabled() = index < Terrain::ocean && has_landmark(index);
	return index;
}
CIV3_ADAPTER(terrain_default_landmark, civ3::game::terrain_default_landmark);

// The flags' setters: whether it causes disease and whether the building
// that cures it does, and its strength. They return the value they set.
uint32_t civ3::game::terrain_set_causes_disease(rc::Cpu&, civ3::biq::Terrain t, uint32_t enabled) {
	if (enabled & 0xFF) t.flags() |= Terrain::causes_disease;
	else t.flags() &= ~Terrain::causes_disease;
	return t.flags();
}
CIV3_ADAPTER(terrain_set_causes_disease, civ3::game::terrain_set_causes_disease);

uint32_t civ3::game::terrain_set_disease_cured(rc::Cpu&, civ3::biq::Terrain t, uint32_t enabled) {
	if (enabled & 0xFF) t.flags() |= Terrain::disease_cured;
	else t.flags() &= ~Terrain::disease_cured;
	return t.flags();
}
CIV3_ADAPTER(terrain_set_disease_cured, civ3::game::terrain_set_disease_cured);

uint32_t civ3::game::terrain_set_disease_strength(rc::Cpu&, civ3::biq::Terrain t, uint32_t strength) {
	t.disease_strength() = static_cast<int32_t>(strength);
	return strength;
}
CIV3_ADAPTER(terrain_set_disease_strength, civ3::game::terrain_set_disease_strength);

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order: the resources' count, then their bits where the
// record has both a count and bits; unknown_80 set to 3 first, as the
// constructor has it; and in the place of the dword that the reader drops,
// landmark_mining_bonus again, copied to a local and written from there.
// Returns fseek's result.
int32_t civ3::biq::terrain::write(rc::Cpu& c, Terrain t, gaddr<CrtFile> file) {
	// The local, below the length in the file's slot; the calls are below it.

	civ3::storage_t<int32_t> again_storage{};
	Local<int32_t> again = civ3::local_view<int32_t>(again_storage);
	RecordWriter w(c, file, 4);
	w.fields(t.resource_count());
	if (const int32_t n = t.resource_count(); n && t.resource_bits()) w.field(t.resource_bits().get().as<int32_t>(), bit_bytes(n));
	w.fields(t.name(), t.civilopedia_entry(), t.irrigation_bonus(), t.mining_bonus(), t.road_bonus(),
	         t.defence_bonus(), t.movement_cost());
	w.field(t.food().ptr(), 0xc);
	w.fields(t.worker_job(), t.pollution_effect(), t.allow_cities(), t.allow_colonies(), t.impassable(),
	         t.impassable_by_wheeled(), t.allow_airfields(), t.allow_forts(), t.allow_outposts(),
	         t.allow_radar_towers());
	t.unknown_80() = 3;
	w.fields(t.unknown_80(), t.landmark_enabled(), t.landmark_food(), t.landmark_shields(), t.landmark_commerce(),
	         t.landmark_irrigation_bonus(), t.landmark_mining_bonus(), t.landmark_road_bonus(),
	         t.landmark_movement_cost(), t.landmark_defence_bonus(), t.landmark_name(),
	         t.landmark_civilopedia_entry());
	again = t.landmark_mining_bonus().get();
	w.field(again.ptr(), 4);
	w.fields(t.flags(), t.disease_strength());
	return w.finish();
}

namespace civ3::biq::terrain {
bool has_resource_bits(rc::Cpu&, Terrain t) { return t.resource_bits().get() != 0; }
int32_t causes_disease(rc::Cpu&, Terrain t) { return (t.flags() & Terrain::causes_disease) ? 1 : 0; }
int32_t disease_strength(rc::Cpu&, Terrain t) { return t.disease_strength(); }
int32_t disease_cured(rc::Cpu&, Terrain t) { return (t.flags() & Terrain::disease_cured) ? 1 : 0; }
gaddr<const char> name(rc::Cpu&, Terrain t) { return t.name().ptr().as<const char>(); }
gaddr<const char> landmark_name(rc::Cpu&, Terrain t) { return t.landmark_name().ptr().as<const char>(); }
} // namespace civ3::biq::terrain

CIV3_ADAPTER(terrain_write, civ3::biq::terrain::write);
CIV3_ADAPTER(terrain_has_resource_bits, civ3::biq::terrain::has_resource_bits);
CIV3_ADAPTER(terrain_causes_disease, civ3::biq::terrain::causes_disease);
CIV3_ADAPTER(terrain_disease_strength, civ3::biq::terrain::disease_strength);
CIV3_ADAPTER(terrain_disease_cured, civ3::biq::terrain::disease_cured);
CIV3_ADAPTER(terrain_name, civ3::biq::terrain::name);
CIV3_ADAPTER(terrain_landmark_name, civ3::biq::terrain::landmark_name);

// read(stream): the record from its length on, with new
// bits for the resources when the record has their count; the flags of a
// record that lacks them made from its impassability, and the default
// disease strength. Returns fseek's result.
int32_t civ3::biq::terrain::read(rc::Cpu& c, Terrain t, gaddr<CrtFile> stream) {
	civ3::storage_t<uint32_t> slot_storage{};
	// The argument's slot, where the original keeps the count of resources
	// and reads the dword the record has before its flags.
	Local<uint32_t> slot = civ3::local_view<uint32_t>(slot_storage);
	civ3::biq::RecordReader in(c, stream, t.unread().ptr());
	in.read_length();
	if (in.left() >= 4) {
		in.field(t.resource_count().ptr(), 4);
		const int32_t count = t.resource_count();
		slot = static_cast<uint32_t>(count);
		free_bits(c, t);
		t.resource_bits().set(0);
		t.resource_count() = count;
		if (count) new_bits(c, t, count);
	}
	if (t.resource_count() && t.resource_bits())
		in.field(t.resource_bits().get(), bit_bytes(t.resource_count()));
	if (in.field(t.name().ptr(), name_size)) in.field(t.civilopedia_entry().ptr(), name_size);
	in.group({{t.irrigation_bonus().ptr(), 4},
	        {t.mining_bonus().ptr(), 4},
	        {t.road_bonus().ptr(), 4},
	        {t.defence_bonus().ptr(), 4},
	        {t.movement_cost().ptr(), 4}});
	// The yields as one read.
	in.field(t.food().ptr(), 0xc);
	in.group({{t.worker_job().ptr(), 4}, {t.pollution_effect().ptr(), 4}});
	in.group({{t.allow_cities().ptr(), 1},
	        {t.allow_colonies().ptr(), 1},
	        {t.impassable().ptr(), 1},
	        {t.impassable_by_wheeled().ptr(), 1},
	        {t.allow_airfields().ptr(), 1},
	        {t.allow_forts().ptr(), 1},
	        {t.allow_outposts().ptr(), 1},
	        {t.allow_radar_towers().ptr(), 1}});
	if (!in.field(t.unknown_80().ptr(), 4)) t.unknown_80() = 0;
	in.field(t.landmark_enabled().ptr(), 1);
	in.group({{t.landmark_food().ptr(), 4},
	        {t.landmark_shields().ptr(), 4},
	        {t.landmark_commerce().ptr(), 4},
	        {t.landmark_irrigation_bonus().ptr(), 4},
	        {t.landmark_mining_bonus().ptr(), 4},
	        {t.landmark_road_bonus().ptr(), 4},
	        {t.landmark_movement_cost().ptr(), 4},
	        {t.landmark_defence_bonus().ptr(), 4}});
	if (in.field(t.landmark_name().ptr(), name_size)) in.field(t.landmark_civilopedia_entry().ptr(), name_size);
	// A dword that nothing keeps, then the flags.
	if (!in.group({{slot.ptr(), 4}, {t.flags().ptr(), 4}})) {
		uint32_t flags = t.flags();
		flags = t.impassable() ? flags | Terrain::impassable_flag : flags & ~Terrain::impassable_flag;
		flags = t.impassable_by_wheeled() ? flags | Terrain::impassable_by_wheeled_flag
		                                  : flags & ~Terrain::impassable_by_wheeled_flag;
		t.flags() = flags & ~(Terrain::causes_disease | Terrain::disease_cured);
	}
	if (in.left() >= 4) in.field(t.disease_strength().ptr(), 4);
	else t.disease_strength() = Terrain::default_disease_strength;
	return in.finish();
}

// resize(count), the scenario's (records.h); the TERR section's reader
// always makes 14.
uint32_t civ3::biq::terrains_resize(rc::Cpu& c, Scenario s, int32_t count) {
	return civ3::biq::resize_array(c, s.terrains(), s.terrain_count(), count, civ3::code_of<&civ3::game::terrain_construct>(), civ3::code_of<&civ3::game::terrain_destruct>());
}

CIV3_ADAPTER(terrains_resize, civ3::biq::terrains_resize);

// The TERR section's reader: its tag again and count, the array of 14 made,
// and the records read. A file of 12 lacks the marsh and the volcano, whose
// records are left as constructed, and is of the old format; one of another
// count is an error, after which its records are read into the 14 all the
// same, as many as it has. Then what files of older versions lack, version
// by version.
void civ3::biq::read_terrains(Cpu& c, Scenario s, gaddr<CrtFile> stream) {
	// The tag and the count, which fread fills, are in the frame, and the
	// calls below them.
	constexpr uint32_t depth = 0x10;

	civ3::storage_t<uint32_t> tag_storage{};
	const civ3::Local<uint32_t> tag = civ3::local_view<uint32_t>(tag_storage);
	civ3::storage_t<int32_t> count_at_storage{};
	const civ3::Local<int32_t> count_at = civ3::local_view<int32_t>(count_at_storage);
	direct_at<crt::fread>(c, depth, tag.ptr(), 4u, 1u, stream);
	s.old_format() = 0;
	direct_at<crt::fread>(c, depth, count_at.ptr(), 4u, 1u, stream);
	const int32_t count = count_at.get();
	const auto terrain = [&](uint32_t index) -> civ3::biq::Terrain { return s.terrains()[index]; };
	const auto read = [&](uint32_t index) {
		civ3::direct_at<civ3::biq::terrain::read>(c, depth, terrain(index), stream);
	};
	if (count == 12) {
		civ3::direct_at<civ3::biq::terrains_resize>(c, depth, s,
			static_cast<int32_t>(Terrain::count));
		s.old_format() = 1;
		for (uint32_t i = 0; i < 12; ++i) read(i < Terrain::marsh ? i : i + 2);
	} else {
		if (count != Terrain::count) {
			civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0u, static_cast<int32_t>(Terrain::count));
			civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0u, s.load_path().ptr().as<const char>(), -1, -1);
			direct_at<ui::error_message>(c, depth, ::source_literals::str_bic_error_terr.ptr(), 1);
		}
		civ3::direct_at<civ3::biq::terrains_resize>(c, depth, s,
			static_cast<int32_t>(Terrain::count));
		// A count above 14 runs past the array, as the original's does.
		for (int32_t i = 0; i < count; ++i) read(static_cast<uint32_t>(i));
	}
	const Version version(s);
	if (version.unrounded_at_most(12.03f)) {
		const auto disease = [&](uint32_t index, bool cured) {
			civ3::direct_at<civ3::game::terrain_set_causes_disease>(c, depth,
				terrain(index), 1);
			civ3::direct_at<civ3::game::terrain_set_disease_strength>(c, depth,
				terrain(index),
				static_cast<uint32_t>(Terrain::default_disease_strength));
			civ3::direct_at<civ3::game::terrain_set_disease_cured>(c, depth,
				terrain(index), cured);
		};
		disease(Terrain::marsh, false);
		disease(Terrain::jungle, false);
		disease(Terrain::flood_plain, true);
	}
	if (version.below(12.0f)) {
		const Terrain first = terrain(0);
		civ3::direct_at<civ3::game::terrain_share_resource_count>(c, depth,
			terrain(Terrain::marsh), first);
		civ3::direct_at<civ3::game::terrain_share_resource_count>(c, depth,
			terrain(Terrain::volcano), first);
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
		volcano.name() = ::source_literals::str_volcano.get();
		marsh.name() = ::source_literals::str_marsh.get();
	}
	if (version.below(12.02f)) {
		for (uint32_t i = 0; i < Terrain::count; ++i)
			civ3::direct_at<civ3::game::terrain_default_landmark>(c, depth, terrain(i),
				i);
	}
	const auto note = [&](gaddr<const char> text) { civ3::platform_at<platform::process::debug_output>(c, depth, civ3::host_text(c, text)); };
	if (version.below(3.09f)) {
		note(::source_literals::str_terr_v3_09.ptr());
		for (const uint32_t i : {Terrain::mountains, Terrain::coast, Terrain::sea, Terrain::ocean})
			terrain(i).allow_cities() = 0;
	}
	if (version.below(3.13f)) {
		note(::source_literals::str_terr_v3_13.ptr());
		for (const uint32_t i : {Terrain::coast, Terrain::sea, Terrain::ocean}) terrain(i).allow_colonies() = 0;
	}
	if (version.below(11.10f)) {
		note(::source_literals::str_terr_v11_10.ptr());
		terrain(Terrain::mountains).impassable_by_wheeled() = 1;
		terrain(Terrain::jungle).impassable_by_wheeled() = 1;
	}
	if (version.below(11.12f)) {
		note(::source_literals::str_terr_v11_12.ptr());
		for (const uint32_t i : {Terrain::coast, Terrain::sea, Terrain::ocean}) {
			const Terrain t = terrain(i);
			t.allow_airfields() = 0;
			t.allow_forts() = 0;
			t.allow_outposts() = 0;
			t.allow_radar_towers() = 0;
		}
	}
}

CIV3_ADAPTER(terrains_read, civ3::biq::read_terrains);

CIV3_ADAPTER(terrain_read, civ3::biq::terrain::read);
