// City constructors and CITY/BINF/POPD/CTPG serialization.

#include "civ3/engine/saved_fields.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/animation.h"
#include "civ3/guest/frame.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/save.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"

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

CIV3_GLOBAL_INIT(citizen_list_capacity, citizen_list_capacity, int32_t, 8);

using civ3::Bitmap;
using civ3::Citizen;
using civ3::City;
using civ3::gaddr;
using civ3::DataIO;
using civ3::IdList;
using civ3::IdSlot;

constexpr uint32_t animation_unread = 5;
constexpr uint32_t list_capacity = 100;
constexpr int32_t first_major_with_version = 0x14, first_minor_with_date = 4;

void set_block(const City& city, const civ3::SavedRange<City>& r) {
	city.io().set_block(city, r);
}

int32_t timer_size(const City& city) {
	const gaddr<int32_t> first = city.timers().get();
	return first ? (city.timers_last().get().as<uint8_t>() - first.as<uint8_t>()) >> 2 : 0;
}

constexpr civ3::SavedRange<City> head_blocks[5] = {
	CIV3_SAVED(City, id, animation_id),
	CIV3_SAVED(City, unhappiness, disease_kind),
	CIV3_SAVED_TO(City, hud_icons, hud_icons, 0x24),
	CIV3_SAVED(City, culture_income, rally_y),
	CIV3_SAVED_TO(City, name, yields[9], 0xc),
};
constexpr civ3::SavedRange<City> version_block = CIV3_SAVED(City, teleports, record_version);
constexpr civ3::SavedRange<City> timer_count_block = CIV3_SAVED(City, timer_count, timer_count);
constexpr civ3::SavedRange<City> extra_shields_block = CIV3_SAVED(City, extra_shields, extra_shields);

void set_head_block(const City& city, int k) { set_block(city, head_blocks[k]); }

// Each timer is stored as a single-dword CITY record (0x004bc650).
// A timer's record: its header, then its value.
struct TimerRecord {
	civ3::RecordHeader header;
	int32_t value;
};
constexpr uint32_t timer_record_size = sizeof(TimerRecord);

} // namespace

namespace civ3::cities {

void renew_citizens(City city) {
	const IdList list = city.citizens();
	const int32_t capacity = citizen_list_capacity();
	if (list.slots().get()) {
		id_list::clear(list, true);
		crt::operator_delete(list.slots().get());
		list.slots().set(0);
	}
	list.capacity() = capacity;
	list.slots().set(crt::operator_new(static_cast<uint32_t>(capacity) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	for (int32_t k = 0; k < list.capacity(); ++k) {
		list.slots()[static_cast<uint32_t>(k)].next_free() = -1;
		list.slots()[static_cast<uint32_t>(k)].item() = 0;
	}
}

int32_t size_level(City city) {
	const int32_t size = city.population().size();
	const int32_t city_max = civ3::the_scenario().rules().city_level_max_size()[1];
	if (size > city_max) return 2;
	const int32_t town_max = civ3::the_scenario().rules().city_level_max_size()[0];
	return size > town_max ? 1 : 0;
}

} // namespace civ3::cities

City civ3::game::city_base_construct(City city) {
	civ3::engine::dataio_construct(city.io());
	city.item_vtable() = CIV3_VTABLE(list_item_vtable);

	const civ3::CityBuildings buildings = city.buildings();
	const uint32_t count = static_cast<uint32_t>(civ3::the_scenario().building_count().get());
	civ3::engine::dataio_construct(buildings.io());
	buildings.io().vtable() = CIV3_VTABLE(city_buildings_vtable);
	buildings.entries().set(0);
	civ3::game::city_buildings_resize(buildings, static_cast<int32_t>(count));
	buildings.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_binf.get()), true);
	buildings.io().set_block(buildings, civ3::city_buildings_block);

	const IdList citizens = city.citizens();
	citizens.vtable() = CIV3_VTABLE(citizens_list_vtable);
	citizens.slots().set(0);
	citizens.free_head() = -1;
	citizens.free_count() = 0;
	citizens.last() = -1;
	citizens.capacity() = 0;

