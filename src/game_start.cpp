// The game objects' construction order is the C++ initializer sequence
// at 0x00680004..0x006803c0. Call their constructors directly, without the
// CRT's initializer walker, command-line/environment setup or WinMain wrapper.
#include "game_start.h"

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3_funcs.h"
#include "platform/heap.h"
#include "platform/host/autotest.h"
#include "platform/lifetime.h"
#include "rc/runtime.h"

namespace {

const rc::HostFn initialize[] = {
	civ3_00405d10, // unit_art_initialize
	civ3_00406df0, // aerial_view_static_init
	civ3_004160c0, // city_form_static_initialize
	civ3_0041c7d0, // luxury_list_static_initialize
	civ3_00427f90, // advisor_words_initialize
	civ3_00467d00, // trivial_static_initialize
	civ3_004680d0,
	civ3_0047aae0,
	civ3_0047b510,
	civ3_0047b5a0,
	civ3_0047d7d0,
	civ3_0047dea0,
	civ3_00484620, // mp_session_static_initialize
	civ3_00484650, // mp_empty_static_initialize
	civ3_00484670, // mp_player_records_static_initialize
	civ3_004846c0, // mp_slots_static_initialize
	civ3_00496720,
	civ3_00499810,
	civ3_0049b030,
	civ3_0049b440,
	civ3_0049ca40,
	civ3_0049e8c0, // popup_form_initialize
	civ3_0049e8f0, // notice_popup_initialize
	civ3_0049eb10, // unused_popup_sprite_21_initialize
	civ3_0049eb50, // unused_popup_sprite_20_initialize
	civ3_0049eb90, // unused_popup_sprite_19_initialize
	civ3_0049ebd0, // unused_popup_sprite_18_initialize
	civ3_0049ec10, // unused_popup_sprite_17_initialize
	civ3_0049ec50, // unused_popup_sprite_16_initialize
	civ3_0049ec90, // unused_popup_sprite_15_initialize
	civ3_0049ecd0, // unused_popup_sprite_14_initialize
	civ3_0049ed10, // unused_popup_sprite_13_initialize
	civ3_0049ed50, // unused_popup_sprite_12_initialize
	civ3_0049ed90, // unused_popup_sprite_11_initialize
	civ3_0049edd0, // unused_popup_sprite_10_initialize
	civ3_0049ee10, // unused_popup_sprite_9_initialize
	civ3_0049ee50, // unused_popup_sprite_8_initialize
	civ3_0049ee90, // unused_popup_sprite_7_initialize
	civ3_0049eed0, // unused_popup_sprite_6_initialize
	civ3_0049ef10, // unused_popup_sprite_5_initialize
	civ3_0049ef50, // unused_popup_sprite_4_initialize
	civ3_0049ef90, // unused_popup_sprite_3_initialize
	civ3_0049efd0, // unused_popup_sprite_2_initialize
	civ3_0049f010, // unused_popup_sprite_1_initialize
	civ3_0049f050, // unused_popup_sprite_0_initialize
	civ3_004a8420, // campaign_screen_initialize
	civ3_004a8450, // campaign_record_initialize
	civ3_004ab8d0, // citizen_art_initialize
	civ3_004c2940, // unread_spaceship_colors_initialize
	civ3_004c2960, // unread_spaceship_ready_colors_initialize
	civ3_004c8d70, // scenario_static_init
	civ3_004c97a0, // civilopedia_initialize
	civ3_004c97d0, // civilopedia_covers_initialize
	civ3_004d77e0, // main_screen_initialize
	civ3_004d7a40, // right_click_menu_initialize
	civ3_004dd710, // input_timer_initialize
	civ3_004e0550, // unused_game_popup_a_initialize
	civ3_004e0580, // unused_game_popup_b_initialize
	civ3_004e86d0, // menu_unit_items_initialize
	civ3_004f4330, // lava_initialize
	civ3_004f7470, // credits_initialize
	civ3_004f8fd0, // culture_advisor_initialize
	civ3_004fca80, // save_guid_initialize
	civ3_004fccb0, // demographics_initialize
	civ3_00504420, // diplomacy_form_initialize
	civ3_0051cb00, // domestic_advisor_initialize
	civ3_00522db0, // era_splash_initialize
	civ3_00528d80, // espionage_screen_initialize
	civ3_0052bc40, // unused_form_initialize
	civ3_0052bdc0, // path_finder_initialize
	civ3_0052e200, // foreign_advisor_initialize
	civ3_00535b10, // unused_playlist_initialize
	civ3_00535b40, // menu_sound_initialize
	civ3_00535b70, // credits_sound_initialize
	civ3_00535ba0, // unit_sounds_initialize
	civ3_00535bf0, // interface_sounds_initialize
	civ3_00535c40, // diplomacy_sounds_initialize
	civ3_00535c90, // button_hover_sound_initialize
	civ3_00535cc0, // ok_click_sound_initialize
	civ3_00535cf0, // diplomacy_sound_initialize
	civ3_00537720, // city_list_initialize
	civ3_005377f0, // colony_list_initialize
	civ3_005378c0, // airbase_list_initialize
	civ3_00537990, // radar_tower_list_initialize
	civ3_00537a60, // outpost_list_initialize
	civ3_00537b30, // victory_location_list_initialize
	civ3_00537c00, // unit_list_initialize
	civ3_00537cd0, // tile_units_initialize
	civ3_00537d40, // players_initialize
	civ3_00537d90, // game_initialize
	civ3_00537dc0, // opengl_renderer_initialize
	civ3_00537df0, // cursor_sprites_initialize
	civ3_0053a130, // gamespy_connecting_static_initialize
	civ3_0053aad0, // governor_static_initialize
	civ3_0053e0c0, // history_book_initialize
	civ3_0053f410, // hall_of_fame_initialize
	civ3_00541a60, // history_initialize
	civ3_00541a90, // victory_status_initialize
	civ3_00548650, // popup_border_centre_surface_initialize
	civ3_00548680, // progress_frame_background_initialize
	civ3_005486b0, // popup_background_surface_initialize
	civ3_005486e0, // control_style_backgrounds_initialize
	civ3_00548730, // foreign_deals_sprite_initialize
	civ3_00548770, // exit_box_sprite_initialize
	civ3_005487b0, // harbour_icon_initialize
	civ3_005487f0, // airport_icon_initialize
	civ3_00548830, // barracks_icon_initialize
	civ3_00548870, // unit_oval_sprite_initialize
	civ3_005488b0, // unit_oval_zoomed_out_sprite_initialize
	civ3_005488f0, // domestic_gold_icon_initialize
	civ3_00548930, // popup_border_bottom_initialize
	civ3_00548970, // popup_border_bottom_left_initialize
	civ3_005489b0, // popup_border_bottom_right_initialize
	civ3_005489f0, // popup_border_left_initialize
	civ3_00548a30, // popup_border_right_initialize
	civ3_00548a70, // popup_border_top_initialize
	civ3_00548ab0, // popup_border_top_left_initialize
	civ3_00548af0, // popup_border_top_right_initialize
	civ3_00548b30, // progress_border_bottom_initialize
	civ3_00548b70, // progress_border_bottom_left_initialize
	civ3_00548bb0, // progress_border_bottom_right_initialize
	civ3_00548bf0, // progress_border_top_initialize
	civ3_00548c30, // progress_border_left_initialize
	civ3_00548c70, // progress_border_right_initialize
	civ3_00548cb0, // progress_border_top_left_initialize
	civ3_00548cf0, // progress_border_top_right_initialize
	civ3_00548d30, // scroll_track_sprite_initialize
	civ3_00548d70, // slider_track_sprite_initialize
	civ3_00548db0, // small_scroll_track_sprite_initialize
	civ3_00548df0, // list_bar_sprite_initialize
	civ3_00548e30, // scroll_thumb_sprite_initialize
	civ3_00548e70, // small_scroll_thumb_sprite_initialize
	civ3_00548eb0, // worked_elsewhere_sprite_initialize
	civ3_00548ef0, // title_background_sprite_initialize
	civ3_00548f30, // foreign_trade_tab_sprite_initialize
	civ3_00548f70, // foreign_tab_sprite_initialize
	civ3_00548fb0, // advisor_button_sprites_initialize
	civ3_00549000, // control_border_bottoms_initialize
	civ3_00549050, // control_border_bottom_lefts_initialize
	civ3_005490a0, // control_border_bottom_rights_initialize
	civ3_005490f0, // control_border_lefts_initialize
	civ3_00549140, // control_border_rights_initialize
	civ3_00549190, // control_border_tops_initialize
	civ3_005491e0, // control_border_top_lefts_initialize
	civ3_00549230, // control_border_top_rights_initialize
	civ3_00549280, // close_button_sprites_initialize
	civ3_005492d0, // check_box_sprites_initialize
	civ3_00549320, // destroyed_city_sprites_initialize
	civ3_00549370, // exit_x_sprites_initialize
	civ3_005493c0, // city_icon_sprites_initialize
	civ3_00549410, // advisor_close_sprites_initialize
	civ3_00549460, // plane_sprites_initialize
	civ3_005494b0, // small_plane_sprites_initialize
	civ3_00549500, // movement_led_sprites_initialize
	civ3_00549550, // menu_scroll_arrows_initialize
	civ3_005495a0, // title_button_sprites_initialize
	civ3_005495f0, // ok_button_sprites_initialize
	civ3_00549640, // scroll_arrow_sprites_initialize
	civ3_00549690, // small_scroll_arrow_sprites_initialize
	civ3_005496e0, // round_button_sprites_initialize
	civ3_00549730, // city_sprites_initialize
	civ3_00549780, // leader_pictures_initialize
	civ3_0054c850, // title_sound_initialize
	civ3_0054c880, // font_table_static_initialize
	civ3_0056bf30, // static_palette_initialize
	civ3_0056bf60, // mp_join_initialize
	civ3_0056c560, // game_menu_initialize
	civ3_0056da60, // military_advisor_initialize
	civ3_0057b240, // palaces_initialize
	civ3_0057b290, // palace_view_initialize
	civ3_0057d7e0, // trade_net_initialize
	civ3_00587a30, // preferences_initialize
	civ3_0058a870, // remark_groups_initialize
	civ3_0058ac50, // replay_city_tiles_initialize
	civ3_0058b0e0, // replay_initialize
	civ3_0058c460, // replay_screen_initialize
	civ3_0059c700, // scenario_pane_middle_initialize
	civ3_0059c740, // scenario_background_initialize
	civ3_0059c790, // scenario_pane_bottom_initialize
	civ3_0059c7e0, // scenario_pane_bottom_left_initialize
	civ3_0059c830, // scenario_pane_bottom_right_initialize
	civ3_0059c880, // scenario_pane_left_initialize
	civ3_0059c8d0, // scenario_pane_right_initialize
	civ3_0059c920, // scenario_pane_top_initialize
	civ3_0059c970, // scenario_pane_top_left_initialize
	civ3_0059c9c0, // scenario_pane_top_right_initialize
	civ3_0059ca10, // scenario_icon_bic_initialize
	civ3_0059ca60, // scenario_icon_bix_initialize
	civ3_0059cab0, // scenario_icon_file_initialize
	civ3_0059cb00, // scenario_list_bic_initialize
	civ3_0059cbd0, // scenario_list_bix_initialize
	civ3_0059cc30, // scenario_list_biq_initialize
	civ3_005a2970, // science_advisor_initialize
	civ3_005a5a00, // spaceship_colors_initialize
	civ3_005a5a20, // spaceship_ready_colors_initialize
	civ3_005a3270, // spaceship_screen_initialize
	civ3_005a67c0, // tech_tree_static_init
	civ3_005aa6c0, // tile_info_initialize
	civ3_005ab2f0, // trade_advisor_initialize
	civ3_005b0300, // deferred_deletions_initialize
	civ3_005b05a0, // tutorial_initialize
	civ3_005b2570, // flak_units_initialize
	civ3_005b67a0, // stealth_target_popup_initialize
	civ3_005b67d0, // stealth_target_candidates_initialize
	civ3_005c3c50, // telepad_popup_initialize
	civ3_005c5f40, // popup_initialize
	civ3_005cf530, // wonder_movie_initialize
	civ3_005d02c0, // wonders_screen_initialize
	civ3_005d1670, // dummy_tile_initialize
	civ3_005f7e00, // sprite_temporary_initialize
	civ3_005f9b90, // sound_wave_static_initialize
	civ3_005f9bd0, // sound_midi_static_initialize
	civ3_005f9c10, // sound_input_static_initialize
	civ3_005fbe40, // palette_primary_initialize
	civ3_005fbe80, // palette_secondary_initialize
	civ3_005fbec0, // palette_list_global_initialize
	civ3_005fc3c0, // sprite_global_initialize
	civ3_00603320, // engine_init_hook
	civ3_00603340, // engine_init_surface_a
	civ3_00603390, // engine_init_surface_b
	civ3_0060ba60, // control_static_init
	civ3_0060cb90, // scroll_bar_width_init
	civ3_0060e5b0, // text_reader_global_init
	civ3_0060e600, // prefs_value_init
	civ3_0060e620, // prefs_value2_init
	civ3_0060e640, // text_indexes_init
	civ3_0060f560, // text_buffer_init
	civ3_0061c6c0, // text_sprite_first_initialize
	civ3_0061c720, // text_sprite_third_initialize
	civ3_0061c780, // text_sprite_second_initialize
	civ3_0061dd10, // engine_check_box_sprite_first_initialize
	civ3_0061dd70, // engine_check_box_sprite_second_initialize
	civ3_0061ddd0, // engine_check_box_sprite_third_initialize
	civ3_00628b00, // file_browser_folder_icon_initialize
	civ3_00628b60, // file_browser_file_icon_initialize
	civ3_00628bc0, // file_browser_up_icon_initialize
	civ3_0062b600, // font_global_initialize
	civ3_0062f2b0, // unread_dword_initialize
	civ3_00633700, // debug_window_initialize
	civ3_00634260, // engine_cursor_sprite_init
};

} // namespace

