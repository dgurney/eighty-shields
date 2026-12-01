// A walked pointer identifies the original field and element within its object.
// The save and dump oracle uses 32-bit pointers, including in nested arrays.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace civ3::state::original {

template <class T> struct Layout;
template <class T> struct Embedded { using type = T; };

template <class T> constexpr size_t size() {
	using E = typename Embedded<T>::type;
	if constexpr (std::is_array_v<T>) return std::extent_v<T> * size<std::remove_extent_t<T>>();
	else if constexpr (!std::is_same_v<T, E>) return size<E>();
	else if constexpr (requires { Layout<T>::size; }) return Layout<T>::size;
	else if constexpr (std::is_pointer_v<T> || std::is_same_v<T, Vtable> || requires { T::is_word; }) return 4;
	else return sizeof(T);
}
template <class T> uint32_t offset(size_t native);

struct Member {
	size_t begin;
	uint32_t original;
	uint32_t (*translate)(size_t);
};
template <class T> uint32_t offset(size_t native) {
	using E = typename Embedded<T>::type;
	if (!native) return 0;
	if constexpr (std::is_array_v<T>) {
		using Item = std::remove_extent_t<T>;
		return static_cast<uint32_t>((native / sizeof(Item)) * size<Item>()) + offset<Item>(native % sizeof(Item));
	} else if constexpr (!std::is_same_v<E, T>) {
		return offset<E>(native);
	} else if constexpr (requires { Layout<T>::members; }) {
		const auto& members = Layout<T>::members;
		const auto next = std::upper_bound(std::begin(members), std::end(members), native,
			[](size_t byte, const Member& field) { return byte < field.begin; });
		if (next != std::begin(members)) {
			const auto& field = *std::prev(next);
			return field.original + field.translate(native - field.begin);
		}
	}
	return static_cast<uint32_t>(native);
}

#define MEMBER(name, position) {offsetof(L, name), position, &offset<decltype(L::name)>}

template <> struct Layout<DataIO> {
	using L = DataIO;
	static constexpr size_t size = 0x1c;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(last_error, 0x4), MEMBER(fourcc, 0x8),
		MEMBER(size, 0xc), MEMBER(reserved, 0x10), MEMBER(block_begin, 0x14),
		MEMBER(block_end, 0x18),
	};
};

template <> struct Layout<Tile> {
	using L = Tile;
	static constexpr size_t size = 0xdc;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(rivers, 0x4), MEMBER(territory, 0x5),
		MEMBER(unknown_06, 0x6), MEMBER(resource, 0x8), MEMBER(unit, 0xc),
		MEMBER(art, 0x10), MEMBER(old_flags, 0x14), MEMBER(barbarian_tribe, 0x18),
		MEMBER(city, 0x1a), MEMBER(building, 0x1c), MEMBER(landmass, 0x1e),
		MEMBER(version, 0x20), MEMBER(unknown_21, 0x21), MEMBER(victory_location, 0x22),
		MEMBER(unknown_24, 0x24), MEMBER(flags, 0x28), MEMBER(unknown_34, 0x34),
		MEMBER(shake, 0x38), {sizeof(TileBase), 0x3c, &offset<TileIO>}, MEMBER(explored, 0x58),
		MEMBER(visible, 0x5c), MEMBER(sight_mask, 0x68), MEMBER(city_area, 0x6c),
		MEMBER(connected_city, 0x6e), MEMBER(seen_overlays, 0xae), MEMBER(visible_by_recon, 0xd0),
		MEMBER(radar_cover, 0xd4), MEMBER(effect, 0xd8),
	};
};

template <> struct Layout<biq::IntVector> {
	using L = biq::IntVector;
	static constexpr size_t size = 0x10;
	static constexpr Member members[]{
		MEMBER(allocator, 0x0), MEMBER(first, 0x4), MEMBER(last, 0x8),
		MEMBER(end, 0xc),
	};
};

template <> struct Layout<UnitEscorters> {
	using L = UnitEscorters;
	static constexpr size_t size = 0x34;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(unknown_1c, 0x1c), MEMBER(count, 0x20),
		MEMBER(ids, 0x24),
	};
};

template <> struct Layout<FlcPlayer> {
	using L = FlcPlayer;
	static constexpr size_t size = 0x44;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(flc, 0x4), MEMBER(sprite, 0x8),
		MEMBER(cache, 0x34), MEMBER(chunk, 0x38), MEMBER(frame, 0x3c),
		MEMBER(direction, 0x40),
	};
};

template <> struct Layout<DwordList> {
	using L = DwordList;
	static constexpr size_t size = 0x10;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(array, 0x4), MEMBER(capacity, 0x8), MEMBER(count, 0xc),
	};
};
// Each kind of list has the list's layout.
template <> struct Embedded<AnimationList> { using type = DwordList; };
template <> struct Embedded<UnitArtFlcs> { using type = DwordList; };
template <> struct Embedded<UnitArtSounds> { using type = DwordList; };
template <> struct Embedded<UnitArtLengths> { using type = DwordList; };
template <> struct Embedded<UnitArtCounts> { using type = DwordList; };