	const civ3::CityPopulation population = city.population();
	civ3::engine::dataio_construct(population.io());
	population.io().vtable() = CIV3_VTABLE(city_population_vtable);
	population.specialists() = 0;
	population.size() = 0;
	population.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_popd.get()), true);

	for (const Bitmap bits : {city.improvements(), city.improvements_too()}) {
		const uint32_t bit_count = static_cast<uint32_t>(civ3::the_scenario().building_count().get());
		civ3::engine::dataio_construct(bits.io());
		bits.io().vtable() = CIV3_VTABLE(bitmap_vtable);
		bits.io().fourcc() =
			civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_bitm.get()), true);
		bits.io().set_block(bits, civ3::bitmap_block);
		civ3::bitmap::init(bits, static_cast<int32_t>(bit_count), true);
	}

	const civ3::Date founded = city.founded();
	civ3::engine::dataio_construct(founded.io());
	founded.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(founded);

	city.timers_allocator() = 0;
	city.timers().set(0);
	city.timers_last().set(0);
	city.timers_end().set(0);

	const civ3::CityCtpg ctpg = city.ctpg();
	civ3::engine::dataio_construct(ctpg.io());
	ctpg.io().vtable() = CIV3_VTABLE(city_ctpg_vtable);
	civ3::game::city_ctpg_init(ctpg);
	civ3::engine::animation_construct(city.animation());
	city.io().vtable() = CIV3_VTABLE(city_base_vtable);
	city.item_vtable() = CIV3_VTABLE(city_base_item_vtable);
	city.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_city.get()), true);
	city.queue_row() = 0;
	city.extra_shields() = 0;
	city.record_version() = City::current_record_version;
	const int32_t timers = civ3::the_scenario().building_count().get();
	city.timer_count() = timers;
	civ3::storage_t<int32_t> initial_storage{};
	const Local<int32_t> initial = civ3::local_view<int32_t>(initial_storage);
	initial.set(0);
	int_vector::resize_entry(city.timer_vector(), static_cast<uint32_t>(timers), initial.ptr());
	for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	city.extra_shields() = 0;
	return city;
}

City civ3::game::city_construct(City city) {
	civ3::game::city_base_construct(city);
	city.io().vtable() = CIV3_VTABLE(city_vtable);
	city.item_vtable() = CIV3_VTABLE(city_item_vtable);
	return city;
}

uint32_t civ3::game::city_record_size(City city) {
	uint32_t total = 0;
	for (int k = 0; k < 5; ++k) {
		set_head_block(city, k);
		total += civ3::engine::dataio_record_size(city.io());
	}
	total += city.population().io().record_size();
	const IdList citizens = city.citizens();
	for (int32_t k = 0; k <= citizens.last(); ++k) {
		if (const Citizen citizen(citizens.object(k).as<Citizen>()); citizen)
			total += citizen.io().record_size();
	}
	total += city.buildings().io().record_size();
	total += city.improvements().io().record_size();
	total += city.founded().io().record_size();
	set_block(city, version_block);
	total += civ3::engine::dataio_record_size(city.io());
	set_block(city, timer_count_block);
	total += civ3::engine::dataio_record_size(city.io());
	total += static_cast<uint32_t>(timer_size(city)) * timer_record_size;
	total += city.ctpg().io().record_size();
	set_block(city, extra_shields_block);
	return total + civ3::engine::dataio_record_size(city.io());
}

uint32_t civ3::game::city_write(City city, gaddr<void> destination) {
	const gaddr<void> bytes = destination;
	uint32_t written = 0;
	for (int k = 0; k < 5; ++k) {
		const uint32_t n = civ3::write_saved_record(city.io(), city, head_blocks[k], civ3::raw_bytes(bytes + written));
		if (!n) return 0;
		written += n;
	}
	auto part = [&](DataIO object) {
		const uint32_t n = object.write(bytes + written);
		written += n;
		return n;
	};
	if (!part(city.population().io())) return 0;
	const IdList citizens = city.citizens();
	for (int32_t k = 0; k <= citizens.last(); ++k) {
		if (const Citizen citizen(citizens.object(k).as<Citizen>()); citizen && !part(citizen.io())) return 0;
	}
	if (!part(city.buildings().io()) || !part(city.improvements().io()) || !part(city.founded().io())) return 0;
	uint32_t n = civ3::write_saved_record(city.io(), city, version_block, civ3::raw_bytes(bytes + written));
	if (!n) return 0;
	written += n;
	city.timer_count() = timer_size(city);
	n = civ3::write_saved_record(city.io(), city, timer_count_block, civ3::raw_bytes(bytes + written));
	if (!n) return 0;
	written += n;
	for (int32_t k = 0; k < city.timer_count(); ++k) {
		civ3::store(civ3::raw_bytes(bytes + written), TimerRecord{{city.io().fourcc().get(), sizeof(int32_t)}, city.timers()[static_cast<uint32_t>(k)].get()});
		written += timer_record_size;
	}
	part(city.ctpg().io());
	n = civ3::write_saved_record(city.io(), city, extra_shields_block, civ3::raw_bytes(bytes + written));
	return n ? n + written : 0;
}

