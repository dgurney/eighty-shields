// Player constructors and LEAD record serialization.

#include "civ3/engine/saved_fields.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/engine/dataio.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"

namespace {
namespace source_literals {

CIV3_STRING(str_cult, "Cult");
CIV3_STRING(str_lead, "lead");

} // namespace source_literals
} // namespace

namespace {
using civ3::DataIO;
using civ3::Player;
using civ3::TripleList;
using civ3::TripleNode;
constexpr uint32_t list_count = 32;

// Save format thresholds that alter the LEAD record layout.
constexpr int32_t first_major_with_minor = 0x11;
constexpr int32_t first_major_with_full_block = 0x16;
constexpr int32_t first_major_with_160c = 0xf;
constexpr int32_t first_minor_with_hotseat_offers = 3;
constexpr int32_t first_minor_with_lists_1ed0 = 6;

// Full block, pre-major-0x16 block, and minor-0 block (18 strategies + two raw runs).
constexpr civ3::SavedRange<Player> block = CIV3_SAVED(Player, id, cities_lost);
constexpr civ3::SavedRange<Player> short_block = CIV3_SAVED(Player, id, contact_kind);
constexpr civ3::SavedRange<Player> oldest_block = CIV3_SAVED_TO(Player, id, units_by_strategy, 0x24);
constexpr civ3::SavedRange<Player> oldest_runs[2] = {
	CIV3_SAVED_TO(Player, units_in_production, units_in_production, 0x24),
	CIV3_SAVED(Player, army_count, score_parts[3]),
};
constexpr float version_scale = 0.01f, version_threshold = 3.0f;

int32_t unit_type_count() { return civ3::the_scenario().unit_type_count(); }
int32_t spaceship_part_count() { return civ3::the_scenario().rules().spaceship_part_count(); }
int32_t good_count() { return civ3::the_scenario().resource_count(); }

// Signed remainder matches original indexing when sum is negative.
uint32_t ring_index(int32_t start, int32_t i) {
	const int32_t sum = static_cast<int32_t>(static_cast<uint32_t>(start) + static_cast<uint32_t>(i));
	return static_cast<uint32_t>(sum % 256);
}

void clear_list(const TripleList& list) {
	for (TripleNode node = *list.head(); node;) {
		const TripleNode next = *node.next();
		node.delete_with(1u);
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

// A list item in the record: its three values.
struct TripleRecord {
	int32_t values[3];
};
static_assert(sizeof(TripleRecord) == 12);

void write_lists(const civ3::Array<TripleList, list_count>& lists, uint8_t* buffer, uint32_t& offset) {
	for (uint32_t k = 0; k < list_count; ++k) {
		const TripleList list = lists[k];
		const int32_t count = list.count();
		TripleNode node = *list.head();
		civ3::store(buffer + offset, count);
		offset += 4;
		if (count <= 0) continue;
		uint32_t out = offset;
		offset += 12 * static_cast<uint32_t>(count);
		for (int32_t n = count; n; --n) {
			civ3::store(buffer + out, TripleRecord{{node.item()[0], node.item()[1], node.item()[2]}});
			out += 12;
			node = *node.next();
		}
	}
}

// Uses unsigned count != 0, unlike write_lists which checks count > 0.
uint32_t lists_size(const civ3::Array<TripleList, list_count>& lists, uint32_t total) {
	for (uint32_t k = 0; k < list_count; ++k) {
		const uint32_t count = static_cast<uint32_t>(lists[k].count().get());
		total += 4;
		if (count) total += 12 * count;
	}
	return total;
}

void read_lists(const civ3::Array<TripleList, list_count>& lists, const uint8_t* buffer, uint32_t& offset) {
	for (uint32_t k = 0; k < list_count; ++k) {
		const int32_t count = civ3::load<int32_t>(buffer + offset);
		offset += 4;
		if (count <= 0) continue;
		uint32_t item = offset;
		offset += 12 * static_cast<uint32_t>(count);
		for (int32_t n = count; n; --n, item += 12) {
			const TripleRecord r = civ3::load<TripleRecord>(buffer + item);
			civ3::triple_list::append(lists[k], r.values[0], r.values[1], r.values[2]);
		}
	}
}

} // namespace

civ3::Player civ3::game::player_construct(const civ3::Player p) {
	civ3::game::player_base_construct(p);
	p.io().vtable() = CIV3_VTABLE(player_vtable);
	return p;
}

// Players live in a static array, so untouched fields remain zero.
civ3::Player civ3::game::player_base_construct(const civ3::Player p) {
	civ3::engine::dataio_construct(p.as<civ3::DataIO>());
	p.tech_acquired_pending() = 0;
	p.tech_acquired_first_source()[0] = 0;
	p.tech_acquired_second_source()[0] = 0;
	p.acquired_tech() = -1;
	const auto lists = [&](const civ3::Array<TripleList, list_count>& l) {
		civ3::crt::eh_vector_constructor_iterator(l.ptr(), sizeof(civ3::TripleListLayout), list_count, civ3::code_of<&civ3::triple_list::construct>(), civ3::code_of<&civ3::triple_list::destruct>());
	};
	lists(p.lists());
	const civ3::Culture culture = p.culture();
	civ3::engine::dataio_construct(culture.as<civ3::DataIO>());
	culture.io().vtable() = CIV3_VTABLE(culture_vtable);
	culture.level() = 0;
	culture.total() = 0;
	culture.per_turn() = 0;
	culture.owner() = -1;
	culture.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cult.get()), true);
	culture.io().set_block(culture, civ3::culture_block);
	const civ3::Vtable kind_vtables[2] = {CIV3_VTABLE(espionage_vtable_1), CIV3_VTABLE(espionage_vtable_2)};
	for (uint32_t k = 0; k < 2; ++k) {
		const civ3::Espionage e = p.espionage()[k];
		civ3::game::espionage_construct(e, static_cast<int32_t>(k + 1));
		e.io().vtable() = kind_vtables[k];
	}
	const civ3::Ring ring = p.research_goals();
	ring.vtable() = CIV3_VTABLE(ring_vtable);
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	lists(p.hotseat_offers());
	lists(p.lists_1ed0());
	const civ3::PlayerHash hash = p.hash();
	hash.count() = 0;
	hash.bucket_count() = 0;
	hash.buckets() = 0;
	hash.vtable() = CIV3_VTABLE(player_hash_vtable);
	hash.mask() = 0x1f;
	p.io().vtable() = CIV3_VTABLE(player_base_vtable);
	p.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_lead.get()), true);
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
	p.repeat_unit_production() = 0;
	p.password()[0] = 0;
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
		clear_list(p.hotseat_offers()[k]);
		clear_list(p.lists_1ed0()[k]);
		p.hotseat_accepted()[k] = 0;
	}
	return p;
}