template <> struct Layout<Animation> {
	using L = Animation;
	static constexpr size_t size = 0x188;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(direction, 0x8),
		MEMBER(queued_kind, 0xc), MEMBER(tile_x, 0x10), MEMBER(tile_y, 0x14),
		MEMBER(x, 0x18), MEMBER(y, 0x1c), MEMBER(playing_direction, 0x20),
		MEMBER(kind, 0x24), MEMBER(to_x, 0x28), MEMBER(to_y, 0x2c),
		MEMBER(unknown_2c, 0x30), MEMBER(base_unknown_34, 0x34), MEMBER(base_unknown_38, 0x38),
		MEMBER(base_unknown_3c, 0x3c), MEMBER(base_unknown_40, 0x40), MEMBER(list, 0x44),
		MEMBER(unknown_54, 0x54), MEMBER(player, 0x58), MEMBER(player2, 0x9c),
		MEMBER(unknown_e0, 0xe0), MEMBER(info, 0xe4), MEMBER(sound_id, 0xe8),
		MEMBER(pending, 0xec), MEMBER(frame_time, 0xf0), MEMBER(move_x, 0xf4),
		MEMBER(move_y, 0xf8), MEMBER(frame, 0xfc), MEMBER(frame_length, 0x100),
		MEMBER(speed, 0x104), MEMBER(rest_kind, 0x108), MEMBER(unknown_10c, 0x10c),
		MEMBER(holds_last_frame, 0x110), MEMBER(holds_art, 0x111), MEMBER(last_kind, 0x114),
		MEMBER(next_kind, 0x118), MEMBER(last_direction, 0x11c), MEMBER(next_direction, 0x120),
		MEMBER(unknown_124, 0x124), MEMBER(restarted, 0x125), MEMBER(started, 0x126),
		MEMBER(race, 0x128), MEMBER(unknown_12c, 0x12c), MEMBER(idle_countdown, 0x130),
		MEMBER(object, 0x134), MEMBER(sounds, 0x138), MEMBER(unknown_184, 0x184),
		MEMBER(moving, 0x185), MEMBER(unknown_186, 0x186),
	};
};

template <> struct Layout<Unit> {
	using L = Unit;
	static constexpr size_t size = 0x404;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, {IdSlot::item_base, 0x1c, &offset<IdItem>}, MEMBER(id, 0x20),
		MEMBER(x, 0x24), MEMBER(y, 0x28), MEMBER(previous_x, 0x2c),
		MEMBER(previous_y, 0x30), MEMBER(owner, 0x34), MEMBER(race, 0x38),
		MEMBER(barbarian_tribe, 0x3c), MEMBER(type, 0x40), MEMBER(experience, 0x44),
		MEMBER(status, 0x48), MEMBER(damage, 0x4c), MEMBER(moves_used, 0x50),
		MEMBER(job_progress, 0x54), MEMBER(job, 0x58), MEMBER(selected, 0x5c),
		MEMBER(moving, 0x5d), MEMBER(container, 0x60), MEMBER(state, 0x64),
		MEMBER(automated, 0x68), MEMBER(recon_x, 0x6c), MEMBER(recon_y, 0x70),
		MEMBER(name, 0x74), MEMBER(goto_x, 0xb0), MEMBER(goto_y, 0xb4),
		MEMBER(target_x, 0xb8), MEMBER(target_y, 0xbc), MEMBER(path, 0xc0),
		MEMBER(path_length, 0x1c0), MEMBER(escortee, 0x1c4), MEMBER(ai_city, 0x1c8),
		MEMBER(unknown_1cc, 0x1cc), MEMBER(army_top_defender, 0x1d0), MEMBER(army_size, 0x1d4),
		MEMBER(old_escorter, 0x1d8), MEMBER(unknown_1dc, 0x1dc), MEMBER(bombard_x, 0x1e0),
		MEMBER(bombard_y, 0x1e4), MEMBER(group_move, 0x1e8), MEMBER(captive_type, 0x1ea),
		MEMBER(captive_race, 0x1ec), MEMBER(unknown_1ed, 0x1ed), MEMBER(record_version, 0x1f0),
		MEMBER(leader_kind, 0x1f4), MEMBER(escorters, 0x1f8), MEMBER(unknown_22c, 0x22c),
		MEMBER(attack_direction, 0x230), MEMBER(attack_target_x, 0x234), MEMBER(attack_target_y, 0x238),
		MEMBER(unknown_23c, 0x23c), MEMBER(unknown_240, 0x240), MEMBER(unknown_244, 0x244),
		MEMBER(opponent, 0x248), MEMBER(unknown_24c, 0x24c), MEMBER(unknown_24d, 0x24d),
		MEMBER(unknown_24e, 0x24e), MEMBER(unknown_24f, 0x24f), MEMBER(unknown_250, 0x250),
		MEMBER(attack_target_holder, 0x254), MEMBER(network_ready, 0x258), MEMBER(spent, 0x259),
		MEMBER(screen_rect, 0x25c), MEMBER(unknown_26c, 0x26c), MEMBER(animation, 0x27c),
	};
};

template <> struct Layout<CityBuildings> {
	using L = CityBuildings;
	static constexpr size_t size = 0x24;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(entries, 0x1c), MEMBER(count, 0x20),
	};
};

template <> struct Layout<IdList> {
	using L = IdList;
	static constexpr size_t size = 0x18;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(slots, 0x4), MEMBER(free_head, 0x8),
		MEMBER(free_count, 0xc), MEMBER(last, 0x10), MEMBER(capacity, 0x14),
	};
};
// Each kind of list has the list's layout.
template <> struct Embedded<CitizensList> { using type = IdList; };
template <> struct Embedded<LandmassList> { using type = IdList; };
template <> struct Embedded<CityIdList> { using type = IdList; };
template <> struct Embedded<ColonyIdList> { using type = IdList; };
template <> struct Embedded<AirbaseIdList> { using type = IdList; };
template <> struct Embedded<RadarTowerIdList> { using type = IdList; };
template <> struct Embedded<OutpostIdList> { using type = IdList; };
template <> struct Embedded<VictoryLocationIdList> { using type = IdList; };
template <> struct Embedded<UnitList> { using type = IdList; };
template <> struct Embedded<DeferredDeletions> { using type = IdList; };

template <> struct Layout<CityPopulation> {
	using L = CityPopulation;
	static constexpr size_t size = 0x24;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(specialists, 0x1c), MEMBER(size, 0x20),
	};
};

template <> struct Layout<Bitmap> {
	using L = Bitmap;
	static constexpr size_t size = 0x44;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(bits, 0x1c), MEMBER(bit_count, 0x3c),
		MEMBER(byte_count, 0x40),
	};
};

