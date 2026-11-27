// The game objects' construction order is the C++ initializer sequence
// at 0x00680004..0x006803c0. Call their constructors directly, without the
// CRT's initializer walker, command-line/environment setup or WinMain wrapper.
#include "platform/log.h"
#include "game_start.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/engine/native/audio_boot.h"
#include "civ3/engine/native/debug_window.h"
#include "civ3/engine/native/engine_check_box_sprites.h"
#include "civ3/engine/native/engine_start.h"
#include "civ3/engine/native/engine_statics.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/palette_list.h"
#include "civ3/engine/native/snippet_sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_statics.h"
#include "civ3/game/native/audio_static.h"
#include "civ3/game/native/game_statics.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/win_main.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/mp_waiting.h"
#include "civ3/ui/native/advisor_tree.h"
#include "civ3/ui/native/aerial_view.h"
#include "civ3/ui/native/art_statics.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/city_form_life.h"
#include "civ3/ui/native/city_form_methods.h"
#include "civ3/ui/native/file_browser_setup.h"
#include "civ3/ui/native/font_table.h"
#include "civ3/ui/native/gamespy_connecting.h"
#include "civ3/ui/native/governor.h"
#include "civ3/ui/native/list_part.h"
#include "civ3/ui/native/screen_statics.h"
#include "platform/host/autotest.h"
#include "platform/lifetime.h"
#include "platform/module.h"
#include "platform/context.h"
#include "platform/host/process.h"
#include "platform/host/rounds.h"

#include <map>

rc::Cpu& initialize_game_process() {
	civ3::detail::bind_globals();
	platform::host::attach_thread_id();
	platform::host::rounds::set_globals([](const platform::heap::Visitor& visit) {
		// Several views may name the same variable. Hash each owning
		// allocation once, including fields outside partial views.
		static const auto ranges = [] {
			std::map<const void*, size_t> objects;
			for (auto* g = civ3::detail::globals; g; g = g->next)
				if (g->size && g->storage == *g->location)
					objects[g->storage] = std::max(objects[g->storage], g->size);
			return objects;
		}();
		for (const auto& [pointer, bytes] : ranges) visit(pointer, bytes);
	});
	static rc::Cpu context;
	return context;
}

