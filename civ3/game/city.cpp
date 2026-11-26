// The city's constructors and its CITY record's write, read and size.
//
// Where the original passes a local's address on (set_block's block, the
// vector's fill value, a DATE on the stack), the local is at its place in the
// original's frame, and the calls are below it.

#include "civ3/guest/city_abi.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/native/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/save.h"

namespace {
namespace source_literals {

CIV3_STRING(str_binf, "BInf");
CIV3_STRING(str_bitm, "bitm");
CIV3_STRING(str_city, "CITY");
CIV3_STRING(str_ctpg, "CTPG");
CIV3_STRING(str_popd, "PopD");

} // namespace source_literals
} // namespace

namespace {

// The tester's city fixtures vary this slot in guest memory, so keep the
// guest read while checking its initial image value.
CIV3_GLOBAL_INIT(citizen_list_capacity, citizen_list_capacity, int32_t, 8);

using civ3::Bitmap;
using civ3::Citizen;
using civ3::City;
using civ3::gaddr;
using civ3::DataIO;
using civ3::IdList;
using civ3::IdSlot;
using rc::Cpu;

// The animation's set-up after a read: from a frame at random, and a 5
// that city_animation_setup does not read.
constexpr uint32_t animation_unread = 5;
// The capacity the list starts with when an object is put in a list without
// slots.
constexpr uint32_t list_capacity = 100;
// The formats from which the record has its version and CTPG, and its DATE.
constexpr int32_t first_major_with_version = 0x14, first_minor_with_date = 4;

int32_t building_count(const Cpu& c) { return civ3::the_scenario(c).building_count(); }

// set_block's call from `depth` below the caller's entry.
void set_block(Cpu& c, uint32_t depth, const City& city, const civ3::SavedRange<City>& r) {
	city.io().set_block_at(c, depth, city, r);
}

// The vector's size, 0 without storage.
int32_t timer_size(const City& city) {
	const gaddr<int32_t> first = city.timers().get();
	return first ? (city.timers_last().get().as<uint8_t>() - first.as<uint8_t>()) >> 2 : 0;
}

// The blocks of the CITY records before the parts.
constexpr civ3::SavedRange<City> head_blocks[5] = {
	CIV3_SAVED(City, id, animation_id),
	CIV3_SAVED(City, unhappiness, disease_kind),
	CIV3_SAVED_TO(City, hud_icons, hud_icons, 0x24),
	CIV3_SAVED(City, culture_income, rally_y),
	// The fifth's last field is the last three of `yields`.
	CIV3_SAVED_TO(City, name, yields[9], 0xc),
};
// The records after the parts: the teleports to the record's version, the
// timers' count, and the extra shields. Each timer is a record of its own,
// of a local (set_timer_block).
constexpr civ3::SavedRange<City> version_block = CIV3_SAVED(City, teleports, record_version);
constexpr civ3::SavedRange<City> timer_count_block = CIV3_SAVED(City, timer_count, timer_count);
constexpr civ3::SavedRange<City> extra_shields_block = CIV3_SAVED(City, extra_shields, extra_shields);

void set_head_block(Cpu& c, uint32_t depth, const City& city, int k) { set_block(c, depth, city, head_blocks[k]); }

// A timer's record: the dword of the local at `timer` below the esp, which
// the original copies each timer through.
void set_timer_block(Cpu& c, uint32_t depth, const City& city, uint32_t timer) {
	city.io().set_local_block_at(c, depth, civ3::Frame(c).local<int32_t>(timer).ptr(), 1, 4);
}

} // namespace

