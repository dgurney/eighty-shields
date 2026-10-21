// The city's constructors and its CITY record's write, read and size
// (docs/re/cities.md). The record functions are the same code in both
// releases; the base's constructor differs in its frame and in the registers
// it keeps its values in.
//
// The functions call at the original's depths with the callee-saved
// registers the original holds there, which their callees save: the parts'
// methods are virtual calls, and the constructor's callees are recompiled.
// Where the original passes a local's address on (set_block's block, the
// vector's fill value, a DATE on the stack), the local is at its place in the
// original's frame.

#include "civ3/game/city.h"
#include "civ3/game/save.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_RECOMPILED(city_buildings_resize);
CIV3_RECOMPILED(bitmap_init);
CIV3_RECOMPILED(date_construct);
CIV3_RECOMPILED(date_set_turn);
CIV3_RECOMPILED(year_to_turn);
CIV3_RECOMPILED(city_ctpg_init);
CIV3_RECOMPILED(animation_construct);
CIV3_RECOMPILED(int_vector_resize);
CIV3_RECOMPILED(int_vector_insert);
CIV3_RECOMPILED(int_vector_size);
CIV3_RECOMPILED(int_vector_erase);
CIV3_RECOMPILED(city_sprite_setup);
CIV3_RECOMPILED(id_list_reset);
CIV3_RECOMPILED(id_list_clear);
CIV3_RECOMPILED(id_list_grow);
CIV3_RECOMPILED(deferred_delete);

namespace {

using civ3::Bitmap;
using civ3::Citizen;
using civ3::City;
using civ3::DataIO;
using civ3::Holding;
using civ3::IdList;
using civ3::IdSlot;
using rc::Cpu;

// MMIO_TOUPPER, which the FOURCCs are made with.
constexpr uint32_t mmio_toupper = 0x10;
// What the constructor's methods are called with: the bitmaps cleared.
constexpr uint32_t clear = 1;
// The sprite's set-up after a read: its animation started, and 5 [what: not
// known].
constexpr uint32_t sprite_start = 1, sprite_5 = 5;
// The list's clear, with its objects handed to the deferred deletion.
constexpr uint32_t deferred = 1;
// The capacity the list starts with when an object is put in a list without
// slots.
constexpr uint32_t list_capacity = 100;
// A DATE's year, which the CTPG's set-up takes.
constexpr uint32_t date_year = 0x68;
// The formats from which the record has its version and CTPG, and its DATE.
constexpr int32_t first_major_with_version = 0x14, first_minor_with_date = 4;

int32_t building_count(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }

void set_block(Cpu& c, uint32_t depth, const City& city, uint32_t first, uint32_t last, uint32_t last_size) {
	civ3::method_at(c, depth, civ3_dataio_set_block, city.addr, {first, last, last_size});
}

// The vector's size, 0 without storage.
int32_t timer_size(const City& city) {
	const uint32_t first = city.timers().get();
	return first ? static_cast<int32_t>(city.timers_last().get() - first) >> 2 : 0;
}

// The blocks of the CITY records, as set_block takes them: the first and the
// last field, and the last's size.
struct Block {
	uint32_t first, last, last_size;
};
constexpr Block head_blocks[5] = {
	{offsetof(City::Layout, id), offsetof(City::Layout, sprite_id), 4},
	{offsetof(City::Layout, unknown_cc), offsetof(City::Layout, unknown_d8), 4},
	{offsetof(City::Layout, unknown_f4), offsetof(City::Layout, unknown_f4), 0x24},
	{offsetof(City::Layout, unknown_13c), offsetof(City::Layout, unknown_1dc), 4},
	// The fifth's last field is the last three of `yields`.
	{offsetof(City::Layout, name), offsetof(City::Layout, yields) + 0x24, 0xc},
};

void set_head_block(Cpu& c, uint32_t depth, const City& city, int k) {
	set_block(c, depth, city, city.addr + head_blocks[k].first, city.addr + head_blocks[k].last,
	          head_blocks[k].last_size);
}

} // namespace

