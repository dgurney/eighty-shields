//! Verifies the original 32-bit field offsets and sizes of game classes
//! (used by value hashing and save serialization).

use civ3_base::layout::{OriginalLayout, offset_of};

fn check<T: OriginalLayout>(size: u32, fields: &[(&str, u32)]) {
	let layout = &T::LAYOUT;
	for &(path, offset) in fields {
		assert_eq!(offset_of(layout, path), offset, "{}.{path}", layout.name);
	}
	assert_eq!(layout.size, size, "sizeof({})", layout.name);
}

/// Original class layouts verified for value hashing.
mod original_offsets {
	use super::check;

	#[test]
	fn intvector() {
		let expected: &[(&str, u32)] = &[
			("allocator", 0x0),
			("first", 0x4),
			("last", 0x8),
			("end", 0xc),
		];
		check::<crate::int_vector::IntVector>(0x10, expected);
	}

	#[test]
	fn unitescorters() {
		let expected: &[(&str, u32)] = &[
			("unknown_1c", 0x1c),
			("count", 0x20),
			("ids", 0x24),
			("io", 0x0),
		];
		check::<crate::unit::UnitEscorters>(0x34, expected);
	}

	#[test]
	fn unit() {
		let expected: &[(&str, u32)] = &[
			("id", 0x20),
			("x", 0x24),
			("y", 0x28),
			("previous_x", 0x2c),
			("previous_y", 0x30),
			("owner", 0x34),
			("race", 0x38),
			("barbarian_tribe", 0x3c),
			("type", 0x40),
			("experience", 0x44),
			("status", 0x48),
			("damage", 0x4c),
			("moves_used", 0x50),
			("job_progress", 0x54),
			("job", 0x58),
			("selected", 0x5c),
			("moving", 0x5d),
			("container", 0x60),
			("state", 0x64),
			("automated", 0x68),
			("recon_x", 0x6c),
			("recon_y", 0x70),
			("name", 0x74),
			("goto_x", 0xb0),
			("goto_y", 0xb4),
			("target_x", 0xb8),
			("target_y", 0xbc),
			("path", 0xc0),
			("path_length", 0x1c0),
			("escortee", 0x1c4),
			("ai_city", 0x1c8),
			("unknown_1cc", 0x1cc),
			("army_top_defender", 0x1d0),
			("army_size", 0x1d4),
			("old_escorter", 0x1d8),
			("unknown_1dc", 0x1dc),
			("bombard_x", 0x1e0),
			("bombard_y", 0x1e4),
			("group_move", 0x1e8),
			("captive_type", 0x1ea),
			("captive_race", 0x1ec),
			("unknown_1ed", 0x1ed),
			("record_version", 0x1f0),
			("leader_kind", 0x1f4),
			("escorters", 0x1f8),
			("unknown_22c", 0x22c),
			("attack_direction", 0x230),
			("attack_target_x", 0x234),
			("attack_target_y", 0x238),
			("unknown_23c", 0x23c),
			("unknown_240", 0x240),
			("unknown_244", 0x244),
			("opponent", 0x248),
			("unknown_24c", 0x24c),
			("unknown_24d", 0x24d),
			("unknown_24e", 0x24e),
			("unknown_24f", 0x24f),
			("unknown_250", 0x250),
			("attack_target_holder", 0x254),
			("network_ready", 0x258),
			("spent", 0x259),
			("screen_rect", 0x25c),
			("unknown_26c", 0x26c),
			("animation", 0x27c),
			("io", 0x0),
			("item_vtable", 0x1c),
		];
		check::<crate::unit::Unit>(0x404, expected);
	}

	#[test]
	fn citybuildings() {
		let expected: &[(&str, u32)] = &[("entries", 0x1c), ("count", 0x20), ("io", 0x0)];
		check::<crate::city::CityBuildings>(0x24, expected);
	}

	#[test]
	fn idlist() {
		let expected: &[(&str, u32)] = &[
			("slots", 0x4),
			("free_head", 0x8),
			("free_count", 0xc),
			("last", 0x10),
			("capacity", 0x14),
			("vtable", 0x0),
		];
		check::<crate::id_list::UnitList>(0x18, expected);
	}

	#[test]
	fn citypopulation() {
		let expected: &[(&str, u32)] = &[("specialists", 0x1c), ("size", 0x20), ("io", 0x0)];
		check::<crate::city::CityPopulation>(0x24, expected);
	}

