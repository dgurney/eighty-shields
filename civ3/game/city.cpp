// The city's constructors and its CITY record's write, read and size.
//
// Where the original passes a local's address on (set_block's block, the
// vector's fill value, a DATE on the stack), the local is at its place in the
// original's frame, and the calls are below it.

#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/save.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(city_buildings_resize);
CIV3_HAND_WRITTEN(bitmap_init);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(year_to_turn);
CIV3_HAND_WRITTEN(city_ctpg_init);
CIV3_RECOMPILED(animation_construct);
CIV3_HAND_WRITTEN(int_vector_resize);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(int_vector_size);
CIV3_HAND_WRITTEN(int_vector_erase);
CIV3_HAND_WRITTEN(city_animation_setup);
CIV3_HAND_WRITTEN(id_list_reset);
CIV3_HAND_WRITTEN(id_list_clear);
CIV3_HAND_WRITTEN(id_list_grow);
CIV3_HAND_WRITTEN(deferred_delete);

namespace {

using civ3::Bitmap;
using civ3::Citizen;
using civ3::City;
using civ3::DataIO;
using civ3::IdList;
using civ3::IdSlot;
using rc::Cpu;

// What the constructor's methods are called with: the bitmaps cleared.
constexpr uint32_t clear = 1;
// The animation's set-up after a read: from a frame at random, and a 5
// that city_animation_setup does not read.
constexpr uint32_t animation_start = 1, animation_unread = 5;
// The list's clear, with its objects handed to the deferred deletion.
constexpr uint32_t deferred = 1;
// The capacity the list starts with when an object is put in a list without
// slots.
constexpr uint32_t list_capacity = 100;
// The formats from which the record has its version and CTPG, and its DATE.
constexpr int32_t first_major_with_version = 0x14, first_minor_with_date = 4;

int32_t building_count(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }

// set_block's call from `depth` below the caller's entry.
void set_block(Cpu& c, uint32_t depth, const City& city, uint32_t first, uint32_t last, uint32_t last_size) {
	civ3::method_at(c, depth, civ3_dataio_set_block, city.io().addr, {first, last, last_size});
}

// The vector's size, 0 without storage.
int32_t timer_size(const City& city) {
	const uint32_t first = city.timers().get();
	return first ? static_cast<int32_t>(city.timers_last().get() - first) >> 2 : 0;
}

// The blocks of the CITY records before the parts.
constexpr DataIO::Block head_blocks[5] = {
	{offsetof(City::Layout, id), offsetof(City::Layout, animation_id), 4},
	{offsetof(City::Layout, unhappiness), offsetof(City::Layout, disease_kind), 4},
	{offsetof(City::Layout, hud_icons), offsetof(City::Layout, hud_icons), 0x24},
	{offsetof(City::Layout, culture_income), offsetof(City::Layout, rally_y), 4},
	// The fifth's last field is the last three of `yields`.
	{offsetof(City::Layout, name), offsetof(City::Layout, yields) + 0x24, 0xc},
};

void set_head_block(Cpu& c, uint32_t depth, const City& city, int k) {
	const DataIO::Block& b = head_blocks[k];
	set_block(c, depth, city, city.addr + b.first, city.addr + b.last, b.last_size);
}

} // namespace

namespace civ3::cities {

void renew_citizens(rc::Cpu& c, uint32_t depth, City city) {
	const IdList list = city.citizens();
	const int32_t capacity = Field<int32_t>(c.mem, globals::citizen_list_capacity);
	if (list.slots().get()) {
		method_at(c, depth, civ3_id_list_clear, list.addr, {deferred});
		direct_at<crt::operator_delete>(c, depth, list.slots().get());
		list.slots().set(0);
	}
	list.capacity() = capacity;
	list.slots().set(direct_at<crt::operator_new>(c, depth, static_cast<uint32_t>(capacity) * 8).addr);
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	for (int32_t k = 0; k < list.capacity(); ++k) {
		list.slots()[static_cast<uint32_t>(k)].next_free() = -1;
		list.slots()[static_cast<uint32_t>(k)].item() = 0;
	}
}

int32_t size_level(rc::Cpu& c, City city) {
	const int32_t size = city.population().size();
	const int32_t city_max = Field<int32_t>(c.mem, globals::scenario_city_level_max_size + 4);
	// ecx and edx as the original's compare leaves them, which callers read
	// the upper parts of (registers.rs).
	if (size > city_max) {
		c.ecx = static_cast<uint32_t>(city_max);
		return 2;
	}
	const int32_t town_max = Field<int32_t>(c.mem, globals::scenario_city_level_max_size);
	c.edx = static_cast<uint32_t>(town_max);
	c.ecx = size > town_max ? 1 : 0;
	return static_cast<int32_t>(c.ecx);
}

} // namespace civ3::cities

