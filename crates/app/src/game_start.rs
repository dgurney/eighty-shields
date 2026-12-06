//! The game's process made ready (its owner states with the globals'
//! initial values, the interface installed), the game objects'
//! construction in the order of the original's initializer sequence at
//! 0x00680004..0x006803c0, called directly, without the C runtime's
//! initializer walker, command-line and environment set-up or WinMain
//! wrapper, then WinMain and the process's exit.

use civ3_engine::state::EngineState;
use civ3_engine::timer::TimerSink;
use civ3_engine::window::message_pump::timer_flush_messages;
use civ3_game::game_statics::{self as statics, Destroyer};
use civ3_game::state::GameState;
use civ3_jgl::graphsy::GraphsyRef;
use civ3_ui::engine::window::window_statics::ExitDestroyer;
use civ3_ui::state::{InterfaceState, UiCx};

use crate::game::win_main::win_main;

/// The game's process: the owner states of the game's globals, which the
/// application lends as one context to everything it calls.
pub struct GameProcess {
	pub gs: Box<GameState>,
	pub es: Box<EngineState>,
	pub ui: Box<InterfaceState>,
}

impl GameProcess {
	/// The context of the three states, which every pump of the host's and
	/// jgl's events takes as the game (`civ3_window::Game`) and the event
	/// sink (`civ3_jgl::graphsy::EventSink`).
	pub fn cx(&mut self) -> UiCx<'_> {
		UiCx::new(&mut self.gs, &mut self.es, &mut self.ui)
	}
}

/// The process made ready for the game's objects: the globals' initial
/// values (the owner states built with them, the engine's first, as
/// the others make their objects at fixed places in its arenas); the
/// interface installed, which here is the interface's state that every
/// context lends the rules as their `Interface` (`UiCx::rules`); the
/// game's thread given its id. The repeated-rounds check hashes the owner
/// states through the context (`civ3_window::Game::state_hash`).
pub fn initialize_game_process() -> GameProcess {
	let mut es = Box::new(EngineState::new());
	let gs = GameState::new(&mut es);
	let ui = Box::new(InterfaceState::new(&mut es));
	civ3_core::process::attach_thread_id();
	GameProcess { gs, es, ui }
}

/// The list that a static object's constructor registered its exit
/// destructor with: each owner state keeps its own, as their destructors
/// need it, and the scenario's, which its constructor leaves to the game.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Registered {
	Engine,
	Game,
	Interface,
	Scenario,
}

/// The order in which the static objects' constructors registered their
/// exit destructors across the owners' lists, which the C runtime's atexit
/// keeps as one list: the exit runs them in reverse.
#[derive(Debug, Default)]
pub struct ExitOrder(pub Vec<Registered>);

/// The flushes of the posted timer ticks that a destructor asks for, held
/// back until it is done.
#[derive(Default)]
struct HeldFlushes(Vec<Option<GraphsyRef>>);

impl TimerSink for HeldFlushes {
	fn flush_timer_messages(&mut self, graphics: Option<GraphsyRef>) -> u32 {
		self.0.push(graphics);
		0
	}
}

/// The lengths of the owners' lists of exit destructors.
fn registered(cx: &UiCx<'_>) -> [usize; 3] {
	[
		cx.es.exit_destructors.len(),
		cx.gs.exit_destroyers.len(),
		cx.ui.exit_destroyers.len(),
	]
}

impl ExitOrder {
	/// A static object constructed by `construct`, the exit destructors it
	/// registered noted in their place.
	fn made<R>(&mut self, cx: &mut UiCx<'_>, construct: impl FnOnce(&mut UiCx<'_>) -> R) {
		let before = registered(cx);
		construct(cx);
		let after = registered(cx);
		let owners = [Registered::Engine, Registered::Game, Registered::Interface];
		for (k, owner) in owners.into_iter().enumerate() {
			for _ in before[k]..after[k] {
				self.0.push(owner);
			}
		}
	}

	/// The exit destructors run, the last registered first, each taken off
	/// its owner's list.
	pub fn run(&mut self, cx: &mut UiCx<'_>) {
		while let Some(owner) = self.0.pop() {
			match owner {
				Registered::Engine => {
					let destructor = cx
						.es
						.exit_destructors
						.pop()
						.expect("an engine destructor in its place");
					destructor(cx.es);
				}
				Registered::Game => {
					let destroy: Destroyer = cx
						.gs
						.exit_destroyers
						.pop()
						.expect("a game destroyer in its place");
					if destroy == Destroyer::input_timer_destroy {
						// The timer's reset flushes the posted ticks, which
						// are handled through the context once it is done.
						let mut held = HeldFlushes::default();
						statics::input_timer_destroy(cx.gs, cx.es, &mut held);
						for graphics in held.0 {
							timer_flush_messages(graphics, cx);
						}
					} else {
						statics::run_exit_destroyer(&mut cx.rules(), destroy);
					}
				}
				Registered::Interface => {
					let destroy: ExitDestroyer = cx
						.ui
						.exit_destroyers
						.pop()
						.expect("an interface destroyer in its place");
					destroy.call(cx);
				}
				Registered::Scenario => {
					civ3_game::save::scenario_life::static_destroy(&mut cx.rules());
				}
			}
		}
	}
}