template <> struct Layout<Date> {
	using L = Date;
	static constexpr size_t size = 0x70;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(text, 0x1c), MEMBER(unit, 0x5c),
		MEMBER(month, 0x60), MEMBER(week, 0x64), MEMBER(year, 0x68),
		MEMBER(unknown_6c, 0x6c),
	};
};

template <> struct Layout<CityCtpg> {
	using L = CityCtpg;
	static constexpr size_t size = 0x30;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(unknown_1c, 0x1c), MEMBER(unknown_20, 0x20),
		MEMBER(year, 0x24), MEMBER(infected, 0x28), MEMBER(losses, 0x2c),
	};
};

template <> struct Layout<City> {
	using L = City;
	static constexpr size_t size = 0x544;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, {IdSlot::item_base, 0x1c, &offset<IdItem>}, MEMBER(id, 0x20),
		MEMBER(x, 0x24), MEMBER(y, 0x26), MEMBER(owner, 0x28),
		MEMBER(unknown_29, 0x29), MEMBER(upkeep, 0x2c), MEMBER(status, 0x30),
		MEMBER(governor, 0x34), MEMBER(build_never, 0x38), MEMBER(build_often, 0x3c),
		MEMBER(food, 0x40), MEMBER(shields, 0x44), MEMBER(pollution, 0x48),
		MEMBER(order, 0x4c), MEMBER(old_founding_year, 0x54), MEMBER(flip_grace, 0x58),
		MEMBER(culture_level, 0x5c), MEMBER(unknown_60, 0x60), MEMBER(diseased, 0x68),
		MEMBER(unknown_69, 0x69), MEMBER(draft_count, 0x6c), MEMBER(draft_unhappy_turns, 0x70),
		MEMBER(variants, 0x74), MEMBER(variants_too, 0x8c), MEMBER(resources, 0x9c),
		MEMBER(hud_drawn, 0xa0), MEMBER(unknown_a1, 0xa1), MEMBER(animation_id, 0xa4),
		MEMBER(buildings, 0xa8), MEMBER(unhappiness, 0xcc), MEMBER(unknown_d5, 0xd5),
		MEMBER(disease_kind, 0xd8), MEMBER(citizens, 0xdc), MEMBER(hud_icons, 0xf4),
		MEMBER(population, 0x118), MEMBER(culture_income, 0x13c), MEMBER(culture, 0x140),
		MEMBER(propaganda_unhappy, 0x1c0), MEMBER(rush_unhappy_turns, 0x1c4), MEMBER(tile_yields, 0x1c8),
		MEMBER(queue_row, 0x1d4), MEMBER(rally_x, 0x1d8), MEMBER(rally_y, 0x1dc),
		MEMBER(name, 0x1e0), MEMBER(queue_count, 0x1f8), MEMBER(queue, 0x1fc),
		MEMBER(yields, 0x244), MEMBER(improvements, 0x274), MEMBER(improvements_too, 0x2b8),
		MEMBER(founded, 0x2fc), MEMBER(teleports, 0x36c), MEMBER(record_version, 0x370),
		MEMBER(timer_count, 0x374), MEMBER(timer_vector, 0x378), MEMBER(ctpg, 0x388),
		MEMBER(extra_shields, 0x3b8), MEMBER(animation, 0x3bc),
	};
};

template <> struct Layout<IdItem> {
	using L = IdItem;
	static constexpr size_t size = 0x4;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>},
	};
};

template <> struct Layout<Citizen> {
	using L = Citizen;
	static constexpr size_t size = 0x14c;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, {IdSlot::item_base, 0x1c, &offset<IdItem>}, MEMBER(status, 0x20),
		MEMBER(tile, 0x21), MEMBER(tip, 0x22), MEMBER(mood, 0x128),
		MEMBER(unknown_12c, 0x12c), MEMBER(race_turn, 0x130), MEMBER(city_id, 0x134),
		MEMBER(index, 0x138), MEMBER(worker_type, 0x13c), MEMBER(race, 0x140),
		MEMBER(owner_race, 0x144), MEMBER(owner_turn, 0x148),
	};
};

template <> struct Layout<TripleList> {
	using L = TripleList;
	static constexpr size_t size = 0x10;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(count, 0x4), MEMBER(head, 0x8),
		MEMBER(tail, 0xc),
	};
};

template <> struct Layout<Culture> {
	using L = Culture;
	static constexpr size_t size = 0x2c;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(level, 0x1c), MEMBER(total, 0x20),
		MEMBER(per_turn, 0x24), MEMBER(owner, 0x28),
	};
};

template <> struct Layout<Espionage> {
	using L = Espionage;
	static constexpr size_t size = 0x3c;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(owner, 0x1c), MEMBER(chance, 0x20),
		MEMBER(unknown_21, 0x21), MEMBER(mission, 0x24), MEMBER(kind, 0x28),
		MEMBER(city, 0x2c), MEMBER(city_owner, 0x30), MEMBER(unknown_34, 0x34),
		MEMBER(cost, 0x38),
	};
};
// The player's two espionages, each its kind's class, have the record's layout.
template <> struct Embedded<DiplomatEspionage> { using type = Espionage; };
template <> struct Embedded<SpyEspionage> { using type = Espionage; };

template <> struct Layout<Ring> {
	using L = Ring;
	static constexpr size_t size = 0x410;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(changed, 0x4), MEMBER(start, 0x8),
		MEMBER(count, 0xc), MEMBER(items, 0x10),
	};
};

template <> struct Layout<PlayerHash> {
	using L = PlayerHash;
	static constexpr size_t size = 0x14;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(buckets, 0x4), MEMBER(count, 0x8),
		MEMBER(bucket_count, 0xc), MEMBER(mask, 0x10),
	};
};