// The base's constructor: the DataIO, the parts' DataIOs, vtables and
// FOURCCs, the parts' set-up by the scenario's building count (the
// buildings' entries, the bitmaps' size, the timers), the animation, and the
// record's version. The other fields are left as they are: the new-city
// set-up or a read writes them. Returns the city.
CIV3_THISCALL(city_base_construct, 0) {
	// Where in the original's frame the local the vector is filled with is,
	// below which the fill is called.
	constexpr uint32_t zero = 0x18;
	const City city(c, c.ecx);
	civ3::call_method(c, civ3_dataio_construct, city.addr);
	city.item_vtable() = civ3::globals::list_item_vtable;

	const civ3::CityBuildings buildings = city.buildings();
	const uint32_t count = static_cast<uint32_t>(building_count(c));
	civ3::call_method(c, civ3_dataio_construct, buildings.addr);
	buildings.io().vtable() = civ3::globals::city_buildings_vtable;
	buildings.entries().set(0);
	civ3::call_method(c, civ3_city_buildings_resize, buildings.addr, {count});
	buildings.io().fourcc() =
		civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_binf, DataIO::mmio_toupper});
	buildings.io().set_block(c, buildings.count().addr, buildings.count().addr, 4);

	const IdList citizens = city.citizens();
	citizens.vtable() = civ3::globals::citizens_list_vtable;
	citizens.slots().set(0);
	citizens.free_head() = -1;
	citizens.free_count() = 0;
	citizens.last() = -1;
	citizens.capacity() = 0;

	const civ3::CityPopulation population = city.population();
	civ3::call_method(c, civ3_dataio_construct, population.addr);
	population.io().vtable() = civ3::globals::city_population_vtable;
	population.specialists() = 0;
	population.size() = 0;
	population.io().fourcc() =
		civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_popd, DataIO::mmio_toupper});

	// The bitmaps, sized by the count as it is when each is made.
	for (const Bitmap bits : {city.improvements(), city.improvements_too()}) {
		const uint32_t bit_count = static_cast<uint32_t>(building_count(c));
		civ3::call_method(c, civ3_dataio_construct, bits.addr);
		bits.io().vtable() = civ3::globals::bitmap_vtable;
		bits.io().fourcc() =
			civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_bitm, DataIO::mmio_toupper});
		bits.io().set_block(c, bits.bits().addr, bits.byte_count().addr, 4);
		civ3::call_method(c, civ3_bitmap_init, bits.addr, {bit_count, clear});
	}

	const civ3::Date founded = city.founded();
	civ3::call_method(c, civ3_dataio_construct, founded.addr);
	founded.io().vtable() = civ3::globals::date_vtable;
	civ3::call_method(c, civ3_date_construct, founded.addr);

	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies a byte of a local of its frame that nothing sets).
	city.timers_allocator() = 0;
	civ3::dead_stack_copied(c, city.timers_allocator().addr, 1);
	city.timers().set(0);
	city.timers_last().set(0);
	city.timers_end().set(0);

	const civ3::CityCtpg ctpg = city.ctpg();
	civ3::call_method(c, civ3_dataio_construct, ctpg.addr);
	ctpg.io().vtable() = civ3::globals::city_ctpg_vtable;
	civ3::call_method(c, civ3_city_ctpg_init, ctpg.addr);
	civ3::call_method(c, civ3_animation_construct, city.animation().addr);
	city.io().vtable() = civ3::globals::city_base_vtable;
	city.item_vtable() = civ3::globals::city_base_item_vtable;
	city.io().fourcc() =
		civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_city, DataIO::mmio_toupper});
	city.queue_row() = 0;
	city.extra_shields() = 0;
	city.record_version() = City::current_record_version;
	const int32_t timers = building_count(c);
	city.timer_count() = timers;
	rc::wr32(c.mem, c.esp - zero, 0);
	civ3::method_at(c, zero, civ3_int_vector_resize, city.timers_allocator().addr,
	                {static_cast<uint32_t>(timers), c.esp - zero});
	for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	city.extra_shields() = 0;
	return city.addr;
}

