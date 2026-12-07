//! The interface: the window system, controls, screens, advisors, the map view,
//! the animator, popups, and the network game.
#![forbid(unsafe_code)]
// Functions keep the original's parameters, read or not.
#![allow(unused_variables)]
// `main` is the main screen's module, not a binary's root.
#![allow(special_module_name)]
// Names keep the original symbols' spelling.
#![allow(
	non_camel_case_types,
	non_upper_case_globals,
	non_snake_case,
	clippy::module_inception
)]

pub mod advisor_base;
pub mod advisor_culture;
pub mod advisor_demographics;
pub mod advisor_domestic;
pub mod advisor_espionage;
pub mod advisor_foreign;
pub mod advisor_military;
pub mod advisor_military_text;
pub mod advisor_science;
pub mod advisor_spaceship;
pub mod advisor_text;
pub mod advisor_trade;
pub mod advisor_tree;
pub mod advisor_wonders;
pub mod advisors;
pub mod advisors_form;
pub mod aerial_view;
pub mod aerial_view_parts;
pub mod animator;
pub mod animator_state;
pub mod art;
pub mod art_loader;
pub mod check_box;
pub mod choice_grid;
pub mod city;
pub mod city_draw;
pub mod city_form;
pub mod civilopedia;
pub mod civilopedia_entry;
pub mod civilopedia_page;
pub mod civilopedia_records;
pub mod civilopedia_section;
pub mod classes;
pub mod context_menu;
pub mod control_node;
pub mod controls;
pub mod credits;
pub mod diplomacy;
pub mod diplomacy_click;
pub mod diplomacy_draw;
pub mod diplomacy_form;
pub mod diplomacy_text;
pub mod dispatch;
pub mod drop_list;
pub mod edit_field;
pub mod end_screens;
pub mod engine;
pub mod era_splash;
pub mod file_browser;
pub mod file_window;
pub mod front_end;
pub mod game;
pub mod game_menu;
pub mod game_popup;
pub mod game_report;
pub mod gamespy_connecting;
pub mod gamespy_staging;
pub mod governor;
pub mod hall_of_fame_screen;
pub mod history_book;
pub mod image_strings;
pub mod interface_art;
pub mod leader_art;
pub mod libs;
pub mod list_box;
pub mod list_part;
pub mod main;
pub mod main_screen;
pub mod map;
pub mod map_view;
pub mod menu_bar;
pub mod mp;
pub mod mp_filters;
pub mod mp_joining;
pub mod mp_lobby;
pub mod mp_setup_screen;
pub mod mp_waiting;
pub mod net;
pub mod palace_view;
pub mod picker;
pub mod player_setup;
pub mod popup;
pub mod preferences_screen;
pub mod radio_list;
pub mod remaster_settings;
pub mod replay_screen;
pub mod scenario_art;
pub mod scenario_list;
pub mod screen_statics;
pub mod screens;
pub mod scroll_bar;
pub mod source_literals;
pub mod state;
pub mod text_field;
pub mod text_field_group;
pub mod text_spill;
pub mod tutorial_popup;
pub mod ui_classes;
pub mod ui_styles;
pub mod unit_draw;
pub mod victory_status;
pub mod victory_status_text;
pub mod window_defaults;
pub mod windows;
pub mod wonder_splash;

#[cfg(test)]
mod testing;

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