	#[test]
	fn bitmap() {
		let expected: &[(&str, u32)] = &[
			("bits", 0x1c),
			("bit_count", 0x3c),
			("byte_count", 0x40),
			("io", 0x0),
		];
		check::<crate::city::Bitmap>(0x44, expected);
	}

	#[test]
	fn date() {
		let expected: &[(&str, u32)] = &[
			("text", 0x1c),
			("unit", 0x5c),
			("month", 0x60),
			("week", 0x64),
			("year", 0x68),
			("unknown_6c", 0x6c),
			("io", 0x0),
		];
		check::<crate::game::Date>(0x70, expected);
	}

	#[test]
	fn cityctpg() {
		let expected: &[(&str, u32)] = &[
			("unknown_1c", 0x1c),
			("unknown_20", 0x20),
			("year", 0x24),
			("infected", 0x28),
			("losses", 0x2c),
			("io", 0x0),
		];
		check::<crate::city::CityCtpg>(0x30, expected);
	}

	#[test]
	fn city() {
		let expected: &[(&str, u32)] = &[
			("id", 0x20),
			("x", 0x24),
			("y", 0x26),
			("owner", 0x28),
			("unknown_29", 0x29),
			("upkeep", 0x2c),
			("status", 0x30),
			("governor", 0x34),
			("build_never", 0x38),
			("build_often", 0x3c),
			("food", 0x40),
			("shields", 0x44),
			("pollution", 0x48),
			("order", 0x4c),
			("old_founding_year", 0x54),
			("flip_grace", 0x58),
			("culture_level", 0x5c),
			("unknown_60", 0x60),
			("diseased", 0x68),
			("unknown_69", 0x69),
			("draft_count", 0x6c),
			("draft_unhappy_turns", 0x70),
			("variants", 0x74),
			("variants_too", 0x8c),
			("resources", 0x9c),
			("hud_drawn", 0xa0),
			("unknown_a1", 0xa1),
			("animation_id", 0xa4),
			("buildings", 0xa8),
			("unhappiness", 0xcc),
			("unknown_d5", 0xd5),
			("disease_kind", 0xd8),
			("citizens", 0xdc),
			("hud_icons", 0xf4),
			("population", 0x118),
			("culture_income", 0x13c),
			("culture", 0x140),
			("propaganda_unhappy", 0x1c0),
			("rush_unhappy_turns", 0x1c4),
			("tile_yields", 0x1c8),
			("queue_row", 0x1d4),
			("rally_x", 0x1d8),
			("rally_y", 0x1dc),
			("name", 0x1e0),
			("queue_count", 0x1f8),
			("queue", 0x1fc),
			("yields", 0x244),
			("improvements", 0x274),
			("improvements_too", 0x2b8),
			("founded", 0x2fc),
			("teleports", 0x36c),
			("record_version", 0x370),
			("timer_count", 0x374),
			("timer_vector", 0x378),
			("ctpg", 0x388),
			("extra_shields", 0x3b8),
			("animation", 0x3bc),
			("io", 0x0),
			("item_vtable", 0x1c),
		];
		check::<crate::city::City>(0x544, expected);
	}

	#[test]
	fn iditem() {
		let expected: &[(&str, u32)] = &[("vtable", 0x0)];
		check::<crate::id_list::IdItem>(0x4, expected);
	}

	#[test]
	fn citizen() {
		let expected: &[(&str, u32)] = &[
			("status", 0x20),
			("tile", 0x21),
			("tip", 0x22),
			("mood", 0x128),
			("unknown_12c", 0x12c),
			("race_turn", 0x130),
			("city_id", 0x134),
			("index", 0x138),
			("worker_type", 0x13c),
			("race", 0x140),
			("owner_race", 0x144),
			("owner_turn", 0x148),
			("io", 0x0),
			("list_item", 0x1c),
		];
		check::<crate::city::Citizen>(0x14c, expected);
	}

	#[test]
	fn triplelist() {
		let expected: &[(&str, u32)] = &[
			("count", 0x4),
			("head", 0x8),
			("tail", 0xc),
			("vtable", 0x0),
		];
		check::<crate::player::TripleList>(0x10, expected);
	}

	#[test]
	fn culture() {
		let expected: &[(&str, u32)] = &[
			("level", 0x1c),
			("total", 0x20),
			("per_turn", 0x24),
			("owner", 0x28),
			("io", 0x0),
		];
		check::<crate::player::Culture>(0x2c, expected);
	}