// The constructor: the base's, below the esi the original saves, and the
// city's vtables. The base writes 0 for the timers' allocator, which
// nothing reads, where the original copies a byte of its frame that
// nothing sets.
CIV3_THISCALL(city_construct, 0) {
	const City city(c, c.ecx);
	civ3::method_at(c, 4, civ3_city_base_construct, city.addr);
	city.io().vtable() = civ3::globals::city_vtable;
	city.item_vtable() = civ3::globals::city_item_vtable;
	return city.addr;
}

// The records' size, each with its header: the five blocks, the parts', the
// citizens' (by their slots, as the write writes them), the version, the
// timers' count and one record per timer, CTPG's and extra_shields.
CIV3_THISCALL(city_record_size, 0) {
	// The local that each timer's block is set to: the slot of the
	// original's `push ecx`, which nothing writes.
	constexpr uint32_t timer = 4, depth = timer;
	const City city(c, c.ecx);
	uint32_t total = 0;
	for (int k = 0; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	}
	total += civ3::virtual_at(c, depth, city.population().addr, DataIO::record_size);
	const IdList citizens = city.citizens();
	for (int32_t k = 0; k <= citizens.last(); ++k) {
		if (!citizens.slots().get() || k > citizens.last()) continue;
		const uint32_t item = citizens.slots()[static_cast<uint32_t>(k)].item();
		if (!item || item == IdList::item_base) continue;
		total += civ3::virtual_at(c, depth, item - IdList::item_base, DataIO::record_size);
	}
	total += civ3::virtual_at(c, depth, city.buildings().addr, DataIO::record_size);
	total += civ3::virtual_at(c, depth, city.improvements().addr, DataIO::record_size);
	total += civ3::virtual_at(c, depth, city.founded().addr, DataIO::record_size);
	set_block(c, depth, city, city.teleports().addr, city.record_version().addr, 4);
	total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	set_block(c, depth, city, city.timer_count().addr, city.timer_count().addr, 4);
	total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	for (uint32_t k = 0; city.timers().get() && k < static_cast<uint32_t>(timer_size(city)); ++k) {
		set_block(c, depth, city, c.esp - timer, c.esp - timer, 4);
		total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	}
	total += civ3::virtual_at(c, depth, city.ctpg().addr, DataIO::record_size);
	set_block(c, depth, city, city.extra_shields().addr, city.extra_shields().addr, 4);
	return total + civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
}

