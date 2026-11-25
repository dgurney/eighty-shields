// The players' constructors and their record's write, read and size.
//
// The record is one DataIO record of the block 0x1c to 0x15b7 and raw data
// after it, which the functions step through themselves.

#include "civ3/game/native/object_lifetimes.h"
#include "civ3/game/native/player.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"

namespace {
namespace source_literals {

CIV3_STRING(str_cult, "Cult");
CIV3_STRING(str_lead, "lead");

} // namespace source_literals
} // namespace

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_size);

namespace {

using civ3::Bytes;
using civ3::DataIO;
using civ3::Player;
using civ3::TripleList;
using civ3::TripleNode;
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
// The record's block, and before major 0x16 a shorter one. The oldest
// record's block (of minor 0) ends with 18 units by strategy, then two runs
// that the read copies itself: 18 units in production, and army_count to
// score_parts' last.
constexpr civ3::SavedRange<Player> block = CIV3_SAVED(Player, id, cities_lost);
constexpr civ3::SavedRange<Player> short_block = CIV3_SAVED(Player, id, contact_kind);
constexpr civ3::SavedRange<Player> oldest_block = CIV3_SAVED_TO(Player, id, units_by_strategy, 0x24);
constexpr civ3::SavedRange<Player> oldest_runs[2] = {
	CIV3_SAVED_TO(Player, units_in_production, units_in_production, 0x24),
	CIV3_SAVED(Player, army_count, score_parts[3]),
};
// The x87 compare's constants, float in the image.
constexpr float version_scale = 0.01f, version_threshold = 3.0f;

int32_t building_count(const Cpu& c) { return civ3::the_scenario(c).building_count(); }
int32_t unit_type_count(const Cpu& c) { return civ3::the_scenario(c).unit_type_count(); }
int32_t spaceship_part_count(const Cpu& c) { return civ3::the_scenario(c).rules().spaceship_part_count(); }
int32_t good_count(const Cpu& c) { return civ3::the_scenario(c).resource_count(); }

// The ring's index of the i'th item: C's remainder, negative for a negative
// sum, which indexes before the items as the original's does.
uint32_t ring_index(int32_t start, int32_t i) {
	const int32_t sum = static_cast<int32_t>(static_cast<uint32_t>(start) + static_cast<uint32_t>(i));
	return static_cast<uint32_t>(sum % 256);
}

// Deletes a list's nodes through their vtables and empties it, as the
// constructor does to lists it has just made empty, and the read.
void clear_list(Cpu& c, const TripleList& list) {
	for (TripleNode node = *list.head(); node;) {
		const TripleNode next = *node.next();
		node.delete_with(c, 1u);
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

// Writes the 32 lists' counts and items (three dwords per item).
void write_lists(const civ3::Array<TripleList, list_count>& lists, const Bytes& buffer, uint32_t& offset) {
	for (uint32_t k = 0; k < list_count; ++k) {
		const TripleList list = lists[k];
		const int32_t count = list.count();
		TripleNode node = *list.head();
		buffer.at<int32_t>(offset) = count;
		offset += 4;
		if (count <= 0) continue;
		uint32_t out = offset;
		offset += 12 * static_cast<uint32_t>(count);
		for (int32_t n = count; n; --n) {
			for (uint32_t field = 0; field < 3; ++field)
				buffer.at<int32_t>(out + field * 4) = node.item()[field];
			out += 12;
			node = *node.next();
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
void read_lists(Cpu& c, const civ3::Array<TripleList, list_count>& lists, const Bytes& buffer, uint32_t& offset) {
	for (uint32_t k = 0; k < list_count; ++k) {
		const int32_t count = buffer.at<int32_t>(offset);
		offset += 4;
		if (count <= 0) continue;
		uint32_t item = offset;
		offset += 12 * static_cast<uint32_t>(count);
		for (int32_t n = count; n; --n, item += 12)
			civ3::direct<civ3::triple_list::append>(c, lists[k], buffer.at<int32_t>(item),
			                                      buffer.at<int32_t>(item + 4), buffer.at<int32_t>(item + 8));
	}
}

} // namespace

// The class's constructor: the base's, and its vtable.
civ3::Player civ3::game::player_construct(rc::Cpu& c, const civ3::Player p) {
	civ3::direct<civ3::game::player_base_construct>(c, civ3::Player(c, p.addr));
	p.io().vtable() = CIV3_VTABLE(player_vtable).addr;
	return p;
}
CIV3_ADAPTER(player_construct, civ3::game::player_construct);

// The base's constructor: the DataIO, the three arrays of lists, the
// culture and the two espionages with their FOURCCs, the ring, the hash
// table, the vtable and FOURCC "LEAD", and the fields below, in the
// original's order. Most of the object it leaves as it is: the players are
// static, so zero.
civ3::Player civ3::game::player_base_construct(rc::Cpu& c, const civ3::Player p) {
	civ3::direct<civ3::engine::dataio_construct>(c, civ3::DataIO(c, p.addr));
	p.tech_acquired_pending() = 0;
	p.tech_acquired_first_source().bytes()[0] = 0;
	p.tech_acquired_second_source().bytes()[0] = 0;
	p.acquired_tech() = -1;
	const auto lists = [&](const civ3::Array<TripleList, list_count>& l) {
		civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, l.addr, sizeof(civ3::TripleListLayout), list_count,
		                                                        civ3::code_of<&civ3::triple_list::construct>().addr,
		                                                        civ3::code_of<&civ3::triple_list::destruct>().addr);
	};
	lists(p.lists());
	const civ3::Culture culture = p.culture();
	civ3::direct<civ3::engine::dataio_construct>(c, civ3::DataIO(c, culture.addr));
	culture.io().vtable() = CIV3_VTABLE(culture_vtable).addr;
	culture.level() = 0;
	culture.total() = 0;
	culture.per_turn() = 0;
	culture.owner() = -1;
	culture.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cult.get()), true);
	culture.io().set_block(c, culture, CIV3_SAVED(civ3::Culture, level, owner));
	constexpr uint32_t kind_vtables[2] = {CIV3_VTABLE(espionage_vtable_1).addr, CIV3_VTABLE(espionage_vtable_2).addr};
	for (uint32_t k = 0; k < 2; ++k) {
		const civ3::Espionage e = p.espionage()[k];
		civ3::direct<civ3::game::espionage_construct>(c, e, static_cast<int32_t>(k + 1));
		e.io().vtable() = kind_vtables[k];
	}
	const civ3::Ring ring = p.research_goals();
	ring.vtable() = CIV3_VTABLE(ring_vtable).addr;
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	lists(p.hotseat_offers());
	lists(p.lists_1ed0());
	const civ3::PlayerHash hash = p.hash();
	hash.count() = 0;
	hash.bucket_count() = 0;
	hash.buckets() = 0;
	hash.vtable() = CIV3_VTABLE(player_hash_vtable).addr;
	hash.mask() = 0x1f;
	p.io().vtable() = CIV3_VTABLE(player_base_vtable).addr;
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
	return p;
}
CIV3_ADAPTER(player_base_construct, civ3::game::player_base_construct);

// The record's bytes: the DataIO's record and what follows it.
uint32_t civ3::game::player_record_size(rc::Cpu& c, const civ3::Player p) {
	p.io().set_block(c, p, block);
	uint32_t total = civ3::direct<civ3::engine::dataio_record_size>(c, civ3::DataIO(c, p.addr));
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
	for (const DataIO io : {p.culture().io(), p.espionage()[0].io(), p.espionage()[1].io()})
		total += io.record_size(c);
	const int32_t ring_count = p.research_goals().count();
	total += 4;
	if (ring_count > 0) total += 4 * static_cast<uint32_t>(ring_count);
	total = lists_size(p.hotseat_offers(), total);
	total = lists_size(p.lists_1ed0(), total);
	return total + 9 * 4;
}
CIV3_ADAPTER(player_record_size, civ3::game::player_record_size);

// write(bytes): the record of the block, with the record's version, then
// the rest. Returns the bytes written, or 0 if a record fails.
uint32_t civ3::game::player_write(rc::Cpu& c, const civ3::Player p, gaddr<void> bytes) {
	const Bytes buffer(c, bytes);
	p.record_version() = Player::current_record_version;
	p.io().set_block(c, p, block);
	uint32_t offset = civ3::direct<civ3::engine::dataio_write>(c, civ3::DataIO(c, p.addr), bytes.addr);
	if (!offset) return 0;
	write_lists(p.lists(), buffer, offset);
	const auto copy = [&](uint32_t from, uint32_t n) {
		if (!from) return;
		(buffer + offset).copy_forward(c, Bytes(c, from), n);
		offset += n;
	};
	const auto copy_landmass = [&](uint32_t from) {
		if (!from) return;
		(buffer + offset).copy_dwords_forward(c, Bytes(c, from), static_cast<uint32_t>(p.landmass_count().get()));
		offset += 4 * static_cast<uint32_t>(p.landmass_count().get());
	};
	if (p.arrays_allocated()) {
		copy(p.building_counts().get(), 2 * static_cast<uint32_t>(building_count(c)));
		copy(p.improvements_ordered().get(), 2 * static_cast<uint32_t>(building_count(c)));
		copy(p.improvement_weights().get(), 2 * static_cast<uint32_t>(building_count(c)));
		if (const uint32_t a = p.small_wonder_cities().get()) {
			const uint32_t n = static_cast<uint32_t>(building_count(c));
			(buffer + offset).copy_dwords_forward(c, Bytes(c, a), n);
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
	for (const DataIO io : {p.culture().io(), p.espionage()[0].io(), p.espionage()[1].io()}) {
		const uint32_t n = io.write(c, (buffer + offset).ptr());
		if (!n) return 0;
		offset += n;
	}
	const civ3::Ring ring = p.research_goals();
	const int32_t ring_count = ring.count();
	if (ring_count) {
		buffer.at<uint32_t>(offset) = static_cast<uint32_t>(ring_count);
		offset += 4;
		for (int32_t i = 0; i < ring_count; ++i) {
			buffer.at<uint32_t>(offset) = ring.items()[ring_index(ring.start(), i)];
			offset += 4;
		}
	} else {
		buffer.at<uint32_t>(offset) = 0;
		offset += 4;
	}
	write_lists(p.hotseat_offers(), buffer, offset);
	write_lists(p.lists_1ed0(), buffer, offset);
	for (uint32_t k = 0; k < 4; ++k, offset += 4) buffer.at<uint32_t>(offset) = static_cast<uint32_t>(p.unknown_15b8()[k].get());
	for (const uint32_t v : {static_cast<uint32_t>(p.capital_loss_turns().get()),
	                         static_cast<uint32_t>(p.capital_taker().get()), p.age_flags().get(), static_cast<uint32_t>(p.science_age_end().get()),
	                         static_cast<uint32_t>(p.next_scientific_leader().get())}) {
		buffer.at<uint32_t>(offset) = v;
		offset += 4;
	}
	return offset;
}
CIV3_ADAPTER(player_write, civ3::game::player_write);

// read(bytes): the block's record of the save's format, the lists, the
// arrays (allocated again), the landmasses' arrays (allocated again, -1 and
// 0, then read), the three records, the ring, the other lists from the
// formats that have them and the dwords of the record's version. Returns the
// bytes read, or 0 if a record fails.
uint32_t civ3::game::player_read(rc::Cpu& c, const civ3::Player p, gaddr<void> bytes) {
	const Bytes buffer(c, bytes);
	p.record_version() = 0;
	uint32_t offset;
	if (civ3::save_minor(c) == 0) {
		p.io().set_block(c, p, oldest_block);
		if (!civ3::direct<civ3::engine::dataio_read>(c, civ3::DataIO(c, p.addr), bytes.addr)) return 0;
		offset = civ3::direct<civ3::engine::dataio_record_size>(c, civ3::DataIO(c, p.addr));
		// The two runs, which the original copies by the block's size.
		for (const civ3::SavedRange<Player>& run : oldest_runs) {
			p.io().set_block(c, p, run);
			civ3::copy_saved(c, p, run, (buffer + offset).ptr().addr, civ3::direct<civ3::engine::dataio_size>(c,
				civ3::DataIO(c, p.addr)));
			offset += civ3::direct<civ3::engine::dataio_size>(c, civ3::DataIO(c, p.addr));
		}
	} else {
		p.io().set_block(c, p, civ3::save_major(c) < first_major_with_full_block ? short_block : block);
		offset = civ3::direct<civ3::engine::dataio_read>(c, civ3::DataIO(c, p.addr), bytes.addr);
		if (!offset) return 0;
	}
	for (uint32_t k = 0; k < list_count; ++k) clear_list(c, p.lists()[k]);
	read_lists(c, p.lists(), buffer, offset);
	const auto copy = [&](uint32_t to, uint32_t n) {
		if (!to) return;
		Bytes(c, to).copy_forward(c, buffer + offset, n);
		offset += n;
	};
	if (p.arrays_allocated()) {
		direct<players::free_arrays>(c, p);
		direct<players::allocate_arrays>(c, p);
		direct<players::clear_arrays>(c, p);
		if (building_count(c)) {
			copy(p.building_counts().get(), 2 * static_cast<uint32_t>(building_count(c)));
			copy(p.improvements_ordered().get(), 2 * static_cast<uint32_t>(building_count(c)));
			copy(p.improvement_weights().get(), 2 * static_cast<uint32_t>(building_count(c)));
			if (const uint32_t a = p.small_wonder_cities().get()) {
				Bytes(c, a).copy_dwords_forward(c, buffer + offset, static_cast<uint32_t>(building_count(c)));
				offset += 4 * static_cast<uint32_t>(building_count(c));
			}
			copy(p.small_wonders_announced().get(), static_cast<uint32_t>(building_count(c)));
		}
		int32_t units;
		if (civ3::save_major(c) >= first_major_with_minor) {
			units = unit_type_count(c);
		} else {
			// Minor (zero-extended) times 0.01f plus major (signed), compared with 3.0f.
			const uint32_t major = the_scenario(c).version().major();
			const uint32_t minor = the_scenario(c).version().minor();
			const double version = static_cast<double>(minor) * static_cast<double>(version_scale) +
			                       static_cast<double>(static_cast<int32_t>(major));
			units = version < static_cast<double>(version_threshold)
			            ? unit_type_count(c)
			            : the_scenario(c).base_unit_type_count();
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
	civ3::direct<civ3::players::free_landmass_arrays>(c, civ3::Player(c, p.addr));
	p.landmass_count() = landmasses;
	if (landmasses) {
		const uint32_t size = 4 * static_cast<uint32_t>(landmasses);
		for (const civ3::Ptr<civ3::Field<int32_t>>& array :
		     {p.unknown_1600(), p.unknown_1604(), p.unknown_1608(), p.unknown_160c(), p.cities_on_landmass()})
			array.set(civ3::direct<civ3::crt::operator_new>(c, size).addr);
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
		const auto read_array = [&](uint32_t a) {
			if (!a) return;
			Bytes(c, a).copy_dwords_forward(c, buffer + offset, count);
			count = static_cast<uint32_t>(p.landmass_count().get());
			offset += 4 * count;
		};
		read_array(p.unknown_1600().get());
		read_array(p.unknown_1604().get());
		read_array(p.unknown_1608().get());
		if (civ3::save_major(c) >= first_major_with_160c) read_array(p.unknown_160c().get());
		read_array(p.cities_on_landmass().get());
	}
	for (const DataIO io : {p.culture().io(), p.espionage()[0].io(), p.espionage()[1].io()}) {
		const uint32_t n = io.read(c, (buffer + offset).ptr());
		if (!n) return 0;
		offset += n;
	}
	const civ3::Ring ring = p.research_goals();
	if (ring.count()) {
		ring.start() = 0;
		ring.count() = 0;
		ring.changed() = 1;
	}
	uint32_t items = buffer.at<uint32_t>(offset);
	offset += 4;
	if (items) {
		do {
			const uint32_t item = buffer.at<uint32_t>(offset);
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
	if (civ3::save_minor(c) >= first_minor_with_hotseat_offers) read_lists(c, p.hotseat_offers(), buffer, offset);
	if (civ3::save_minor(c) >= first_minor_with_lists_1ed0) read_lists(c, p.lists_1ed0(), buffer, offset);
	const int32_t version = p.record_version();
	const auto field = [&](civ3::Field<int32_t> f) {
		f = buffer.at<int32_t>(offset);
		offset += 4;
	};
	if (version >= 1)
		for (uint32_t k = 0; k < 4; ++k) field(p.unknown_15b8()[k]);
	if (version >= 2) {
		field(p.capital_loss_turns());
		field(p.capital_taker());
	}
	if (version >= 3) {
		p.age_flags() = buffer.at<uint32_t>(offset);
		offset += 4;
		field(p.science_age_end());
	}
	if (version >= 4) field(p.next_scientific_leader());
	return offset;
}
CIV3_ADAPTER(player_read, civ3::game::player_read);

// Scalar deleting destructor of a Ring (0x0047a960).
civ3::Ring civ3::rings::delete_with(rc::Cpu& c, Ring ring, uint32_t flags) {
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	ring.vtable() = CIV3_VTABLE(ring_vtable).addr;
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(ring.addr));
	return ring;
}

CIV3_ADAPTER(ring_delete, civ3::rings::delete_with);

// Sets one relation entry toward `other` (0x0047a850).
void civ3::players::set_relation(rc::Cpu&, Player self, uint32_t other, uint32_t kind, int32_t value) {
	self.relations()[other][kind] = value;
}

CIV3_ADAPTER(player_set_relation, civ3::players::set_relation);

// Whether this player is present in the game's active player mask (0x00495f80).
bool civ3::players::in_game(rc::Cpu& c, Player self) {
	const uint32_t id = static_cast<uint32_t>(self.id().get()) & 31u;
	return (the_game(c).player_bits() & (1u << id)) != 0;
}

CIV3_ADAPTER(player_in_game, civ3::players::in_game);
