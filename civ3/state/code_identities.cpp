// Original entry addresses of functions stored in callback fields, for value hashing.
#include "civ3/x86.h"
#include "jgl/graphsy.h"

#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/text.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/audio.h"
#include "civ3/game/city.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/player.h"
#include "civ3/game/remarks.h"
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
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/victory_status.h"
#include "jgl/surface.h"

namespace civ3::state {
namespace {
const bool registered_code_identities = [] {
	auto& ids = ::civ3::function_identities();
	ids.emplace(reinterpret_cast<const void*>(&::civ3::engine::biq_record_destruct), 0x005f9920u); // biq_record_destruct
	ids.emplace(reinterpret_cast<const void*>(&::civ3::game::button_hover_sound_play), 0x00535ff0u); // button_hover_sound_play
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::button_timer), 0x0060b8e0u); // button_timer
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::city_form_draw_improvement_icons), 0x00421240u); // city_form_draw_improvement_icons
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::city_form_draw_improvement_text), 0x00421190u); // city_form_draw_improvement_text
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::city_form_draw_production_row), 0x0041c680u); // city_form_draw_production_row
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::city_form_draw_production_text), 0x004237c0u); // city_form_draw_production_text
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::city_form_production_choose), 0x0041c140u); // city_form_production_choose
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::city_form_queue_choose), 0x0041c150u); // city_form_queue_choose
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::civilopedia_compare), 0x004cb810u); // civilopedia_compare
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::civilopedia_section_choose), 0x004d5ed0u); // civilopedia_section_choose
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::civilopedia_section_draw_row), 0x004d5ea0u); // civilopedia_section_draw_row
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::context_menu_more), 0x004d7bf0u); // context_menu_more
	ids.emplace(reinterpret_cast<const void*>(&::civ3::save::dcl_read_file), 0x005f74b0u); // dcl_read_file
	ids.emplace(reinterpret_cast<const void*>(&::civ3::save::dcl_write_file), 0x005f7500u); // dcl_write_file
	ids.emplace(reinterpret_cast<const void*>(&::civ3::engine::debug_trace), 0x005f98b0u); // debug_trace
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::diplomacy_form_idle), 0x0051b4e0u); // diplomacy_form_idle
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::era_splash_answer), 0x00522de0u); // era_splash_answer
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::file_browser_row_icon), 0x0062ac90u); // file_browser_row_icon
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::file_window_row_icon), 0x004a00f0u); // file_window_row_icon
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::game_popup_draw_title), 0x0049f360u); // game_popup_draw_title
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::gamespy_connecting_answer), 0x0053a4f0u); // gamespy_connecting_answer
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_civilization), 0x005414c0u); // high_score_order_civilization
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_civilization_reverse), 0x005415b0u); // high_score_order_civilization_reverse
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_difficulty), 0x00541310u); // high_score_order_difficulty
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_difficulty_reverse), 0x005412c0u); // high_score_order_difficulty_reverse
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_name), 0x00541360u); // high_score_order_name
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_name_reverse), 0x00541410u); // high_score_order_name_reverse
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_score), 0x00541290u); // high_score_order_score
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_score_reverse), 0x00541260u); // high_score_order_score_reverse
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_victory), 0x005416a0u); // high_score_order_victory
	ids.emplace(reinterpret_cast<const void*>(&::civ3::hall_of_fame::order_victory_reverse), 0x00541790u); // high_score_order_victory_reverse
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::histograph_compare), 0x00545fc0u); // histograph_compare
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::history_book_compare_ranks), 0x0053ec40u); // history_book_compare_ranks
	ids.emplace(reinterpret_cast<const void*>(&::civ3::id_list::object), 0x00437870u); // id_list_object
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::input_tick), 0x004de5c0u); // input_tick
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::main_screen_click_timer), 0x004ee590u); // main_screen_click_timer
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::main_screen_hold_timer), 0x004ee6b0u); // main_screen_hold_timer
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::main_screen_timer_tick), 0x004ee790u); // main_screen_timer_tick
	ids.emplace(reinterpret_cast<const void*>(&::civ3::map::compare_continents), 0x005ebd20u); // map_compare_continents
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::map_message_first_second), 0x004ee500u); // map_message_first_second
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::map_message_time_restart), 0x004ee4e0u); // map_message_time_restart
	ids.emplace(reinterpret_cast<const void*>(&::civ3::game::ok_click_sound_play), 0x00535f60u); // ok_click_sound_play
	ids.emplace(reinterpret_cast<const void*>(&::civ3::players::in_game), 0x00495f80u); // player_in_game
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::player_setup_animate), 0x00585280u); // player_setup_animate
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::popup_answer_running), 0x006138a0u); // popup_answer_running
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::popup_paint_background), 0x0054b090u); // popup_paint_background
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::region_map_timer), 0x0060f390u); // region_map_timer
	ids.emplace(reinterpret_cast<const void*>(&::civ3::game::remark_output_debug_string), 0x0058a860u); // remark_output_debug_string
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::scenario_row_draw), 0x0059fa80u); // scenario_row_draw
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::summary_open_culture_advisor), 0x00585a10u); // summary_open_culture_advisor
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::summary_open_foreign_advisor), 0x005859f0u); // summary_open_foreign_advisor
	ids.emplace(reinterpret_cast<const void*>(&::civ3::ui::text_field_blink), 0x006258e0u); // text_field_blink
	ids.emplace(reinterpret_cast<const void*>(&::civ3::game::unit_sound_event), 0x00536000u); // unit_sound_event
	return true;
}();
} // namespace
} // namespace civ3::state
