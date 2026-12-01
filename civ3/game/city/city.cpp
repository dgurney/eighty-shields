// City constructors and CITY/BINF/POPD/CTPG serialization.

#include "platform/log.h"
#include "civ3/engine/saved_fields.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/animation.h"
#include "civ3/globals.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"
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
using civ3::DataIO;
using civ3::IdList;
using civ3::IdSlot;

constexpr uint32_t animation_unread = 5;
constexpr uint32_t list_capacity = 100;
constexpr int32_t first_major_with_version = 0x14, first_minor_with_date = 4;

void set_block(City* city, const civ3::SavedRange<City>& r) {
	city->set_block(city, r);
}

int32_t timer_size(City* city) {
	int32_t* const first = city->timers();
	return first ? (reinterpret_cast<uint8_t*>(city->timers_last()) - reinterpret_cast<uint8_t*>(first)) >> 2 : 0;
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

void set_head_block(City* city, int k) { set_block(city, head_blocks[k]); }

// Each timer is stored as a single-dword CITY record (0x004bc650).
// A timer's record: its header, then its value.
struct TimerRecord {
	civ3::RecordHeader header;
	int32_t value;
};
constexpr uint32_t timer_record_size = sizeof(TimerRecord);

} // namespace

void civ3::City::renew_citizens(civ3::GameState& rules_state) {
	City* city = this;
	IdList* list = &city->citizens;
	const int32_t capacity = citizen_list_capacity();
	if (list->slots) {
		list->clear(rules_state, true);
		crt::operator_delete(list->slots);
		list->slots = 0;
	}
	list->capacity = capacity;
	list->slots = static_cast<civ3::IdSlot*>(crt::operator_new(static_cast<uint32_t>(capacity) * sizeof(IdSlot)));
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
	for (int32_t k = 0; k < list->capacity; ++k) {
		list->slots[k].next_free = -1;
		list->slots[k].item = 0;
	}
}

int32_t civ3::City::size_level(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t size = city->population.size;
	const int32_t city_max = rules_state.scenario.rules.city_level_max_size[1];
	if (size > city_max) return 2;
	const int32_t town_max = rules_state.scenario.rules.city_level_max_size[0];
	return size > town_max ? 1 : 0;
}

// The buildings' record: no entries, then as many as the scenario's
// buildings, "BINF".
civ3::CityBuildings::CityBuildings(civ3::GameState& rules_state) {
	const uint32_t n = static_cast<uint32_t>(rules_state.scenario.building_count);
	entries = 0;
	resize(static_cast<int32_t>(n));
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_binf.get()), true);
	set_block(this, civ3::city_buildings_block);
}
civ3::CityPopulation::CityPopulation() {
	specialists = 0;
	size = 0;
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_popd.get()), true);
}
// A bitmap of `bit_count` bits, all clear, "BITM".
civ3::Bitmap::Bitmap(int32_t bit_count) {
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_bitm.get()), true);
	set_block(this, civ3::bitmap_block);
	init(bit_count, true);
}
civ3::CityCtpg::CityCtpg(civ3::GameState& rules_state) { init(rules_state); }

// The city's base: its DataIO and list-item bases, its records (the
// buildings', its population's, the two bitmaps of the scenario's buildings,
// its founding date and its CTPG), its citizens' list, its timers' vector and
// its animation, then the base's vtables, "CITY" and its fields.
civ3::CityBase::CityBase(civ3::GameState& rules_state)
    : buildings(rules_state), improvements(rules_state.scenario.building_count),
      improvements_too(rules_state.scenario.building_count), founded(rules_state), ctpg(rules_state) {
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_city.get()), true);
	queue_row = 0;
	extra_shields = 0;
	record_version = City::current_record_version;
	const int32_t timers = rules_state.scenario.building_count;
	timer_count = timers;
	int32_t initial{};
	initial = 0;
	timer_vector.resize_entry(static_cast<uint32_t>(timers), &initial);
	for (int32_t k = 0; k < timer_count; ++k) this->timers()[k] = 0;
	extra_shields = 0;
}
civ3::City::City(civ3::GameState& rules_state) : CityBase(rules_state) {}