// The base's constructor: the DataIO, the parts' DataIOs, vtables and
// FOURCCs, the parts' set-up by the scenario's building count (the
// buildings' entries, the bitmaps' size, the timers), the sprite, and the
// record's version. The other fields are left as they are: the new-city
// set-up or a read writes them. Returns the city.
CIV3_THISCALL(city_base_construct, 0) {
	// The original's frame (GOG's has a dword more of locals), the vector's
	// allocator, an empty class whose copy is a byte of a local nothing sets,
	// and the local the vector is filled with.
	constexpr uint32_t depth = civ3::off(0x28, 0x2c);
	constexpr uint32_t allocator = civ3::off(0x15, 0x19), zero = civ3::off(0x14, 0x18);
	const City city(c, c.ecx);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::city_base_construct_unwind);
	const Holding ebx(c, &Cpu::ebx, c.ebx), ebp(c, &Cpu::ebp, c.ebp), esi(c, &Cpu::esi, city.addr),
		edi(c, &Cpu::edi, c.edi);
	civ3::method_at(c, depth, civ3_dataio_construct, city.addr);
	city.list_vtable() = civ3::globals::list_item_vtable;
	registration.state(0);
	// Steam keeps 0 in ebx and the building count in ebp, GOG 0 in ebp and
	// the count, then mmioStringToFOURCCA's address, in ebx.
	const uint32_t mmio = rc::rd32(c.mem, civ3::imports::mmioStringToFOURCCA);
	if constexpr (civ3::release_is_gog) {
		c.ebp = 0;
		c.ebx = static_cast<uint32_t>(building_count(c));
	} else {
		c.ebx = 0;
		c.ebp = static_cast<uint32_t>(building_count(c));
	}

	const civ3::CityBuildings buildings = city.buildings();
	const uint32_t count = static_cast<uint32_t>(building_count(c));
	c.edi = buildings.addr;
	civ3::method_at(c, depth, civ3_dataio_construct, buildings.addr);
	registration.state(2);
	buildings.io().vtable() = civ3::globals::city_buildings_vtable;
	buildings.entries().set(0);
	civ3::method_at(c, depth, civ3_city_buildings_resize, buildings.addr, {count});
	if constexpr (civ3::release_is_gog) c.ebx = mmio;
	buildings.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA,
	                                          {civ3::globals::str_binf, mmio_toupper});
	civ3::method_at(c, depth, civ3_dataio_set_block, buildings.addr,
	                {buildings.count().addr, buildings.count().addr, 4});

	const IdList citizens = city.citizens();
	citizens.vtable() = civ3::globals::id_list_vtable;
	citizens.slots().set(0);
	citizens.free_head() = -1;
	citizens.free_count() = 0;
	citizens.last() = -1;
	citizens.capacity() = 0;

	const civ3::CityPopulation population = city.population();
	registration.state(4);
	c.edi = population.addr;
	civ3::method_at(c, depth, civ3_dataio_construct, population.addr);
	population.io().vtable() = civ3::globals::city_population_vtable;
	population.unknown_1c() = 0;
	population.size() = 0;
	population.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA,
	                                           {civ3::globals::str_popd, mmio_toupper});

	// The bitmaps, sized by the count as it is when each is made.
	for (const Bitmap bits : {city.improvements(), city.improvements_too()}) {
		const uint32_t bit_count = static_cast<uint32_t>(building_count(c));
		if constexpr (!civ3::release_is_gog) c.ebp = bit_count;
		registration.state(bits == city.improvements() ? 5 : 7);
		c.edi = bits.addr;
		civ3::method_at(c, depth, civ3_dataio_construct, bits.addr);
		registration.state(bits == city.improvements() ? 6 : 8);
		bits.io().vtable() = civ3::globals::bitmap_vtable;
		bits.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA,
		                                     {civ3::globals::str_bitm, mmio_toupper});
		civ3::method_at(c, depth, civ3_dataio_set_block, bits.addr, {bits.bits().addr, bits.byte_count().addr, 4});
		civ3::method_at(c, depth, civ3_bitmap_init, bits.addr, {bit_count, clear});
	}

	const civ3::Date founded = city.founded();
	registration.state(9);
	c.edi = founded.addr;
	civ3::method_at(c, depth, civ3_dataio_construct, founded.addr);
	registration.state(0xa);
	founded.io().vtable() = civ3::globals::date_vtable;
	civ3::method_at(c, depth, civ3_date_construct, founded.addr);

	city.timers_allocator() = rc::rd8(c.mem, c.esp - allocator);
	city.timers().set(0);
	city.timers_last().set(0);
	city.timers_end().set(0);
	c.edi = city.timers_allocator().addr;

	const civ3::CityCtpg ctpg = city.ctpg();
	registration.state(0xc);
	if constexpr (!civ3::release_is_gog) c.ebp = ctpg.addr;
	civ3::method_at(c, depth, civ3_dataio_construct, ctpg.addr);
	registration.state(0xd);
	ctpg.io().vtable() = civ3::globals::city_ctpg_vtable;
	civ3::method_at(c, depth, civ3_city_ctpg_init, ctpg.addr);
	registration.state(0xe);
	civ3::method_at(c, depth, civ3_animation_construct, city.sprite().addr);
	registration.state(0xf);
	city.io().vtable() = civ3::globals::city_base_vtable;
	city.list_vtable() = civ3::globals::city_base_list_vtable;
	city.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA,
	                                     {civ3::globals::str_city, mmio_toupper});
	city.unknown_1d4() = 0;
	city.extra_shields() = 0;
	city.record_version() = City::current_record_version;
	const int32_t timers = building_count(c);
	city.timer_count() = timers;
	civ3::leave(c, -static_cast<int32_t>(zero), 0);
	civ3::method_at(c, depth, civ3_int_vector_resize, city.timers_allocator().addr,
	                {static_cast<uint32_t>(timers), c.esp - zero});
	for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	city.extra_shields() = 0;
	return city.addr;
}