	#[test]
	fn espionage() {
		let expected: &[(&str, u32)] = &[
			("owner", 0x1c),
			("chance", 0x20),
			("unknown_21", 0x21),
			("mission", 0x24),
			("kind", 0x28),
			("city", 0x2c),
			("city_owner", 0x30),
			("unknown_34", 0x34),
			("cost", 0x38),
			("io", 0x0),
		];
		check::<crate::player::Espionage>(0x3c, expected);
	}

	#[test]
	fn ring() {
		let expected: &[(&str, u32)] = &[
			("changed", 0x4),
			("start", 0x8),
			("count", 0xc),
			("items", 0x10),
			("vtable", 0x0),
		];
		check::<crate::player::Ring>(0x410, expected);
	}

	#[test]
	fn playerhash() {
		let expected: &[(&str, u32)] = &[
			("buckets", 0x4),
			("count", 0x8),
			("bucket_count", 0xc),
			("mask", 0x10),
			("vtable", 0x0),
		];
		check::<crate::player::PlayerHash>(0x14, expected);
	}

	#[test]
	fn player() {
		let expected: &[(&str, u32)] = &[
			("id", 0x1c),
			("race", 0x20),
			("unknown_24", 0x24),
			("unknown_28", 0x28),
			("capital", 0x2c),
			("difficulty", 0x30),
			("government_timer", 0x34),
			("next_military_leader", 0x38),
			("golden_age_end", 0x3c),
			("flags", 0x40),
			("gold_key", 0x44),
			("gold_rest", 0x48),
			("score", 0x4c),
			("unknown_50", 0x50),
			("anarchy_turns", 0x9c),
			("government", 0xa0),
			("mobilized", 0xa4),
			("tiles_discovered", 0xa8),
			("tech_acquired_pending", 0xac),
			("tech_acquired_first_source", 0xad),
			("tech_acquired_second_source", 0xcd),
			("acquired_tech", 0xf0),
			("era", 0xf4),
			("research_bulbs", 0xf8),
			("research", 0xfc),
			("research_turns", 0x100),
			("future_techs", 0x104),
			("units_by_strategy", 0x108),
			("units_in_production", 0x148),
			("army_count", 0x188),
			("unit_count", 0x18c),
			("military_unit_count", 0x190),
			("city_count", 0x194),
			("colony_count", 0x198),
			("landmass_count", 0x19c),
			("tech_count", 0x1a0),
			("luxury_rate", 0x1a4),
			("science_rate", 0x1a8),
			("tax_rate", 0x1ac),
			("relations", 0x1b0),
			("unknown_b30", 0xb30),
			("unknown_bb0", 0xbb0),
			("unknown_c30", 0xc30),
			("unknown_cb0", 0xcb0),
			("at_war", 0xd30),
			("embassy", 0xd50),
			("spy", 0xd70),
			("unknown_d90", 0xd90),
			("unknown_db0", 0xdb0),
			("unknown_e30", 0xe30),
			("contact", 0xeb0),
			("treaties", 0xf30),
			("alliances", 0xfb0),
			("embargoes", 0x1030),
			("kept_queue", 0x10b0),
			("colour", 0x10f8),
			("custom_leader_name", 0x10fc),
			("custom_leader_title", 0x111c),
			("custom_formal_name", 0x1134),
			("custom_noun", 0x115c),
			("custom_adjective", 0x1184),
			("custom_gender", 0x11ac),
			("custom_198", 0x11b0),
			("arrays_allocated", 0x11b4),
			("destroyed_by", 0x11b5),
			("score_parts", 0x11b8),
			("airbase_count", 0x11c8),
			("victory_points", 0x11cc),
			("radar_tower_count", 0x11dc),
			("outpost_count", 0x11e0),
			("hotseat_accepted", 0x11e4),
			("password", 0x1204),
			("next_city_name", 0x1308),
			("repeat_unit_production", 0x130c),
			("deal_waiting", 0x130d),
			("deal_message", 0x1330),
			("deal_arg", 0x13b0),
			("deal_from", 0x1430),
			("deal_no_audience", 0x14b0),
			("deal_meeting", 0x14d0),
			("deal_their_proposal", 0x14f0),
			("contact_waiting", 0x1510),
			("contact_kind", 0x1530),
			("record_version", 0x15b0),
			("cities_lost", 0x15b4),
			("unknown_15b8", 0x15b8),
			("capital_loss_turns", 0x15c8),
			("capital_taker", 0x15cc),
			("age_flags", 0x15d0),
			("science_age_end", 0x15d4),
			("next_scientific_leader", 0x15d8),
			("building_counts", 0x15dc),
			("improvements_ordered", 0x15e0),
			("improvement_weights", 0x15e4),
			("small_wonder_cities", 0x15e8),
			("small_wonders_announced", 0x15ec),
			("unit_type_counts", 0x15f0),
			("units_ordered", 0x15f4),
			("unit_weights", 0x15f8),
			("spaceship_parts", 0x15fc),
			("unknown_1600", 0x1600),
			("unknown_1604", 0x1604),
			("unknown_1608", 0x1608),
			("unknown_160c", 0x160c),
			("cities_on_landmass", 0x1610),
			("unknown_1614", 0x1614),
			("spare_resources", 0x1618),
			("lists", 0x161c),
			("culture", 0x181c),
			("diplomat_espionage", 0x1848),
			("spy_espionage", 0x1884),
			("research_goals", 0x18c0),
			("hotseat_offers", 0x1cd0),
			("lists_1ed0", 0x1ed0),
			("hash", 0x20d0),
			("io", 0x0),
		];
		check::<crate::player::Player>(0x20e4, expected);
	}