// A citizen (its constructor, which the city's read and the citizens'
// insert inline): its list item, content, of no city, index, race or tile,
// "CTZN" and its block.
civ3::Citizen::Citizen() {
	status = 0;
	tile = 0;
	tip[0] = 0;
	mood = Citizen::content;
	unknown_12c = 0;
	race_turn = 0;
	city_id = -1;
	index = -1;
	worker_type = 0;
	race = 0;
	owner_race = -1;
	owner_turn = -1;
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_ctzn.get()), true);
	set_block(this, civ3::citizen_block);
}


uint32_t civ3::CityBase::record_size(civ3::GameState& rules_state) {
	City* city = static_cast<civ3::City*>(this);
	uint32_t total = 0;
	for (int k = 0; k < 5; ++k) {
		set_head_block(city, k);
		total += city->DataIO::block_record_size();
	}
	total += city->population.record_size(rules_state);
	IdList* citizens = &city->citizens;
	for (int32_t k = 0; k <= citizens->last; ++k) {
		if (Citizen* citizen(static_cast<Citizen*>(citizens->object(k))); citizen)
			total += citizen->record_size(rules_state);
	}
	total += city->buildings.record_size(rules_state);
	total += city->improvements.record_size(rules_state);
	total += city->founded.record_size(rules_state);
	set_block(city, version_block);
	total += city->DataIO::block_record_size();
	set_block(city, timer_count_block);
	total += city->DataIO::block_record_size();
	total += static_cast<uint32_t>(timer_size(city)) * timer_record_size;
	total += city->ctpg.record_size(rules_state);
	set_block(city, extra_shields_block);
	return total + city->DataIO::block_record_size();
}

uint32_t civ3::CityBase::write(civ3::GameState& rules_state, void* destination) {
	City* city = static_cast<civ3::City*>(this);
	uint8_t* const bytes = static_cast<uint8_t*>(destination);
	uint32_t written = 0;
	for (int k = 0; k < 5; ++k) {
		const uint32_t n = civ3::write_saved_record(city, city, head_blocks[k], civ3::raw_bytes(bytes + static_cast<int32_t>(written)));
		if (!n) return 0;
		written += n;
	}
	auto part = [&](DataIO* object) {
		const uint32_t n = object->write(rules_state, bytes + static_cast<int32_t>(written));
		written += n;
		return n;
	};
	if (!part(&city->population)) return 0;
	IdList* citizens = &city->citizens;
	for (int32_t k = 0; k <= citizens->last; ++k) {
		if (Citizen* citizen(static_cast<Citizen*>(citizens->object(k))); citizen && !part(citizen)) return 0;
	}
	if (!part(&city->buildings) || !part(&city->improvements) || !part(&city->founded)) return 0;
	uint32_t n = civ3::write_saved_record(city, city, version_block, civ3::raw_bytes(bytes + static_cast<int32_t>(written)));
	if (!n) return 0;
	written += n;
	city->timer_count = timer_size(city);
	n = civ3::write_saved_record(city, city, timer_count_block, civ3::raw_bytes(bytes + static_cast<int32_t>(written)));
	if (!n) return 0;
	written += n;
	for (int32_t k = 0; k < city->timer_count; ++k) {
		civ3::store(civ3::raw_bytes(bytes + static_cast<int32_t>(written)), TimerRecord{{city->fourcc, sizeof(int32_t)}, city->timers()[k]});
		written += timer_record_size;
	}
	part(&city->ctpg);
	n = civ3::write_saved_record(city, city, extra_shields_block, civ3::raw_bytes(bytes + static_cast<int32_t>(written)));
	return n ? n + written : 0;
}