namespace civ3::cities {

void renew_citizens(rc::Cpu& c, uint32_t depth, City city) {
	const IdList list = city.citizens();
	const int32_t capacity = citizen_list_capacity(c);
	if (list.slots().get()) {
		direct_at<id_list::clear>(c, depth, list, true);
		direct_at<crt::operator_delete>(c, depth, list.slots().get());
		list.slots().set(0);
	}
	list.capacity() = capacity;
	list.slots().set(direct_at<crt::operator_new>(c, depth, static_cast<uint32_t>(capacity) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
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
	const int32_t city_max = civ3::the_scenario(c).rules().city_level_max_size()[1];
	// ecx and edx as the original's compare leaves them, which callers read
	// the upper parts of (registers.rs).
	if (size > city_max) {
		city_abi::metropolis_limit(c, city_max);
		return 2;
	}
	const int32_t town_max = civ3::the_scenario(c).rules().city_level_max_size()[0];
	const int32_t level = size > town_max ? 1 : 0;
	city_abi::town_limit(c, town_max, level);
	return level;
}

} // namespace civ3::cities

// The base's constructor: the DataIO, the parts' DataIOs, vtables and
// FOURCCs, the parts' set-up by the scenario's building count (the
// buildings' entries, the bitmaps' size, the timers), the animation, and the
// record's version. The other fields are left as they are: the new-city
// set-up or a read writes them. Returns the city.
City civ3::game::city_base_construct(rc::Cpu& c, City city) {
	// Where in the original's frame the local the vector is filled with is,
	// below which the fill is called.
	constexpr uint32_t zero = 0x18;
	civ3::direct<civ3::engine::dataio_construct>(c, city.io());
	city.item_vtable() = CIV3_VTABLE(list_item_vtable);

	const civ3::CityBuildings buildings = city.buildings();
	const uint32_t count = static_cast<uint32_t>(building_count(c));
	civ3::direct<civ3::engine::dataio_construct>(c, buildings.io());
	buildings.io().vtable() = CIV3_VTABLE(city_buildings_vtable);
	buildings.entries().set(0);
	civ3::direct<civ3::game::city_buildings_resize>(c, buildings, static_cast<int32_t>(count));
	buildings.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_binf.get()), true);
	buildings.io().set_block(c, buildings, CIV3_SAVED(civ3::CityBuildings, count, count));

	const IdList citizens = city.citizens();
	citizens.vtable() = CIV3_VTABLE(citizens_list_vtable);
	citizens.slots().set(0);
	citizens.free_head() = -1;
	citizens.free_count() = 0;
	citizens.last() = -1;
	citizens.capacity() = 0;

	const civ3::CityPopulation population = city.population();
	civ3::direct<civ3::engine::dataio_construct>(c, population.io());
	population.io().vtable() = CIV3_VTABLE(city_population_vtable);
	population.specialists() = 0;
	population.size() = 0;
	population.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_popd.get()), true);

	// The bitmaps, sized by the count as it is when each is made.
	for (const Bitmap bits : {city.improvements(), city.improvements_too()}) {
		const uint32_t bit_count = static_cast<uint32_t>(building_count(c));
		civ3::direct<civ3::engine::dataio_construct>(c, bits.io());
		bits.io().vtable() = CIV3_VTABLE(bitmap_vtable);
		bits.io().fourcc() =
			civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_bitm.get()), true);
		bits.io().set_block(c, bits, CIV3_SAVED(Bitmap, bits, byte_count));
		civ3::direct<civ3::bitmap::init>(c, bits, static_cast<int32_t>(bit_count), true);
	}

	const civ3::Date founded = city.founded();
	civ3::direct<civ3::engine::dataio_construct>(c, founded.io());
	founded.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::direct<civ3::date::construct>(c, founded);

	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies a byte of a local of its frame that nothing sets).
	city.timers_allocator() = 0;
	civ3::dead_stack_copied(c, city.timers_allocator().ptr(), 1);
	city.timers().set(0);
	city.timers_last().set(0);
	city.timers_end().set(0);

	const civ3::CityCtpg ctpg = city.ctpg();
	civ3::direct<civ3::engine::dataio_construct>(c, ctpg.io());
	ctpg.io().vtable() = CIV3_VTABLE(city_ctpg_vtable);
	civ3::direct<civ3::game::city_ctpg_init>(c, ctpg);
	civ3::direct<civ3::engine::animation_construct>(c, city.animation());
	city.io().vtable() = CIV3_VTABLE(city_base_vtable);
	city.item_vtable() = CIV3_VTABLE(city_base_item_vtable);
	city.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_city.get()), true);
	city.queue_row() = 0;
	city.extra_shields() = 0;
	city.record_version() = City::current_record_version;
	const int32_t timers = building_count(c);
	city.timer_count() = timers;
	const Local<int32_t> initial = Frame(c).local<int32_t>(zero);
	initial.set(0);
	direct_at<int_vector::resize_entry>(c, zero, city.timer_vector(), static_cast<uint32_t>(timers), initial.ptr());
	for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	city.extra_shields() = 0;
	return city;
}