// write(bytes): the records in the order of the size's. Returns the bytes
// written, or 0 if a record fails, but for CTPG's, whose result is added.
CIV3_THISCALL(city_write, 1) {
	// The timer written, in the slot of the original's `push ecx`.
	constexpr uint32_t timer = 4, depth = timer;
	const City city(c, c.ecx);
	const uint32_t bytes = A(0);
	uint32_t written = 0;
	for (int k = 0; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		const uint32_t n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
		if (!n) return 0;
		written += n;
	}
	auto part = [&](uint32_t object) {
		const uint32_t n = civ3::virtual_at(c, depth, object, DataIO::write, {bytes + written});
		written += n;
		return n;
	};
	if (!part(city.population().addr)) return 0;
	const IdList citizens = city.citizens();
	for (int32_t k = 0; k <= citizens.last(); ++k) {
		if (!citizens.slots().get() || k > citizens.last()) continue;
		const uint32_t item = citizens.slots()[static_cast<uint32_t>(k)].item();
		if (!item || item == IdList::item_base) continue;
		if (!part(item - IdList::item_base)) return 0;
	}
	if (!part(city.buildings().addr) || !part(city.improvements().addr) || !part(city.founded().addr)) return 0;
	set_block(c, depth, city, city.teleports().addr, city.record_version().addr, 4);
	uint32_t n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
	if (!n) return 0;
	written += n;
	city.timer_count() = timer_size(city);
	set_block(c, depth, city, city.timer_count().addr, city.timer_count().addr, 4);
	n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
	if (!n) return 0;
	written += n;
	// The original counts the timers in its argument's slot.
	const uint32_t counter = c.esp + 4;
	uint32_t k = 0;
	rc::wr32(c.mem, counter, k);
	for (; static_cast<int32_t>(k) < city.timer_count(); rc::wr32(c.mem, counter, ++k)) {
		rc::wr32(c.mem, c.esp - timer, static_cast<uint32_t>(city.timers()[k].get()));
		set_block(c, depth, city, c.esp - timer, c.esp - timer, 4);
		n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
		if (!n) return 0;
		written += n;
	}
	part(city.ctpg().addr);
	set_block(c, depth, city, city.extra_shields().addr, city.extra_shields().addr, 4);
	n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
	return n ? n + written : 0;
}

namespace {

// The read's citizens: the city's list emptied (the citizens it held handed
// to the deferred deletion) and given its first slots, and each citizen read
// into a new one and put in the list at its index. Returns false if a
// citizen's record fails.
bool read_citizens(Cpu& c, const City& city, uint32_t bytes, uint32_t& read) {
	constexpr uint32_t citizen_size = 0x14c;
	const IdList list = city.citizens();
	list.free_head() = -1;
	list.last() = -1;
	list.free_count() = 0;
	if (list.slots().get()) {
		for (int32_t k = 0; k < list.capacity(); ++k) {
			const IdSlot slot = list.slots()[static_cast<uint32_t>(k)];
			slot.next_free() = -1;
			if (const uint32_t item = slot.item()) civ3::call_method(c, civ3_deferred_delete, item);
			list.slots()[static_cast<uint32_t>(k)].item() = 0;
		}
	}
	civ3::cities::renew_citizens(c, 0, city);
	for (int32_t k = 0; k < city.population().size(); ++k) {
		const Citizen citizen(c, civ3::direct<civ3::crt::operator_new>(c, citizen_size).addr);
		// Without memory, the original reads through the null object's
		// vtable, which faults.
		if (!citizen) civ3::call_virtual(c, 0, DataIO::read, {bytes + read});
		civ3::call_method(c, civ3_dataio_construct, citizen.addr);
		citizen.item_vtable() = civ3::globals::list_item_vtable;
		citizen.unknown_12c() = 0;
		citizen.race_turn() = 0;
		citizen.worker_type() = 0;
		citizen.race() = 0;
		citizen.io().vtable() = civ3::globals::citizen_vtable;
		citizen.item_vtable() = civ3::globals::citizen_item_vtable;
		citizen.status() = 0;
		citizen.tile() = 0;
		citizen.tip().bytes()[0] = 0;
		citizen.mood() = 1;
		citizen.city_id() = -1;
		citizen.index() = -1;
		citizen.owner_race() = -1;
		citizen.owner_turn() = -1;
		citizen.io().fourcc() =
			civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_ctzn, DataIO::mmio_toupper});
		citizen.io().set_block(c, citizen.status().addr, citizen.owner_turn().addr, 4);
		const uint32_t n = civ3::call_virtual(c, citizen.addr, DataIO::read, {bytes + read});
		if (!n) return false;
		const int32_t index = citizen.index();
		read += n;
		if (!list.slots().get()) civ3::call_method(c, civ3_id_list_reset, list.addr, {list_capacity});
		const uint32_t item = citizen.addr + IdList::item_base;
		if (index <= list.last()) {
			if (const uint32_t old = list.slots()[static_cast<uint32_t>(index)].item()) {
				civ3::call_method(c, civ3_deferred_delete, old);
				list.slots()[static_cast<uint32_t>(index)].item() = item;
				continue;
			}
		}
		while (index > list.capacity() - 1) civ3::call_method(c, civ3_id_list_grow, list.addr);
		// The slots between the last and this one become free.
		if (index > list.last()) {
			for (int32_t free = list.last() + 1; free != index; ++free) {
				list.last() = free;
				list.slots()[static_cast<uint32_t>(free)].next_free() = list.free_head();
				list.free_head() = free;
				list.free_count() += 1;
			}
			list.last() = index;
		}
		const IdSlot slot = list.slots()[static_cast<uint32_t>(index)];
		slot.item() = item;
		// Taken off the free list if it is on it.
		if (list.free_head() != -1) {
			if (list.free_head() == index) {
				list.free_head() = slot.next_free();
				list.free_count() -= 1;
			} else {
				for (int32_t at = list.free_head(); at != -1;) {
					const IdSlot before = list.slots()[static_cast<uint32_t>(at)];
					if (before.next_free() == index) {
						before.next_free() = slot.next_free();
						list.free_count() -= 1;
						break;
					}
					at = before.next_free();
				}
			}
		}
		slot.next_free() = -1;
	}
	return true;
}

} // namespace

