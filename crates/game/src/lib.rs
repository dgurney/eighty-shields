//! The rules: `GameState`, the game's classes, BIQ, the saves and their records,
//! the multiplayer object's data, and the value hash's walk of the game.
#![forbid(unsafe_code)]
// Game functions keep the original binary's parameters, read or not.
#![allow(unused_variables)]
// Names keep the original binary's symbol spellings.
#![allow(
	non_camel_case_types,
	non_upper_case_globals,
	non_snake_case,
	clippy::module_inception
)]
// Game functions keep the original binary's parameter lists.
#![allow(clippy::too_many_arguments)]

pub mod ai;
pub mod animation_queue;
pub mod audio;
pub mod audio_policy;
pub mod biq;
pub mod city;
pub mod combat;
pub mod constants;
pub mod dates;
pub mod diplomacy;
pub mod enemy_scan;
pub mod engine;
pub mod espionage;
pub mod fighter;
pub mod folded_methods;
pub mod game;
pub mod game_record;
pub mod game_start;
pub mod game_statics;
pub mod hall_of_fame;
pub mod id_list;
pub mod image_strings;
pub mod install;
pub mod int_vector;
pub mod interface;
pub mod labels;
pub mod list_classes;
pub mod map;
pub mod map_generation;
pub mod map_placement;
pub mod map_queries;
pub mod net;
pub mod new_game;
pub mod object_lifetimes;
pub mod palace;
pub mod path_finder;
pub mod player;
pub mod prefs;
pub mod random;
pub mod remarks;
pub mod replay;
pub mod save;
pub mod scenario;
pub mod scenario_load;
pub mod score;
pub mod source_literals;
pub mod start_up;
pub mod state;
pub mod territory;
pub mod tile;
pub mod tile_effect;
pub mod trade_net;
pub mod turn_loop;
pub mod tutorial;
pub mod tutorial_lessons;
pub mod ui;
pub mod unit;
pub mod unit_id_list;
pub mod unit_state;
pub mod victory;
pub mod victory_end;
pub mod win_main;
pub mod world_turn;

#[cfg(any(test, feature = "testing"))]
pub mod testing;

#[cfg(test)]
mod tests {
	#[test]
	fn integers_wrap() {
		// The workspace's profiles turn overflow checks off, as the original's
		// arithmetic wraps.
		let max = std::hint::black_box(i32::MAX);
		assert_eq!(max + 1, i32::MIN);
	}
}
