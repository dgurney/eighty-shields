// The players' constructors and their record's write, read and size
// (docs/re/players.md). The functions are the same in both releases but for
// scheduling and which registers hold what, which matters where they call:
// the callees save the callee-saved registers, so each call is made with
// what the original holds in them there.
//
// The record is one DataIO record of the block 0x1c to 0x15b7 and raw data
// after it, which the functions step through themselves.

#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_size);
CIV3_HAND_WRITTEN(eh_vector_constructor_iterator);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(player_base_construct);
CIV3_RECOMPILED(espionage_construct);
CIV3_RECOMPILED(triple_list_append);
CIV3_RECOMPILED(player_free_arrays);
CIV3_RECOMPILED(player_allocate_arrays);
CIV3_RECOMPILED(player_clear_arrays);
CIV3_RECOMPILED(player_free_landmass_arrays);

namespace {

using civ3::DataIO;
using civ3::Holding;
using civ3::Player;
using civ3::TripleList;
using rc::Cpu;

// MMIO_TOUPPER, which the FOURCCs are made with.
constexpr uint32_t mmio_toupper = 0x10;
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
constexpr int32_t first_minor_with_lists_1cd0 = 3;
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

// The four callee-saved registers as the original has them at a call.
struct Held {
	Holding ebx, esi, edi, ebp;
	Held(Cpu& c, uint32_t b, uint32_t s, uint32_t d, uint32_t p)
		: ebx(c, &Cpu::ebx, b), esi(c, &Cpu::esi, s), edi(c, &Cpu::edi, d), ebp(c, &Cpu::ebp, p) {}
};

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
// constructor does to lists it has just made empty; the caller holds the
// registers the original has at the calls.
void clear_list(Cpu& c, uint32_t depth, const TripleList& list) {
	for (uint32_t node = list.head().get(); node;) {
		const uint32_t next = rd(c, node + static_cast<uint32_t>(offsetof(civ3::TripleNodeLayout, next)));
		civ3::virtual_at(c, depth, node, 0, {1});
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

// Writes the 32 lists' counts and items. Returns what the original leaves
// in esi: the last node's second item, else `esi`.
uint32_t write_lists(Cpu& c, const civ3::Array<TripleList, list_count>& lists, uint32_t bytes, uint32_t& offset,
                     uint32_t esi) {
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
			esi = rd(c, node + 8);
			wr(c, out + 4, esi);
			wr(c, out + 8, rd(c, node + 0xc));
			out += 0xc;
			node = rd(c, node + 0x10);
		}
	}
	return esi;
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

// Reads the 32 lists' items and appends them. The appends are called with
// esi at the next item, edi at their arguments and ebp past the list's
// items, as the original's.
void read_lists(Cpu& c, uint32_t depth, const civ3::Array<TripleList, list_count>& lists, uint32_t self,
                uint32_t bytes, uint32_t& offset, uint32_t& esi, uint32_t& edi) {
	for (uint32_t k = 0; k < list_count; ++k) {
		offset += 4;
		const int32_t count = static_cast<int32_t>(rd(c, bytes + offset - 4));
		if (count <= 0) continue;
		uint32_t item = bytes + offset;
		offset += 12 * static_cast<uint32_t>(count);
		edi = c.esp - depth - 0xc;
		for (int32_t n = count; n; --n) {
			esi = item + 0xc;
			const Held held(c, self, esi, edi, offset);
			c.ecx = lists[k].addr;
			civ3::call_at(c, depth, civ3_triple_list_append, {rd(c, item), rd(c, item + 4), rd(c, item + 8)});
			item += 0xc;
		}
	}
}

} // namespace

// The class's constructor: the base's, and its vtable.
CIV3_THISCALL(player_construct, 0) {
	const Player p(c, c.ecx);
	{
		const Holding esi(c, &Cpu::esi, p.addr);
		civ3::method_at(c, 4, civ3_player_base_construct, p.addr);
	}
	p.io().vtable() = civ3::globals::player_vtable;
	return p.addr;
}

// The base's constructor: the DataIO, the three arrays of lists, the
// culture and the two espionages with their FOURCCs, the ring, the hash
// table, the vtable and FOURCC "LEAD", and the fields below, in the
// original's order. Most of the object it leaves as it is: the players are
// static, so zero.
CIV3_THISCALL(player_base_construct, 0) {
	constexpr uint32_t depth = 0x2c;
	const Player p(c, c.ecx);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::player_base_construct_unwind);
	const Holding esi(c, &Cpu::esi, p.addr);
	civ3::method_at(c, depth, civ3_dataio_construct, p.addr);
	const Holding ebx(c, &Cpu::ebx, 0);
	registration.state(0);
	p.unknown_ac() = 0;
	p.unknown_ad().bytes()[0] = 0;
	p.unknown_ad().bytes()[0x20] = 0;
	p.unknown_f0() = -1;
	const auto lists = [&](const civ3::Array<TripleList, list_count>& l) {
		civ3::call_at(c, depth, civ3_eh_vector_constructor_iterator,
		              {l.addr, sizeof(civ3::TripleListLayout), list_count, civ3::entries::triple_list_construct,
		               civ3::entries::triple_list_destruct});
	};
	lists(p.lists());
	registration.state(1);
	const civ3::Culture culture = p.culture();
	const Holding edi(c, &Cpu::edi, culture.addr);
	civ3::method_at(c, depth, civ3_dataio_construct, culture.addr);
	const Holding ebp(c, &Cpu::ebp, culture.unknown_1c().addr);
	registration.state(2);
	culture.io().vtable() = civ3::globals::culture_vtable;
	culture.unknown_1c() = 0;
	culture.total() = 0;
	culture.unknown_24() = 0;
	culture.unknown_28() = -1;
	culture.io().fourcc() =
		civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_cult, mmio_toupper});
	civ3::method_at(c, depth, civ3_dataio_set_block, culture.addr,
	                {culture.unknown_1c().addr, culture.unknown_28().addr, 4});
	constexpr uint32_t kind_vtables[2] = {civ3::globals::espionage_vtable_1, civ3::globals::espionage_vtable_2};
	for (uint32_t k = 0; k < 2; ++k) {
		const civ3::Espionage e = p.espionage()[k];
		c.edi = e.addr;
		registration.state(3 + k);
		civ3::method_at(c, depth, civ3_espionage_construct, e.addr, {k + 1});
		e.io().vtable() = kind_vtables[k];
	}
	const civ3::Ring ring = p.ring();
	ring.vtable() = civ3::globals::ring_vtable;
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	registration.state(6);
	lists(p.lists_1cd0());
	registration.state(7);
	lists(p.lists_1ed0());
	const civ3::PlayerHash hash = p.hash();
	hash.count() = 0;
	hash.bucket_count() = 0;
	hash.buckets() = 0;
	hash.vtable() = civ3::globals::player_hash_vtable;
	hash.mask() = 0x1f;
	registration.state(9);
	p.io().vtable() = civ3::globals::player_base_vtable;
	p.io().fourcc() =
		civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_lead, mmio_toupper});
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 1;
	p.unknown_15d0() &= ~1u;
	p.building_counts() = nullptr;
	p.unknown_15e0() = nullptr;
	p.unknown_15e4() = nullptr;
	p.unknown_15e8() = nullptr;
	p.unknown_15ec() = nullptr;
	p.unit_type_counts() = nullptr;
	p.unknown_15f4() = nullptr;
	p.unknown_15f8() = nullptr;
	p.unknown_15fc() = nullptr;
	p.unknown_1614() = nullptr;
	p.unknown_1618() = nullptr;
	p.unknown_1600() = nullptr;
	p.unknown_1604() = nullptr;
	p.unknown_1608() = nullptr;
	p.unknown_160c() = nullptr;
	p.cities_on_landmass() = nullptr;
	p.arrays_allocated() = 0;
	p.unknown_11b5() = -1;
	for (uint32_t k = 0; k < 4; ++k) p.unknown_11b8()[k] = 0.0f;
	p.unknown_130c() = 0;
	p.password().bytes()[0] = 0;
	p.unknown_15c8() = 0;
	p.unknown_15cc() = -1;
	for (uint32_t k = 0; k < list_count; ++k) {
		p.unknown_1510()[k] = 0;
		p.unknown_1530()[k] = -1;
		p.unknown_130d()[k] = 0;
		p.unknown_1330()[k] = -1;
		p.unknown_13b0()[k] = -1;
		p.unknown_1430()[k] = -1;
		p.unknown_14b0()[k] = 0;
		p.unknown_14d0()[k] = 0;
		p.unknown_14f0()[k] = 0;
		// The loop's cursors: edi at the byte arrays, ebp at the last lists.
		const Holding edi_k(c, &Cpu::edi, p.unknown_130d()[k].addr),
			ebp_k(c, &Cpu::ebp, p.lists_1ed0()[k].head().addr);
		clear_list(c, depth, p.lists_1cd0()[k]);
		clear_list(c, depth, p.lists_1ed0()[k]);
		p.unknown_11e4()[k] = 0;
	}
	return p.addr;
}