// read(bytes): the records in the order of the write's, the citizens into
// new objects, and the animation set up from the first record. The DATE is
// read from saved games of minor 4 on (before, it is the turn of
// old_founding_year), the version and the record after it from major 0x14
// (before, both are 0); the version tells whether the timers, CTPG and
// extra_shields were saved. Returns the bytes read, or 0 if a record fails,
// but for CTPG's, whose result is added.
CIV3_THISCALL(city_read, 1) {
	// The locals whose addresses the original passes on: each timer read,
	// the vector's fill value and the DATE that CTPG's set-up makes; the
	// calls are below them.
	constexpr uint32_t timer = 0x88, fill = 0x84, date = 0x7c, depth = timer;
	const City city(c, c.ecx);
	const uint32_t bytes = A(0);
	city.record_version() = 0;
	set_head_block(c, depth, city, 0);
	uint32_t read = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes});
	if (!read) return 0;
	if (const auto animation = static_cast<uint32_t>(city.animation_id().get()))
		civ3::method_at(c, depth, civ3_city_animation_setup, city.addr, {animation, animation_start, animation_unread});
	for (int k = 1; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		const uint32_t n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		read += n;
	}
	uint32_t n = civ3::virtual_at(c, depth, city.population().addr, DataIO::read, {bytes + read});
	if (!n) return 0;
	read += n;
	if (!read_citizens(c, city, bytes, read)) return 0;
	n = civ3::virtual_at(c, depth, city.buildings().addr, DataIO::read, {bytes + read});
	if (!n) return 0;
	read += n;
	const Bitmap improvements = city.improvements(), too = city.improvements_too();
	n = civ3::virtual_at(c, depth, improvements.addr, DataIO::read, {bytes + read});
	if (!n) return 0;
	read += n;
	// The bitmap's assignment: all but the vtable, the bits a byte at a time.
	too.io().last_error() = improvements.io().last_error();
	too.io().fourcc() = improvements.io().fourcc();
	too.io().size() = improvements.io().size();
	too.io().reserved() = improvements.io().reserved();
	too.io().block_begin() = improvements.io().block_begin();
	too.io().block_end() = improvements.io().block_end();
	for (uint32_t k = 0; k < 32; ++k) too.bits()[k] = improvements.bits()[k];
	too.bit_count() = improvements.bit_count();
	too.byte_count() = improvements.byte_count();
	if (civ3::save_minor(c) >= first_minor_with_date) {
		n = civ3::virtual_at(c, depth, city.founded().addr, DataIO::read, {bytes + read});
		if (!n) return 0;
		read += n;
	} else {
		const uint32_t turn =
			civ3::call_at(c, depth, civ3_year_to_turn, {static_cast<uint32_t>(city.old_founding_year().get())});
		civ3::direct_at<civ3::date::set_turn>(c, depth, city.founded(), static_cast<int32_t>(turn));
	}
	if (civ3::save_major(c) >= first_major_with_version) {
		set_block(c, depth, city, city.teleports().addr, city.record_version().addr, 4);
		n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		read += n;
	} else {
		city.teleports() = 0;
	}
	if (city.record_version() >= 2) {
		city.timer_count() = timer_size(city);
		set_block(c, depth, city, city.timer_count().addr, city.timer_count().addr, 4);
		n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		read += n;
		for (int32_t k = 0; k < city.timer_count(); ++k) {
			rc::wr32(c.mem, c.esp - timer, 0);
			set_block(c, depth, city, c.esp - timer, c.esp - timer, 4);
			n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
			if (!n) return 0;
			read += n;
			city.timers()[static_cast<uint32_t>(k)] = static_cast<int32_t>(rc::rd32(c.mem, c.esp - timer));
		}
	} else {
		// One timer per improvement, all 0.
		const uint32_t count = static_cast<uint32_t>(building_count(c));
		const uint32_t vector = city.timers_allocator().addr;
		city.timer_count() = static_cast<int32_t>(count);
		rc::wr32(c.mem, c.esp - fill, 0);
		const uint32_t size = static_cast<uint32_t>(timer_size(city));
		if (size < count) {
			civ3::method_at(c, depth, civ3_int_vector_insert, vector, {city.timers_last().get(), count - size,
			                                                             c.esp - fill});
		} else if (count < civ3::method_at(c, depth, civ3_int_vector_size, vector)) {
			civ3::method_at(c, depth, civ3_int_vector_erase, vector,
			                {city.timers().get() + count * 4, city.timers_last().get()});
		}
		for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	}
	const civ3::CityCtpg ctpg = city.ctpg();
	if (city.record_version() >= 3) {
		read += civ3::virtual_at(c, depth, ctpg.addr, DataIO::read, {bytes + read});
	} else {
		// CTPG as its set-up makes it, with a new DATE's year.
		ctpg.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA,
		                                     {civ3::globals::str_ctpg, DataIO::mmio_toupper});
		const civ3::Date fresh(c, c.esp - date);
		civ3::method_at(c, depth, civ3_dataio_construct, fresh.addr);
		fresh.io().vtable() = civ3::globals::date_vtable;
		civ3::method_at(c, depth, civ3_date_construct, fresh.addr);
		civ3::method_at(c, depth, civ3_date_construct, fresh.addr);
		const int32_t year = fresh.year();
		ctpg.unknown_20() = 0;
		ctpg.year() = year ? year : 1;
		ctpg.infected() = 0;
		ctpg.losses() = 0;
		ctpg.unknown_1c() = 1;
		civ3::method_at(c, depth, civ3_dataio_destruct, fresh.addr);
	}
	if (city.record_version() >= 4) {
		set_block(c, depth, city, city.extra_shields().addr, city.extra_shields().addr, 4);
		n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		read += n;
	} else {
		city.extra_shields() = 0;
	}
	city.record_version() = City::current_record_version;
	return read;
}
CIV3_ADAPTER(city_size_level, civ3::cities::size_level);