uint32_t civ3::game::player_record_size(const civ3::Player p) {
	p.io().set_block(p, block);
	uint32_t total = civ3::engine::dataio_record_size(p.as<civ3::DataIO>());
	total = lists_size(p.lists(), total);
	if (p.arrays_allocated()) {
		if (const uint32_t n = static_cast<uint32_t>(civ3::the_scenario().building_count().get())) {
			if (p.building_counts()) total += 2 * n;
			if (p.improvements_ordered()) total += 2 * n;
			if (p.improvement_weights()) total += 2 * n;
			if (p.small_wonder_cities()) total += 4 * n;
			if (p.small_wonders_announced()) total += n;
		}
		if (const uint32_t n = static_cast<uint32_t>(unit_type_count())) {
			if (p.unit_type_counts()) total += 2 * n;
			if (p.units_ordered()) total += 2 * n;
			if (p.unit_weights()) total += 2 * n;
		}
		if (const uint32_t n = static_cast<uint32_t>(spaceship_part_count()); n && p.spaceship_parts()) total += 2 * n;
		if (const uint32_t n = static_cast<uint32_t>(good_count())) {
			if (p.unknown_1614()) total += 0x60 * n;
			if (p.spare_resources()) total += n;
		}
	}
	if (const uint32_t n = static_cast<uint32_t>(p.landmass_count().get())) {
		if (p.unknown_1600()) total += 4 * n;
		if (p.unknown_1604()) total += 4 * n;
		if (p.unknown_1608()) total += 4 * n;
		if (civ3::save_major() >= first_major_with_160c && p.unknown_160c()) total += 4 * n;
		if (p.cities_on_landmass()) total += 4 * n;
	}
	for (const DataIO io : {p.culture().io(), p.espionage()[0].io(), p.espionage()[1].io()})
		total += io.record_size();
	const int32_t ring_count = p.research_goals().count();
	total += 4;
	if (ring_count > 0) total += 4 * static_cast<uint32_t>(ring_count);
	total = lists_size(p.hotseat_offers(), total);
	total = lists_size(p.lists_1ed0(), total);
	return total + 9 * 4;
}

