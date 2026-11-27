// Original entry addresses of functions stored in Code<> fields, for value hashing.
#include "civ3/guest/code.h"
#include "jgl/graphsy.h"

#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/biq/native/civilization.h"
#include "civ3/game/biq/native/government.h"
#include "civ3/game/biq/native/leader.h"
#include "civ3/game/biq/native/map_objects.h"
#include "civ3/game/biq/native/terrain.h"
#include "civ3/game/biq/native/unit_type.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/city.h"
#include "civ3/game/native/game_statics.h"
#include "civ3/game/native/player.h"
#include "civ3/game/native/remarks.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/control_art.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/native/advisors_form.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/city_form_production.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/file_browser_setup.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/ui/native/interface_art.h"
#include "civ3/ui/native/main_gui.h"
#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/screen_statics.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/victory_status.h"
#include "jgl/surface.h"

namespace civ3::state {
namespace {
const bool registered_code_identities = [] {
	auto& ids = ::civ3::function_identities();
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_city_construct>::invoke, 0x0059b800u); // biq_city_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_city_destruct>::invoke, 0x00403560u); // biq_city_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_civilization_construct>::invoke, 0x0059c660u); // biq_civilization_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_civilization_destruct>::invoke, 0x0059b500u); // biq_civilization_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_colony_construct>::invoke, 0x0059b980u); // biq_colony_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_government_construct>::invoke, 0x005e3a20u); // biq_government_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_government_destruct>::invoke, 0x004034d0u); // biq_government_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_leader_construct>::invoke, 0x0059bf90u); // biq_leader_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_leader_destruct>::invoke, 0x00403570u); // biq_leader_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::biq_record_destruct>::invoke, 0x005f9920u); // biq_record_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_start_location_construct>::invoke, 0x0059b530u); // biq_start_location_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::biq_unit_construct>::invoke, 0x0059c580u); // biq_unit_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::button_construct>::invoke, 0x00609f50u); // button_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::button_destruct>::invoke, 0x00416000u); // button_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::button_hover_sound_play>::invoke, 0x00535ff0u); // button_hover_sound_play
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::button_timer>::invoke, 0x0060b8e0u); // button_timer
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::check_box_complete_destruct>::invoke, 0x0052e3e0u); // check_box_complete_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::check_box_construct>::invoke, 0x0061de30u); // check_box_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::city_form_draw_improvement_icons>::invoke, 0x00421240u); // city_form_draw_improvement_icons
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::city_form_draw_improvement_text>::invoke, 0x00421190u); // city_form_draw_improvement_text
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::city_form_draw_production_row>::invoke, 0x0041c680u); // city_form_draw_production_row
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::city_form_draw_production_text>::invoke, 0x004237c0u); // city_form_draw_production_text
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::city_form_production_choose>::invoke, 0x0041c140u); // city_form_production_choose
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::city_form_queue_choose>::invoke, 0x0041c150u); // city_form_queue_choose
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::civilopedia_compare>::invoke, 0x004cb810u); // civilopedia_compare
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::civilopedia_section_choose>::invoke, 0x004d5ed0u); // civilopedia_section_choose
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::civilopedia_section_draw_row>::invoke, 0x004d5ea0u); // civilopedia_section_draw_row
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::command_button_construct>::invoke, 0x00558c10u); // command_button_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::command_button_destruct>::invoke, 0x004ee430u); // command_button_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::context_menu_more>::invoke, 0x004d7bf0u); // context_menu_more
	ids.emplace(&::civ3::detail::Native<&::civ3::game::dataio_only_destruct>::invoke, 0x004ac3f0u); // dataio_only_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::save::dcl_read_file>::invoke, 0x005f74b0u); // dcl_read_file
	ids.emplace(&::civ3::detail::Native<&::civ3::save::dcl_write_file>::invoke, 0x005f7500u); // dcl_write_file
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::debug_trace>::invoke, 0x005f98b0u); // debug_trace
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::diplomacy_form_idle>::invoke, 0x0051b4e0u); // diplomacy_form_idle
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::era_splash_answer>::invoke, 0x00522de0u); // era_splash_answer
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::file_browser_row_icon>::invoke, 0x0062ac90u); // file_browser_row_icon
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::file_window_row_icon>::invoke, 0x004a00f0u); // file_window_row_icon
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::flc_construct>::invoke, 0x00600cd0u); // flc_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::flc_destruct>::invoke, 0x004c8c80u); // flc_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::flc_player_construct>::invoke, 0x005f7b30u); // flc_player_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::flc_player_destruct>::invoke, 0x004034e0u); // flc_player_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::font_construct>::invoke, 0x0062b650u); // font_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::font_destruct>::invoke, 0x005206b0u); // font_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::game_popup_draw_title>::invoke, 0x0049f360u); // game_popup_draw_title
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::gamespy_connecting_answer>::invoke, 0x0053a4f0u); // gamespy_connecting_answer
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::gamespy_picker_construct>::invoke, 0x00496880u); // gamespy_picker_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::gamespy_picker_destruct>::invoke, 0x004968a0u); // gamespy_picker_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::governor_picker_construct>::invoke, 0x0053e0a0u); // governor_picker_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_civilization>::invoke, 0x005414c0u); // high_score_order_civilization
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_civilization_reverse>::invoke, 0x005415b0u); // high_score_order_civilization_reverse
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_difficulty>::invoke, 0x00541310u); // high_score_order_difficulty
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_difficulty_reverse>::invoke, 0x005412c0u); // high_score_order_difficulty_reverse
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_name>::invoke, 0x00541360u); // high_score_order_name
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_name_reverse>::invoke, 0x00541410u); // high_score_order_name_reverse
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_score>::invoke, 0x00541290u); // high_score_order_score
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_score_reverse>::invoke, 0x00541260u); // high_score_order_score_reverse
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_victory>::invoke, 0x005416a0u); // high_score_order_victory
	ids.emplace(&::civ3::detail::Native<&::civ3::hall_of_fame::order_victory_reverse>::invoke, 0x00541790u); // high_score_order_victory_reverse
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::histograph_compare>::invoke, 0x00545fc0u); // histograph_compare
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::history_book_compare_ranks>::invoke, 0x0053ec40u); // history_book_compare_ranks
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::history_book_entry_construct>::invoke, 0x0053f3d0u); // history_book_entry_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::history_book_entry_destruct>::invoke, 0x0053f3e0u); // history_book_entry_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::id_list::object>::invoke, 0x00437870u); // id_list_object
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::improvement_art_construct>::invoke, 0x0054c820u); // improvement_art_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::improvement_art_destruct>::invoke, 0x0054bac0u); // improvement_art_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::input_tick>::invoke, 0x004de5c0u); // input_tick
	ids.emplace(&::civ3::detail::Native<&::jgl::surface::construct>::invoke, 0x100015f0u); // jgl_surface_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::main_screen_click_timer>::invoke, 0x004ee590u); // main_screen_click_timer
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::main_screen_hold_timer>::invoke, 0x004ee6b0u); // main_screen_hold_timer
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::main_screen_timer_tick>::invoke, 0x004ee790u); // main_screen_timer_tick
	ids.emplace(&::civ3::detail::Native<&::civ3::map::compare_continents>::invoke, 0x005ebd20u); // map_compare_continents
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::map_message_construct>::invoke, 0x004ee490u); // map_message_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::map_message_destruct>::invoke, 0x004ee4d0u); // map_message_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::map_message_first_second>::invoke, 0x004ee500u); // map_message_first_second
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::map_message_time_restart>::invoke, 0x004ee4e0u); // map_message_time_restart
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::map_view_tile_construct>::invoke, 0x005784a0u); // map_view_tile_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::map_view_tile_destruct>::invoke, 0x005780c0u); // map_view_tile_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::mp_game_construct>::invoke, 0x00483f40u); // mp_game_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::mp_game_destruct>::invoke, 0x00483f80u); // mp_game_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::mp_player_record_construct>::invoke, 0x00495fa0u); // mp_player_record_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::mp_setup_slot_construct>::invoke, 0x004961e0u); // mp_setup_slot_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::mp_setup_slot_destruct>::invoke, 0x00496200u); // mp_setup_slot_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::ok_click_sound_play>::invoke, 0x00535f60u); // ok_click_sound_play
	ids.emplace(&::civ3::detail::Native<&::civ3::game::palace_construct>::invoke, 0x0057cc60u); // palace_construct
	ids.emplace(&::civ3::detail::Native<&::jgl::palette::destruct>::invoke, 0x1003cf30u); // palette_object_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::picker_destruct_thunk>::invoke, 0x0053abd0u); // picker_destruct_thunk
	ids.emplace(&::civ3::detail::Native<&::civ3::game::player_construct>::invoke, 0x00539990u); // player_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::players::in_game>::invoke, 0x00495f80u); // player_in_game
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::player_setup_animate>::invoke, 0x00585280u); // player_setup_animate
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::player_setup_picker_construct>::invoke, 0x005814f0u); // player_setup_picker_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::popup_answer_running>::invoke, 0x006138a0u); // popup_answer_running
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::popup_paint_background>::invoke, 0x0054b090u); // popup_paint_background
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::region_entry_construct>::invoke, 0x0060edf0u); // region_entry_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::region_entry_destruct>::invoke, 0x0060f550u); // region_entry_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::region_map_timer>::invoke, 0x0060f390u); // region_map_timer
	ids.emplace(&::civ3::detail::Native<&::civ3::game::remark_output_debug_string>::invoke, 0x0058a860u); // remark_output_debug_string
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::scenario_row_draw>::invoke, 0x0059fa80u); // scenario_row_draw
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::scroll_bar_construct>::invoke, 0x0060cbb0u); // scroll_bar_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::scroll_bar_destruct>::invoke, 0x004243f0u); // scroll_bar_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::sound_channel_construct>::invoke, 0x005f9560u); // sound_channel_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::sound_channel_destroy>::invoke, 0x005f8e30u); // sound_channel_destroy
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::sound_wave_construct>::invoke, 0x005fa5c0u); // sound_wave_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::sound_wave_destroy>::invoke, 0x005fa640u); // sound_wave_destroy
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::sprite_construct>::invoke, 0x005f7e50u); // sprite_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::sprite_destruct>::invoke, 0x00403450u); // sprite_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::summary_open_culture_advisor>::invoke, 0x00585a10u); // summary_open_culture_advisor
	ids.emplace(&::civ3::detail::Native<&::civ3::game::summary_open_foreign_advisor>::invoke, 0x005859f0u); // summary_open_foreign_advisor
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::surface_construct>::invoke, 0x005fc420u); // surface_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::surface_destruct>::invoke, 0x005fc580u); // surface_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::terrain_construct>::invoke, 0x005e8af0u); // terrain_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::terrain_destruct>::invoke, 0x00403690u); // terrain_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::text_field_blink>::invoke, 0x006258e0u); // text_field_blink
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::text_index_construct>::invoke, 0x0060ec20u); // text_index_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::engine::text_index_destruct>::invoke, 0x0060ec70u); // text_index_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::triple_list::construct>::invoke, 0x0051c800u); // triple_list_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::triple_list::destruct>::invoke, 0x00441c60u); // triple_list_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::unit_sound_event>::invoke, 0x00536000u); // unit_sound_event
	ids.emplace(&::civ3::detail::Native<&::civ3::game::unit_type_construct>::invoke, 0x0059c070u); // unit_type_construct
	ids.emplace(&::civ3::detail::Native<&::civ3::game::unit_type_destruct>::invoke, 0x00403590u); // unit_type_destruct
	ids.emplace(&::civ3::detail::Native<&::civ3::ui::victory_status_picker_construct>::invoke, 0x00541cf0u); // victory_status_picker_construct
	return true;
}();
} // namespace
} // namespace civ3::state