namespace {

constexpr uint32_t entry_size = sizeof(civ3::BuildingEntry::Layout);

// `rep movsd` then `rep movsb` of `bytes`, as the originals copy the
// buildings' entries.
void copy_bytes(Cpu& c, uint32_t dst, uint32_t src, uint32_t bytes) {
	uint32_t eax = 0, n = bytes >> 2;
	rc::rep_movs<uint32_t>(c, c.mem, eax, n, src, dst);
	n = bytes & 3;
	rc::rep_movs<uint8_t>(c, c.mem, eax, n, src, dst);
}

// The buildings' entries: `count` of them, each of no year, civ or culture.
void new_entries(Cpu& c, const civ3::CityBuildings& b) {
	const uint32_t count = static_cast<uint32_t>(b.count().get());
	b.entries().set(civ3::direct<civ3::crt::operator_new>(c, count * entry_size).addr);
	for (int32_t k = 0; k < b.count(); ++k) {
		const civ3::BuildingEntry e = b.entries()[static_cast<uint32_t>(k)];
		e.year() = 0;
		e.civ() = -1;
		e.culture() = 0;
	}
}

// The CTPG's two blocks, its first field and the rest.
void ctpg_block(Cpu& c, const civ3::CityCtpg& p, bool second) {
	if (second) {
		p.io().set_block(c, p.unknown_20().addr, p.losses().addr, 4);
	} else {
		p.io().set_block(c, p.unknown_1c().addr, p.unknown_1c().addr, 4);
	}
}

// The CTPG's fields as its constructor and set-up leave them: the year a
// DATE made on the frame (at `date`, `depth` above the calls) starts at, 1
// for 0, none of the plague.
void ctpg_reset(Cpu& c, uint32_t depth, const civ3::CityCtpg& p, uint32_t date) {
	const civ3::Date d(c, date);
	civ3::method_at(c, depth, civ3_dataio_construct, d.addr);
	d.io().vtable() = civ3::globals::date_vtable;
	civ3::method_at(c, depth, civ3_date_construct, d.addr);
	civ3::method_at(c, depth, civ3_date_construct, d.addr);
	p.unknown_20() = 0;
	const int32_t year = d.year();
	p.year() = year ? year : 1;
	p.infected() = 0;
	p.losses() = 0;
	p.unknown_1c() = 1;
	civ3::method_at(c, depth, civ3_dataio_destruct, d.addr);
}

} // namespace