template <> struct Layout<Player> {
	using L = Player;
	static constexpr size_t size = 0x20e4;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(id, 0x1c), MEMBER(race, 0x20),
		MEMBER(unknown_24, 0x24), MEMBER(unknown_28, 0x28), MEMBER(capital, 0x2c),
		MEMBER(difficulty, 0x30), MEMBER(government_timer, 0x34), MEMBER(next_military_leader, 0x38),
		MEMBER(golden_age_end, 0x3c), MEMBER(flags, 0x40), MEMBER(gold_key, 0x44),
		MEMBER(gold_rest, 0x48), MEMBER(score, 0x4c), MEMBER(unknown_50, 0x50),
		MEMBER(anarchy_turns, 0x9c), MEMBER(government, 0xa0), MEMBER(mobilized, 0xa4),
		MEMBER(tiles_discovered, 0xa8), MEMBER(tech_acquired_pending, 0xac), MEMBER(tech_acquired_first_source, 0xad),
		MEMBER(tech_acquired_second_source, 0xcd), MEMBER(acquired_tech, 0xf0), MEMBER(era, 0xf4),
		MEMBER(research_bulbs, 0xf8), MEMBER(research, 0xfc), MEMBER(research_turns, 0x100),
		MEMBER(future_techs, 0x104), MEMBER(units_by_strategy, 0x108), MEMBER(units_in_production, 0x148),
		MEMBER(army_count, 0x188), MEMBER(unit_count, 0x18c), MEMBER(military_unit_count, 0x190),
		MEMBER(city_count, 0x194), MEMBER(colony_count, 0x198), MEMBER(landmass_count, 0x19c),
		MEMBER(tech_count, 0x1a0), MEMBER(luxury_rate, 0x1a4), MEMBER(science_rate, 0x1a8),
		MEMBER(tax_rate, 0x1ac), MEMBER(relations, 0x1b0), MEMBER(unknown_b30, 0xb30),
		MEMBER(unknown_bb0, 0xbb0), MEMBER(unknown_c30, 0xc30), MEMBER(unknown_cb0, 0xcb0),
		MEMBER(at_war, 0xd30), MEMBER(embassy, 0xd50), MEMBER(spy, 0xd70),
		MEMBER(unknown_d90, 0xd90), MEMBER(unknown_db0, 0xdb0), MEMBER(unknown_e30, 0xe30),
		MEMBER(contact, 0xeb0), MEMBER(treaties, 0xf30), MEMBER(alliances, 0xfb0),
		MEMBER(embargoes, 0x1030), MEMBER(kept_queue, 0x10b0), MEMBER(colour, 0x10f8),
		MEMBER(custom_leader_name, 0x10fc), MEMBER(custom_leader_title, 0x111c), MEMBER(custom_formal_name, 0x1134),
		MEMBER(custom_noun, 0x115c), MEMBER(custom_adjective, 0x1184), MEMBER(custom_gender, 0x11ac),
		MEMBER(custom_198, 0x11b0), MEMBER(arrays_allocated, 0x11b4), MEMBER(destroyed_by, 0x11b5),
		MEMBER(score_parts, 0x11b8), MEMBER(airbase_count, 0x11c8), MEMBER(victory_points, 0x11cc),
		MEMBER(radar_tower_count, 0x11dc), MEMBER(outpost_count, 0x11e0), MEMBER(hotseat_accepted, 0x11e4),
		MEMBER(password, 0x1204), MEMBER(next_city_name, 0x1308), MEMBER(repeat_unit_production, 0x130c),
		MEMBER(deal_waiting, 0x130d), MEMBER(deal_message, 0x1330), MEMBER(deal_arg, 0x13b0),
		MEMBER(deal_from, 0x1430), MEMBER(deal_no_audience, 0x14b0), MEMBER(deal_meeting, 0x14d0),
		MEMBER(deal_their_proposal, 0x14f0), MEMBER(contact_waiting, 0x1510), MEMBER(contact_kind, 0x1530),
		MEMBER(record_version, 0x15b0), MEMBER(cities_lost, 0x15b4), MEMBER(unknown_15b8, 0x15b8),
		MEMBER(capital_loss_turns, 0x15c8), MEMBER(capital_taker, 0x15cc), MEMBER(age_flags, 0x15d0),
		MEMBER(science_age_end, 0x15d4), MEMBER(next_scientific_leader, 0x15d8), MEMBER(building_counts, 0x15dc),
		MEMBER(improvements_ordered, 0x15e0), MEMBER(improvement_weights, 0x15e4), MEMBER(small_wonder_cities, 0x15e8),
		MEMBER(small_wonders_announced, 0x15ec), MEMBER(unit_type_counts, 0x15f0), MEMBER(units_ordered, 0x15f4),
		MEMBER(unit_weights, 0x15f8), MEMBER(spaceship_parts, 0x15fc), MEMBER(unknown_1600, 0x1600),
		MEMBER(unknown_1604, 0x1604), MEMBER(unknown_1608, 0x1608), MEMBER(unknown_160c, 0x160c),
		MEMBER(cities_on_landmass, 0x1610), MEMBER(unknown_1614, 0x1614), MEMBER(spare_resources, 0x1618),
		MEMBER(lists, 0x161c), MEMBER(culture, 0x181c), MEMBER(diplomat_espionage, 0x1848),
		MEMBER(spy_espionage, 0x1884),
		MEMBER(research_goals, 0x18c0), MEMBER(hotseat_offers, 0x1cd0), MEMBER(lists_1ed0, 0x1ed0),
		MEMBER(hash, 0x20d0),
	};
};