	#[test]
	fn fighter() {
		let expected: &[(&str, u32)] = &[
			("attacker", 0x0),
			("defender", 0x4),
			("defender_may_retreat", 0x8),
			("attacker_may_retreat", 0x9),
			("play_animations", 0xa),
			("unknown_0b", 0xb),
			("attack_direction", 0xc),
			("defence_direction", 0x10),
			("attacker_x", 0x14),
			("attacker_y", 0x18),
			("defender_x", 0x1c),
			("defender_y", 0x20),
		];
		check::<crate::fighter::Fighter>(0x24, expected);
	}

	#[test]
	fn plague() {
		let expected: &[(&str, u32)] = &[
			("unknown_1c", 0x1c),
			("occurrences", 0x20),
			("unknown_24", 0x24),
			("start", 0x28),
			("checked", 0x98),
			("io", 0x0),
		];
		check::<crate::game::Plague>(0x108, expected);
	}

	#[test]
	fn game() {
		let expected: &[(&str, u32)] = &[
			("save_nonce", 0x1c),
			("preferences", 0x20),
			("flags", 0x24),
			("debug_bits", 0x28),
			("difficulty", 0x2c),
			("unknown_030", 0x30),
			("unit_count", 0x34),
			("city_count", 0x38),
			("colony_count", 0x3c),
			("nuclear_events", 0x40),
			("warming_level", 0x44),
			("end_kind", 0x48),
			("winner", 0x4c),
			("un_countdown", 0x50),
			("turn", 0x54),
			("unknown_058", 0x58),
			("random", 0x5c),
			("unknown_060", 0x60),
			("human_players", 0x64),
			("player_bits", 0x68),
			("races", 0x6c),
			("barbarian_tribes_in_use", 0x70),
			("players_by_rank", 0xbc),
			("unknown_13c", 0x13c),
			("continent_count", 0x140),
			("last_player", 0x144),
			("airbase_count", 0x148),
			("victory_location_count", 0x14c),
			("radar_tower_count", 0x150),
			("outpost_count", 0x154),
			("unknown_158", 0x158),
			("is_pbem", 0x15c),
			("password", 0x15d),
			("time_limit", 0x264),
			("victory_point_limit", 0x268),
			("turn_limit", 0x26c),
			("play_time", 0x270),
			("un_owner", 0x274),
			("un_voted", 0x278),
			("un_votes", 0x298),
			("un_candidates", 0x318),
			("un_accepted", 0x338),
			("is_offline_mp", 0x339),
			("unknown_33a", 0x33a),
			("record_version", 0x33c),
			("unknown_340", 0x340),
			("gold_for_capture", 0x36c),
			("date", 0x370),
			("plague", 0x3e0),
			("aggression", 0x4e8),
			("ticks_at_save", 0x4ec),
			("per_continent", 0x4f0),
			("per_tech_1", 0x4f4),
			("wonder_cities", 0x4f8),
			("wonders_built", 0x4fc),
			("building_kinds", 0x500),
			("building_kinds_often", 0x504),
			("unit_type_kinds", 0x508),
			("unit_type_kinds_often", 0x50c),
			("tech_kinds", 0x510),
			("ai_patrol", 0x514),
			("io", 0x0),
		];
		check::<crate::game::Game>(0x518, expected);
	}
}