// The CTPG's constructor, its set-up (the FOURCC and fields, as the
// constructor's), and its record's read, write and size: its two blocks in
// turn. The DATE is at its place in the original's frame.
CIV3_THISCALL(city_ctpg_construct, 0) {
	constexpr uint32_t depth = 0x88, date = 0x7c;
	const civ3::CityCtpg p(c, c.ecx);
	civ3::method_at(c, depth, civ3_dataio_construct, p.addr);
	p.io().vtable() = civ3::globals::city_ctpg_vtable;
	p.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_ctpg, DataIO::mmio_toupper});
	ctpg_reset(c, depth, p, c.esp - date);
	return p.addr;
}

CIV3_THISCALL(city_ctpg_init, 0) {
	constexpr uint32_t depth = 0x84, date = 0x7c;
	const civ3::CityCtpg p(c, c.ecx);
	p.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_ctpg, DataIO::mmio_toupper});
	ctpg_reset(c, depth, p, c.esp - date);
	return c.eax;
}

CIV3_THISCALL(city_ctpg_read, 1) {
	const civ3::CityCtpg p(c, c.ecx);
	const uint32_t bytes = A(0);
	ctpg_block(c, p, false);
	const uint32_t n = civ3::call_method(c, civ3_dataio_read, p.addr, {bytes});
	ctpg_block(c, p, true);
	return n + civ3::call_method(c, civ3_dataio_read, p.addr, {bytes + n});
}

CIV3_THISCALL(city_ctpg_write, 1) {
	const civ3::CityCtpg p(c, c.ecx);
	const uint32_t bytes = A(0);
	ctpg_block(c, p, false);
	const uint32_t n = civ3::call_method(c, civ3_dataio_write, p.addr, {bytes});
	ctpg_block(c, p, true);
	return n + civ3::call_method(c, civ3_dataio_write, p.addr, {bytes + n});
}

CIV3_THISCALL(city_ctpg_record_size, 0) {
	const civ3::CityCtpg p(c, c.ecx);
	ctpg_block(c, p, false);
	const uint32_t n = civ3::call_method(c, civ3_dataio_record_size, p.addr);
	ctpg_block(c, p, true);
	return n + civ3::call_method(c, civ3_dataio_record_size, p.addr);
}