// The record's bytes: the DataIO's record and what follows it.
CIV3_THISCALL(player_record_size, 0) {
	constexpr uint32_t depth = 8;
	const Player p(c, c.ecx);
	const Holding edi(c, &Cpu::edi, p.addr);
	civ3::method_at(c, depth, civ3_dataio_set_block, p.addr, {p.id().addr, p.unknown_15b4().addr, 4});
	uint32_t total = civ3::method_at(c, depth, civ3_dataio_record_size, p.addr);
	total = lists_size(p.lists(), total);
	if (p.arrays_allocated()) {
		if (const uint32_t n = static_cast<uint32_t>(building_count(c))) {
			if (p.building_counts()) total += 2 * n;
			if (p.unknown_15e0()) total += 2 * n;
			if (p.unknown_15e4()) total += 2 * n;
			if (p.unknown_15e8()) total += 4 * n;
			if (p.unknown_15ec()) total += n;
		}
		if (const uint32_t n = static_cast<uint32_t>(unit_type_count(c))) {
			if (p.unit_type_counts()) total += 2 * n;
			if (p.unknown_15f4()) total += 2 * n;
			if (p.unknown_15f8()) total += 2 * n;
		}
		if (const uint32_t n = static_cast<uint32_t>(spaceship_part_count(c)); n && p.unknown_15fc()) total += 2 * n;
		if (const uint32_t n = static_cast<uint32_t>(good_count(c))) {
			if (p.unknown_1614()) total += 0x60 * n;
			if (p.unknown_1618()) total += n;
		}
	}
	if (const uint32_t n = static_cast<uint32_t>(p.landmass_count().get())) {
		if (p.unknown_1600()) total += 4 * n;
		if (p.unknown_1604()) total += 4 * n;
		if (p.unknown_1608()) total += 4 * n;
		if (civ3::save_major(c) >= first_major_with_160c && p.unknown_160c()) total += 4 * n;
		if (p.cities_on_landmass()) total += 4 * n;
	}
	for (const uint32_t io : {p.culture().addr, p.espionage()[0].addr, p.espionage()[1].addr}) {
		const Holding esi(c, &Cpu::esi, total);
		total += civ3::virtual_at(c, depth, io, DataIO::record_size);
	}
	const int32_t ring_count = p.ring().count();
	total += 4;
	if (ring_count > 0) total += 4 * static_cast<uint32_t>(ring_count);
	total = lists_size(p.lists_1cd0(), total);
	total = lists_size(p.lists_1ed0(), total);
	return total + 9 * 4;
}