/// Original class layouts verified for struct sizes and field offsets.
mod headers {
	use super::check;
	use civ3_base::layout::SavedRange;

	#[test]
	fn new_game() {
		check::<crate::game::NewGame>(
			0x264,
			&[
				("preferences", 0x004),
				("difficulty", 0x008),
				("rules", 0x00c),
				("factions", 0x010),
				("turn_limit", 0x08c),
				("victory_point_limit", 0x090),
				("cities_to_eliminate", 0x094),
				("one_city_culture", 0x098),
				("all_cities_culture", 0x09c),
				("domination_terrain", 0x0a0),
				("domination_population", 0x0a4),
				("points_wonders", 0x0a8),
				("points_kills", 0x0ac),
				("points_advances", 0x0b0),
				("points_cities", 0x0b4),
				("points_locations", 0x0b8),
				("points_princess", 0x0bc),
				("gold_for_capture", 0x0c0),
				("aggression", 0x0c4),
				("main_volume", 0x0c8),
				("sound_volume", 0x0cc),
				("music_volume", 0x0d0),
				("clean_map", 0x0d4),
				("governor", 0x0d8),
				("governor_never", 0x0dc),
				("governor_often", 0x0e0),
				("leader_name", 0x0e4),
				("leader_title", 0x104),
				("formal_name", 0x11c),
				("noun", 0x144),
				("adjective", 0x16c),
				("gender", 0x194),
				("unknown_198", 0x198),
				("aridity", 0x19c),
				("barbarian_activity", 0x1a0),
				("landmass", 0x1a4),
				("ocean_coverage", 0x1a8),
				("temperature", 0x1ac),
				("age", 0x1b0),
				("world_size", 0x1b4),
				("seed", 0x1b8),
				("seed_name", 0x1bc),
				("final_aridity", 0x1c8),
				("final_barbarian_activity", 0x1cc),
				("final_landmass", 0x1d0),
				("final_ocean_coverage", 0x1d4),
				("final_temperature", 0x1d8),
				("final_age", 0x1dc),
				("final_world_size", 0x1e0),
				("final_civs", 0x1e4),
				("seafaring", 0x260),
			],
		);
	}

	#[test]
	fn custom_leader() {
		check::<crate::new_game::CustomLeader>(
			0xb8,
			&[
				("leader_title", 0x20),
				("formal_name", 0x38),
				("noun", 0x60),
				("adjective", 0x88),
				("gender", 0xb0),
				("unknown_b4", 0xb4),
			],
		);
	}

	#[test]
	fn small_records() {
		check::<crate::audio::MusicTrack>(0x1c, &[("introduction_count", 0x18)]);
		check::<crate::audio::AudioEvent>(0x10c, &[("sound", 0x104), ("enabled", 0x108)]);
		check::<crate::espionage::EspionageChoice>(0x08, &[("level", 0x04)]);
		check::<crate::city::BuildingEntry>(0xc, &[("civ", 0x4), ("culture", 0x8)]);
		check::<crate::city::CityOrder>(0x8, &[("type", 0x4)]);
		check::<crate::unit::TileUnitSlot>(0x8, &[("unit", 0x4)]);
		check::<crate::unit::TileHolders>(
			0x14,
			&[("occupier", 0x08), ("owner", 0x0c), ("holder", 0x10)],
		);
		check::<crate::player::PlayerHashBucket>(8, &[("value", 4)]);
		check::<crate::random::Random>(0x4, &[("state", 0x0)]);
		check::<crate::player::TripleNode>(0x18, &[("item", 0x04), ("next", 0x10), ("prev", 0x14)]);
		check::<crate::unit_id_list::UnitIdNode>(
			0x10,
			&[("id", 0x04), ("next", 0x08), ("prev", 0x0c)],
		);
		check::<crate::unit_id_list::UnitIdList>(
			0x10,
			&[("count", 0x04), ("first", 0x08), ("last", 0x0c)],
		);
		check::<crate::net::net_queue::QueueNode>(0x8, &[("message", 0x0), ("next", 0x4)]);
		check::<crate::net::net_queue::NetQueue>(0x24, &[("head", 0x1c), ("cursor", 0x20)]);
		check::<crate::id_list::IdSlot<crate::unit::UnitRef>>(
			0x8,
			&[("next_free", 0x0), ("item", 0x4)],
		);
	}