// The population's read: before major 0x0b its two counts as two bytes, in
// a local of the original's frame; then the two dwords.
CIV3_THISCALL(city_population_read, 1) {
	constexpr uint32_t depth = 0xc, counts = 6;
	constexpr int32_t first_major_with_dwords = 0xb;
	const civ3::CityPopulation pop(c, c.ecx);
	const uint32_t bytes = A(0);
	if (civ3::Field<int32_t>(c.mem, civ3::globals::save_major) >= first_major_with_dwords) {
		civ3::method_at(c, depth, civ3_dataio_set_block, pop.addr, {pop.specialists().addr, pop.size().addr, 4});
		return civ3::method_at(c, depth, civ3_dataio_read, pop.addr, {bytes});
	}
	const uint32_t at = c.esp - counts;
	civ3::method_at(c, depth, civ3_dataio_set_block, pop.addr, {at, at + 1, 1});
	const uint32_t n = civ3::method_at(c, depth, civ3_dataio_read, pop.addr, {bytes});
	pop.specialists() = rc::rd8(c.mem, at);
	pop.size() = rc::rd8(c.mem, at + 1);
	return n;
}

// The buildings' record: its count, then the entries as they are. A read of
// another count makes the entries anew (each of none) before it copies
// them; the size is the count's record's and the entries'.
CIV3_THISCALL(city_buildings_read, 1) {
	const civ3::CityBuildings b(c, c.ecx);
	const uint32_t bytes = A(0);
	const int32_t was = b.count();
	const uint32_t n = civ3::call_method(c, civ3_dataio_read, b.addr, {bytes});
	if (was != b.count()) {
		if (const uint32_t old = b.entries().get()) {
			civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(old));
			b.entries().set(0);
		}
		if (b.count()) new_entries(c, b);
	}
	const uint32_t size = static_cast<uint32_t>(b.count().get()) * entry_size;
	copy_bytes(c, b.entries().get(), bytes + n, size);
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}

CIV3_THISCALL(city_buildings_write, 1) {
	const civ3::CityBuildings b(c, c.ecx);
	const uint32_t bytes = A(0);
	const uint32_t n = civ3::call_method(c, civ3_dataio_write, b.addr, {bytes});
	if (!n) return 0;
	copy_bytes(c, bytes + n, b.entries().get(), static_cast<uint32_t>(b.count().get()) * entry_size);
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}

CIV3_THISCALL(city_buildings_record_size, 0) {
	const civ3::CityBuildings b(c, c.ecx);
	const uint32_t n = civ3::call_method(c, civ3_dataio_record_size, b.addr);
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}

// The entries made anew for `count` buildings.
CIV3_THISCALL(city_buildings_resize, 1) {
	const civ3::CityBuildings b(c, c.ecx);
	b.count() = static_cast<int32_t>(A(0));
	if (const uint32_t old = b.entries().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(old));
		b.entries().set(0);
	}
	if (b.count()) new_entries(c, b);
	return c.eax;
}

// Its vtable's slots is_metropolis and is_city_or_larger: its size level
// (size_level, inlined) at least 2, and at least 1. The original's compares
// leave ecx and edx, which these do not set: the exe holds the two
// functions' addresses only in the city's vtable (0x0066dcd8, 0x0066dcdc),
// so every call is an indirect call of game code through slot 0x60 or 0x64.
// The recompiler's analysis of the original's callers (civ3_registers.bin)
// finds no known read of ecx or edx after any call through either slot, of
// any class, but three of edx's upper half, all on tiles: 0x004158bf and
// 0x005d75a9 call map_tile's tile, and 0x0044c2a6 pushes an argument, which
// these slots do not take. The reads it marks maybe there are those it
// assumes of every indirect call's target, a later call's or the caller's.
namespace {
uint32_t level_at_least(Cpu& c, int32_t least) {
	const City city(c, c.ecx);
	const int32_t size = city.population().size();
	const int32_t level = size > civ3::Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size + 4) ? 2
	                      : size > civ3::Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size) ? 1
	                                                                                                     : 0;
	return level >= least ? 1 : 0;
}
} // namespace

CIV3_THISCALL(city_is_metropolis, 0) { return level_at_least(c, 2); }
CIV3_THISCALL(city_is_city_or_larger, 0) { return level_at_least(c, 1); }