// The constructor: the base's, below the esi the original saves, and the
// city's vtables. The base writes 0 for the timers' allocator, which
// nothing reads, where the original copies a byte of its frame that
// nothing sets.
City civ3::game::city_construct(rc::Cpu& c, City city) {
	civ3::direct_at<civ3::game::city_base_construct>(c, 4, city);
	city.io().vtable() = CIV3_VTABLE(city_vtable);
	city.item_vtable() = CIV3_VTABLE(city_item_vtable);
	return city;
}

// The records' size, each with its header: the five blocks, the parts', the
// citizens' (by their slots, as the write writes them), the version, the
// timers' count and one record per timer, CTPG's and extra_shields.
uint32_t civ3::game::city_record_size(rc::Cpu& c, City city) {
	// The local that each timer's block is set to: the slot of the
	// original's `push ecx`, which nothing writes.
	constexpr uint32_t timer = 4, depth = timer;
	uint32_t total = 0;
	for (int k = 0; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		total += civ3::direct_at<civ3::engine::dataio_record_size>(c, depth, city.io());
	}
	total += city.population().io().record_size_at(c, depth);
	const IdList citizens = city.citizens();
	for (int32_t k = 0; k <= citizens.last(); ++k) {
		if (const Citizen citizen(c, citizens.object(k).as<Citizen>()); citizen)
			total += citizen.io().record_size_at(c, depth);
	}
	total += city.buildings().io().record_size_at(c, depth);
	total += city.improvements().io().record_size_at(c, depth);
	total += city.founded().io().record_size_at(c, depth);
	set_block(c, depth, city, version_block);
	total += civ3::direct_at<civ3::engine::dataio_record_size>(c, depth, city.io());
	set_block(c, depth, city, timer_count_block);
	total += civ3::direct_at<civ3::engine::dataio_record_size>(c, depth, city.io());
	for (uint32_t k = 0; city.timers().get() && k < static_cast<uint32_t>(timer_size(city)); ++k) {
		set_timer_block(c, depth, city, timer);
		total += civ3::direct_at<civ3::engine::dataio_record_size>(c, depth, city.io());
	}
	total += city.ctpg().io().record_size_at(c, depth);
	set_block(c, depth, city, extra_shields_block);
	return total + civ3::direct_at<civ3::engine::dataio_record_size>(c, depth, city.io());
}

// write(bytes): the records in the order of the size's. Returns the bytes
// written, or 0 if a record fails, but for CTPG's, whose result is added.
uint32_t civ3::game::city_write(rc::Cpu& c, City city, gaddr<void> destination) {
	// The timer written, in the slot of the original's `push ecx`.
	constexpr uint32_t timer = 4, depth = timer;
	const gaddr<void> bytes = destination;
	uint32_t written = 0;
	for (int k = 0; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		const uint32_t n = civ3::direct_at<civ3::engine::dataio_write>(c, depth, city.io(), civ3::gaddr<void>(bytes + written));
		if (!n) return 0;
		written += n;
	}
	auto part = [&](DataIO object) {
		const uint32_t n = object.write_at(c, depth, bytes + written);
		written += n;
		return n;
	};
	if (!part(city.population().io())) return 0;
	const IdList citizens = city.citizens();
	for (int32_t k = 0; k <= citizens.last(); ++k) {
		if (const Citizen citizen(c, citizens.object(k).as<Citizen>()); citizen && !part(citizen.io())) return 0;
	}
	if (!part(city.buildings().io()) || !part(city.improvements().io()) || !part(city.founded().io())) return 0;
	set_block(c, depth, city, version_block);
	uint32_t n = civ3::direct_at<civ3::engine::dataio_write>(c, depth, city.io(), civ3::gaddr<void>(bytes + written));
	if (!n) return 0;
	written += n;
	city.timer_count() = timer_size(city);
	set_block(c, depth, city, timer_count_block);
	n = civ3::direct_at<civ3::engine::dataio_write>(c, depth, city.io(), civ3::gaddr<void>(bytes + written));
	if (!n) return 0;
	written += n;
	// The original counts the timers in its argument's slot.
	const Local<uint32_t> counter = Frame(c).arg<uint32_t>(0);
	const Local<int32_t> saved_timer = Frame(c).local<int32_t>(timer);
	uint32_t k = 0;
	counter.set(k);
	for (; static_cast<int32_t>(k) < city.timer_count(); counter.set(++k)) {
		saved_timer.set(city.timers()[k]);
		set_timer_block(c, depth, city, timer);
		n = civ3::direct_at<civ3::engine::dataio_write>(c, depth, city.io(), civ3::gaddr<void>(bytes + written));
		if (!n) return 0;
		written += n;
	}
	part(city.ctpg().io());
	set_block(c, depth, city, extra_shields_block);
	n = civ3::direct_at<civ3::engine::dataio_write>(c, depth, city.io(), civ3::gaddr<void>(bytes + written));
	return n ? n + written : 0;
}