	#[test]
	fn tile_units() {
		check::<crate::unit::TileUnits>(
			0x1c,
			&[
				("slots", 0x04),
				("free_head", 0x08),
				("free_count", 0x0c),
				("last", 0x10),
				("capacity", 0x14),
				("no_unit", 0x18),
			],
		);
	}

	#[test]
	fn records() {
		check::<crate::palace::Palace>(
			0xb0,
			&[
				("achievements", 0x1c),
				("parts", 0x20),
				("levels_offered", 0xa0),
				("levels_built", 0xa4),
				("built", 0xa8),
				("levels_to_build", 0xac),
			],
		);
		check::<crate::score::HistoryTurn>(
			0x28,
			&[
				("next", 0x04),
				("turn", 0x08),
				("year", 0x0c),
				("count", 0x10),
				("players", 0x14),
				("power", 0x18),
				("scores", 0x1c),
				("cultures", 0x20),
				("victory_points", 0x24),
			],
		);
		check::<crate::score::History>(
			0x40,
			&[
				("turn_count", 0x1c),
				("players", 0x20),
				("first", 0x24),
				("last", 0x28),
				("top_cities", 0x2c),
			],
		);
		check::<crate::tutorial::Tutorial>(
			0x2794,
			&[
				("on", 0x1c),
				("city_lessons_given", 0x1d),
				("given", 0x20),
				("texts", 0x2784),
			],
		);
	}

	#[test]
	fn network() {
		check::<crate::animation_queue::Queues>(
			0x7a26c - 0x2268,
			&[
				("unit", 0x4268 - 0x2268),
				("action", 0x20268 - 0x2268),
				("time", 0x3a268 - 0x2268),
				("move_unit", 0x44268 - 0x2268),
				("move_time", 0x6a268 - 0x2268),
				("moves_changed", 0x72268 - 0x2268),
				("other", 0x7226c - 0x2268),
			],
		);
		check::<crate::net::meetings::MpMeetings>(0x8c, &[("kinds", 0x0c)]);
		check::<crate::net::meetings::MpPendingDeal>(
			0x34,
			&[
				("message", 0x04),
				("arg", 0x08),
				("civ", 0x0c),
				("no_audience", 0x10),
				("meeting", 0x11),
				("their_proposal", 0x12),
				("our_offers", 0x14),
				("their_offers", 0x24),
			],
		);
		check::<crate::net::mp_player::Record>(
			crate::net::mp_player::size,
			&[
				("name", 0x004),
				("title", 0x414),
				("gender", 0x518),
				("unknown_51c", 0x51c),
				("slot", 0x620),
				("ready", 0x624),
				("unknown_628", 0x628),
				("civ", 0x62c),
				("player", 0x630),
				("kind", 0x634),
				("repeat_unit_production", 0x638),
			],
		);
		assert_eq!(
			civ3_base::original_offset!(crate::net::mp_player::Record, "player")
				- civ3_base::original_offset!(crate::net::mp_player::Record, "name"),
			crate::net::mp_player::player_at
		);
		check::<crate::net::message::MessageHead>(
			crate::net::message::head_size,
			&[
				("kind", 0x04),
				("to", 0x0c),
				("to_id", 0x1c),
				("due_step", 0x28),
			],
		);
		check::<crate::net::mp_object::MpObject>(
			0x7bfd4,
			&[
				("unknown_1c", 0x1c),
				("step", 0x20),
				("clock", 0x24),
				("game_type", 0x28),
				("turn_timer", 0x2c),
				("progress_from", 0x30),
				("progress_to", 0x34),
				("running", 0x38),
				("turn_begun", 0x39),
				("fought", 0x3a),
				("go_replied", 0x3b),
				("draw_kept", 0x3bf),
				("in_audience", 0x423),
				("dropped", 0x424),
				("go_replied_at", 0x430),
				("draws", 0x1240),
				("go_at", 0x2050),
				("step_began", 0x2054),
				("latency", 0x2058),
				("latency_step", 0x205c),
				("steps_since_reset", 0x2060),
				("deferred_popup", 0x2064),
				("deferred_args", 0x2068),
				("clock_started", 0x2078),
				("turn_player", 0x207c),
				("most_idle_units", 0x2080),
				("most_cities", 0x2084),
				("weighed_step", 0x2088),
				("pauses", 0x208c),
				("audience_wait", 0x209c),
				("interval", 0x211c),
				("elimination_step", 0x2120),
				("end_turn_step", 0x2124),
				("unknown_2128", 0x2128),
				("turn_done", 0x2129),
				("player_marks", 0x2132),
				("online_rand_noise", 0x213b),
				("paused", 0x213d),
				("resynching", 0x213e),
				("unknown_213f", 0x213f),
				("game_end_running", 0x2140),
				("run_sent", 0x2141),
				("battle_tiles", 0x2164),
				("fighting", 0x2168),
				("animating", 0x2169),
				("waiting", 0x216a),
				("end_requested", 0x216b),
				("queue", 0x216c),
				("attacks", 0x2190),
				("we_have_not_accepted", 0x21a0),
				("they_have_not_accepted", 0x21a4),
				("un_votes", 0x21a8),
				("un_voted", 0x2228),
				("un_candidates", 0x2248),
				("animation_queues", crate::animation_queue::Queues::at),
				("meetings", crate::net::mp_object::MpObject::meetings_at),
				(
					"pending_deal",
					crate::net::mp_object::MpObject::pending_deal_at,
				),
				("city_flags", crate::net::mp_object::MpObject::city_flags_at),
			],
		);
	}