template <> struct Layout<biq::GameSetup> {
	using L = biq::GameSetup;
	static constexpr size_t size = 0x3100;
	static constexpr Member members[]{
		MEMBER(use_default_rules, 0x0), MEMBER(default_victory_conditions, 0x4), MEMBER(playable_civs, 0x8),
		MEMBER(civ_alliances, 0xc), MEMBER(playable_civ_count, 0x10), MEMBER(rules, 0x14),
		MEMBER(place_captured_units, 0x18), MEMBER(auto_place_kings, 0x1c), MEMBER(auto_place_victory_locations, 0x20),
		MEMBER(debug_mode, 0x24), MEMBER(use_time_limit, 0x28), MEMBER(base_time_unit, 0x2c),
		MEMBER(start_month, 0x30), MEMBER(start_week, 0x34), MEMBER(start_year, 0x38),
		MEMBER(minute_time_limit, 0x3c), MEMBER(turn_limit, 0x40), MEMBER(turns_per_timescale_part, 0x44),
		MEMBER(time_units_per_turn, 0x60), MEMBER(victory_point_limit, 0x7c), MEMBER(city_elimination_count, 0x80),
		MEMBER(one_city_culture_win_limit, 0x84), MEMBER(all_cities_culture_win_limit, 0x88), MEMBER(domination_terrain_percent, 0x8c),
		MEMBER(domination_population_percent, 0x90), MEMBER(wonder_vp, 0x94), MEMBER(defeating_unit_vp, 0x98),
		MEMBER(advancement_vp, 0x9c), MEMBER(city_conquest_vp, 0xa0), MEMBER(victory_location_vp, 0xa4),
		MEMBER(capture_special_unit_vp, 0xa8), MEMBER(gold_for_capture, 0xac), MEMBER(fantasy_mode, 0xb0),
		MEMBER(search_folders, 0xb4), MEMBER(alliance_names, 0x1504), MEMBER(alliance_wars, 0x1a04),
		MEMBER(alliance_victory_type, 0x1a68), MEMBER(respawn_flag_units, 0x1a6c), MEMBER(capture_any_flag, 0x1a70),
		MEMBER(map_visible, 0x1a71), MEMBER(unknown_1a72, 0x1a72), MEMBER(plague_name, 0x1a73),
		MEMBER(permit_plagues, 0x1b77), MEMBER(plague_earliest_start, 0x1b78), MEMBER(plague_variation, 0x1b7c),
		MEMBER(plague_duration, 0x1b80), MEMBER(plague_strength, 0x1b84), MEMBER(plague_grace_period, 0x1b88),
		MEMBER(plague_max_occurrences, 0x1b8c), MEMBER(unknown_1b90, 0x1b90), MEMBER(unknown_1b94, 0x1b94),
		MEMBER(scenario_name, 0x1b98), MEMBER(retain_culture, 0x1c9c), MEMBER(eruption_period, 0x1ca0),
		MEMBER(search_path, 0x1ca4), MEMBER(mp_base_time, 0x30f4), MEMBER(mp_city_time, 0x30f8),
		MEMBER(mp_unit_time, 0x30fc),
	};
};

template <> struct Layout<biq::Rules> {
	using L = biq::Rules;
	static constexpr size_t size = 0x138;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(unread, 0x4), MEMBER(city_level_names, 0x8),
		MEMBER(spaceship_parts, 0x68), MEMBER(advanced_barbarian, 0x6c), MEMBER(basic_barbarian, 0x70),
		MEMBER(barbarian_sea_unit, 0x74), MEMBER(cities_per_army, 0x78), MEMBER(riot_chance, 0x7c),
		MEMBER(draft_turn_penalty, 0x80), MEMBER(shield_cost_in_gold, 0x84), MEMBER(fortress_defence_bonus, 0x88),
		MEMBER(citizens_per_happy_face, 0x8c), MEMBER(unknown_90, 0x90), MEMBER(unknown_94, 0x94),
		MEMBER(forest_shields, 0x98), MEMBER(shield_value_in_gold, 0x9c), MEMBER(citizen_value_in_shields, 0xa0),
		MEMBER(default_difficulty, 0xa4), MEMBER(battle_created_unit, 0xa8), MEMBER(build_army_unit, 0xac),
		MEMBER(building_defence_bonus, 0xb0), MEMBER(citizen_defence_bonus, 0xb4), MEMBER(default_money_resource, 0xb8),
		MEMBER(air_intercept_chance, 0xbc), MEMBER(stealth_intercept_chance, 0xc0), MEMBER(spaceship_part_count, 0xc4),
		MEMBER(starting_treasury, 0xc8), MEMBER(unknown_cc, 0xcc), MEMBER(food_per_citizen, 0xd0),
		MEMBER(river_defence_bonus, 0xd4), MEMBER(hurry_turn_penalty, 0xd8), MEMBER(scout_unit, 0xdc),
		MEMBER(captured_unit, 0xe0), MEMBER(road_movement_rate, 0xe4), MEMBER(start_unit_1, 0xe8),
		MEMBER(start_unit_2, 0xec), MEMBER(love_king_min_population, 0xf0), MEMBER(city_level_defence_bonus, 0xf4),
		MEMBER(city_level_max_size, 0x100), MEMBER(fortification_defence_bonus, 0x10c), MEMBER(culture_level_names, 0x110),
		MEMBER(border_expansion_multiplier, 0x114), MEMBER(culture_level_count, 0x118), MEMBER(border_factor, 0x11c),
		MEMBER(future_tech_cost, 0x120), MEMBER(golden_age_turns, 0x124), MEMBER(max_research_turns, 0x128),
		MEMBER(min_research_turns, 0x12c), MEMBER(flag_unit, 0x130), MEMBER(upgrade_cost, 0x134),
	};
};

template <> struct Layout<Fighter> {
	using L = Fighter;
	static constexpr size_t size = 0x24;
	static constexpr Member members[]{
		MEMBER(attacker, 0x0), MEMBER(defender, 0x4), MEMBER(defender_may_retreat, 0x8),
		MEMBER(attacker_may_retreat, 0x9), MEMBER(play_animations, 0xa), MEMBER(unknown_0b, 0xb),
		MEMBER(attack_direction, 0xc), MEMBER(defence_direction, 0x10), MEMBER(attacker_x, 0x14),
		MEMBER(attacker_y, 0x18), MEMBER(defender_x, 0x1c), MEMBER(defender_y, 0x20),
	};
};