namespace {

// The read's citizens: the city's list emptied (the citizens it held handed
// to the deferred deletion) and given its first slots, and each citizen read
// into a new one and put in the list at its index. Returns false if a
// citizen's record fails.
bool read_citizens(Cpu& c, const City& city, gaddr<void> bytes, uint32_t& read) {
	constexpr uint32_t citizen_size = 0x14c;
	const IdList list = city.citizens();
	list.free_head() = -1;
	list.last() = -1;
	list.free_count() = 0;
	if (list.slots().get()) {
		for (int32_t k = 0; k < list.capacity(); ++k) {
			const IdSlot slot = list.slots()[static_cast<uint32_t>(k)];
			slot.next_free() = -1;
			if (const civ3::gaddr<civ3::IdItem> item = slot.item().get()) civ3::direct<civ3::id_list::deferred_delete>(c, item);
			list.slots()[static_cast<uint32_t>(k)].item() = 0;
		}
	}
	civ3::cities::renew_citizens(c, 0, city);
	for (int32_t k = 0; k < city.population().size(); ++k) {
		const Citizen citizen = Citizen(c, civ3::direct<civ3::crt::operator_new>(c, citizen_size).as<Citizen>());
		// Without memory, the original reads through the null object's
		// vtable, which faults.
		if (!citizen) ::civ3::DataIO(c, 0).read(c, bytes + read);
		civ3::direct<civ3::engine::dataio_construct>(c, citizen.io());
		citizen.list_item().vtable() = CIV3_VTABLE(list_item_vtable);
		citizen.unknown_12c() = 0;
		citizen.race_turn() = 0;
		citizen.worker_type() = 0;
		citizen.race() = 0;
		citizen.io().vtable() = CIV3_VTABLE(citizen_vtable);
		citizen.list_item().vtable() = CIV3_VTABLE(citizen_item_vtable);
		citizen.status() = 0;
		citizen.tile() = 0;
		citizen.tip().bytes()[0] = 0;
		citizen.mood() = 1;
		citizen.city_id() = -1;
		citizen.index() = -1;
		citizen.owner_race() = -1;
		citizen.owner_turn() = -1;
		citizen.io().fourcc() =
			civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_ctzn.get()), true);
		citizen.io().set_block(c, citizen, CIV3_SAVED(civ3::Citizen, status, owner_turn));
		const uint32_t n = citizen.io().read(c, bytes + read);
		if (!n) return false;
		const int32_t index = citizen.index();
		read += n;
		if (!list.slots().get()) civ3::direct<civ3::id_list::reset>(c, list,
			static_cast<int32_t>(list_capacity));
		const civ3::IdItem item = citizen.list_item();
		if (index <= list.last()) {
			if (const civ3::gaddr<civ3::IdItem> old = list.slots()[static_cast<uint32_t>(index)].item().get()) {
				civ3::direct<civ3::id_list::deferred_delete>(c, old);
				list.slots()[static_cast<uint32_t>(index)].item() = item;
				continue;
			}
		}
		while (index > list.capacity() - 1) civ3::direct<civ3::id_list::grow>(c, list);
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
uint32_t civ3::game::city_read(rc::Cpu& c, City city, gaddr<void> source) {
	// The locals whose addresses the original passes on: each timer read,
	// the vector's fill value and the DATE that CTPG's set-up makes; the
	// calls are below them.
	constexpr uint32_t timer = 0x88, fill = 0x84, date = 0x7c, depth = timer;
	const gaddr<void> bytes = source;
	city.record_version() = 0;
	set_head_block(c, depth, city, 0);
	uint32_t read = civ3::direct_at<civ3::engine::dataio_read>(c, depth, city.io(), bytes);
	if (!read) return 0;
	if (const auto animation = static_cast<uint32_t>(city.animation_id().get()))
		civ3::direct_at<civ3::cities::animation_setup>(c, depth, city, animation, true, animation_unread);
	for (int k = 1; k < 5; ++k) {
		set_head_block(c, depth, city, k);
		const uint32_t n = civ3::direct_at<civ3::engine::dataio_read>(c, depth, city.io(), civ3::gaddr<void>(bytes + read));
		if (!n) return 0;
		read += n;
	}
	uint32_t n = city.population().io().read_at(c, depth, bytes + read);
	if (!n) return 0;
	read += n;
	if (!read_citizens(c, city, bytes, read)) return 0;
	n = city.buildings().io().read_at(c, depth, bytes + read);
	if (!n) return 0;
	read += n;
	const Bitmap improvements = city.improvements(), too = city.improvements_too();
	n = improvements.io().read_at(c, depth, bytes + read);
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
		n = city.founded().io().read_at(c, depth, bytes + read);
		if (!n) return 0;
		read += n;
	} else {
		const uint32_t turn =
			civ3::direct_at<civ3::game::year_to_turn>(c, depth, city.old_founding_year().get());
		civ3::direct_at<civ3::date::set_turn>(c, depth, city.founded(), static_cast<int32_t>(turn));
	}
	if (civ3::save_major(c) >= first_major_with_version) {
		set_block(c, depth, city, version_block);
		n = civ3::direct_at<civ3::engine::dataio_read>(c, depth, city.io(), civ3::gaddr<void>(bytes + read));
		if (!n) return 0;
		read += n;
	} else {
		city.teleports() = 0;
	}
	if (city.record_version() >= 2) {
		city.timer_count() = timer_size(city);
		set_block(c, depth, city, timer_count_block);
		n = civ3::direct_at<civ3::engine::dataio_read>(c, depth, city.io(), civ3::gaddr<void>(bytes + read));
		if (!n) return 0;
		read += n;
		for (int32_t k = 0; k < city.timer_count(); ++k) {
			const Local<int32_t> saved_timer = Frame(c).local<int32_t>(timer);
			saved_timer.set(0);
			set_timer_block(c, depth, city, timer);
			n = civ3::direct_at<civ3::engine::dataio_read>(c, depth, city.io(), civ3::gaddr<void>(bytes + read));
			if (!n) return 0;
			read += n;
			city.timers()[static_cast<uint32_t>(k)] = saved_timer.get();
		}
	} else {
		// One timer per improvement, all 0.
		const uint32_t count = static_cast<uint32_t>(building_count(c));
		const biq::IntVector vector = city.timer_vector();
		city.timer_count() = static_cast<int32_t>(count);
		const Local<int32_t> initial = Frame(c).local<int32_t>(fill);
		initial.set(0);
		const uint32_t size = static_cast<uint32_t>(timer_size(city));
		if (size < count) {
			direct_at<int_vector::insert>(c, depth, vector, city.timers_last().get(), count - size, initial.ptr());
		} else if (count < direct_at<int_vector::size>(c, depth, vector)) {
			direct_at<int_vector::erase>(c, depth, vector, city.timers()[count].ptr(), city.timers_last().get());
		}
		for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	}
	const civ3::CityCtpg ctpg = city.ctpg();
	if (city.record_version() >= 3) {
		read += ctpg.io().read_at(c, depth, bytes + read);
	} else {
		// CTPG as its set-up makes it, with a new DATE's year.
		ctpg.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_ctpg.get()), true);
		const civ3::Date fresh = civ3::Frame(c).local<civ3::Date>(date);
		civ3::direct_at<civ3::engine::dataio_construct>(c, depth, fresh.io());
		fresh.io().vtable() = CIV3_VTABLE(date_vtable);
		civ3::direct_at<civ3::date::construct>(c, depth, fresh);
		civ3::direct_at<civ3::date::construct>(c, depth, fresh);
		const int32_t year = fresh.year();
		ctpg.unknown_20() = 0;
		ctpg.year() = year ? year : 1;
		ctpg.infected() = 0;
		ctpg.losses() = 0;
		ctpg.unknown_1c() = 1;
		civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, fresh.io());
	}
	if (city.record_version() >= 4) {
		set_block(c, depth, city, extra_shields_block);
		n = civ3::direct_at<civ3::engine::dataio_read>(c, depth, city.io(), civ3::gaddr<void>(bytes + read));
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

// The buildings' entries: `count` of them, each of no year, civ or culture.
void new_entries(Cpu& c, const civ3::CityBuildings& b) {
	const uint32_t count = static_cast<uint32_t>(b.count().get());
	b.entries().set(civ3::direct<civ3::crt::operator_new>(c, count * entry_size).as<civ3::BuildingEntry>());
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
		p.io().set_block(c, p, CIV3_SAVED(civ3::CityCtpg, unknown_20, losses));
	} else {
		p.io().set_block(c, p, CIV3_SAVED(civ3::CityCtpg, unknown_1c, unknown_1c));
	}
}