	fn range(r: SavedRange) -> (u32, u32) {
		(r.file_first, r.size())
	}

	// Saved byte range (file offset and size) for each record block.
	#[test]
	fn saved_ranges() {
		assert_eq!(range(crate::game::date_block), (0x1c, 0x54));
		assert_eq!(range(crate::city::city_buildings_block), (0x20, 4));
		assert_eq!(range(crate::city::city_population_block), (0x1c, 8));
		assert_eq!(range(crate::city::bitmap_block), (0x1c, 0x28));
		assert_eq!(range(crate::city::citizen_block), (0x20, 0x12c));
		assert_eq!(range(crate::player::culture_block), (0x1c, 0x10));
		assert_eq!(range(crate::player::espionage_block), (0x1c, 0x20));
		assert_eq!(range(crate::palace::palace_block), (0x1c, 0x94));
		assert_eq!(range(crate::tutorial::tutorial_block), (0x1c, 0x5c));
	}
}

/// A record's block moves its fields at their file offsets.
mod blocks {
	use civ3_base::layout::{read_block, write_block};

	#[test]
	fn a_citizens_block_round_trips() {
		let citizen = crate::city::Citizen {
			status: 1,
			tile: 2,
			tip: civ3_base::FixedString::from_text(b"tip"),
			mood: 3,
			owner_turn: -1,
			..Default::default()
		};
		let range = crate::city::citizen_block;
		let mut payload = vec![0xee; range.size() as usize];
		write_block(&citizen, &range, &mut payload);
		assert_eq!(&payload[..5], &[1, 2, b't', b'i', b'p']);
		assert_eq!(&payload[0x128 - 0x20..0x12c - 0x20], &3i32.to_le_bytes());
		assert_eq!(&payload[0x148 - 0x20..], &(-1i32).to_le_bytes());
		let mut back = crate::city::Citizen::default();
		read_block(&mut back, &range, &payload);
		assert_eq!(
			(back.status, back.tile, back.tip.view(), back.mood),
			(1, 2, &b"tip"[..], 3)
		);
		assert_eq!(back.owner_turn, -1);
	}

	#[test]
	fn the_game_record_saves_its_listed_fields() {
		let mut game = crate::game::Game {
			turn: 0x1234,
			password: civ3_base::FixedString::from_text(b"pw"),
			..Default::default()
		};
		game.unknown_340[10] = 7;
		let range = civ3_base::saved!(crate::game::Game, "save_nonce", "unknown_340");
		assert_eq!((range.file_first, range.size()), (0x1c, 0x36c - 0x1c));
		let mut payload = vec![0; range.size() as usize];
		write_block(&game, &range, &mut payload);
		assert_eq!(&payload[0x54 - 0x1c..0x58 - 0x1c], &0x1234i32.to_le_bytes());
		assert_eq!(&payload[0x15d - 0x1c..0x15f - 0x1c], b"pw");
		assert_eq!(&payload[0x368 - 0x1c..], &7i32.to_le_bytes());
	}
}