/// Every static object's constructor in the order of the C runtime's table of
/// initialisers (0x00680004..0x006803c0; `initialize_game_objects`), the
/// interface's, the game's, the scenario's and the engine's mixed as the
/// original's table lists them: they share the C runtime's rand state, the
/// engine's arenas and the one order of the exit destructors, so this is the
/// one place that states it. The static objects' lifetimes need no start
/// (`civ3_core::lifetime`), and the C runtime's rand state is the engine's
/// (`es.rand`), which the value hash's walk reads.
pub fn initialize_game_objects(cx: &mut UiCx<'_>, exits: &mut ExitOrder) {
	use civ3_engine::graphics::{
		engine_check_box_sprites as check_boxes, palette_list, snippet_sprites,
	};
	use civ3_engine::text::text_fields;
	use civ3_engine::{audio_boot, engine_statics};
	use civ3_game::audio_policy as audio;
	use civ3_ui::art::{art_statics as art, interface_art};
	use civ3_ui::controls::{button_input, file_browser_setup, list_part};
	use civ3_ui::engine::engine_start;
	use civ3_ui::engine::window::{debug_window, window_statics};
	use civ3_ui::mp::{
		gamespy_connecting, gamespy_staging, mp_filters, mp_joining, mp_lobby, mp_setup_session,
		mp_waiting,
	};
	use civ3_ui::net::layer_state;
	use civ3_ui::screens::{interface_statics, screen_statics as screens};

	let s = exits;
	s.made(cx, |cx| statics::unit_art_initialize(&mut cx.rules()));
	s.made(cx, civ3_ui::city::aerial_view::aerial_view_static_init);
	s.made(
		cx,
		civ3_ui::city::city_form_life::city_form_static_initialize,
	);
	s.made(
		cx,
		civ3_ui::city::city_form_methods::luxury_list_static_initialize,
	);
	s.made(cx, interface_statics::advisor_words_initialize);
	s.made(cx, |cx| statics::trivial_static_initialize(cx.gs));
	s.made(cx, |cx| civ3_game::net::mp_object::init(cx.gs));
	s.made(cx, mp_joining::mp_joining_static_initialize);
	s.made(cx, layer_state::layer_initialize);
	s.made(cx, mp_filters::mp_filters_static_initialize);
	s.made(cx, mp_waiting::mp_waiting_static_initialize);
	s.made(cx, mp_lobby::mp_lobby_static_initialize);
	s.made(cx, mp_setup_session::mp_session_static_initialize);
	s.made(cx, mp_setup_session::mp_empty_static_initialize);
	s.made(cx, mp_setup_session::mp_player_records_static_initialize);
	s.made(cx, mp_setup_session::mp_slots_static_initialize);
	s.made(cx, gamespy_staging::gamespy_staging_static_initialize);
	s.made(cx, layer_state::layer_log_initialize);
	s.made(cx, layer_state::received_initialize);
	s.made(cx, layer_state::hosts_initialize);
	s.made(cx, screens::advisors_initialize);
	s.made(cx, screens::popup_form_initialize);
	s.made(cx, screens::notice_popup_initialize);
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 21));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 20));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 19));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 18));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 17));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 16));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 15));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 14));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 13));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 12));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 11));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 10));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 9));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 8));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 7));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 6));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 5));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 4));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 3));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 2));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 1));
	s.made(cx, |cx| screens::unused_popup_sprite_initialize(cx, 0));
	s.made(cx, screens::campaign_screen_initialize);
	s.made(cx, |cx| {
		statics::campaign_record_initialize(&mut cx.rules())
	});
	s.made(cx, interface_statics::citizen_art_initialize);
	s.made(cx, interface_statics::unread_spaceship_colors_initialize);
	s.made(
		cx,
		interface_statics::unread_spaceship_ready_colors_initialize,
	);
	// The scenario's constructor leaves its exit destructor to the game.
	s.made(cx, |cx| {
		civ3_game::save::scenario_life::static_init(&mut cx.rules())
	});
	s.0.push(Registered::Scenario);
	s.made(cx, screens::civilopedia_initialize);
	s.made(cx, screens::civilopedia_covers_initialize);
	s.made(cx, screens::main_screen_initialize);
	s.made(cx, screens::right_click_menu_initialize);
	s.made(cx, |cx| statics::input_timer_initialize(cx.gs));
	s.made(cx, screens::unused_game_popup_a_initialize);
	s.made(cx, screens::unused_game_popup_b_initialize);
	s.made(cx, screens::menu_unit_items_initialize);
	s.made(cx, |cx| statics::lava_initialize(cx.gs));
	s.made(cx, screens::credits_initialize);
	s.made(cx, screens::culture_advisor_initialize);
	s.made(cx, |cx| statics::save_guid_initialize(cx.gs));
	s.made(cx, screens::demographics_initialize);
	s.made(cx, screens::diplomacy_form_initialize);
	s.made(cx, screens::domestic_advisor_initialize);
	s.made(cx, screens::era_splash_initialize);
	s.made(cx, screens::espionage_screen_initialize);
	s.made(cx, screens::unused_form_initialize);
	s.made(cx, |cx| statics::path_finder_initialize(cx.gs));
	s.made(cx, screens::foreign_advisor_initialize);
	s.made(cx, |cx| audio::unused_playlist_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::menu_sound_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::credits_sound_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::unit_sounds_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::interface_sounds_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::diplomacy_sounds_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::button_hover_sound_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::ok_click_sound_initialize(cx.gs, cx.es));
	s.made(cx, |cx| audio::diplomacy_sound_initialize(cx.gs, cx.es));
	s.made(cx, |cx| statics::city_list_initialize(cx.gs));
	s.made(cx, |cx| statics::colony_list_initialize(cx.gs));
	s.made(cx, |cx| statics::airbase_list_initialize(cx.gs));
	s.made(cx, |cx| statics::radar_tower_list_initialize(cx.gs));
	s.made(cx, |cx| statics::outpost_list_initialize(cx.gs));
	s.made(cx, |cx| statics::victory_location_list_initialize(cx.gs));
	s.made(cx, |cx| statics::unit_list_initialize(cx.gs));
	s.made(cx, |cx| statics::tile_units_initialize(cx.gs));
	s.made(cx, |cx| statics::players_initialize(cx.gs));
	s.made(cx, |cx| statics::game_initialize(cx.gs));
	s.made(cx, |cx| {
		statics::opengl_renderer_initialize(&mut cx.rules())
	});
	s.made(cx, interface_statics::cursor_sprites_initialize);
	s.made(cx, gamespy_connecting::gamespy_connecting_static_initialize);
	s.made(cx, civ3_ui::city::governor::governor_static_initialize);
	s.made(cx, screens::history_book_initialize);
	s.made(cx, screens::hall_of_fame_initialize);
	s.made(cx, |cx| statics::history_initialize(cx.gs));
	s.made(cx, interface_statics::victory_status_initialize);
	s.made(cx, art::popup_border_centre_surface_initialize);
	s.made(cx, art::progress_frame_background_initialize);
	s.made(cx, art::popup_background_surface_initialize);
	s.made(cx, art::control_style_backgrounds_initialize);
	s.made(cx, art::foreign_deals_sprite_initialize);
	s.made(cx, art::exit_box_sprite_initialize);
	s.made(cx, art::harbour_icon_initialize);
	s.made(cx, art::airport_icon_initialize);
	s.made(cx, art::barracks_icon_initialize);
	s.made(cx, art::unit_oval_sprite_initialize);
	s.made(cx, art::unit_oval_zoomed_out_sprite_initialize);
	s.made(cx, art::domestic_gold_icon_initialize);
	s.made(cx, art::popup_border_bottom_initialize);
	s.made(cx, art::popup_border_bottom_left_initialize);
	s.made(cx, art::popup_border_bottom_right_initialize);
	s.made(cx, art::popup_border_left_initialize);
	s.made(cx, art::popup_border_right_initialize);
	s.made(cx, art::popup_border_top_initialize);
	s.made(cx, art::popup_border_top_left_initialize);
	s.made(cx, art::popup_border_top_right_initialize);
	s.made(cx, art::progress_border_bottom_initialize);
	s.made(cx, art::progress_border_bottom_left_initialize);
	s.made(cx, art::progress_border_bottom_right_initialize);
	s.made(cx, art::progress_border_top_initialize);
	s.made(cx, art::progress_border_left_initialize);
	s.made(cx, art::progress_border_right_initialize);
	s.made(cx, art::progress_border_top_left_initialize);
	s.made(cx, art::progress_border_top_right_initialize);
	s.made(cx, art::scroll_track_sprite_initialize);
	s.made(cx, art::slider_track_sprite_initialize);
	s.made(cx, art::small_scroll_track_sprite_initialize);
	s.made(cx, art::list_bar_sprite_initialize);
	s.made(cx, art::scroll_thumb_sprite_initialize);
	s.made(cx, art::small_scroll_thumb_sprite_initialize);
	s.made(cx, art::worked_elsewhere_sprite_initialize);
	s.made(cx, art::title_background_sprite_initialize);
	s.made(cx, art::foreign_trade_tab_sprite_initialize);
	s.made(cx, art::foreign_tab_sprite_initialize);
	s.made(cx, art::advisor_button_sprites_initialize);
	s.made(cx, art::control_border_bottoms_initialize);
	s.made(cx, art::control_border_bottom_lefts_initialize);
	s.made(cx, art::control_border_bottom_rights_initialize);
	s.made(cx, art::control_border_lefts_initialize);
	s.made(cx, art::control_border_rights_initialize);
	s.made(cx, art::control_border_tops_initialize);
	s.made(cx, art::control_border_top_lefts_initialize);
	s.made(cx, art::control_border_top_rights_initialize);
	s.made(cx, art::close_button_sprites_initialize);
	s.made(cx, art::check_box_sprites_initialize);
	s.made(cx, art::destroyed_city_sprites_initialize);
	s.made(cx, art::exit_x_sprites_initialize);
	s.made(cx, art::city_icon_sprites_initialize);
	s.made(cx, art::advisor_close_sprites_initialize);
	s.made(cx, art::plane_sprites_initialize);
	s.made(cx, art::small_plane_sprites_initialize);
	s.made(cx, art::movement_led_sprites_initialize);
	s.made(cx, art::menu_scroll_arrows_initialize);
	s.made(cx, art::title_button_sprites_initialize);
	s.made(cx, art::ok_button_sprites_initialize);
	s.made(cx, art::scroll_arrow_sprites_initialize);
	s.made(cx, art::small_scroll_arrow_sprites_initialize);
	s.made(cx, art::round_button_sprites_initialize);
	s.made(cx, art::city_sprites_initialize);
	s.made(cx, art::leader_pictures_initialize);
	s.made(cx, |cx| audio::title_sound_initialize(cx.gs, cx.es));
	s.made(cx, interface_art::font_table_static_initialize);
	s.made(cx, |cx| statics::static_palette_initialize(&mut cx.rules()));
	s.made(cx, interface_statics::mp_join_initialize);
	s.made(cx, screens::game_menu_initialize);
	s.made(cx, screens::military_advisor_initialize);
	s.made(cx, |cx| statics::palaces_initialize(cx.gs));
	s.made(cx, screens::palace_view_initialize);
	s.made(cx, |cx| statics::trade_net_initialize(cx.gs));
	s.made(cx, interface_statics::preferences_initialize);
	s.made(cx, |cx| statics::remark_groups_initialize(cx.gs));
	s.made(cx, |cx| statics::replay_city_tiles_initialize(cx.gs));
	s.made(cx, |cx| statics::replay_initialize(cx.gs));
	s.made(cx, screens::replay_screen_initialize);
	s.made(cx, screens::scenario_pane_middle_initialize);
	s.made(cx, screens::scenario_background_initialize);
	s.made(cx, screens::scenario_pane_bottom_initialize);
	s.made(cx, screens::scenario_pane_bottom_left_initialize);
	s.made(cx, screens::scenario_pane_bottom_right_initialize);
	s.made(cx, screens::scenario_pane_left_initialize);
	s.made(cx, screens::scenario_pane_right_initialize);
	s.made(cx, screens::scenario_pane_top_initialize);
	s.made(cx, screens::scenario_pane_top_left_initialize);
	s.made(cx, screens::scenario_pane_top_right_initialize);
	s.made(cx, screens::scenario_icon_bic_initialize);
	s.made(cx, screens::scenario_icon_bix_initialize);
	s.made(cx, screens::scenario_icon_file_initialize);
	s.made(cx, screens::scenario_list_bic_initialize);
	s.made(cx, screens::scenario_list_bix_initialize);
	s.made(cx, screens::scenario_list_biq_initialize);
	s.made(cx, screens::science_advisor_initialize);
	s.made(cx, interface_statics::spaceship_colors_initialize);
	s.made(cx, interface_statics::spaceship_ready_colors_initialize);
	s.made(cx, screens::spaceship_screen_initialize);
	s.made(cx, civ3_ui::advisors::advisor_tree::tech_tree_static_init);
	s.made(cx, screens::tile_info_initialize);
	s.made(cx, screens::trade_advisor_initialize);
	s.made(cx, |cx| statics::deferred_deletions_initialize(cx.gs));
	s.made(cx, screens::tutorial_initialize);
	s.made(cx, |cx| statics::flak_units_initialize(cx.gs));
	s.made(cx, screens::stealth_target_popup_initialize);
	s.made(cx, |cx| {
		statics::stealth_target_candidates_initialize(cx.gs)
	});
	s.made(cx, screens::telepad_popup_initialize);
	s.made(cx, screens::unit_selection_popup_initialize);
	s.made(cx, screens::wonder_movie_initialize);
	s.made(cx, screens::wonders_screen_initialize);
	s.made(cx, |cx| statics::dummy_tile_initialize(cx.gs));
	s.made(cx, |cx| engine_statics::sprite_temporary_initialize(cx.es));
	s.made(cx, |cx| audio_boot::sound_wave_static_initialize(cx.es));
	s.made(cx, |cx| audio_boot::sound_midi_static_initialize(cx.es));
	s.made(cx, |cx| audio_boot::sound_input_static_initialize(cx.es));
	s.made(cx, |cx| palette_list::palette_primary_initialize(cx.es));
	s.made(cx, |cx| palette_list::palette_secondary_initialize(cx.es));
	s.made(cx, |cx| palette_list::palette_list_global_initialize(cx.es));
	s.made(cx, |cx| palette_list::sprite_global_initialize(cx.es));
	s.made(cx, window_statics::engine_init_hook);
	s.made(cx, window_statics::engine_init_surface_a);
	s.made(cx, window_statics::engine_init_surface_b);
	s.made(cx, button_input::control_static_init);
	s.made(cx, list_part::scroll_bar_width_init);
	s.made(cx, |cx| text_fields::text_reader_global_init(cx.es));
	s.made(cx, |cx| text_fields::prefs_value_init(cx.es));
	s.made(cx, |cx| text_fields::prefs_value2_init(cx.es));
	s.made(cx, |cx| text_fields::text_indexes_init(cx.es));
	s.made(cx, |cx| text_fields::text_buffer_init(cx.es));
	s.made(cx, |cx| {
		snippet_sprites::text_sprite_first_initialize(cx.es)
	});
	s.made(cx, |cx| {
		snippet_sprites::text_sprite_third_initialize(cx.es)
	});
	s.made(cx, |cx| {
		snippet_sprites::text_sprite_second_initialize(cx.es)
	});
	s.made(cx, |cx| {
		check_boxes::engine_check_box_sprite_first_initialize(cx.es)
	});
	s.made(cx, |cx| {
		check_boxes::engine_check_box_sprite_second_initialize(cx.es)
	});
	s.made(cx, |cx| {
		check_boxes::engine_check_box_sprite_third_initialize(cx.es)
	});
	s.made(cx, file_browser_setup::file_browser_folder_icon_initialize);
	s.made(cx, file_browser_setup::file_browser_file_icon_initialize);
	s.made(cx, file_browser_setup::file_browser_up_icon_initialize);
	s.made(cx, |cx| {
		civ3_engine::text::fonts::font_global_initialize(cx.es)
	});
	s.made(cx, |cx| engine_statics::unread_dword_initialize(cx.es));
	s.made(cx, debug_window::debug_window_initialize);
	s.made(cx, engine_start::engine_cursor_sprite_init);
}

/// The game objects made, then WinMain, whose result is the process's
/// status, as the C runtime's exit gives it: the static objects' exit
/// destructors, the last registered first, then the platform's
/// (`civ3_core::lifetime::exit`, which flushes the streams and ends the
/// process).
pub fn start_game(mut process: GameProcess) -> ! {
	let mut exits = ExitOrder::default();
	let mut cx = process.cx();
	initialize_game_objects(&mut cx, &mut exits);
	civ3_core::log::log(
		civ3_core::log::Level::Info,
		format_args!("starting game at WinMain"),
	);
	let result = win_main(&mut cx) as u32;
	exits.run(&mut cx);
	civ3_core::lifetime::exit(result)
}