// write(bytes): the record of the block, with the record's version, then
// the rest. Returns the bytes written, or 0 if a record fails.
CIV3_THISCALL(player_write, 1) {
	constexpr uint32_t depth = 0x20;
	const Player p(c, c.ecx);
	const uint32_t bytes = A(0);
	const Holding edi(c, &Cpu::edi, p.addr);
	p.record_version() = Player::current_record_version;
	civ3::method_at(c, depth, civ3_dataio_set_block, p.addr, {p.id().addr, p.unknown_15b4().addr, 4});
	uint32_t offset;
	{
		const Holding ebp(c, &Cpu::ebp, bytes);
		offset = civ3::method_at(c, depth, civ3_dataio_write, p.addr, {bytes});
	}
	if (!offset) return 0;
	// esi as the original leaves it: each array's pointer is loaded into it
	// and tested, and a copy leaves it past what it copied; before them, a
	// node's second item.
	uint32_t esi = write_lists(c, p.lists(), bytes, offset, c.esi);
	const auto copy = [&](uint32_t from, uint32_t n) {
		esi = from;
		if (!from) return;
		civ3::copy_forward(c, bytes + offset, from, n);
		esi = from + n;
		offset += n;
	};
	const auto copy_landmass = [&](uint32_t from) {
		esi = from;
		if (!from) return;
		const uint32_t n = static_cast<uint32_t>(p.landmass_count().get());
		copy_dwords(c, bytes + offset, from, n);
		esi = from + 4 * n;
		offset += 4 * static_cast<uint32_t>(p.landmass_count().get());
	};
	if (p.arrays_allocated()) {
		copy(p.building_counts().get(), 2 * static_cast<uint32_t>(building_count(c)));
		copy(p.unknown_15e0().get(), 2 * static_cast<uint32_t>(building_count(c)));
		copy(p.unknown_15e4().get(), 2 * static_cast<uint32_t>(building_count(c)));
		if (const uint32_t a = esi = p.unknown_15e8().get()) {
			const uint32_t n = static_cast<uint32_t>(building_count(c));
			copy_dwords(c, bytes + offset, a, n);
			esi = a + 4 * n;
			offset += 4 * n;
		}
		copy(p.unknown_15ec().get(), static_cast<uint32_t>(building_count(c)));
		if (p.arrays_allocated()) {
			copy(p.unit_type_counts().get(), 2 * static_cast<uint32_t>(unit_type_count(c)));
			copy(p.unknown_15f4().get(), 2 * static_cast<uint32_t>(unit_type_count(c)));
			copy(p.unknown_15f8().get(), 2 * static_cast<uint32_t>(unit_type_count(c)));
			if (p.arrays_allocated()) {
				copy(p.unknown_15fc().get(), 2 * static_cast<uint32_t>(spaceship_part_count(c)));
				if (p.arrays_allocated()) {
					copy(p.unknown_1614().get(), 0x60 * static_cast<uint32_t>(good_count(c)));
					copy(p.unknown_1618().get(), static_cast<uint32_t>(good_count(c)));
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
		const Held held(c, offset, esi, p.addr, bytes);
		const uint32_t n = civ3::virtual_at(c, depth, io, DataIO::write, {bytes + offset});
		if (!n) return 0;
		offset += n;
	}
	const civ3::Ring ring = p.ring();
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
	write_lists(c, p.lists_1cd0(), bytes, offset, esi);
	write_lists(c, p.lists_1ed0(), bytes, offset, esi);
	for (uint32_t k = 0; k < 4; ++k, offset += 4) wr(c, bytes + offset, static_cast<uint32_t>(p.unknown_15b8()[k].get()));
	for (const uint32_t v : {static_cast<uint32_t>(p.unknown_15c8().get()), static_cast<uint32_t>(p.unknown_15cc().get()),
	                         p.unknown_15d0().get(), static_cast<uint32_t>(p.unknown_15d4().get()),
	                         static_cast<uint32_t>(p.unknown_15d8().get())}) {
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
	constexpr uint32_t depth = 0x20;
	const Player p(c, c.ecx);
	const uint32_t bytes = A(0);
	// What the original holds in esi and edi, which it uses for the copies
	// and loops; ebx holds the player and ebp the offset.
	uint32_t esi = civ3::release_is_gog ? c.esi : 0, edi = c.edi, ebp = c.ebp;
	const auto held = [&]() { return Held(c, p.addr, esi, edi, ebp); };
	p.record_version() = 0;
	uint32_t offset;
	if (civ3::save_minor(c) == 0) {
		{
			const Held h = held();
			civ3::method_at(c, depth, civ3_dataio_set_block, p.addr, {p.id().addr, at(p, old_last), old_size});
			if (!civ3::method_at(c, depth, civ3_dataio_read, p.addr, {bytes})) return 0;
			offset = civ3::method_at(c, depth, civ3_dataio_record_size, p.addr);
		}
		ebp = offset;
		// The two runs, which the original copies by the block's size.
		struct Run {
			uint32_t first, last, last_size;
		};
		for (const Run& run : {Run{old_second, old_second, old_size}, Run{old_third, old_third_last, 4}}) {
			edi = at(p, run.first);
			const Held h = held();
			civ3::method_at(c, depth, civ3_dataio_set_block, p.addr, {at(p, run.first), at(p, run.last), run.last_size});
			const uint32_t n = civ3::method_at(c, depth, civ3_dataio_size, p.addr);
			civ3::copy_forward(c, at(p, run.first), bytes + offset, n);
			c.esi = esi = bytes + offset + n;
			c.edi = edi = at(p, run.first) + n;
			ebp = offset += civ3::method_at(c, depth, civ3_dataio_size, p.addr);
		}
		if (!civ3::release_is_gog) esi = 0;
	} else {
		const uint32_t last = civ3::save_major(c) < first_major_with_full_block ? p.unknown_1530().addr
		                                                                          : p.unknown_15b4().addr;
		const uint32_t last_size = civ3::save_major(c) < first_major_with_full_block ? 0x80u : 4u;
		const Held h = held();
		civ3::method_at(c, depth, civ3_dataio_set_block, p.addr, {p.id().addr, last, last_size});
		offset = civ3::method_at(c, depth, civ3_dataio_read, p.addr, {bytes});
		if (!offset) return 0;
		ebp = offset;
	}
	for (uint32_t k = 0; k < list_count; ++k) {
		edi = p.lists()[k].addr;
		for (uint32_t node = p.lists()[k].head().get(); node;) {
			esi = rd(c, node + 0x10);
			const Held h = held();
			civ3::virtual_at(c, depth, node, 0, {1});
			node = esi;
		}
		const TripleList list = p.lists()[k];
		list.head() = nullptr;
		list.tail() = nullptr;
		list.count() = 0;
		if (!civ3::release_is_gog) esi = 0;
	}
	edi = p.lists()[list_count - 1].addr + sizeof(civ3::TripleListLayout);
	read_lists(c, depth, p.lists(), p.addr, bytes, offset, esi, edi);
	ebp = offset;
	// Each array's pointer is loaded into edi and tested; a copy leaves esi
	// and edi past what it copied.
	const auto copy = [&](uint32_t to, uint32_t n) {
		edi = to;
		if (!to) return;
		civ3::copy_forward(c, to, bytes + offset, n);
		esi = bytes + offset + n;
		edi = to + n;
		offset += n;
	};
	if (p.arrays_allocated()) {
		for (const rc::HostFn fn : {civ3_player_free_arrays, civ3_player_allocate_arrays, civ3_player_clear_arrays}) {
			const Held h = held();
			civ3::method_at(c, depth, fn, p.addr);
		}
		if (building_count(c)) {
			copy(p.building_counts().get(), 2 * static_cast<uint32_t>(building_count(c)));
			copy(p.unknown_15e0().get(), 2 * static_cast<uint32_t>(building_count(c)));
			copy(p.unknown_15e4().get(), 2 * static_cast<uint32_t>(building_count(c)));
			if (const uint32_t a = edi = p.unknown_15e8().get()) {
				const uint32_t n = static_cast<uint32_t>(building_count(c));
				copy_dwords(c, a, bytes + offset, n);
				esi = bytes + offset + 4 * n;
				edi = a + 4 * n;
				offset += 4 * static_cast<uint32_t>(building_count(c));
			}
			copy(p.unknown_15ec().get(), static_cast<uint32_t>(building_count(c)));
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
			copy(p.unknown_15f4().get(), n);
			copy(p.unknown_15f8().get(), n);
		}
		if (spaceship_part_count(c)) copy(p.unknown_15fc().get(), 2 * static_cast<uint32_t>(spaceship_part_count(c)));
		if (good_count(c)) {
			copy(p.unknown_1614().get(), 0x60 * static_cast<uint32_t>(good_count(c)));
			copy(p.unknown_1618().get(), static_cast<uint32_t>(good_count(c)));
		}
		ebp = offset;
	}
	const int32_t landmasses = p.landmass_count();
	esi = static_cast<uint32_t>(landmasses);
	{
		const Held h = held();
		civ3::method_at(c, depth, civ3_player_free_landmass_arrays, p.addr);
	}
	p.landmass_count() = landmasses;
	if (landmasses) {
		const uint32_t size = 4 * static_cast<uint32_t>(landmasses);
		edi = size;
		const Held h = held();
		const civ3::Ptr<civ3::Field<int32_t>> arrays[5] = {p.unknown_1600(), p.unknown_1604(), p.unknown_1608(),
		                                                    p.unknown_160c(), p.cities_on_landmass()};
		// The arguments stay pushed until the last call.
		for (uint32_t k = 0; k < 5; ++k) arrays[k].set(civ3::call_at(c, depth + 4 * k, civ3_operator_new, {size}));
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
			edi = a;
			if (!a) return;
			copy_dwords(c, a, bytes + offset, count);
			esi = bytes + offset + 4 * count;
			edi = a + 4 * count;
			count = static_cast<uint32_t>(p.landmass_count().get());
			offset += 4 * count;
		};
		read_array(p.unknown_1600().get());
		read_array(p.unknown_1604().get());
		read_array(p.unknown_1608().get());
		if (civ3::save_major(c) >= first_major_with_160c) read_array(p.unknown_160c().get());
		read_array(p.cities_on_landmass().get());
	}
	ebp = offset;
	esi = bytes;
	for (const uint32_t io : {p.culture().addr, p.espionage()[0].addr, p.espionage()[1].addr}) {
		uint32_t n;
		{
			const Held h = held();
			n = civ3::virtual_at(c, depth, io, DataIO::read, {bytes + offset});
		}
		edi = 0;
		if (!n) return 0;
		ebp = offset += n;
	}
	const civ3::Ring ring = p.ring();
	if (ring.count()) {
		ring.start() = 0;
		ring.count() = 0;
		ring.changed() = 1;
	}
	uint32_t items = rd(c, bytes + offset);
	offset += 4;
	if (items) {
		do {
			const int32_t count = ring.count();
			if (civ3::release_is_gog) edi = static_cast<uint32_t>(count);
			const uint32_t item = rd(c, bytes + offset);
			const uint32_t index = ring_index(ring.start(), count);
			offset += 4;
			ring.items()[index] = static_cast<int32_t>(item);
			ring.count() = ring.count() + 1;
			ring.changed() = 1;
		} while (--items);
	}
	ebp = offset;
	for (uint32_t k = 0; k < list_count; ++k) {
		esi = p.lists_1ed0()[k].head().addr;
		if (!civ3::release_is_gog) edi = 0;
		for (const TripleList list : {p.lists_1cd0()[k], p.lists_1ed0()[k]}) {
			for (uint32_t node = list.head().get(); node;) {
				edi = rd(c, node + 0x10);
				const Held h = held();
				civ3::virtual_at(c, depth, node, 0, {1});
				node = edi;
			}
			list.head() = nullptr;
			list.tail() = nullptr;
			list.count() = 0;
		}
	}
	if (civ3::save_minor(c) >= first_minor_with_lists_1cd0) read_lists(c, depth, p.lists_1cd0(), p.addr, bytes, offset, esi, edi);
	if (civ3::save_minor(c) >= first_minor_with_lists_1ed0) read_lists(c, depth, p.lists_1ed0(), p.addr, bytes, offset, esi, edi);
	const int32_t version = p.record_version();
	const auto field = [&](civ3::Field<int32_t> f) {
		f = static_cast<int32_t>(rd(c, bytes + offset));
		offset += 4;
	};
	if (version >= 1)
		for (uint32_t k = 0; k < 4; ++k) field(p.unknown_15b8()[k]);
	if (version >= 2) {
		field(p.unknown_15c8());
		field(p.unknown_15cc());
	}
	if (version >= 3) {
		p.unknown_15d0() = rd(c, bytes + offset);
		offset += 4;
		field(p.unknown_15d4());
	}
	if (version >= 4) field(p.unknown_15d8());
	return offset;
}