template <> struct Layout<Map> {
	using L = Map;
	static constexpr size_t size = 0x238;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(world, 0x4), MEMBER(landmass_regions, 0x38),
		MEMBER(tile_regions, 0x3c), MEMBER(tile_count, 0x40), MEMBER(jobs, 0x44),
		MEMBER(tiles, 0x148), MEMBER(resource_counts, 0x14c), MEMBER(largest_sea, 0x150),
		MEMBER(height, 0x154), MEMBER(civ_distance, 0x158), MEMBER(civ_count, 0x15c),
		MEMBER(unknown_160, 0x160), MEMBER(unknown_164, 0x164), MEMBER(width, 0x168),
		MEMBER(start_locations, 0x16c), MEMBER(seed, 0x1ec), MEMBER(wrap_flags, 0x1f0),
		{sizeof(MapBase), 0x1f4, &offset<WorldRecord>}, MEMBER(unknown_210, 0x210), MEMBER(continents, 0x214),
		MEMBER(landmasses, 0x218), MEMBER(stored_continent_count, 0x230), MEMBER(renderer, 0x234),
	};
};

template <> struct Layout<Scenario> {
	using L = Scenario;
	static constexpr size_t size = 0x409c;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(rules_kind, 0x1c), MEMBER(default_rules_kind, 0x1d),
		MEMBER(loaded, 0x1e), MEMBER(rules_file, 0x1f), MEMBER(biq_size, 0x124),
		MEMBER(path, 0x128), MEMBER(file, 0x22c), MEMBER(path_changed, 0x330),
		MEMBER(unknown_331, 0x331), MEMBER(from_saved_game, 0x332), MEMBER(civ3_folder, 0x333),
		MEMBER(ptw_folder, 0x437), MEMBER(load_path, 0x63f), MEMBER(found, 0x743),
		MEMBER(sections_loaded, 0x848), MEMBER(default_citizen, 0x85c), MEMBER(lowest_culture_ratio, 0x860),
		MEMBER(lowest_culture_ratio_index, 0x864), MEMBER(default_government, 0x868), MEMBER(first_human_player, 0x86c),
		MEMBER(dated_tech_count, 0x870), MEMBER(base_unit_type_count, 0x874), MEMBER(building_count, 0x878),
		MEMBER(city_count, 0x87c), MEMBER(citizen_count, 0x880), MEMBER(colony_count, 0x884),
		MEMBER(culture_count, 0x888), MEMBER(difficulty_count, 0x88c), MEMBER(era_count, 0x890),
		MEMBER(espionage_count, 0x894), MEMBER(experience_count, 0x898), MEMBER(resource_count, 0x89c),
		MEMBER(government_count, 0x8a0), MEMBER(leader_count, 0x8a4), MEMBER(unit_type_count, 0x8a8),
		MEMBER(civilization_count, 0x8ac), MEMBER(start_location_count, 0x8b0), MEMBER(tech_count, 0x8b4),
		MEMBER(worker_job_count, 0x8b8), MEMBER(terrain_count, 0x8bc), MEMBER(unit_count, 0x8c0),
		MEMBER(world_size_count, 0x8c4), MEMBER(transition_government, 0x8c8), MEMBER(version, 0x8cc),
		MEMBER(old_format, 0xba0), MEMBER(buildings, 0xba4), MEMBER(citizens, 0xba8),
		MEMBER(cities, 0xbac), MEMBER(colonies, 0xbb0), MEMBER(cultures, 0xbb4),
		MEMBER(difficulties, 0xbb8), MEMBER(eras, 0xbbc), MEMBER(espionage, 0xbc0),
		MEMBER(experience, 0xbc4), MEMBER(game_setup, 0xbc8), MEMBER(civilizations, 0x3cc8),
		MEMBER(resources, 0x3ccc), MEMBER(governments, 0x3cd0), MEMBER(leaders, 0x3cd4),
		MEMBER(unit_types, 0x3cd8), MEMBER(rules, 0x3cdc), MEMBER(start_locations, 0x3e14),
		MEMBER(techs, 0x3e18), MEMBER(worker_jobs, 0x3e1c), MEMBER(terrains, 0x3e20),
		MEMBER(units, 0x3e24), MEMBER(world_sizes, 0x3e28), MEMBER(flavors, 0x3e2c),
		MEMBER(screen_width, 0x3e30), MEMBER(screen_height, 0x3e34), MEMBER(map_zoomed, 0x3e38),
		MEMBER(explosion_palette, 0x3e3c), MEMBER(fighter, 0x3e40), MEMBER(map, 0x3e64),
	};
};

template <> struct Layout<Plague> {
	using L = Plague;
	static constexpr size_t size = 0x108;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(unknown_1c, 0x1c), MEMBER(occurrences, 0x20),
		MEMBER(unknown_24, 0x24), MEMBER(start, 0x28), MEMBER(checked, 0x98),
	};
};

