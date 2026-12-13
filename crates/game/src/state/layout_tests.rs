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
	fn original_painter_and_rule_offsets() {
		use crate::{biq::game_rules::Rules, engine::map_renderer::Civ3Painter};
		use civ3_base::original_offset;

		assert_eq!(original_offset!(Civ3Painter, "grid_line_width"), 0x2c4);
		assert_eq!(original_offset!(Civ3Painter, "highlight_line_width"), 0x2cc);
		assert_eq!(original_offset!(Civ3Painter, "city"), 0x3e94);
		assert_eq!(original_offset!(Rules, "legacy_after_happy_faces[0]"), 0x90);
		assert_eq!(original_offset!(Rules, "legacy_after_happy_faces[1]"), 0x94);
		assert_eq!(original_offset!(Rules, "legacy_after_treasury"), 0xcc);
	}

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
	fn id_list() {
		let expected: &[(&str, u32)] = &[
			("list_header", 0x1c),
			("count", 0x20),
			("ids", 0x24),
			("io", 0x0),
		];
		check::<crate::unit::IdList>(0x34, expected);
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
			("orders", 0x64),
			("automated", 0x68),
			("recon_x", 0x6c),
			("recon_y", 0x70),
			("name", 0x74),
			("goto_x", 0xb0),
			("goto_y", 0xb4),
			("ai_target_x", 0xb8),
			("ai_target_y", 0xbc),
			("path", 0xc0),
			("path_length", 0x1c0),
			("protected_unit_id", 0x1c4),
			("worker_city_id", 0x1c8),
			("unused_saved_word", 0x1cc),
			("army_top_defender", 0x1d0),
			("army_size", 0x1d4),
			("old_protector", 0x1d8),
			("animating_action", 0x1dc),
			("bombard_x", 0x1e0),
			("bombard_y", 0x1e4),
			("stack_move", 0x1e8),
			("princess_type", 0x1ea),
			("princess_race", 0x1ec),
			("charmed", 0x1ed),
			("record_version", 0x1f0),
			("leader_kind", 0x1f4),
			("protectors", 0x1f8),
			("battle.network_action_lock", 0x22c),
			("battle.attack_direction", 0x230),
			("battle.target_x", 0x234),
			("battle.target_y", 0x238),
			("battle.reserved[0]", 0x23c),
			("battle.reserved[1]", 0x240),
			("battle.awaiting_defensive_bombard", 0x244),
			("battle.enemy_id", 0x248),
			("in_selection_cycle", 0x24c),
			("has_animation_focus", 0x24d),
			("in_battle_animation", 0x24e),
			("entering_sight", 0x24f),
			("leaving_sight", 0x250),
			("attack_target_holder", 0x254),
			("network_ready", 0x258),
			("spent", 0x259),
			("screen_rect", 0x25c),
			("unused_screen_rect", 0x26c),
			("animation", 0x27c),
			("io", 0x0),
			("item_vtable", 0x1c),
		];
		check::<crate::unit::Unit>(0x404, expected);
	}

	#[test]
	fn citybuildings() {
		let expected: &[(&str, u32)] = &[("entries", 0x1c), ("count", 0x20), ("io", 0x0)];
		check::<crate::city::BuildingInfo>(0x24, expected);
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
		check::<crate::trash_array::UnitList>(0x18, expected);
	}

	#[test]
	fn citypopulation() {
		let expected: &[(&str, u32)] = &[("specialists", 0x1c), ("size", 0x20), ("io", 0x0)];
		check::<crate::city::PopulationData>(0x24, expected);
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
			("date_marker", 0x6c),
			("io", 0x0),
		];
		check::<crate::game::GameDate>(0x70, expected);
	}

	#[test]
	fn cityctpg() {
		let expected: &[(&str, u32)] = &[
			("record_version", 0x1c),
			("reserved", 0x20),
			("year", 0x24),
			("infected", 0x28),
			("losses", 0x2c),
			("io", 0x0),
		];
		check::<crate::city::CityPlague>(0x30, expected);
	}

	#[test]
	fn city() {
		let expected: &[(&str, u32)] = &[
			("id", 0x20),
			("x", 0x24),
			("y", 0x26),
			("owner", 0x28),
			("owner_padding", 0x29),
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
			("unused_saved_bytes", 0x60),
			("diseased", 0x68),
			("disease_padding", 0x69),
			("draft_count", 0x6c),
			("draft_unhappy_turns", 0x70),
			("low_tower_variants", 0x74),
			("high_tower_variants", 0x8c),
			("resources", 0x9c),
			("hud_drawn", 0xa0),
			("hud_padding", 0xa1),
			("animation_id", 0xa4),
			("buildings", 0xa8),
			("unhappiness", 0xcc),
			("unhappiness_padding", 0xd5),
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
			("plague", 0x388),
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
		check::<crate::trash_array::TrashItem>(0x4, expected);
	}

	#[test]
	fn citizen() {
		let expected: &[(&str, u32)] = &[
			("status", 0x20),
			("tile", 0x21),
			("tip", 0x22),
			("mood", 0x128),
			("head_variant", 0x12c),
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
	fn offer_list() {
		let expected: &[(&str, u32)] = &[
			("count", 0x4),
			("head", 0x8),
			("tail", 0xc),
			("vtable", 0x0),
		];
		check::<crate::player::OfferList>(0x10, expected);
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
			("chance_padding", 0x21),
			("mission", 0x24),
			("kind", 0x28),
			("city", 0x2c),
			("city_owner", 0x30),
			("reserved_mission_arg", 0x34),
			("cost", 0x38),
			("io", 0x0),
		];
		check::<crate::player::Espionage>(0x3c, expected);
	}

	#[test]
	fn tech_queue() {
		let expected: &[(&str, u32)] = &[
			("changed", 0x4),
			("start", 0x8),
			("count", 0xc),
			("items", 0x10),
			("vtable", 0x0),
		];
		check::<crate::player::TechQueue>(0x410, expected);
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
			("power_rank", 0x24),
			("power", 0x28),
			("capital", 0x2c),
			("difficulty", 0x30),
			("government_timer", 0x34),
			("next_military_leader", 0x38),
			("golden_age_end", 0x3c),
			("flags", 0x40),
			("gold_key", 0x44),
			("gold_rest", 0x48),
			("score", 0x4c),
			("barbarian_attack_reported", 0x50),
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
			("contact_cooldown", 0xb30),
			("war_peace_cooldown", 0xbb0),
			("demand_budget", 0xc30),
			("war_weariness_by_player", 0xcb0),
			("at_war", 0xd30),
			("embassy", 0xd50),
			("spy", 0xd70),
			("spy_planting_failed", 0xd90),
			("intruder_threat", 0xdb0),
			("gold_per_turn_paid", 0xe30),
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
			("custom_leader_marker", 0x11b0),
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
			("victory_points_by_source", 0x15b8),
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
			("landmass_flags", 0x1600),
			("exploration_flags", 0x1604),
			("target_city_by_landmass", 0x1608),
			("weakest_target_by_landmass", 0x160c),
			("cities_on_landmass", 0x1610),
			("resource_trades", 0x1614),
			("spare_resources", 0x1618),
			("active_deals", 0x161c),
			("culture", 0x181c),
			("diplomat_espionage", 0x1848),
			("spy_espionage", 0x1884),
			("research_goals", 0x18c0),
			("hotseat_their_offers", 0x1cd0),
			("hotseat_our_offers", 0x1ed0),
			("hash", 0x20d0),
			("io", 0x0),
		];
		check::<crate::player::Leader>(0x20e4, expected);
	}

	#[test]
	fn plague() {
		let expected: &[(&str, u32)] = &[
			("record_version", 0x1c),
			("occurrences", 0x20),
			("reserved", 0x24),
			("start", 0x28),
			("checked", 0x98),
			("io", 0x0),
		];
		check::<crate::game::PlagueInfo>(0x108, expected);
	}

	#[test]
	fn game() {
		let expected: &[(&str, u32)] = &[
			("save_id", 0x1c),
			("preferences", 0x20),
			("flags", 0x24),
			("debug_bits", 0x28),
			("difficulty", 0x2c),
			("reserved_header_word", 0x30),
			("unit_count", 0x34),
			("city_count", 0x38),
			("colony_count", 0x3c),
			("nuclear_events", 0x40),
			("warming_level", 0x44),
			("end_kind", 0x48),
			("winner", 0x4c),
			("un_countdown", 0x50),
			("turn", 0x54),
			("legacy_year", 0x58),
			("random", 0x5c),
			("reserved_roster_word", 0x60),
			("human_players", 0x64),
			("active_players", 0x68),
			("active_races", 0x6c),
			("barbarian_tribes_in_use", 0x70),
			("players_by_rank", 0xbc),
			("reserved_after_rankings", 0x13c),
			("continent_count", 0x140),
			("last_player", 0x144),
			("airbase_count", 0x148),
			("victory_location_count", 0x14c),
			("radar_tower_count", 0x150),
			("outpost_count", 0x154),
			("offline_mp_player", 0x158),
			("is_pbem", 0x15c),
			("password", 0x15d),
			("time_limit", 0x264),
			("victory_point_limit", 0x268),
			("turn_limit", 0x26c),
			("elapsed_time_ms", 0x270),
			("un_owner", 0x274),
			("un_voted", 0x278),
			("un_votes", 0x298),
			("un_candidates", 0x318),
			("un_accepted", 0x338),
			("is_offline_mp", 0x339),
			("offline_mp_padding", 0x33a),
			("record_version", 0x33c),
			("victory_conditions", 0x340),
			("gold_for_capture", 0x36c),
			("date", 0x370),
			("plague", 0x3e0),
			("aggression", 0x4e8),
			("elapsed_time_start_ms", 0x4ec),
			("cities_per_continent", 0x4f0),
			("players_with_tech", 0x4f4),
			("wonder_cities", 0x4f8),
			("wonders_built", 0x4fc),
			("building_governor_flags", 0x500),
			("building_governor_flags_often", 0x504),
			("unit_governor_flags", 0x508),
			("unit_governor_flags_often", 0x50c),
			("tech_governor_flags", 0x510),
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
	fn small_records() {
		check::<crate::city::CityOrder>(0x8, &[("type", 0x4)]);
		check::<crate::random::Civ3Random>(0x4, &[("state", 0x0)]);
		check::<crate::unit_id_list::UnitIdList>(
			0x10,
			&[("count", 0x04), ("first", 0x08), ("last", 0x0c)],
		);
		check::<crate::net::net_queue::NetQueue>(0x24, &[("head", 0x1c), ("cursor", 0x20)]);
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
		check::<crate::tutorial::Civ3Tutorial>(
			0x2794,
			&[
				("active", 0x1c),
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
				("bomber", 0x7226c - 0x2268),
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
		check::<crate::net::mp_player::PlayerData>(
			crate::net::mp_player::SIZE,
			&[
				("name", 0x004),
				("title", 0x414),
				("gender", 0x518),
				("unused_text", 0x51c),
				("slot", 0x620),
				("ready", 0x624),
				("reserved", 0x628),
				("civ", 0x62c),
				("player", 0x630),
				("kind", 0x634),
				("repeat_unit_production", 0x638),
			],
		);
		assert_eq!(
			civ3_base::original_offset!(crate::net::mp_player::PlayerData, "player")
				- civ3_base::original_offset!(crate::net::mp_player::PlayerData, "name"),
			crate::net::mp_player::PLAYER_AT
		);
		check::<crate::net::message::MessageHead>(
			crate::net::message::HEAD_SIZE,
			&[
				("kind", 0x04),
				("to", 0x0c),
				("peer_id", 0x1c),
				("receive_buffer_handle", 0x20),
				("sender_context", 0x24),
				("due_turn_slice", 0x28),
				("turn_slice_elapsed_ms", 0x2c),
			],
		);
		check::<crate::net::civ3_peer::Civ3Peer>(
			0x7bfd4,
			&[
				("use_network_player_id", 0x1c),
				("turn_slice", 0x20),
				("clock", 0x24),
				("game_type", 0x28),
				("turn_timer", 0x2c),
				("progress_from", 0x30),
				("progress_to", 0x34),
				("running", 0x38),
				("turn_begun", 0x39),
				("fought", 0x3a),
				("checked_in", 0x3b),
				("draw_kept", 0x3bf),
				("in_audience", 0x423),
				("dropped", 0x424),
				("checked_in_at", 0x430),
				("draws", 0x1240),
				("go_at", 0x2050),
				("turn_slice_started_at", 0x2054),
				("turn_slice_ms", 0x2058),
				("last_metering_slice", 0x205c),
				("turn_slices_since_reset", 0x2060),
				("deferred_popup", 0x2064),
				("deferred_args", 0x2068),
				("clock_started", 0x2078),
				("turn_player", 0x207c),
				("most_idle_units", 0x2080),
				("most_cities", 0x2084),
				("weighed_step", 0x2088),
				("pauses", 0x208c),
				("audience_wait", 0x209c),
				("turn_slices_between_faction_upkeep", 0x211c),
				("elimination_slice", 0x2120),
				("end_turn_slice", 0x2124),
				("deferred_popup_checked", 0x2128),
				("turn_done", 0x2129),
				("player_marks", 0x2132),
				("online_rand_noise", 0x213b),
				("paused", 0x213d),
				("resynching", 0x213e),
				("un_vote_prompt_pending", 0x213f),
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
				("animation_queues", crate::animation_queue::Queues::AT),
				("meetings", crate::net::civ3_peer::Civ3Peer::MEETINGS_AT),
				(
					"pending_deal",
					crate::net::civ3_peer::Civ3Peer::PENDING_DEAL_AT,
				),
				("city_flags", crate::net::civ3_peer::Civ3Peer::CITY_FLAGS_AT),
			],
		);
	}

	fn range(r: SavedRange) -> (u32, u32) {
		(r.file_first, r.size())
	}

	// Saved byte range (file offset and size) for each record block.
	#[test]
	fn saved_ranges() {
		assert_eq!(range(crate::game::DATE_BLOCK), (0x1c, 0x54));
		assert_eq!(range(crate::city::CITY_BUILDINGS_BLOCK), (0x20, 4));
		assert_eq!(range(crate::city::CITY_POPULATION_BLOCK), (0x1c, 8));
		assert_eq!(range(crate::city::BITMAP_BLOCK), (0x1c, 0x28));
		assert_eq!(range(crate::city::CITIZEN_BLOCK), (0x20, 0x12c));
		assert_eq!(range(crate::player::CULTURE_BLOCK), (0x1c, 0x10));
		assert_eq!(range(crate::player::ESPIONAGE_BLOCK), (0x1c, 0x20));
		assert_eq!(range(crate::palace::PALACE_BLOCK), (0x1c, 0x94));
		assert_eq!(range(crate::tutorial::TUTORIAL_BLOCK), (0x1c, 0x5c));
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
		let range = crate::city::CITIZEN_BLOCK;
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
		game.victory_conditions[10] = 7;
		let range = civ3_base::saved!(crate::game::Game, "save_id", "victory_conditions");
		assert_eq!((range.file_first, range.size()), (0x1c, 0x36c - 0x1c));
		let mut payload = vec![0; range.size() as usize];
		write_block(&game, &range, &mut payload);
		assert_eq!(&payload[0x54 - 0x1c..0x58 - 0x1c], &0x1234i32.to_le_bytes());
		assert_eq!(&payload[0x15d - 0x1c..0x15f - 0x1c], b"pw");
		assert_eq!(&payload[0x368 - 0x1c..], &7i32.to_le_bytes());
	}
}