namespace {

bool read_citizens(civ3::GameState& rules_state, City* city, void* bytes, uint32_t& read) {
	constexpr uint32_t citizen_size = sizeof(Citizen);
	IdList* list = &city->citizens;
	list->free_head = -1;
	list->last = -1;
	list->free_count = 0;
	if (list->slots) {
		for (int32_t k = 0; k < list->capacity; ++k) {
			IdSlot* slot = &list->slots[k];
			slot->next_free = -1;
			if (civ3::IdItem* item = slot->item) civ3::id_list::deferred_delete(rules_state, item);
			list->slots[k].item = 0;
		}
	}
	city->renew_citizens(rules_state);
	for (int32_t k = 0; k < city->population.size; ++k) {
		Citizen* citizen = static_cast<Citizen*>(civ3::crt::operator_new(citizen_size));
		// The original reads into a citizen it failed to allocate, a call
		// through a null object that ends the process.
		if (!citizen) platform::fatal("city read: no memory for a citizen");
		new (citizen) Citizen;
		const uint32_t n = citizen->read(rules_state, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(read));
		if (!n) return false;
		const int32_t index = citizen->index;
		read += n;
		if (!list->slots) list->reset(rules_state, static_cast<int32_t>(list_capacity));
		civ3::IdItem* item = citizen;
		if (index <= list->last) {
			if (civ3::IdItem* old = list->slots[index].item) {
				civ3::id_list::deferred_delete(rules_state, old);
				list->slots[index].item = item;
				continue;
			}
		}
		while (index > list->capacity - 1) list->grow();
		if (index > list->last) {
			for (int32_t free = list->last + 1; free != index; ++free) {
				list->last = free;
				list->slots[free].next_free = list->free_head;
				list->free_head = free;
				list->free_count += 1;
			}
			list->last = index;
		}
		IdSlot* slot = &list->slots[index];
		slot->item = item;
		if (list->free_head != -1) {
			if (list->free_head == index) {
				list->free_head = slot->next_free;
				list->free_count -= 1;
			} else {
				for (int32_t at = list->free_head; at != -1;) {
					IdSlot* before = &list->slots[at];
					if (before->next_free == index) {
						before->next_free = slot->next_free;
						list->free_count -= 1;
						break;
					}
					at = before->next_free;
				}
			}
		}
		slot->next_free = -1;
	}
	return true;
}

} // namespace