namespace {

bool read_citizens(const City& city, gaddr<void> bytes, uint32_t& read) {
	constexpr uint32_t citizen_size = sizeof(Citizen::Layout);
	const IdList list = city.citizens();
	list.free_head() = -1;
	list.last() = -1;
	list.free_count() = 0;
	if (list.slots().get()) {
		for (int32_t k = 0; k < list.capacity(); ++k) {
			const IdSlot slot = list.slots()[static_cast<uint32_t>(k)];
			slot.next_free() = -1;
			if (const civ3::gaddr<civ3::IdItem> item = slot.item().get()) civ3::id_list::deferred_delete(item);
			list.slots()[static_cast<uint32_t>(k)].item() = 0;
		}
	}
	civ3::cities::renew_citizens(city);
	for (int32_t k = 0; k < city.population().size(); ++k) {
		const Citizen citizen = Citizen(civ3::crt::operator_new(citizen_size).as<Citizen>());
		if (!citizen) ::civ3::DataIO(0).read(bytes + read);
		civ3::engine::dataio_construct(citizen.io());
		citizen.list_item().vtable() = CIV3_VTABLE(list_item_vtable);
		citizen.unknown_12c() = 0;
		citizen.race_turn() = 0;
		citizen.worker_type() = 0;
		citizen.race() = 0;
		citizen.io().vtable() = CIV3_VTABLE(citizen_vtable);
		citizen.list_item().vtable() = CIV3_VTABLE(citizen_item_vtable);
		citizen.status() = 0;
		citizen.tile() = 0;
		citizen.tip()[0] = 0;
		citizen.mood() = 1;
		citizen.city_id() = -1;
		citizen.index() = -1;
		citizen.owner_race() = -1;
		citizen.owner_turn() = -1;
		citizen.io().fourcc() =
			civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_ctzn.get()), true);
		citizen.io().set_block(citizen, civ3::citizen_block);
		const uint32_t n = citizen.io().read(bytes + read);
		if (!n) return false;
		const int32_t index = citizen.index();
		read += n;
		if (!list.slots().get()) civ3::id_list::reset(list, static_cast<int32_t>(list_capacity));
		const civ3::IdItem item = citizen.list_item();
		if (index <= list.last()) {
			if (const civ3::gaddr<civ3::IdItem> old = list.slots()[static_cast<uint32_t>(index)].item().get()) {
				civ3::id_list::deferred_delete(old);
				list.slots()[static_cast<uint32_t>(index)].item() = item;
				continue;
			}
		}
		while (index > list.capacity() - 1) civ3::id_list::grow(list);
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

uint32_t civ3::game::city_read(City city, gaddr<void> source) {
	const gaddr<void> bytes = source;
	city.record_version() = 0;
	uint32_t read = civ3::read_saved_record(city.io(), city, head_blocks[0], civ3::raw_bytes(bytes));
	if (!read) return 0;
	if (const auto animation = static_cast<uint32_t>(city.animation_id().get()))
		civ3::cities::animation_setup(city, animation, true, animation_unread);
	for (int k = 1; k < 5; ++k) {
		const uint32_t n = civ3::read_saved_record(city.io(), city, head_blocks[k], civ3::raw_bytes(bytes + read));
		if (!n) return 0;
		read += n;
	}
	uint32_t n = city.population().io().read(bytes + read);
	if (!n) return 0;
	read += n;
	if (!read_citizens(city, bytes, read)) return 0;
	n = city.buildings().io().read(bytes + read);
	if (!n) return 0;
	read += n;
	const Bitmap improvements = city.improvements(), too = city.improvements_too();
	n = improvements.io().read(bytes + read);
	if (!n) return 0;
	read += n;
	too.io().last_error() = improvements.io().last_error();
	too.io().fourcc() = improvements.io().fourcc();
	too.io().size() = improvements.io().size();
	too.io().reserved() = improvements.io().reserved();
	too.io().block_begin() = improvements.io().block_begin();
	too.io().block_end() = improvements.io().block_end();
	for (uint32_t k = 0; k < 32; ++k) too.bits()[k] = improvements.bits()[k];
	too.bit_count() = improvements.bit_count();
	too.byte_count() = improvements.byte_count();
	if (civ3::save_minor() >= first_minor_with_date) {
		n = city.founded().io().read(bytes + read);
		if (!n) return 0;
		read += n;
	} else {
		const uint32_t turn =
			civ3::game::year_to_turn(city.old_founding_year().get());
		civ3::date::set_turn(city.founded(), static_cast<int32_t>(turn));
	}
	if (civ3::save_major() >= first_major_with_version) {
		n = civ3::read_saved_record(city.io(), city, version_block, civ3::raw_bytes(bytes + read));
		if (!n) return 0;
		read += n;
	} else {
		city.teleports() = 0;
	}
	if (city.record_version() >= 2) {
		city.timer_count() = timer_size(city);
		n = civ3::read_saved_record(city.io(), city, timer_count_block, civ3::raw_bytes(bytes + read));
		if (!n) return 0;
		read += n;
		for (int32_t k = 0; k < city.timer_count(); ++k) {
			uint8_t* const record = civ3::raw_bytes(bytes + read);
			const auto recorded = engine::dataio_payload_size(city.io(), record);
			if (!recorded) return 0;
			city.io().size() = sizeof(int32_t);
			const Field<int32_t> timer = city.timers()[static_cast<uint32_t>(k)];
			timer.set(0);
			SavedFields(record + DataIO::header, *recorded, false).scalar(0, timer);
			read += DataIO::header + *recorded;
		}
	} else {
		const uint32_t count = static_cast<uint32_t>(civ3::the_scenario().building_count().get());
		const biq::IntVector vector = city.timer_vector();
		city.timer_count() = static_cast<int32_t>(count);
		civ3::storage_t<int32_t> initial_storage{};
		const Local<int32_t> initial = civ3::local_view<int32_t>(initial_storage);
		initial.set(0);
		const uint32_t size = static_cast<uint32_t>(timer_size(city));
		if (size < count) {
			int_vector::insert(vector, city.timers_last().get(), count - size, initial.ptr());
		} else if (count < int_vector::size(vector)) {
			int_vector::erase(vector, city.timers()[count].ptr(), city.timers_last().get());
		}
		for (int32_t k = 0; k < city.timer_count(); ++k) city.timers()[static_cast<uint32_t>(k)] = 0;
	}
	const civ3::CityCtpg ctpg = city.ctpg();
	if (city.record_version() >= 3) {
		read += ctpg.io().read(bytes + read);
	} else {
		civ3::game::city_ctpg_init(ctpg);
	}
	if (city.record_version() >= 4) {
		n = civ3::read_saved_record(city.io(), city, extra_shields_block, civ3::raw_bytes(bytes + read));
		if (!n) return 0;
		read += n;
	} else {
		city.extra_shields() = 0;
	}
	city.record_version() = City::current_record_version;
	return read;
}

namespace {

constexpr uint32_t entry_size = sizeof(civ3::BuildingEntry::Layout);

void new_entries(const civ3::CityBuildings& b) {
	const uint32_t count = static_cast<uint32_t>(b.count().get());
	b.entries().set(civ3::crt::operator_new(count * entry_size).as<civ3::BuildingEntry>());
	for (int32_t k = 0; k < b.count(); ++k) {
		const civ3::BuildingEntry e = b.entries()[static_cast<uint32_t>(k)];
		e.year() = 0;
		e.civ() = -1;
		e.culture() = 0;
	}
}

constexpr auto ctpg_version = CIV3_SAVED(civ3::CityCtpg, unknown_1c, unknown_1c);
constexpr auto ctpg_fields = CIV3_SAVED(civ3::CityCtpg, unknown_20, losses);

void ctpg_reset(const civ3::CityCtpg& p, civ3::Date d) {
	civ3::engine::dataio_construct(d.io());
	d.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(d);
	civ3::date::construct(d);
	p.unknown_20() = 0;
	const int32_t year = d.year();
	p.year() = year ? year : 1;
	p.infected() = 0;
	p.losses() = 0;
	p.unknown_1c() = 1;
	civ3::engine::dataio_destruct(d.io());
}

} // namespace

civ3::CityCtpg civ3::game::city_ctpg_construct(CityCtpg p) {
	civ3::storage_t<Date> date_storage{};
	civ3::engine::dataio_construct(p.io());
	p.io().vtable() = CIV3_VTABLE(city_ctpg_vtable);
	p.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_ctpg.get()), true);
	ctpg_reset(p, civ3::local_view<Date>(date_storage));
	return p;
}