// The CTPG's fields as its constructor and set-up leave them: the year a
// DATE made on the frame (at `date`, `depth` above the calls) starts at, 1
// for 0, none of the plague.
void ctpg_reset(Cpu& c, uint32_t depth, const civ3::CityCtpg& p, civ3::Date d) {
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, d.io());
	d.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::direct_at<civ3::date::construct>(c, depth, d);
	civ3::direct_at<civ3::date::construct>(c, depth, d);
	p.unknown_20() = 0;
	const int32_t year = d.year();
	p.year() = year ? year : 1;
	p.infected() = 0;
	p.losses() = 0;
	p.unknown_1c() = 1;
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, d.io());
}

} // namespace

// The CTPG's constructor, its set-up (the FOURCC and fields, as the
// constructor's), and its record's read, write and size: its two blocks in
// turn. The DATE is at its place in the original's frame.
civ3::CityCtpg civ3::game::city_ctpg_construct(rc::Cpu& c, CityCtpg p) {
	constexpr uint32_t depth = 0x88, date = 0x7c;
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, p.io());
	p.io().vtable() = CIV3_VTABLE(city_ctpg_vtable);
	p.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_ctpg.get()), true);
	ctpg_reset(c, depth, p, Frame(c).local<Date>(date));
	return p;
}