template <> struct Layout<Game> {
	using L = Game;
	static constexpr size_t size = 0x518;
	static constexpr Member members[]{
		{0, 0x0, &offset<DataIO>}, MEMBER(save_nonce, 0x1c), MEMBER(preferences, 0x20),
		MEMBER(flags, 0x24), MEMBER(debug_bits, 0x28), MEMBER(difficulty, 0x2c),
		MEMBER(unknown_030, 0x30), MEMBER(unit_count, 0x34), MEMBER(city_count, 0x38),
		MEMBER(colony_count, 0x3c), MEMBER(nuclear_events, 0x40), MEMBER(warming_level, 0x44),
		MEMBER(end_kind, 0x48), MEMBER(winner, 0x4c), MEMBER(un_countdown, 0x50),
		MEMBER(turn, 0x54), MEMBER(unknown_058, 0x58), MEMBER(random, 0x5c),
		MEMBER(unknown_060, 0x60), MEMBER(human_players, 0x64), MEMBER(player_bits, 0x68),
		MEMBER(races, 0x6c), MEMBER(barbarian_tribes_in_use, 0x70), MEMBER(players_by_rank, 0xbc),
		MEMBER(unknown_13c, 0x13c), MEMBER(continent_count, 0x140), MEMBER(last_player, 0x144),
		MEMBER(airbase_count, 0x148), MEMBER(victory_location_count, 0x14c), MEMBER(radar_tower_count, 0x150),
		MEMBER(outpost_count, 0x154), MEMBER(unknown_158, 0x158), MEMBER(is_pbem, 0x15c),
		MEMBER(password, 0x15d), MEMBER(time_limit, 0x264), MEMBER(victory_point_limit, 0x268),
		MEMBER(turn_limit, 0x26c), MEMBER(play_time, 0x270), MEMBER(un_owner, 0x274),
		MEMBER(un_voted, 0x278), MEMBER(un_votes, 0x298), MEMBER(un_candidates, 0x318),
		MEMBER(un_accepted, 0x338), MEMBER(is_offline_mp, 0x339), MEMBER(unknown_33a, 0x33a),
		MEMBER(record_version, 0x33c), MEMBER(unknown_340, 0x340), MEMBER(gold_for_capture, 0x36c),
		MEMBER(date, 0x370), MEMBER(plague, 0x3e0), MEMBER(aggression, 0x4e8),
		MEMBER(ticks_at_save, 0x4ec), MEMBER(per_continent, 0x4f0), MEMBER(per_tech_1, 0x4f4),
		MEMBER(wonder_cities, 0x4f8), MEMBER(wonders_built, 0x4fc), MEMBER(building_kinds, 0x500),
		MEMBER(building_kinds_often, 0x504), MEMBER(unit_type_kinds, 0x508), MEMBER(unit_type_kinds_often, 0x50c),
		MEMBER(tech_kinds, 0x510), MEMBER(ai_patrol, 0x514),
	};
};

template <> struct Layout<biq::City> {
	using L = biq::City;
	static constexpr size_t size = 0x48;
	static constexpr Member members[]{
		MEMBER(has_walls, 0x0), MEMBER(has_palace, 0x1), MEMBER(name, 0x2),
		MEMBER(owner_type, 0x1c), MEMBER(buildings, 0x20), MEMBER(culture, 0x24),
		MEMBER(building_count, 0x28), MEMBER(owner, 0x2c), MEMBER(size, 0x30),
		MEMBER(x, 0x34), MEMBER(y, 0x38), MEMBER(city_level, 0x3c),
		MEMBER(border_level, 0x40), MEMBER(use_auto_name, 0x44),
	};
};

template <> struct Layout<biq::Civilization> {
	using L = biq::Civilization;
	static constexpr size_t size = 0x974;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(city_names_borrowed, 0x4), MEMBER(military_leaders_borrowed, 0x8),
		MEMBER(scientific_leaders_borrowed, 0xc), MEMBER(unread, 0x10), MEMBER(city_names, 0x14),
		MEMBER(military_leaders, 0x18), MEMBER(leader_name, 0x1c), MEMBER(leader_title, 0x3c),
		MEMBER(civilopedia, 0x54), MEMBER(adjective, 0x74), MEMBER(name, 0x9c),
		MEMBER(noun, 0xc4), MEMBER(forward_animations, 0xec), MEMBER(reverse_animations, 0x4fc),
		MEMBER(culture_group, 0x90c), MEMBER(leader_gender, 0x910), MEMBER(gender, 0x914),
		MEMBER(aggression, 0x918), MEMBER(id, 0x91c), MEMBER(shunned_government, 0x920),
		MEMBER(favourite_government, 0x924), MEMBER(city_name_count, 0x928), MEMBER(military_leader_count, 0x92c),
		MEMBER(default_colour, 0x930), MEMBER(unique_colour, 0x934), MEMBER(free_techs, 0x938),
		MEMBER(traits, 0x948), MEMBER(governor_settings, 0x94c), MEMBER(build_never, 0x950),
		MEMBER(build_often, 0x954), MEMBER(plurality, 0x958), MEMBER(king_unit, 0x95c),
		MEMBER(flavours, 0x960), MEMBER(format, 0x964), MEMBER(diplomacy_text, 0x968),
		MEMBER(scientific_leader_count, 0x96c), MEMBER(scientific_leaders, 0x970),
	};
};

template <> struct Layout<biq::Government> {
	using L = biq::Government;
	static constexpr size_t size = 0x1e8;
	static constexpr Member members[]{
		{0, 0x0, &offset<Vtable>}, MEMBER(relations_borrowed, 0x4), MEMBER(unread, 0x8),
		MEMBER(is_default, 0xc), MEMBER(is_transition, 0x10), MEMBER(requires_maintenance, 0x14),
		MEMBER(unknown_18, 0x18), MEMBER(tile_penalty, 0x1c), MEMBER(trade_bonus, 0x20),
		MEMBER(xenophobic, 0x24), MEMBER(force_resettlement, 0x28), MEMBER(name, 0x2c),
		MEMBER(civilopedia, 0x6c), MEMBER(ruler_titles, 0x8c), MEMBER(corruption, 0x18c),
		MEMBER(immune_to, 0x190), MEMBER(diplomat_level, 0x194), MEMBER(spy_level, 0x198),
		MEMBER(relations, 0x19c), MEMBER(hurrying, 0x1a0), MEMBER(assimilation, 0x1a4),
		MEMBER(draft_limit, 0x1a8), MEMBER(military_police_limit, 0x1ac), MEMBER(relation_count, 0x1b0),
		MEMBER(ruler_title_pairs, 0x1b4), MEMBER(required_tech, 0x1b8), MEMBER(rate_cap, 0x1bc),
		MEMBER(worker_rate, 0x1c0), MEMBER(unknown_1c4, 0x1c4), MEMBER(free_units, 0x1d0),
		MEMBER(free_units_per_town, 0x1d4), MEMBER(free_units_per_city, 0x1d8), MEMBER(free_units_per_metropolis, 0x1dc),
		MEMBER(unit_cost, 0x1e0), MEMBER(war_weariness, 0x1e4),
	};
};