// The constructor: the base's, and the city's vtables.
CIV3_THISCALL(city_construct, 0) {
	const City city(c, c.ecx);
	const Holding esi(c, &Cpu::esi, city.addr);
	civ3::method_at(c, 4, civ3_city_base_construct, city.addr);
	city.io().vtable() = civ3::globals::city_vtable;
	city.list_vtable() = civ3::globals::city_list_vtable;
	return city.addr;
}

// The records' size, each with its header: the five blocks, the parts', the
// citizens' (by their slots, as the write writes them), the version, the
// timers' count and one record per timer, CTPG's and extra_shields.
CIV3_THISCALL(city_record_size, 0) {
	constexpr uint32_t depth = 0x10;
	// The local that each timer's block is set to: the slot of the
	// original's `push ecx`, which nothing writes.
	constexpr uint32_t timer = 4;
	const City city(c, c.ecx);
	const Holding ebx(c, &Cpu::ebx, c.ebx), esi(c, &Cpu::esi, city.addr), edi(c, &Cpu::edi, c.edi);
	uint32_t total = 0;
	for (int k = 0; k < 5; ++k) {
		// edi holds the sum of the records before from the second on.
		if (k) c.edi = total;
		set_head_block(c, depth, city, k);
		total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	}
	c.edi = total;
	c.edi = total += civ3::virtual_at(c, depth, city.population().addr, DataIO::record_size);
	// ebx counts the slots.
	const IdList citizens = city.citizens();
	c.ebx = 0;
	for (int32_t k = 0; k <= citizens.last(); c.ebx = static_cast<uint32_t>(++k)) {
		if (!citizens.slots().get() || k > citizens.last()) continue;
		const uint32_t item = citizens.slots()[static_cast<uint32_t>(k)].item();
		if (!item || item == IdList::item_base) continue;
		c.edi = total += civ3::virtual_at(c, depth, item - IdList::item_base, DataIO::record_size);
	}
	c.edi = total += civ3::virtual_at(c, depth, city.buildings().addr, DataIO::record_size);
	c.edi = total += civ3::virtual_at(c, depth, city.improvements().addr, DataIO::record_size);
	c.edi = total += civ3::virtual_at(c, depth, city.founded().addr, DataIO::record_size);
	set_block(c, depth, city, city.unknown_36c().addr, city.record_version().addr, 4);
	c.edi = total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	set_block(c, depth, city, city.timer_count().addr, city.timer_count().addr, 4);
	c.edi = total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	c.ebx = 0;
	for (uint32_t k = 0; city.timers().get() && k < static_cast<uint32_t>(timer_size(city)); c.ebx = ++k) {
		set_block(c, depth, city, c.esp - timer, c.esp - timer, 4);
		c.edi = total += civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
	}
	c.edi = total += civ3::virtual_at(c, depth, city.ctpg().addr, DataIO::record_size);
	set_block(c, depth, city, city.extra_shields().addr, city.extra_shields().addr, 4);
	return total + civ3::method_at(c, depth, civ3_dataio_record_size, city.addr);
}