void civ3::game::city_ctpg_init(rc::Cpu& c, CityCtpg p) {
	constexpr uint32_t depth = 0x84, date = 0x7c;
	p.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_ctpg.get()), true);
	ctpg_reset(c, depth, p, Frame(c).local<Date>(date));
}

uint32_t civ3::game::city_ctpg_read(rc::Cpu& c, const civ3::CityCtpg p, const civ3::gaddr<uint8_t> bytes) {
	ctpg_block(c, p, false);
	const uint32_t n = civ3::direct<civ3::engine::dataio_read>(c, p.io(), bytes);
	ctpg_block(c, p, true);
	return n + civ3::direct<civ3::engine::dataio_read>(c, p.io(), bytes + static_cast<int32_t>(n));
}
CIV3_ADAPTER(city_ctpg_read, civ3::game::city_ctpg_read);

uint32_t civ3::game::city_ctpg_write(rc::Cpu& c, const civ3::CityCtpg p, const civ3::gaddr<uint8_t> bytes) {
	ctpg_block(c, p, false);
	const uint32_t n = civ3::direct<civ3::engine::dataio_write>(c, p.io(), bytes);
	ctpg_block(c, p, true);
	return n + civ3::direct<civ3::engine::dataio_write>(c, p.io(), bytes + static_cast<int32_t>(n));
}
CIV3_ADAPTER(city_ctpg_write, civ3::game::city_ctpg_write);

uint32_t civ3::game::city_ctpg_record_size(rc::Cpu& c, const civ3::CityCtpg p) {
	ctpg_block(c, p, false);
	const uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, p.io());
	ctpg_block(c, p, true);
	return n + civ3::direct<civ3::engine::dataio_record_size>(c, p.io());
}
CIV3_ADAPTER(city_ctpg_record_size, civ3::game::city_ctpg_record_size);