void civ3::game::city_ctpg_init(CityCtpg p) {
	civ3::storage_t<Date> date_storage{};
	p.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_ctpg.get()), true);
	ctpg_reset(p, civ3::local_view<Date>(date_storage));
}

uint32_t civ3::game::city_ctpg_read(const civ3::CityCtpg p, const civ3::gaddr<uint8_t> bytes) {
	const uint32_t n = read_saved_record(p.io(), p, ctpg_version, civ3::raw_bytes(bytes));
	return n + read_saved_record(p.io(), p, ctpg_fields, civ3::raw_bytes(bytes + static_cast<int32_t>(n)));
}
uint32_t civ3::game::city_ctpg_write(const civ3::CityCtpg p, const civ3::gaddr<uint8_t> bytes) {
	const uint32_t n = write_saved_record(p.io(), p, ctpg_version, civ3::raw_bytes(bytes));
	return n + write_saved_record(p.io(), p, ctpg_fields, civ3::raw_bytes(bytes + static_cast<int32_t>(n)));
}
uint32_t civ3::game::city_ctpg_record_size(const civ3::CityCtpg p) {
	p.io().set_block(p, ctpg_version);
	const uint32_t n = civ3::engine::dataio_record_size(p.io());
	p.io().set_block(p, ctpg_fields);
	return n + civ3::engine::dataio_record_size(p.io());
}