// write(bytes): the records in the order of the size's. Returns the bytes
// written, or 0 if a record fails, but for CTPG's, whose result is added.
CIV3_THISCALL(city_write, 1) {
	constexpr uint32_t depth = 0x14;
	// The timer written, in the slot of the original's `push ecx`.
	constexpr uint32_t timer = 4;
	const City city(c, c.ecx);
	const uint32_t bytes = A(0);
	const Holding ebx(c, &Cpu::ebx, c.ebx), ebp(c, &Cpu::ebp, c.ebp), esi(c, &Cpu::esi, city.addr),
		edi(c, &Cpu::edi, c.edi);
	uint32_t written = 0;
	for (int k = 0; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		// ebx holds `bytes` from the first write on, edi what is written
		// from the second.
		c.ebx = bytes;
		const uint32_t n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
		if (!n) return 0;
		c.edi = written += n;
	}
	auto part = [&](uint32_t part) {
		const uint32_t n = civ3::virtual_at(c, depth, part, DataIO::write, {bytes + written});
		c.edi = written += n;
		return n;
	};
	if (!part(city.population().addr)) return 0;
	// ebp counts the slots.
	const IdList citizens = city.citizens();
	c.ebp = 0;
	for (int32_t k = 0; k <= citizens.last(); c.ebp = static_cast<uint32_t>(++k)) {
		if (!citizens.slots().get() || k > citizens.last()) continue;
		const uint32_t item = citizens.slots()[static_cast<uint32_t>(k)].item();
		if (!item || item == IdList::item_base) continue;
		if (!part(item - IdList::item_base)) return 0;
	}
	if (!part(city.buildings().addr) || !part(city.improvements().addr) || !part(city.founded().addr)) return 0;
	set_block(c, depth, city, city.unknown_36c().addr, city.record_version().addr, 4);
	uint32_t n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
	if (!n) return 0;
	c.edi = written += n;
	c.ebp = city.timer_count().addr;
	city.timer_count() = timer_size(city);
	set_block(c, depth, city, city.timer_count().addr, city.timer_count().addr, 4);
	n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
	if (!n) return 0;
	c.edi = written += n;
	// The original counts the timers in its argument's slot.
	const uint32_t counter = c.esp + 4;
	uint32_t k = 0;
	rc::wr32(c.mem, counter, k);
	for (; static_cast<int32_t>(k) < city.timer_count(); rc::wr32(c.mem, counter, ++k)) {
		civ3::leave(c, -static_cast<int32_t>(timer), city.timers()[k]);
		set_block(c, depth, city, c.esp - timer, c.esp - timer, 4);
		n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
		if (!n) return 0;
		c.edi = written += n;
	}
	part(city.ctpg().addr);
	set_block(c, depth, city, city.extra_shields().addr, city.extra_shields().addr, 4);
	n = civ3::method_at(c, depth, civ3_dataio_write, city.addr, {bytes + written});
	return n ? n + written : 0;
}