// The population's read: before major 0x0b its two counts as two bytes, in
// a local of the original's frame; then the two dwords.
uint32_t civ3::game::city_population_read(rc::Cpu& c, CityPopulation pop, gaddr<void> bytes) {
	constexpr uint32_t depth = 0xc, counts = 6;
	constexpr int32_t first_major_with_dwords = 0xb;
		if (civ3::save_major(c) >= first_major_with_dwords) {
		pop.io().set_block_at(c, depth, pop, civ3::city_population_block);
		return civ3::direct_at<civ3::engine::dataio_read>(c, depth, pop.io(), bytes.as<void>());
	}
	const auto saved_counts = Frame(c).local<uint8_t[2]>(counts);
	pop.io().set_local_block_at(c, depth, saved_counts.ptr(), 2, 1);
	const uint32_t n = civ3::direct_at<civ3::engine::dataio_read>(c, depth, pop.io(), bytes.as<void>());
	pop.specialists() = saved_counts[0];
	pop.size() = saved_counts[1];
	return n;
}

// The buildings' record: its count, then the entries as they are. A read of
// another count makes the entries anew (each of none) before it copies
// them; the size is the count's record's and the entries'.
uint32_t civ3::game::city_buildings_read(rc::Cpu& c, const civ3::CityBuildings b, const civ3::gaddr<uint8_t> bytes) {
	const int32_t was = b.count();
	const uint32_t n = civ3::direct<civ3::engine::dataio_read>(c, b.io(), bytes);
	if (was != b.count()) {
		if (const gaddr<civ3::BuildingEntry> old = b.entries().get()) {
			civ3::direct<civ3::crt::operator_delete>(c, old);
			b.entries().set(nullptr);
		}
		if (b.count()) new_entries(c, b);
	}
	const uint32_t size = static_cast<uint32_t>(b.count().get()) * entry_size;
	civ3::Bytes(b.entries()).copy_forward(c, (civ3::Bytes(c, bytes) + n), size);
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}
CIV3_ADAPTER(city_buildings_read, civ3::game::city_buildings_read);

uint32_t civ3::game::city_buildings_write(rc::Cpu& c, const civ3::CityBuildings b, const civ3::gaddr<uint8_t> bytes) {
	const uint32_t n = civ3::direct<civ3::engine::dataio_write>(c, b.io(), bytes);
	if (!n) return 0;
	(civ3::Bytes(c, bytes) + n).copy_forward(c, civ3::Bytes(b.entries()), static_cast<uint32_t>(b.count().get()) * entry_size);
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}
CIV3_ADAPTER(city_buildings_write, civ3::game::city_buildings_write);

uint32_t civ3::game::city_buildings_record_size(rc::Cpu& c, const civ3::CityBuildings b) {
	const uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, b.io());
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}
CIV3_ADAPTER(city_buildings_record_size, civ3::game::city_buildings_record_size);

// The entries made anew for `count` buildings.
void civ3::game::city_buildings_resize(rc::Cpu& c, CityBuildings b, int32_t count) {
	b.count() = count;
	if (const gaddr<civ3::BuildingEntry> old = b.entries().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(old));
		b.entries().set(0);
	}
	if (b.count()) new_entries(c, b);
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
uint32_t level_at_least(Cpu& c, City city, int32_t least) {
	const int32_t size = city.population().size();
	const int32_t level = size > civ3::the_scenario(c).rules().city_level_max_size()[1] ? 2
	                      : size > civ3::the_scenario(c).rules().city_level_max_size()[0] ? 1
	                                                                                                     : 0;
	return level >= least ? 1 : 0;
}
} // namespace

uint32_t civ3::game::city_is_metropolis(rc::Cpu& c, City city) { return level_at_least(c, city, 2); }
CIV3_ADAPTER(city_is_metropolis, civ3::game::city_is_metropolis);
uint32_t civ3::game::city_is_city_or_larger(rc::Cpu& c, City city) { return level_at_least(c, city, 1); }
CIV3_ADAPTER(city_is_city_or_larger, civ3::game::city_is_city_or_larger);

CIV3_ADAPTER(city_base_construct, civ3::game::city_base_construct);
CIV3_ADAPTER(city_construct, civ3::game::city_construct);
CIV3_ADAPTER(city_record_size, civ3::game::city_record_size);
CIV3_ADAPTER(city_write, civ3::game::city_write);
CIV3_ADAPTER(city_read, civ3::game::city_read);
CIV3_ADAPTER(city_ctpg_construct, civ3::game::city_ctpg_construct);
CIV3_ADAPTER(city_ctpg_init, civ3::game::city_ctpg_init);
CIV3_ADAPTER(city_population_read, civ3::game::city_population_read);
CIV3_ADAPTER(city_buildings_resize, civ3::game::city_buildings_resize);