void initialize_game_objects(rc::Cpu& c) {
	platform::lifetime::start(c);
	// The hand-written rand keeps its state in the host (civ3/crt/rand.cpp),
	// where the state hash takes it.
	platform::host::autotest::set_rand_state(civ3::crt::rand_state);
	civ3::game::unit_art_initialize(c);
	civ3::ui::aerial_view_static_init(c);
	civ3::ui::city_form_static_initialize(c);
	civ3::ui::luxury_list_static_initialize(c);
	civ3::game::advisor_words_initialize(c);
	civ3::game::trivial_static_initialize(c);
	civ3::net::init(c);
	civ3::ui::mp_joining_static_initialize(c);
	civ3::net::layer_initialize(c);
	civ3::ui::mp_filters_static_initialize(c);
	civ3::ui::mp_waiting_static_initialize(c);
	civ3::ui::mp_lobby_static_initialize(c);
	civ3::ui::mp_session_static_initialize(c);
	civ3::ui::mp_empty_static_initialize(c);
	civ3::ui::mp_player_records_static_initialize(c);
	civ3::ui::mp_slots_static_initialize(c);
	civ3::ui::gamespy_staging_static_initialize(c);
	civ3::net::layer_log_initialize(c);
	civ3::net::received_initialize(c);
	civ3::net::hosts_initialize(c);
	civ3::ui::advisors_initialize(c);
	civ3::ui::popup_form_initialize(c);
	civ3::ui::notice_popup_initialize(c);
	civ3::ui::unused_popup_sprite_21_initialize(c);
	civ3::ui::unused_popup_sprite_20_initialize(c);
	civ3::ui::unused_popup_sprite_19_initialize(c);
	civ3::ui::unused_popup_sprite_18_initialize(c);
	civ3::ui::unused_popup_sprite_17_initialize(c);
	civ3::ui::unused_popup_sprite_16_initialize(c);
	civ3::ui::unused_popup_sprite_15_initialize(c);
	civ3::ui::unused_popup_sprite_14_initialize(c);
	civ3::ui::unused_popup_sprite_13_initialize(c);
	civ3::ui::unused_popup_sprite_12_initialize(c);
	civ3::ui::unused_popup_sprite_11_initialize(c);
	civ3::ui::unused_popup_sprite_10_initialize(c);
	civ3::ui::unused_popup_sprite_9_initialize(c);
	civ3::ui::unused_popup_sprite_8_initialize(c);
	civ3::ui::unused_popup_sprite_7_initialize(c);
	civ3::ui::unused_popup_sprite_6_initialize(c);
	civ3::ui::unused_popup_sprite_5_initialize(c);
	civ3::ui::unused_popup_sprite_4_initialize(c);
	civ3::ui::unused_popup_sprite_3_initialize(c);
	civ3::ui::unused_popup_sprite_2_initialize(c);
	civ3::ui::unused_popup_sprite_1_initialize(c);
	civ3::ui::unused_popup_sprite_0_initialize(c);
	civ3::ui::campaign_screen_initialize(c);
	civ3::game::campaign_record_initialize(c);
	civ3::game::citizen_art_initialize(c);
	civ3::game::unread_spaceship_colors_initialize(c);
	civ3::game::unread_spaceship_ready_colors_initialize(c);
	civ3::scenario::static_init(c);
	civ3::ui::civilopedia_initialize(c);
	civ3::ui::civilopedia_covers_initialize(c);
	civ3::ui::main_screen_initialize(c);
	civ3::ui::right_click_menu_initialize(c);
	civ3::game::input_timer_initialize(c);
	civ3::ui::unused_game_popup_a_initialize(c);
	civ3::ui::unused_game_popup_b_initialize(c);
	civ3::ui::menu_unit_items_initialize(c);
	civ3::game::lava_initialize(c);
	civ3::ui::credits_initialize(c);
	civ3::ui::culture_advisor_initialize(c);
	civ3::game::save_guid_initialize(c);
	civ3::ui::demographics_initialize(c);
	civ3::ui::diplomacy_form_initialize(c);
	civ3::ui::domestic_advisor_initialize(c);
	civ3::ui::era_splash_initialize(c);
	civ3::ui::espionage_screen_initialize(c);
	civ3::ui::unused_form_initialize(c);
	civ3::game::path_finder_initialize(c);
	civ3::ui::foreign_advisor_initialize(c);
	civ3::game::unused_playlist_initialize(c);
	civ3::game::menu_sound_initialize(c);
	civ3::game::credits_sound_initialize(c);
	civ3::game::unit_sounds_initialize(c);
	civ3::game::interface_sounds_initialize(c);
	civ3::game::diplomacy_sounds_initialize(c);
	civ3::game::button_hover_sound_initialize(c);
	civ3::game::ok_click_sound_initialize(c);
	civ3::game::diplomacy_sound_initialize(c);
	civ3::game::city_list_initialize(c);
	civ3::game::colony_list_initialize(c);
	civ3::game::airbase_list_initialize(c);
	civ3::game::radar_tower_list_initialize(c);
	civ3::game::outpost_list_initialize(c);
	civ3::game::victory_location_list_initialize(c);
	civ3::game::unit_list_initialize(c);
	civ3::game::tile_units_initialize(c);
	civ3::game::players_initialize(c);
	civ3::game::game_initialize(c);
	civ3::game::opengl_renderer_initialize(c);
	civ3::game::cursor_sprites_initialize(c);
	civ3::ui::gamespy_connecting_static_initialize(c);
	civ3::ui::governor_static_initialize(c);
	civ3::ui::history_book_initialize(c);
	civ3::ui::hall_of_fame_initialize(c);
	civ3::game::history_initialize(c);
	civ3::game::victory_status_initialize(c);
	civ3::ui::popup_border_centre_surface_initialize(c);
	civ3::ui::progress_frame_background_initialize(c);
	civ3::ui::popup_background_surface_initialize(c);
	civ3::ui::control_style_backgrounds_initialize(c);
	civ3::ui::foreign_deals_sprite_initialize(c);
	civ3::ui::exit_box_sprite_initialize(c);
	civ3::ui::harbour_icon_initialize(c);
	civ3::ui::airport_icon_initialize(c);
	civ3::ui::barracks_icon_initialize(c);
	civ3::ui::unit_oval_sprite_initialize(c);
	civ3::ui::unit_oval_zoomed_out_sprite_initialize(c);
	civ3::ui::domestic_gold_icon_initialize(c);
	civ3::ui::popup_border_bottom_initialize(c);
	civ3::ui::popup_border_bottom_left_initialize(c);
	civ3::ui::popup_border_bottom_right_initialize(c);
	civ3::ui::popup_border_left_initialize(c);
	civ3::ui::popup_border_right_initialize(c);
	civ3::ui::popup_border_top_initialize(c);
	civ3::ui::popup_border_top_left_initialize(c);
	civ3::ui::popup_border_top_right_initialize(c);
	civ3::ui::progress_border_bottom_initialize(c);
	civ3::ui::progress_border_bottom_left_initialize(c);
	civ3::ui::progress_border_bottom_right_initialize(c);
	civ3::ui::progress_border_top_initialize(c);
	civ3::ui::progress_border_left_initialize(c);
	civ3::ui::progress_border_right_initialize(c);
	civ3::ui::progress_border_top_left_initialize(c);
	civ3::ui::progress_border_top_right_initialize(c);
	civ3::ui::scroll_track_sprite_initialize(c);
	civ3::ui::slider_track_sprite_initialize(c);
	civ3::ui::small_scroll_track_sprite_initialize(c);
	civ3::ui::list_bar_sprite_initialize(c);
	civ3::ui::scroll_thumb_sprite_initialize(c);
	civ3::ui::small_scroll_thumb_sprite_initialize(c);
	civ3::ui::worked_elsewhere_sprite_initialize(c);
	civ3::ui::title_background_sprite_initialize(c);
	civ3::ui::foreign_trade_tab_sprite_initialize(c);
	civ3::ui::foreign_tab_sprite_initialize(c);
	civ3::ui::advisor_button_sprites_initialize(c);
	civ3::ui::control_border_bottoms_initialize(c);
	civ3::ui::control_border_bottom_lefts_initialize(c);
	civ3::ui::control_border_bottom_rights_initialize(c);
	civ3::ui::control_border_lefts_initialize(c);
	civ3::ui::control_border_rights_initialize(c);
	civ3::ui::control_border_tops_initialize(c);
	civ3::ui::control_border_top_lefts_initialize(c);
	civ3::ui::control_border_top_rights_initialize(c);
	civ3::ui::close_button_sprites_initialize(c);
	civ3::ui::check_box_sprites_initialize(c);
	civ3::ui::destroyed_city_sprites_initialize(c);
	civ3::ui::exit_x_sprites_initialize(c);
	civ3::ui::city_icon_sprites_initialize(c);
	civ3::ui::advisor_close_sprites_initialize(c);
	civ3::ui::plane_sprites_initialize(c);
	civ3::ui::small_plane_sprites_initialize(c);
	civ3::ui::movement_led_sprites_initialize(c);
	civ3::ui::menu_scroll_arrows_initialize(c);
	civ3::ui::title_button_sprites_initialize(c);
	civ3::ui::ok_button_sprites_initialize(c);
	civ3::ui::scroll_arrow_sprites_initialize(c);
	civ3::ui::small_scroll_arrow_sprites_initialize(c);
	civ3::ui::round_button_sprites_initialize(c);
	civ3::ui::city_sprites_initialize(c);
	civ3::ui::leader_pictures_initialize(c);
	civ3::game::title_sound_initialize(c);
	civ3::ui::font_table_static_initialize(c);
	civ3::game::static_palette_initialize(c);
	civ3::game::mp_join_initialize(c);
	civ3::ui::game_menu_initialize(c);
	civ3::ui::military_advisor_initialize(c);
	civ3::game::palaces_initialize(c);
	civ3::ui::palace_view_initialize(c);
	civ3::game::trade_net_initialize(c);
	civ3::game::preferences_initialize(c);
	civ3::game::remark_groups_initialize(c);
	civ3::game::replay_city_tiles_initialize(c);
	civ3::game::replay_initialize(c);
	civ3::ui::replay_screen_initialize(c);
	civ3::ui::scenario_pane_middle_initialize(c);
	civ3::ui::scenario_background_initialize(c);
	civ3::ui::scenario_pane_bottom_initialize(c);
	civ3::ui::scenario_pane_bottom_left_initialize(c);
	civ3::ui::scenario_pane_bottom_right_initialize(c);
	civ3::ui::scenario_pane_left_initialize(c);
	civ3::ui::scenario_pane_right_initialize(c);
	civ3::ui::scenario_pane_top_initialize(c);
	civ3::ui::scenario_pane_top_left_initialize(c);
	civ3::ui::scenario_pane_top_right_initialize(c);
	civ3::ui::scenario_icon_bic_initialize(c);
	civ3::ui::scenario_icon_bix_initialize(c);
	civ3::ui::scenario_icon_file_initialize(c);
	civ3::ui::scenario_list_bic_initialize(c);
	civ3::ui::scenario_list_bix_initialize(c);
	civ3::ui::scenario_list_biq_initialize(c);
	civ3::ui::science_advisor_initialize(c);
	civ3::game::spaceship_colors_initialize(c);
	civ3::game::spaceship_ready_colors_initialize(c);
	civ3::ui::spaceship_screen_initialize(c);
	civ3::ui::tech_tree_static_init(c);
	civ3::ui::tile_info_initialize(c);
	civ3::ui::trade_advisor_initialize(c);
	civ3::game::deferred_deletions_initialize(c);
	civ3::ui::tutorial_initialize(c);
	civ3::game::flak_units_initialize(c);
	civ3::ui::stealth_target_popup_initialize(c);
	civ3::game::stealth_target_candidates_initialize(c);
	civ3::ui::telepad_popup_initialize(c);
	civ3::ui::popup_initialize(c);
	civ3::ui::wonder_movie_initialize(c);
	civ3::ui::wonders_screen_initialize(c);
	civ3::game::dummy_tile_initialize(c);
	civ3::engine::sprite_temporary_initialize(c);
	civ3::engine::sound_wave_static_initialize(c);
	civ3::engine::sound_midi_static_initialize(c);
	civ3::engine::sound_input_static_initialize(c);
	civ3::engine::palette_primary_initialize(c);
	civ3::engine::palette_secondary_initialize(c);
	civ3::engine::palette_list_global_initialize(c);
	civ3::engine::sprite_global_initialize(c);
	civ3::engine::engine_init_hook(c);
	civ3::engine::engine_init_surface_a(c);
	civ3::engine::engine_init_surface_b(c);
	civ3::ui::control_static_init(c);
	civ3::ui::scroll_bar_width_init(c);
	civ3::engine::text_reader_global_init(c);
	civ3::engine::prefs_value_init(c);
	civ3::engine::prefs_value2_init(c);
	civ3::engine::text_indexes_init(c);
	civ3::engine::text_buffer_init(c);
	civ3::engine::text_sprite_first_initialize(c);
	civ3::engine::text_sprite_third_initialize(c);
	civ3::engine::text_sprite_second_initialize(c);
	civ3::engine::engine_check_box_sprite_first_initialize(c);
	civ3::engine::engine_check_box_sprite_second_initialize(c);
	civ3::engine::engine_check_box_sprite_third_initialize(c);
	civ3::ui::file_browser_folder_icon_initialize(c);
	civ3::ui::file_browser_file_icon_initialize(c);
	civ3::ui::file_browser_up_icon_initialize(c);
	civ3::engine::font_global_initialize(c);
	civ3::engine::unread_dword_initialize(c);
	civ3::engine::debug_window_initialize(c);
	civ3::engine::engine_cursor_sprite_init(c);
}

void start_game(rc::Cpu& c) {
	initialize_game_objects(c);
	PLATFORM_INFO("starting game at WinMain");
	const uint32_t result = civ3::win_main(c, platform::module::game(c), 0, nullptr, 10);
	platform::lifetime::exit(result);
}