namespace {

// The read's citizens: the city's list emptied (the citizens it held handed
// to the deferred deletion) and given its first slots, and each citizen read
// into a new one and put in the list at its index, with the registers the
// original holds at each call (ebx the bytes read, on entry). Returns false
// if a citizen's record fails.
bool read_citizens(Cpu& c, uint32_t depth, const City& city, uint32_t bytes, uint32_t& read,
                   const civ3::Registration& registration) {
	constexpr uint32_t citizen_size = 0x14c;
	const IdList list = city.citizens();
	c.edi = list.addr;
	list.free_head() = -1;
	list.last() = -1;
	list.free_count() = 0;
	if (list.slots().get()) {
		for (int32_t k = 0; k < list.capacity(); ++k) {
			const IdSlot slot = list.slots()[static_cast<uint32_t>(k)];
			slot.next_free() = -1;
			if (const uint32_t item = slot.item()) {
				c.esi = static_cast<uint32_t>(k);
				civ3::method_at(c, depth, civ3_deferred_delete, item);
			}
			list.slots()[static_cast<uint32_t>(k)].item() = 0;
		}
	}
	const int32_t capacity = civ3::Field<int32_t>(c.mem, civ3::globals::citizen_list_capacity);
	c.esi = static_cast<uint32_t>(capacity);
	if (list.slots().get()) {
		civ3::method_at(c, depth, civ3_id_list_clear, list.addr, {deferred});
		civ3::call_at(c, depth, civ3_operator_delete, {list.slots().get()});
		list.slots().set(0);
	}
	list.capacity() = capacity;
	list.slots().set(civ3::call_at(c, depth, civ3_operator_new, {static_cast<uint32_t>(capacity) * 8}));
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	for (int32_t k = 0; k < list.capacity(); ++k) {
		list.slots()[static_cast<uint32_t>(k)].next_free() = -1;
		list.slots()[static_cast<uint32_t>(k)].item() = 0;
	}
	c.esi = 0;
	for (int32_t k = 0; k < city.population().size(); ++k) {
		// ebx holds the bytes read before the first, then the last
		// citizen's list item; esi the last citizen's index.
		const Citizen citizen(c, civ3::call_at(c, depth, civ3_operator_new, {citizen_size}));
		registration.state(0);
		c.esi = citizen.addr;
		// Without memory, the original reads through the null object's
		// vtable, which faults.
		if (!citizen) civ3::virtual_at(c, depth, 0, DataIO::read, {bytes + read});
		civ3::method_at(c, depth, civ3_dataio_construct, citizen.addr);
		citizen.list_vtable() = civ3::globals::list_item_vtable;
		citizen.unknown_12c() = 0;
		citizen.unknown_130() = 0;
		citizen.unknown_13c() = 0;
		citizen.unknown_140() = 0;
		registration.state(2);
		citizen.io().vtable() = civ3::globals::citizen_vtable;
		citizen.list_vtable() = civ3::globals::citizen_list_vtable;
		for (uint32_t b = 0; b < 3; ++b) citizen.unknown_20()[b] = 0;
		citizen.unknown_128() = 1;
		citizen.unknown_134() = -1;
		citizen.index() = -1;
		citizen.unknown_144() = -1;
		citizen.unknown_148() = -1;
		c.ebx = citizen.unknown_20().addr;
		citizen.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA,
		                                        {civ3::globals::str_ctzn, mmio_toupper});
		civ3::method_at(c, depth, civ3_dataio_set_block, citizen.addr,
		                {citizen.unknown_20().addr, citizen.unknown_148().addr, 4});
		c.ebx = citizen.addr;
		registration.state(0xFFFFFFFFu);
		const uint32_t n = civ3::virtual_at(c, depth, citizen.addr, DataIO::read, {bytes + read});
		if (!n) return false;
		const int32_t index = citizen.index();
		c.esi = static_cast<uint32_t>(index);
		read += n;
		if (!list.slots().get()) civ3::method_at(c, depth, civ3_id_list_reset, list.addr, {list_capacity});
		const uint32_t item = citizen.addr + IdList::item_base;
		if (index <= list.last()) {
			if (const uint32_t old = list.slots()[static_cast<uint32_t>(index)].item()) {
				civ3::method_at(c, depth, civ3_deferred_delete, old);
				list.slots()[static_cast<uint32_t>(index)].item() = item;
				c.ebx = item;
				continue;
			}
		}
		while (index > list.capacity() - 1) civ3::method_at(c, depth, civ3_id_list_grow, list.addr);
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
		c.ebx = item;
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
// new objects, and the sprite set up from the first record. The DATE is read
// from saved games of minor 4 on (before, it is the turn of
// old_founding_year), the version and the record after it from major 0x14
// (before, both are 0); the version tells whether the timers, CTPG and
// extra_shields were saved. Returns the bytes read, or 0 if a record fails,
// but for CTPG's, whose result is added.
CIV3_THISCALL(city_read, 1) {
	constexpr uint32_t depth = 0x98;
	// The locals whose addresses the original passes on: each timer read,
	// the vector's fill value and the DATE that CTPG's set-up makes.
	constexpr uint32_t timer = 0x88, fill = 0x84, date = 0x7c;
	const City city(c, c.ecx);
	const uint32_t bytes = A(0);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::city_read_unwind);
	// ebp holds the city, ebx the bytes read from the first record on.
	const Holding ebx(c, &Cpu::ebx, c.ebx), ebp(c, &Cpu::ebp, city.addr), esi(c, &Cpu::esi, c.esi),
		edi(c, &Cpu::edi, city.sprite_id().addr);
	city.record_version() = 0;
	set_head_block(c, depth, city, 0);
	c.esi = bytes;
	uint32_t read = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes});
	if (!read) return 0;
	c.ebx = read;
	c.edi = static_cast<uint32_t>(city.sprite_id().get());
	if (c.edi) civ3::method_at(c, depth, civ3_city_sprite_setup, city.addr, {c.edi, sprite_start, sprite_5});
	for (int k = 1; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		const uint32_t n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		c.ebx = read += n;
	}
	uint32_t n = civ3::virtual_at(c, depth, city.population().addr, DataIO::read, {bytes + read});
	if (!n) return 0;
	c.ebx = read += n;
	if (!read_citizens(c, depth, city, bytes, read, registration)) return 0;
	c.ebx = read;
	c.esi = 0;
	n = civ3::virtual_at(c, depth, city.buildings().addr, DataIO::read, {bytes + read});
	if (!n) return 0;
	c.ebx = read += n;
	const Bitmap improvements = city.improvements(), too = city.improvements_too();
	c.esi = improvements.addr;
	n = civ3::virtual_at(c, depth, improvements.addr, DataIO::read, {bytes + read});
	if (!n) return 0;
	c.ebx = read += n;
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
	c.edi = too.bits().addr + 32;
	if (civ3::save_minor(c) >= first_minor_with_date) {
		c.edi = bytes;
		n = civ3::virtual_at(c, depth, city.founded().addr, DataIO::read, {bytes + read});
		if (!n) return 0;
		c.ebx = read += n;
	} else {
		const uint32_t turn =
			civ3::call_at(c, depth, civ3_year_to_turn, {static_cast<uint32_t>(city.old_founding_year().get())});
		civ3::method_at(c, depth, civ3_date_set_turn, city.founded().addr, {turn});
		c.edi = bytes;
	}
	if (civ3::save_major(c) >= first_major_with_version) {
		set_block(c, depth, city, city.unknown_36c().addr, city.record_version().addr, 4);
		n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		c.ebx = read += n;
	} else {
		city.unknown_36c() = 0;
	}
	if (city.record_version() >= 2) {
		c.esi = city.timer_count().addr;
		city.timer_count() = timer_size(city);
		set_block(c, depth, city, city.timer_count().addr, city.timer_count().addr, 4);
		n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		c.ebx = read += n;
		// edi counts the timers.
		c.edi = 0;
		for (int32_t k = 0; k < city.timer_count(); c.edi = static_cast<uint32_t>(++k)) {
			civ3::leave(c, -static_cast<int32_t>(timer), 0);
			set_block(c, depth, city, c.esp - timer, c.esp - timer, 4);
			n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
			if (!n) return 0;
			c.ebx = read += n;
			city.timers()[static_cast<uint32_t>(k)] = static_cast<int32_t>(rc::rd32(c.mem, c.esp - timer));
		}
	} else {
		// One timer per improvement, all 0.
		const uint32_t count = static_cast<uint32_t>(building_count(c));
		const uint32_t vector = city.timers_allocator().addr;
		c.esi = vector;
		city.timer_count() = static_cast<int32_t>(count);
		civ3::leave(c, -static_cast<int32_t>(fill), 0);
		const uint32_t size = static_cast<uint32_t>(timer_size(city));
		if (size < count) {
			c.edi = count - size;
			civ3::method_at(c, depth, civ3_int_vector_insert, vector, {city.timers_last().get(), count - size,
			                                                             c.esp - fill});
		} else {
			c.edi = count;
			if (count < civ3::method_at(c, depth, civ3_int_vector_size, vector))
				civ3::method_at(c, depth, civ3_int_vector_erase, vector,
				                {city.timers().get() + count * 4, city.timers_last().get()});
		}
		for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	}
	c.edi = city.record_version().addr;
	const civ3::CityCtpg ctpg = city.ctpg();
	if (city.record_version() >= 3) {
		c.ebx = read += civ3::virtual_at(c, depth, ctpg.addr, DataIO::read, {bytes + read});
	} else {
		// CTPG as its set-up makes it, with a new DATE's year.
		ctpg.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA,
		                                     {civ3::globals::str_ctpg, mmio_toupper});
		const civ3::Date fresh(c, c.esp - date);
		civ3::method_at(c, depth, civ3_dataio_construct, fresh.addr);
		registration.state(3);
		fresh.io().vtable() = civ3::globals::date_vtable;
		civ3::method_at(c, depth, civ3_date_construct, fresh.addr);
		registration.state(4);
		civ3::method_at(c, depth, civ3_date_construct, fresh.addr);
		const uint32_t year = rc::rd32(c.mem, fresh.addr + date_year);
		c.esi = 0;
		ctpg.unknown_20() = 0;
		ctpg.year() = static_cast<int32_t>(year ? year : 1);
		ctpg.unknown_28() = 0;
		ctpg.unknown_2c() = 0;
		ctpg.unknown_1c() = 1;
		registration.state(0xFFFFFFFFu);
		civ3::method_at(c, depth, civ3_dataio_destruct, fresh.addr);
	}
	c.esi = 0;
	if (city.record_version() >= 4) {
		set_block(c, depth, city, city.extra_shields().addr, city.extra_shields().addr, 4);
		n = civ3::method_at(c, depth, civ3_dataio_read, city.addr, {bytes + read});
		if (!n) return 0;
		c.ebx = read += n;
	} else {
		city.extra_shields() = 0;
	}
	city.record_version() = City::current_record_version;
	return read;
}