template <> struct Layout<biq::Leader> {
	using L = biq::Leader;
	static constexpr size_t size = 0x6c;
	static constexpr Member members[]{
		MEMBER(unread, 0x0), MEMBER(custom_civ_data, 0x4), MEMBER(human, 0x8),
		MEMBER(name, 0xc), MEMBER(start_units, 0x34), MEMBER(gender, 0x38),
		MEMBER(start_techs, 0x3c), MEMBER(difficulty, 0x40), MEMBER(initial_era, 0x44),
		MEMBER(start_cash, 0x48), MEMBER(government, 0x4c), MEMBER(start_tech_count, 0x50),
		MEMBER(start_unit_count, 0x54), MEMBER(civ, 0x58), MEMBER(color, 0x5c),
		MEMBER(skip_first_turn, 0x60), MEMBER(unknown_64, 0x64), MEMBER(start_embassies, 0x68),
	};
};

template <> struct Layout<biq::IntList> {
	using L = biq::IntList;
	static constexpr size_t size = 0x18;
	static constexpr Member members[]{
		MEMBER(unknown_0, 0x0), MEMBER(count, 0x4), MEMBER(items, 0x8),
	};
};

template <> struct Layout<biq::UnitType> {
	using L = biq::UnitType;
	static constexpr size_t size = 0x138;
	static constexpr Member members[]{
		MEMBER(unread, 0x0), MEMBER(zone_of_control, 0x4), MEMBER(name, 0x8),
		MEMBER(civilopedia_entry, 0x28), MEMBER(bombard_strength, 0x48), MEMBER(bombard_range, 0x4c),
		MEMBER(capacity, 0x50), MEMBER(shield_cost, 0x54), MEMBER(defence, 0x58),
		MEMBER(icon, 0x5c), MEMBER(attack, 0x60), MEMBER(operational_range, 0x64),
		MEMBER(population_cost, 0x68), MEMBER(rate_of_fire, 0x6c), MEMBER(movement, 0x70),
		MEMBER(required_tech, 0x74), MEMBER(upgrade_to, 0x78), MEMBER(required_resources, 0x7c),
		MEMBER(abilities, 0x88), MEMBER(ai_strategies, 0x8c), MEMBER(available_to, 0x90),
		MEMBER(old_orders, 0x94), MEMBER(old_air_missions, 0x98), MEMBER(unit_class, 0x9c),
		MEMBER(base_type, 0xa0), MEMBER(hit_point_bonus, 0xa4), MEMBER(actions, 0xa8),
		MEMBER(bombard_effects, 0xbc), MEMBER(ignore_movement_cost, 0xc0), MEMBER(requires_support, 0xd0),
		MEMBER(cost_format, 0xd4), MEMBER(telepad_range, 0xd8), MEMBER(unit_telepads, 0xdc),
		MEMBER(enslave_results_in, 0xf4), MEMBER(stealth_targets, 0xf8), MEMBER(building_telepads, 0x110),
		MEMBER(creates_craters, 0x128), MEMBER(worker_strength, 0x12c), MEMBER(more_abilities, 0x130),
		MEMBER(air_defence, 0x134),
	};
};

template <> struct Layout<biq::Terrain> {
	using L = biq::Terrain;
	static constexpr size_t size = 0xf0;
	static constexpr Member members[]{
		MEMBER(resource_bits_borrowed, 0x0), MEMBER(unread, 0x4), MEMBER(resource_bits, 0x8),
		MEMBER(name, 0xc), MEMBER(civilopedia_entry, 0x2c), MEMBER(irrigation_bonus, 0x4c),
		MEMBER(mining_bonus, 0x50), MEMBER(road_bonus, 0x54), MEMBER(defence_bonus, 0x58),
		MEMBER(movement_cost, 0x5c), MEMBER(resource_count, 0x60), MEMBER(food, 0x64),
		MEMBER(shields, 0x68), MEMBER(commerce, 0x6c), MEMBER(worker_job, 0x70),
		MEMBER(pollution_effect, 0x74), MEMBER(allow_cities, 0x78), MEMBER(allow_colonies, 0x79),
		MEMBER(impassable, 0x7a), MEMBER(impassable_by_wheeled, 0x7b), MEMBER(allow_airfields, 0x7c),
		MEMBER(allow_forts, 0x7d), MEMBER(allow_outposts, 0x7e), MEMBER(allow_radar_towers, 0x7f),
		MEMBER(unknown_80, 0x80), MEMBER(landmark_enabled, 0x84), MEMBER(landmark_food, 0x88),
		MEMBER(landmark_shields, 0x8c), MEMBER(landmark_commerce, 0x90), MEMBER(landmark_irrigation_bonus, 0x94),
		MEMBER(landmark_mining_bonus, 0x98), MEMBER(landmark_road_bonus, 0x9c), MEMBER(landmark_movement_cost, 0xa0),
		MEMBER(landmark_defence_bonus, 0xa4), MEMBER(landmark_name, 0xa8), MEMBER(landmark_civilopedia_entry, 0xc8),
		MEMBER(flags, 0xe8), MEMBER(disease_strength, 0xec),
	};
};

#undef MEMBER
} // namespace civ3::state::original