uint32_t civ3::game::city_population_read(CityPopulation pop, gaddr<void> bytes) {
	constexpr int32_t first_major_with_dwords = 0xb;
	const uint8_t* const record = civ3::raw_bytes(bytes);
	if (save_major() >= first_major_with_dwords)
		return read_saved_record(pop.io(), pop, city_population_block, record);

	// Pre-major-0xb POPD stores two uint8_t counts (0x004bcb00).
	pop.io().size() = 2;
	const auto count = engine::dataio_payload_size(pop.io(), record);
	pop.specialists() = count && *count >= 1 ? record[DataIO::header] : 0;
	pop.size() = count && *count >= 2 ? record[DataIO::header + 1] : 0;
	return count ? DataIO::header + *count : 0;
}

uint32_t civ3::game::city_buildings_read(const civ3::CityBuildings b, const civ3::gaddr<uint8_t> bytes) {
	const int32_t was = b.count();
	const uint32_t n = civ3::engine::dataio_read(b.io(), bytes);
	if (was != b.count()) {
		if (const gaddr<civ3::BuildingEntry> old = b.entries().get()) {
			civ3::crt::operator_delete(old);
			b.entries().set(nullptr);
		}
		if (b.count()) new_entries(b);
	}
	const uint32_t size = static_cast<uint32_t>(b.count().get()) * entry_size;
	civ3::copy_forward(civ3::raw_bytes(b.entries().get()), civ3::raw_bytes(bytes) + n, size);
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}
uint32_t civ3::game::city_buildings_write(const civ3::CityBuildings b, const civ3::gaddr<uint8_t> bytes) {
	const uint32_t n = civ3::engine::dataio_write(b.io(), bytes);
	if (!n) return 0;
	civ3::copy_forward(civ3::raw_bytes(bytes) + n, civ3::raw_bytes(b.entries().get()), static_cast<uint32_t>(b.count().get()) * entry_size);
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}
uint32_t civ3::game::city_buildings_record_size(const civ3::CityBuildings b) {
	const uint32_t n = civ3::engine::dataio_record_size(b.io());
	return n + static_cast<uint32_t>(b.count().get()) * entry_size;
}

void civ3::game::city_buildings_resize(CityBuildings b, int32_t count) {
	b.count() = count;
	if (const gaddr<civ3::BuildingEntry> old = b.entries().get()) {
		civ3::crt::operator_delete(civ3::gaddr<void>(old));
		b.entries().set(0);
	}
	if (b.count()) new_entries(b);
}

uint32_t civ3::game::city_is_metropolis(City city) { return civ3::cities::size_level(city) >= 2 ? 1u : 0u; }
uint32_t civ3::game::city_is_city_or_larger(City city) { return civ3::cities::size_level(city) >= 1 ? 1u : 0u; }