uint32_t civ3::CityBase::read(civ3::GameState& rules_state, void* source) {
	City* city = static_cast<civ3::City*>(this);
	uint8_t* const bytes = static_cast<uint8_t*>(source);
	city->record_version = 0;
	uint32_t read = civ3::read_saved_record(city, city, head_blocks[0], civ3::raw_bytes(bytes));
	if (!read) return 0;
	if (const auto animation = static_cast<uint32_t>(city->animation_id))
		city->animation_setup(animation, true, animation_unread);
	for (int k = 1; k < 5; ++k) {
		const uint32_t n = civ3::read_saved_record(city, city, head_blocks[k], civ3::raw_bytes(bytes + static_cast<int32_t>(read)));
		if (!n) return 0;
		read += n;
	}
	uint32_t n = city->population.read(rules_state, bytes + static_cast<int32_t>(read));
	if (!n) return 0;
	read += n;
	if (!read_citizens(rules_state, city, bytes, read)) return 0;
	n = city->buildings.read(rules_state, bytes + static_cast<int32_t>(read));
	if (!n) return 0;
	read += n;
	Bitmap* improvements = &city->improvements, *too = &city->improvements_too;
	n = improvements->read(rules_state, bytes + static_cast<int32_t>(read));
	if (!n) return 0;
	read += n;
	too->last_error = improvements->last_error;
	too->fourcc = improvements->fourcc;
	too->size = improvements->size;
	too->reserved = improvements->reserved;
	too->block_begin = improvements->block_begin;
	too->block_end = improvements->block_end;
	for (uint32_t k = 0; k < 32; ++k) too->bits[k] = improvements->bits[k];
	too->bit_count = improvements->bit_count;
	too->byte_count = improvements->byte_count;
	if (rules_state.save_minor >= first_minor_with_date) {
		n = city->founded.read(rules_state, bytes + static_cast<int32_t>(read));
		if (!n) return 0;
		read += n;
	} else {
		const uint32_t turn =
			civ3::game::year_to_turn(rules_state, city->old_founding_year);
		city->founded.set_turn(rules_state, static_cast<int32_t>(turn));
	}
	if (rules_state.save_major >= first_major_with_version) {
		n = civ3::read_saved_record(city, city, version_block, civ3::raw_bytes(bytes + static_cast<int32_t>(read)));
		if (!n) return 0;
		read += n;
	} else {
		city->teleports = 0;
	}
	if (city->record_version >= 2) {
		city->timer_count = timer_size(city);
		n = civ3::read_saved_record(city, city, timer_count_block, civ3::raw_bytes(bytes + static_cast<int32_t>(read)));
		if (!n) return 0;
		read += n;
		for (int32_t k = 0; k < city->timer_count; ++k) {
			uint8_t* const record = civ3::raw_bytes(bytes + static_cast<int32_t>(read));
			const auto recorded = city->DataIO::payload_size(record);
			if (!recorded) return 0;
			city->size = sizeof(int32_t);
			int32_t& timer = city->timers()[k];
			timer = 0;
			SavedFields(record + DataIO::header, *recorded, false).scalar(0, timer);
			read += DataIO::header + *recorded;
		}
	} else {
		const uint32_t count = static_cast<uint32_t>(rules_state.scenario.building_count);
		biq::IntVector* vector = &city->timer_vector;
		city->timer_count = static_cast<int32_t>(count);
		int32_t initial{};
		initial = 0;
		const uint32_t size = static_cast<uint32_t>(timer_size(city));
		if (size < count) {
			vector->insert(city->timers_last(), count - size, &initial);
		} else if (count < vector->size()) {
			vector->erase(&city->timers()[static_cast<int32_t>(count)], city->timers_last());
		}
		for (int32_t k = 0; k < city->timer_count; ++k) city->timers()[k] = 0;
	}
	civ3::CityCtpg* ctpg = &city->ctpg;
	if (city->record_version >= 3) {
		read += ctpg->read(rules_state, bytes + static_cast<int32_t>(read));
	} else {
		ctpg->init(rules_state);
	}
	if (city->record_version >= 4) {
		n = civ3::read_saved_record(city, city, extra_shields_block, civ3::raw_bytes(bytes + static_cast<int32_t>(read)));
		if (!n) return 0;
		read += n;
	} else {
		city->extra_shields = 0;
	}
	city->record_version = City::current_record_version;
	return read;
}

namespace {

constexpr uint32_t entry_size = sizeof(civ3::BuildingEntry);

void new_entries(civ3::CityBuildings* b) {
	const uint32_t count = static_cast<uint32_t>(b->count);
	b->entries = static_cast<civ3::BuildingEntry*>(civ3::crt::operator_new(count * entry_size));
	for (int32_t k = 0; k < b->count; ++k) {
		civ3::BuildingEntry* e = &b->entries[k];
		e->year = 0;
		e->civ = -1;
		e->culture = 0;
	}
}

constexpr auto ctpg_version = CIV3_SAVED(civ3::CityCtpg, unknown_1c, unknown_1c);
constexpr auto ctpg_fields = CIV3_SAVED(civ3::CityCtpg, unknown_20, losses);

void ctpg_reset(civ3::GameState& rules_state, civ3::CityCtpg* p, civ3::Date* d) {
	d->reset_to_start(rules_state);
	p->unknown_20 = 0;
	const int32_t year = d->year;
	p->year = year ? year : 1;
	p->infected = 0;
	p->losses = 0;
	p->unknown_1c = 1;
}

} // namespace


void civ3::CityCtpg::init(civ3::GameState& rules_state) {
	CityCtpg* p = this;
	Date date_storage(rules_state);
	p->fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_ctpg.get()), true);
	ctpg_reset(rules_state, p, &date_storage);
}