void start_game(rc::Cpu& c) {
	platform::lifetime::start();
	// Recompiled allocation and per-thread CRT helpers still read these
	// ABI fields. The heap itself is the platform's TLSF heap; _getptd
	// lazily creates its record on the platform's TLS slot (0x0064dc93).
	rc::wr32(c.mem, civ3::globals::_crtheap, platform::heap::create());
	rc::wr32(c.mem, civ3::globals::__active_heap, 1);
	rc::wr32(c.mem, civ3::globals::__tlsindex,
		civ3::call_import(c, civ3::imports::TlsAlloc));
	// The hand-written rand keeps its state in the host (civ3/crt/rand.cpp),
	// where the state hash takes it.
	platform::host::autotest::set_rand_state(civ3::crt::rand_state);
	// Recompiled multibyte helpers use the platform's ANSI code page. The
	// float conversions' table (_cfltcvt_init, 0x00649e86) is not filled:
	// the compatibility formatting converts floats itself, and nothing else
	// calls through it (civ3/crt/output.cpp).
	civ3::call(c, civ3_0065561c);
	for (const rc::HostFn construct : initialize) civ3::call(c, construct);
	RC_INFO("starting game at WinMain");
	const uint32_t result = civ3::call(c, civ3_0056bf90, {civ3_module.base, 0, 0, 10});
	platform::lifetime::exit(result);
}