uint32_t civ3::game::player_write(const civ3::Player p, gaddr<void> bytes) {
	uint8_t* const buffer = civ3::raw_bytes(bytes);
	p.record_version() = Player::current_record_version;
	uint32_t offset = civ3::write_saved_record(p.io(), p, block, buffer);
	if (!offset) return 0;
	write_lists(p.lists(), buffer, offset);
	const auto copy = [&](gaddr<const void> from, uint32_t n) {
		if (!from) return;
		civ3::copy_forward(buffer + offset, civ3::raw_bytes(from), n);
		offset += n;
	};
	const auto copy_landmass = [&](gaddr<int32_t> from) {
		if (!from) return;
		civ3::copy_dwords_forward(buffer + offset, civ3::raw_bytes(from), static_cast<uint32_t>(p.landmass_count().get()));
		offset += 4 * static_cast<uint32_t>(p.landmass_count().get());
	};
	if (p.arrays_allocated()) {
		copy(p.building_counts().get(), 2 * static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
		copy(p.improvements_ordered().get(), 2 * static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
		copy(p.improvement_weights().get(), 2 * static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
		if (const gaddr<int32_t> a = p.small_wonder_cities().get()) {
			const uint32_t n = static_cast<uint32_t>(civ3::the_scenario().building_count().get());
			civ3::copy_dwords_forward(buffer + offset, civ3::raw_bytes(a), n);
			offset += 4 * n;
		}
		copy(p.small_wonders_announced().get(), static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
		if (p.arrays_allocated()) {
			copy(p.unit_type_counts().get(), 2 * static_cast<uint32_t>(unit_type_count()));
			copy(p.units_ordered().get(), 2 * static_cast<uint32_t>(unit_type_count()));
			copy(p.unit_weights().get(), 2 * static_cast<uint32_t>(unit_type_count()));
			if (p.arrays_allocated()) {
				copy(p.spaceship_parts().get(), 2 * static_cast<uint32_t>(spaceship_part_count()));
				if (p.arrays_allocated()) {
					copy(p.unknown_1614().get(), 0x60 * static_cast<uint32_t>(good_count()));
					copy(p.spare_resources().get(), static_cast<uint32_t>(good_count()));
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
	for (const DataIO io : {p.culture().io(), p.espionage()[0].io(), p.espionage()[1].io()}) {
		const uint32_t n = io.write(bytes + static_cast<int32_t>(offset));
		if (!n) return 0;
		offset += n;
	}
	const civ3::Ring ring = p.research_goals();
	const int32_t ring_count = ring.count();
	if (ring_count) {
		civ3::store(buffer + offset, static_cast<uint32_t>(ring_count));
		offset += 4;
		for (int32_t i = 0; i < ring_count; ++i) {
			civ3::store(buffer + offset, static_cast<uint32_t>(ring.items()[ring_index(ring.start(), i)]));
			offset += 4;
		}
	} else {
		civ3::store(buffer + offset, uint32_t{0});
		offset += 4;
	}
	write_lists(p.hotseat_offers(), buffer, offset);
	write_lists(p.lists_1ed0(), buffer, offset);
	for (uint32_t k = 0; k < 4; ++k, offset += 4) civ3::store(buffer + offset, static_cast<uint32_t>(p.unknown_15b8()[k].get()));
	for (const uint32_t v : {static_cast<uint32_t>(p.capital_loss_turns().get()),
	                         static_cast<uint32_t>(p.capital_taker().get()), p.age_flags().get(), static_cast<uint32_t>(p.science_age_end().get()),
	                         static_cast<uint32_t>(p.next_scientific_leader().get())}) {
		civ3::store(buffer + offset, v);
		offset += 4;
	}
	return offset;
}

uint32_t civ3::game::player_read(const civ3::Player p, gaddr<void> bytes) {
	const uint8_t* const buffer = civ3::raw_bytes(bytes);
	p.record_version() = 0;
	uint32_t offset;
	if (civ3::save_minor() == 0) {
		if (!civ3::read_saved_record(p.io(), p, oldest_block, buffer)) return 0;
		offset = civ3::engine::dataio_record_size(p.as<civ3::DataIO>());
		for (const civ3::SavedRange<Player>& run : oldest_runs) {
			p.io().set_block(p, run);
			civ3::copy_saved(p, run, buffer + offset, civ3::engine::dataio_size(p.as<civ3::DataIO>()));
			offset += civ3::engine::dataio_size(p.as<civ3::DataIO>());
		}
	} else {
		const auto& range = civ3::save_major() < first_major_with_full_block ? short_block : block;
		offset = civ3::read_saved_record(p.io(), p, range, buffer);
		if (!offset) return 0;
	}
	for (uint32_t k = 0; k < list_count; ++k) clear_list(p.lists()[k]);
	read_lists(p.lists(), buffer, offset);
	const auto copy = [&](gaddr<void> to, uint32_t n) {
		if (!to) return;
		civ3::copy_forward(civ3::raw_bytes(to), buffer + offset, n);
		offset += n;
	};
	if (p.arrays_allocated()) {
		players::free_arrays(p);
		players::allocate_arrays(p);
		players::clear_arrays(p);
		if (civ3::the_scenario().building_count().get()) {
			copy(p.building_counts().get(), 2 * static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
			copy(p.improvements_ordered().get(), 2 * static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
			copy(p.improvement_weights().get(), 2 * static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
			if (const gaddr<int32_t> a = p.small_wonder_cities().get()) {
				civ3::copy_dwords_forward(civ3::raw_bytes(a), buffer + offset, static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
				offset += 4 * static_cast<uint32_t>(civ3::the_scenario().building_count().get());
			}
			copy(p.small_wonders_announced().get(), static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
		}
		int32_t units;
		if (civ3::save_major() >= first_major_with_minor) {
			units = unit_type_count();
		} else {
			// Match original float-promoted scenario version check (< 3.0f).
			const uint32_t major = the_scenario().version().major();
			const uint32_t minor = the_scenario().version().minor();
			const double version = static_cast<double>(minor) * static_cast<double>(version_scale) +
			                       static_cast<double>(static_cast<int32_t>(major));
			units = version < static_cast<double>(version_threshold)
			            ? unit_type_count()
			            : the_scenario().base_unit_type_count();
		}
		if (units) {
			const uint32_t n = 2 * static_cast<uint32_t>(units);
			copy(p.unit_type_counts().get(), n);
			copy(p.units_ordered().get(), n);
			copy(p.unit_weights().get(), n);
		}
		if (spaceship_part_count()) copy(p.spaceship_parts().get(), 2 * static_cast<uint32_t>(spaceship_part_count()));
		if (good_count()) {
			copy(p.unknown_1614().get(), 0x60 * static_cast<uint32_t>(good_count()));
			copy(p.spare_resources().get(), static_cast<uint32_t>(good_count()));
		}
	}
	const int32_t landmasses = p.landmass_count();
	civ3::players::free_landmass_arrays(p);
	p.landmass_count() = landmasses;
	if (landmasses) {
		const uint32_t size = 4 * static_cast<uint32_t>(landmasses);
		for (const civ3::Ptr<civ3::Field<int32_t>>& array :
		     {p.unknown_1600(), p.unknown_1604(), p.unknown_1608(), p.unknown_160c(), p.cities_on_landmass()})
			array.set(civ3::crt::operator_new(size).as<int32_t>());
	}
	for (int32_t i = 0; i < landmasses; ++i) {
		const uint32_t index = static_cast<uint32_t>(i);
		p.unknown_1600()[index] = 0;
		p.unknown_1608()[index] = -1;
		p.unknown_160c()[index] = -1;
		p.cities_on_landmass()[index] = 0;
		p.unknown_1604()[index] = 0;
	}
	if (const int32_t n = p.landmass_count(); n) {
		uint32_t count = static_cast<uint32_t>(n);
		const auto read_array = [&](gaddr<int32_t> a) {
			if (!a) return;
			civ3::copy_dwords_forward(civ3::raw_bytes(a), buffer + offset, count);
			count = static_cast<uint32_t>(p.landmass_count().get());
			offset += 4 * count;
		};
		read_array(p.unknown_1600().get());
		read_array(p.unknown_1604().get());
		read_array(p.unknown_1608().get());
		if (civ3::save_major() >= first_major_with_160c) read_array(p.unknown_160c().get());
		read_array(p.cities_on_landmass().get());
	}
	for (const DataIO io : {p.culture().io(), p.espionage()[0].io(), p.espionage()[1].io()}) {
		const uint32_t n = io.read(bytes + static_cast<int32_t>(offset));
		if (!n) return 0;
		offset += n;
	}
	const civ3::Ring ring = p.research_goals();
	if (ring.count()) {
		ring.start() = 0;
		ring.count() = 0;
		ring.changed() = 1;
	}
	uint32_t items = civ3::load<uint32_t>(buffer + offset);
	offset += 4;
	if (items) {
		do {
			const uint32_t item = civ3::load<uint32_t>(buffer + offset);
			const uint32_t index = ring_index(ring.start(), ring.count());
			offset += 4;
			ring.items()[index] = static_cast<int32_t>(item);
			ring.count() = ring.count() + 1;
			ring.changed() = 1;
		} while (--items);
	}
	for (uint32_t k = 0; k < list_count; ++k) {
		clear_list(p.hotseat_offers()[k]);
		clear_list(p.lists_1ed0()[k]);
	}
	if (civ3::save_minor() >= first_minor_with_hotseat_offers) read_lists(p.hotseat_offers(), buffer, offset);
	if (civ3::save_minor() >= first_minor_with_lists_1ed0) read_lists(p.lists_1ed0(), buffer, offset);
	const int32_t version = p.record_version();
	const auto field = [&](civ3::Field<int32_t> f) {
		f = civ3::load<int32_t>(buffer + offset);
		offset += 4;
	};
	if (version >= 1)
		for (uint32_t k = 0; k < 4; ++k) field(p.unknown_15b8()[k]);
	if (version >= 2) {
		field(p.capital_loss_turns());
		field(p.capital_taker());
	}
	if (version >= 3) {
		p.age_flags() = civ3::load<uint32_t>(buffer + offset);
		offset += 4;
		field(p.science_age_end());
	}
	if (version >= 4) field(p.next_scientific_leader());
	return offset;
}

// 0x0047a960
civ3::Ring civ3::rings::delete_with(Ring ring, uint32_t flags) {
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	ring.vtable() = CIV3_VTABLE(ring_vtable);
	if (flags & 1) crt::operator_delete(ring.ptr());
	return ring;
}

// 0x0047a850
void civ3::players::set_relation(Player self, uint32_t other, uint32_t kind, int32_t value) {
	self.relations()[other][kind] = value;
}

// 0x00495f80
bool civ3::players::in_game(Player self) {
	const uint32_t id = static_cast<uint32_t>(self.id().get()) & 31u;
	return (the_game().player_bits() & (1u << id)) != 0;
}

uint32_t civ3::players::is_human(Player self) {
	const uint32_t id = static_cast<uint32_t>(self.id());
	return (civ3::the_game().human_players() & (1u << (id & 31))) != 0 ? 1u : 0u;
}