uint32_t civ3::CityCtpg::read(civ3::GameState&, void* a0) {
	civ3::CityCtpg* p = this;
	uint8_t* const bytes = static_cast<uint8_t*>(a0);
	const uint32_t n = read_saved_record(p, p, ctpg_version, civ3::raw_bytes(bytes));
	return n + read_saved_record(p, p, ctpg_fields, civ3::raw_bytes(bytes + static_cast<int32_t>(n)));
}
uint32_t civ3::CityCtpg::write(civ3::GameState&, void* a0) {
	civ3::CityCtpg* p = this;
	uint8_t* const bytes = static_cast<uint8_t*>(a0);
	const uint32_t n = write_saved_record(p, p, ctpg_version, civ3::raw_bytes(bytes));
	return n + write_saved_record(p, p, ctpg_fields, civ3::raw_bytes(bytes + static_cast<int32_t>(n)));
}
uint32_t civ3::CityCtpg::record_size(civ3::GameState&) {
	civ3::CityCtpg* p = this;
	p->set_block(p, ctpg_version);
	const uint32_t n = p->DataIO::block_record_size();
	p->set_block(p, ctpg_fields);
	return n + p->DataIO::block_record_size();
}

uint32_t civ3::CityPopulation::read(civ3::GameState& rules_state, void* bytes) {
	CityPopulation* pop = this;
	constexpr int32_t first_major_with_dwords = 0xb;
	const uint8_t* const record = civ3::raw_bytes(bytes);
	if (rules_state.save_major >= first_major_with_dwords)
		return read_saved_record(pop, pop, city_population_block, record);

	// Pre-major-0xb POPD stores two uint8_t counts (0x004bcb00).
	pop->size = 2;
	const auto count = pop->DataIO::payload_size(record);
	pop->specialists = count && *count >= 1 ? record[DataIO::header] : 0;
	pop->size = count && *count >= 2 ? record[DataIO::header + 1] : 0;
	return count ? DataIO::header + *count : 0;
}

uint32_t civ3::CityBuildings::read(civ3::GameState& rules_state, void* a0) {
	civ3::CityBuildings* b = this;
	uint8_t* const bytes = static_cast<uint8_t*>(a0);
	const int32_t was = b->count;
	const uint32_t n = b->DataIO::read(rules_state, bytes);
	if (was != b->count) {
		if (civ3::BuildingEntry* old = b->entries) {
			civ3::crt::operator_delete(old);
			b->entries = nullptr;
		}
		if (b->count) new_entries(b);
	}
	const uint32_t size = static_cast<uint32_t>(b->count) * entry_size;
	civ3::copy_forward(civ3::raw_bytes(b->entries), civ3::raw_bytes(bytes) + n, size);
	return n + static_cast<uint32_t>(b->count) * entry_size;
}
uint32_t civ3::CityBuildings::write(civ3::GameState& rules_state, void* a0) {
	civ3::CityBuildings* b = this;
	uint8_t* const bytes = static_cast<uint8_t*>(a0);
	const uint32_t n = b->DataIO::write(rules_state, bytes);
	if (!n) return 0;
	civ3::copy_forward(civ3::raw_bytes(bytes) + n, civ3::raw_bytes(b->entries), static_cast<uint32_t>(b->count) * entry_size);
	return n + static_cast<uint32_t>(b->count) * entry_size;
}
uint32_t civ3::CityBuildings::record_size(civ3::GameState&) {
	civ3::CityBuildings* b = this;
	const uint32_t n = b->DataIO::block_record_size();
	return n + static_cast<uint32_t>(b->count) * entry_size;
}

void civ3::CityBuildings::resize(int32_t count) {
	CityBuildings* b = this;
	b->count = count;
	if (civ3::BuildingEntry* old = b->entries) {
		civ3::crt::operator_delete(static_cast<void*>(old));
		b->entries = 0;
	}
	if (b->count) new_entries(b);
}

uint32_t civ3::City::is_metropolis(civ3::GameState& rules_state) {
	City* city = this;
	return city->size_level(rules_state) >= 2 ? 1u : 0u;
}
uint32_t civ3::City::is_city_or_larger(civ3::GameState& rules_state) {
	City* city = this;
	return city->size_level(rules_state) >= 1 ? 1u : 0u;
}
