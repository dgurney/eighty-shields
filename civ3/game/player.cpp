// The players' constructors and their record's write, read and size.
//
// The record is one DataIO record of the block 0x1c to 0x15b7 and raw data
// after it, which the functions step through themselves.

#include "civ3/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_size);
CIV3_HAND_WRITTEN(player_base_construct);
CIV3_HAND_WRITTEN(espionage_construct);
CIV3_HAND_WRITTEN(player_free_arrays);
CIV3_HAND_WRITTEN(player_allocate_arrays);
CIV3_HAND_WRITTEN(player_clear_arrays);
CIV3_HAND_WRITTEN(player_free_landmass_arrays);

namespace {

using civ3::DataIO;
using civ3::Player;
using civ3::TripleList;
using rc::Cpu;

constexpr uint32_t list_count = 32;
// The save formats that change the record: before major 0x11 there is no
// minor and the record is the oldest; the block ends at 0x1530 before major
// 0x16; the second per-landmass array of -1s is saved from major 0xf on, the
// second lists from minor 3 and the third from minor 6. Before major 0x11 a
// scenario of version 3.0 or later sizes the per-unit-type arrays by its
// base unit types.
constexpr int32_t first_major_with_minor = 0x11;
constexpr int32_t first_major_with_full_block = 0x16;
constexpr int32_t first_major_with_160c = 0xf;
constexpr int32_t first_minor_with_hotseat_offers = 3;
constexpr int32_t first_minor_with_lists_1ed0 = 6;
// The oldest record's block: 0x1c to 0x12b in the record, then two raw runs
// that the read copies itself.
constexpr uint32_t old_last = 0x108, old_size = 0x24, old_second = 0x148, old_third = 0x188, old_third_last = 0x11c4;
// The x87 compare's constants, float in the image.
constexpr float version_scale = 0.01f, version_threshold = 3.0f;

uint32_t at(const Player& p, uint32_t offset) { return p.addr + offset; }

civ3::Field<int32_t> global(const Cpu& c, uint32_t a) { return {c.mem, a}; }
int32_t building_count(const Cpu& c) { return global(c, civ3::globals::scenario_building_count); }
int32_t unit_type_count(const Cpu& c) { return global(c, civ3::globals::scenario_unit_type_count); }
int32_t spaceship_part_count(const Cpu& c) { return global(c, civ3::globals::scenario_spaceship_part_count); }
int32_t good_count(const Cpu& c) { return global(c, civ3::globals::scenario_good_count); }

uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// `rep movsd` of n dwords, as the original copies the int32 arrays.
void copy_dwords(Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	uint32_t eax = 0;
	rc::rep_movs<uint32_t>(c, c.mem, eax, n, src, dst);
}

// The ring's index of the i'th item: C's remainder, negative for a negative
// sum, which indexes before the items as the original's does.
uint32_t ring_index(int32_t start, int32_t i) {
	const int32_t sum = static_cast<int32_t>(static_cast<uint32_t>(start) + static_cast<uint32_t>(i));
	return static_cast<uint32_t>(sum % 256);
}

// Deletes a list's nodes through their vtables and empties it, as the
// constructor does to lists it has just made empty, and the read.
void clear_list(Cpu& c, const TripleList& list) {
	for (uint32_t node = list.head().get(); node;) {
		const uint32_t next = rd(c, node + static_cast<uint32_t>(offsetof(civ3::TripleNodeLayout, next)));
		civ3::call_virtual(c, node, 0, {1});
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

// Writes the 32 lists' counts and items.
void write_lists(Cpu& c, const civ3::Array<TripleList, list_count>& lists, uint32_t bytes, uint32_t& offset) {
	for (uint32_t k = 0; k < list_count; ++k) {
		const TripleList list = lists[k];
		const int32_t count = list.count();
		uint32_t node = list.head().get();
		wr(c, bytes + offset, static_cast<uint32_t>(count));
		offset += 4;
		if (count <= 0) continue;
		uint32_t out = bytes + offset;
		offset += 12 * static_cast<uint32_t>(count);
		for (int32_t n = count; n; --n) {
			wr(c, out, rd(c, node + 4));
			wr(c, out + 4, rd(c, node + 8));
			wr(c, out + 8, rd(c, node + 0xc));
			out += 0xc;
			node = rd(c, node + 0x10);
		}
	}
}

// The lists' bytes in the record: a count each, and 12 bytes per item for a
// count that is not 0 (unsigned, unlike the write's).
uint32_t lists_size(const civ3::Array<TripleList, list_count>& lists, uint32_t total) {
	for (uint32_t k = 0; k < list_count; ++k) {
		const uint32_t count = static_cast<uint32_t>(lists[k].count().get());
		total += 4;
		if (count) total += 12 * count;
	}
	return total;
}

// Reads the 32 lists' items and appends them.
void read_lists(Cpu& c, const civ3::Array<TripleList, list_count>& lists, uint32_t bytes, uint32_t& offset) {
	for (uint32_t k = 0; k < list_count; ++k) {
		offset += 4;
		const int32_t count = static_cast<int32_t>(rd(c, bytes + offset - 4));
		if (count <= 0) continue;
		uint32_t item = bytes + offset;
		offset += 12 * static_cast<uint32_t>(count);
		for (int32_t n = count; n; --n, item += 0xc)
			civ3::direct<civ3::triple_list::append>(c, lists[k], static_cast<int32_t>(rd(c, item)),
			                                        static_cast<int32_t>(rd(c, item + 4)), static_cast<int32_t>(rd(c, item + 8)));
	}
}

} // namespace

// The class's constructor: the base's, and its vtable.
CIV3_THISCALL(player_construct, 0) {
	const Player p(c, c.ecx);
	civ3::call_method(c, civ3_player_base_construct, p.addr);
	p.io().vtable() = civ3::globals::player_vtable;
	return p.addr;
}

// The base's constructor: the DataIO, the three arrays of lists, the
// culture and the two espionages with their FOURCCs, the ring, the hash
// table, the vtable and FOURCC "LEAD", and the fields below, in the
// original's order. Most of the object it leaves as it is: the players are
// static, so zero.
CIV3_THISCALL(player_base_construct, 0) {
	const Player p(c, c.ecx);
	civ3::call_method(c, civ3_dataio_construct, p.addr);
	p.unknown_ac() = 0;
	p.unknown_ad().bytes()[0] = 0;
	p.unknown_ad().bytes()[0x20] = 0;
	p.unknown_f0() = -1;
	const auto lists = [&](const civ3::Array<TripleList, list_count>& l) {
		civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, l.addr, sizeof(civ3::TripleListLayout), list_count,
		                                                        civ3::entries::triple_list_construct,
		                                                        civ3::entries::triple_list_destruct);
	};
	lists(p.lists());
	const civ3::Culture culture = p.culture();
	civ3::call_method(c, civ3_dataio_construct, culture.addr);
	culture.io().vtable() = civ3::globals::culture_vtable;
	culture.level() = 0;
	culture.total() = 0;
	culture.per_turn() = 0;
	culture.owner() = -1;
	culture.io().fourcc() =
		civ3::record_code(c.mem + civ3::globals::str_cult, true);
	culture.io().set_block(c, culture.level().addr, culture.owner().addr, 4);
	constexpr uint32_t kind_vtables[2] = {civ3::globals::espionage_vtable_1, civ3::globals::espionage_vtable_2};
	for (uint32_t k = 0; k < 2; ++k) {
		const civ3::Espionage e = p.espionage()[k];
		civ3::call_method(c, civ3_espionage_construct, e.addr, {k + 1});
		e.io().vtable() = kind_vtables[k];
	}
	const civ3::Ring ring = p.research_goals();
	ring.vtable() = civ3::globals::ring_vtable;
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	lists(p.hotseat_offers());
	lists(p.lists_1ed0());
	const civ3::PlayerHash hash = p.hash();
	hash.count() = 0;
	hash.bucket_count() = 0;
	hash.buckets() = 0;
	hash.vtable() = civ3::globals::player_hash_vtable;
	hash.mask() = 0x1f;
	p.io().vtable() = civ3::globals::player_base_vtable;
	p.io().fourcc() =
		civ3::record_code(c.mem + civ3::globals::str_lead, true);
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 1;
	p.age_flags() &= ~1u;
	p.building_counts() = nullptr;
	p.improvements_ordered() = nullptr;
	p.improvement_weights() = nullptr;
	p.small_wonder_cities() = nullptr;
	p.small_wonders_announced() = nullptr;
	p.unit_type_counts() = nullptr;
	p.units_ordered() = nullptr;
	p.unit_weights() = nullptr;
	p.spaceship_parts() = nullptr;
	p.unknown_1614() = nullptr;
	p.spare_resources() = nullptr;
	p.unknown_1600() = nullptr;
	p.unknown_1604() = nullptr;
	p.unknown_1608() = nullptr;
	p.unknown_160c() = nullptr;
	p.cities_on_landmass() = nullptr;
	p.arrays_allocated() = 0;
	p.destroyed_by() = -1;
	for (uint32_t k = 0; k < 4; ++k) p.score_parts()[k] = 0.0f;
	p.unknown_130c() = 0;
	p.password().bytes()[0] = 0;
	p.capital_loss_turns() = 0;
	p.capital_taker() = -1;
	for (uint32_t k = 0; k < list_count; ++k) {
		p.contact_waiting()[k] = 0;
		p.contact_kind()[k] = -1;
		p.deal_waiting()[k] = 0;
		p.deal_message()[k] = -1;
		p.deal_arg()[k] = -1;
		p.deal_from()[k] = -1;
		p.deal_no_audience()[k] = 0;
		p.deal_meeting()[k] = 0;
		p.deal_their_proposal()[k] = 0;
		clear_list(c, p.hotseat_offers()[k]);
		clear_list(c, p.lists_1ed0()[k]);
		p.hotseat_accepted()[k] = 0;
	}
	return p.addr;
}

// The record's bytes: the DataIO's record and what follows it.
CIV3_THISCALL(player_record_size, 0) {
	const Player p(c, c.ecx);
	p.io().set_block(c, p.id().addr, p.cities_lost().addr, 4);
	uint32_t total = civ3::call_method(c, civ3_dataio_record_size, p.addr);
	total = lists_size(p.lists(), total);
	if (p.arrays_allocated()) {
		if (const uint32_t n = static_cast<uint32_t>(building_count(c))) {
			if (p.building_counts()) total += 2 * n;
			if (p.improvements_ordered()) total += 2 * n;
			if (p.improvement_weights()) total += 2 * n;
			if (p.small_wonder_cities()) total += 4 * n;
			if (p.small_wonders_announced()) total += n;
		}
		if (const uint32_t n = static_cast<uint32_t>(unit_type_count(c))) {
			if (p.unit_type_counts()) total += 2 * n;
			if (p.units_ordered()) total += 2 * n;
			if (p.unit_weights()) total += 2 * n;
		}
		if (const uint32_t n = static_cast<uint32_t>(spaceship_part_count(c)); n && p.spaceship_parts()) total += 2 * n;
		if (const uint32_t n = static_cast<uint32_t>(good_count(c))) {
			if (p.unknown_1614()) total += 0x60 * n;
			if (p.spare_resources()) total += n;
		}
	}
	if (const uint32_t n = static_cast<uint32_t>(p.landmass_count().get())) {
		if (p.unknown_1600()) total += 4 * n;
		if (p.unknown_1604()) total += 4 * n;
		if (p.unknown_1608()) total += 4 * n;
		if (civ3::save_major(c) >= first_major_with_160c && p.unknown_160c()) total += 4 * n;
		if (p.cities_on_landmass()) total += 4 * n;
	}
	for (const uint32_t io : {p.culture().addr, p.espionage()[0].addr, p.espionage()[1].addr})
		total += civ3::call_virtual(c, io, DataIO::record_size);
	const int32_t ring_count = p.research_goals().count();
	total += 4;
	if (ring_count > 0) total += 4 * static_cast<uint32_t>(ring_count);
	total = lists_size(p.hotseat_offers(), total);
	total = lists_size(p.lists_1ed0(), total);
	return total + 9 * 4;
}

// write(bytes): the record of the block, with the record's version, then
// the rest. Returns the bytes written, or 0 if a record fails.
CIV3_THISCALL(player_write, 1) {
	const Player p(c, c.ecx);
	const uint32_t bytes = A(0);
	p.record_version() = Player::current_record_version;
	p.io().set_block(c, p.id().addr, p.cities_lost().addr, 4);
	uint32_t offset = civ3::call_method(c, civ3_dataio_write, p.addr, {bytes});
	if (!offset) return 0;
	write_lists(c, p.lists(), bytes, offset);
	const auto copy = [&](uint32_t from, uint32_t n) {
		if (!from) return;
		civ3::copy_forward(c, bytes + offset, from, n);
		offset += n;
	};
	const auto copy_landmass = [&](uint32_t from) {
		if (!from) return;
		copy_dwords(c, bytes + offset, from, static_cast<uint32_t>(p.landmass_count().get()));
		offset += 4 * static_cast<uint32_t>(p.landmass_count().get());
	};
	if (p.arrays_allocated()) {
		copy(p.building_counts().get(), 2 * static_cast<uint32_t>(building_count(c)));
		copy(p.improvements_ordered().get(), 2 * static_cast<uint32_t>(building_count(c)));
		copy(p.improvement_weights().get(), 2 * static_cast<uint32_t>(building_count(c)));
		if (const uint32_t a = p.small_wonder_cities().get()) {
			const uint32_t n = static_cast<uint32_t>(building_count(c));
			copy_dwords(c, bytes + offset, a, n);
			offset += 4 * n;
		}
		copy(p.small_wonders_announced().get(), static_cast<uint32_t>(building_count(c)));
		if (p.arrays_allocated()) {
			copy(p.unit_type_counts().get(), 2 * static_cast<uint32_t>(unit_type_count(c)));
			copy(p.units_ordered().get(), 2 * static_cast<uint32_t>(unit_type_count(c)));
			copy(p.unit_weights().get(), 2 * static_cast<uint32_t>(unit_type_count(c)));
			if (p.arrays_allocated()) {
				copy(p.spaceship_parts().get(), 2 * static_cast<uint32_t>(spaceship_part_count(c)));
				if (p.arrays_allocated()) {
					copy(p.unknown_1614().get(), 0x60 * static_cast<uint32_t>(good_count(c)));
					copy(p.spare_resources().get(), static_cast<uint32_t>(good_count(c)));
				}
			}
		}
	}
	if (p.landmass_count()) {
		copy_landmass(p.unknown_1600().get());
		copy_landmass(p.unknown_1604().get());
		copy_landmass(p.unknown_1608().get());
		copy_landmass(p.unknown_160c().get());
		copy_landmass(p.cities_on_landmass().get());
	}
	for (const uint32_t io : {p.culture().addr, p.espionage()[0].addr, p.espionage()[1].addr}) {
		const uint32_t n = civ3::call_virtual(c, io, DataIO::write, {bytes + offset});
		if (!n) return 0;
		offset += n;
	}
	const civ3::Ring ring = p.research_goals();
	const int32_t ring_count = ring.count();
	if (ring_count) {
		wr(c, bytes + offset, static_cast<uint32_t>(ring_count));
		offset += 4;
		for (int32_t i = 0; i < ring_count; ++i) {
			wr(c, bytes + offset, ring.items()[ring_index(ring.start(), i)]);
			offset += 4;
		}
	} else {
		wr(c, bytes + offset, 0);
		offset += 4;
	}
	write_lists(c, p.hotseat_offers(), bytes, offset);
	write_lists(c, p.lists_1ed0(), bytes, offset);
	for (uint32_t k = 0; k < 4; ++k, offset += 4) wr(c, bytes + offset, static_cast<uint32_t>(p.unknown_15b8()[k].get()));
	for (const uint32_t v : {static_cast<uint32_t>(p.capital_loss_turns().get()),
	                         static_cast<uint32_t>(p.capital_taker().get()), p.age_flags().get(), static_cast<uint32_t>(p.science_age_end().get()),
	                         static_cast<uint32_t>(p.next_scientific_leader().get())}) {
		wr(c, bytes + offset, v);
		offset += 4;
	}
	return offset;
}

// read(bytes): the block's record of the save's format, the lists, the
// arrays (allocated again), the landmasses' arrays (allocated again, -1 and
// 0, then read), the three records, the ring, the other lists from the
// formats that have them and the dwords of the record's version. Returns the
// bytes read, or 0 if a record fails.
CIV3_THISCALL(player_read, 1) {
	const Player p(c, c.ecx);
	const uint32_t bytes = A(0);
	p.record_version() = 0;
	uint32_t offset;
	if (civ3::save_minor(c) == 0) {
		p.io().set_block(c, p.id().addr, at(p, old_last), old_size);
		if (!civ3::call_method(c, civ3_dataio_read, p.addr, {bytes})) return 0;
		offset = civ3::call_method(c, civ3_dataio_record_size, p.addr);
		// The two runs, which the original copies by the block's size.
		for (const DataIO::Block& run : {DataIO::Block{old_second, old_second, old_size},
		                                 DataIO::Block{old_third, old_third_last, 4}}) {
			p.io().set_block(c, p.addr, run);
			civ3::copy_forward(c, at(p, run.first), bytes + offset, civ3::call_method(c, civ3_dataio_size, p.addr));
			offset += civ3::call_method(c, civ3_dataio_size, p.addr);
		}
	} else {
		const uint32_t last = civ3::save_major(c) < first_major_with_full_block ? p.contact_kind().addr
		                                                                          : p.cities_lost().addr;
		const uint32_t last_size = civ3::save_major(c) < first_major_with_full_block ? 0x80u : 4u;
		p.io().set_block(c, p.id().addr, last, last_size);
		offset = civ3::call_method(c, civ3_dataio_read, p.addr, {bytes});
		if (!offset) return 0;
	}
	for (uint32_t k = 0; k < list_count; ++k) clear_list(c, p.lists()[k]);
	read_lists(c, p.lists(), bytes, offset);
	const auto copy = [&](uint32_t to, uint32_t n) {
		if (!to) return;
		civ3::copy_forward(c, to, bytes + offset, n);
		offset += n;
	};
	if (p.arrays_allocated()) {
		for (const rc::HostFn fn : {civ3_player_free_arrays, civ3_player_allocate_arrays, civ3_player_clear_arrays})
			civ3::call_method(c, fn, p.addr);
		if (building_count(c)) {
			copy(p.building_counts().get(), 2 * static_cast<uint32_t>(building_count(c)));
			copy(p.improvements_ordered().get(), 2 * static_cast<uint32_t>(building_count(c)));
			copy(p.improvement_weights().get(), 2 * static_cast<uint32_t>(building_count(c)));
			if (const uint32_t a = p.small_wonder_cities().get()) {
				copy_dwords(c, a, bytes + offset, static_cast<uint32_t>(building_count(c)));
				offset += 4 * static_cast<uint32_t>(building_count(c));
			}
			copy(p.small_wonders_announced().get(), static_cast<uint32_t>(building_count(c)));
		}
		int32_t units;
		if (civ3::save_major(c) >= first_major_with_minor) {
			units = unit_type_count(c);
		} else {
			// `fild qword` of the minor, zero-extended, times 0.01 plus the
			// major, compared with 3.0, all in the x87 model as the original's.
			const uint32_t major = global(c, civ3::globals::scenario_biq_major).get();
			const uint32_t minor = global(c, civ3::globals::scenario_biq_minor).get();
			rc::fpush(c, static_cast<double>(minor));
			rc::farith(c, 0, version_scale, '*', false);
			rc::farith(c, 0, static_cast<int32_t>(major), '+', false);
			rc::fcom(c, FST(0), version_threshold);
			rc::fpop(c);
			units = c.fpu.sw & 0x100 ? unit_type_count(c) : global(c, civ3::globals::scenario_base_unit_type_count);
		}
		if (units) {
			const uint32_t n = 2 * static_cast<uint32_t>(units);
			copy(p.unit_type_counts().get(), n);
			copy(p.units_ordered().get(), n);
			copy(p.unit_weights().get(), n);
		}
		if (spaceship_part_count(c)) copy(p.spaceship_parts().get(), 2 * static_cast<uint32_t>(spaceship_part_count(c)));
		if (good_count(c)) {
			copy(p.unknown_1614().get(), 0x60 * static_cast<uint32_t>(good_count(c)));
			copy(p.spare_resources().get(), static_cast<uint32_t>(good_count(c)));
		}
	}
	const int32_t landmasses = p.landmass_count();
	civ3::call_method(c, civ3_player_free_landmass_arrays, p.addr);
	p.landmass_count() = landmasses;
	if (landmasses) {
		const uint32_t size = 4 * static_cast<uint32_t>(landmasses);
		for (const civ3::Ptr<civ3::Field<int32_t>>& array :
		     {p.unknown_1600(), p.unknown_1604(), p.unknown_1608(), p.unknown_160c(), p.cities_on_landmass()})
			array.set(civ3::direct<civ3::crt::operator_new>(c, size).addr);
	}
	for (int32_t i = 0; i < landmasses; ++i) {
		const uint32_t i4 = 4 * static_cast<uint32_t>(i);
		wr(c, p.unknown_1600().get() + i4, 0);
		wr(c, p.unknown_1608().get() + i4, 0xFFFFFFFFu);
		wr(c, p.unknown_160c().get() + i4, 0xFFFFFFFFu);
		wr(c, p.cities_on_landmass().get() + i4, 0);
		wr(c, p.unknown_1604().get() + i4, 0);
	}
	if (const int32_t n = p.landmass_count(); n) {
		uint32_t count = static_cast<uint32_t>(n);
		const auto read_array = [&](uint32_t a) {
			if (!a) return;
			copy_dwords(c, a, bytes + offset, count);
			count = static_cast<uint32_t>(p.landmass_count().get());
			offset += 4 * count;
		};
		read_array(p.unknown_1600().get());
		read_array(p.unknown_1604().get());
		read_array(p.unknown_1608().get());
		if (civ3::save_major(c) >= first_major_with_160c) read_array(p.unknown_160c().get());
		read_array(p.cities_on_landmass().get());
	}
	for (const uint32_t io : {p.culture().addr, p.espionage()[0].addr, p.espionage()[1].addr}) {
		const uint32_t n = civ3::call_virtual(c, io, DataIO::read, {bytes + offset});
		if (!n) return 0;
		offset += n;
	}
	const civ3::Ring ring = p.research_goals();
	if (ring.count()) {
		ring.start() = 0;
		ring.count() = 0;
		ring.changed() = 1;
	}
	uint32_t items = rd(c, bytes + offset);
	offset += 4;
	if (items) {
		do {
			const uint32_t item = rd(c, bytes + offset);
			const uint32_t index = ring_index(ring.start(), ring.count());
			offset += 4;
			ring.items()[index] = static_cast<int32_t>(item);
			ring.count() = ring.count() + 1;
			ring.changed() = 1;
		} while (--items);
	}
	for (uint32_t k = 0; k < list_count; ++k) {
		clear_list(c, p.hotseat_offers()[k]);
		clear_list(c, p.lists_1ed0()[k]);
	}
	if (civ3::save_minor(c) >= first_minor_with_hotseat_offers) read_lists(c, p.hotseat_offers(), bytes, offset);
	if (civ3::save_minor(c) >= first_minor_with_lists_1ed0) read_lists(c, p.lists_1ed0(), bytes, offset);
	const int32_t version = p.record_version();
	const auto field = [&](civ3::Field<int32_t> f) {
		f = static_cast<int32_t>(rd(c, bytes + offset));
		offset += 4;
	};
	if (version >= 1)
		for (uint32_t k = 0; k < 4; ++k) field(p.unknown_15b8()[k]);
	if (version >= 2) {
		field(p.capital_loss_turns());
		field(p.capital_taker());
	}
	if (version >= 3) {
		p.age_flags() = rd(c, bytes + offset);
		offset += 4;
		field(p.science_age_end());
	}
	if (version >= 4) field(p.next_scientific_leader());
	return offset;
}

// Scalar deleting destructor of a Ring (0x0047a960).
CIV3_THISCALL(ring_delete, 1) {
	const civ3::Ring ring(c, c.ecx);
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	ring.vtable() = civ3::globals::ring_vtable;
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(ring.addr));
	return ring.addr;
}

// Sets one relation entry toward `other` (0x0047a850).
CIV3_THISCALL(player_set_relation, 3) {
	Player(c, c.ecx).relations()[A(0)][A(1)] = static_cast<int32_t>(A(2));
	return c.eax;
}

// Whether this player is present in the game's active player mask (0x00495f80).
CIV3_THISCALL(player_in_game, 0) {
	const uint32_t id = static_cast<uint32_t>(Player(c, c.ecx).id().get()) & 31u;
	return (civ3::the_game(c).player_bits() & (1u << id)) != 0 ? 1u : 0u;
}
