// Constant vtable and vbtable definitions for Civ3Conquests.exe.

#include "civ3/guest/override.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/engine/files.h"
#include "civ3/engine/ini_file.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/animation_step.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/debug_window.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/event_sink.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/movies.h"
#include "civ3/engine/native/palette_list.h"
#include "civ3/engine/native/progress_window.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_field_thunks.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_list.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/unit_art.h"
#include "civ3/engine/native/window_drawing.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/window_lifecycle.h"
#include "civ3/engine/native/window_modal.h"
#include "civ3/engine/native/window_routing.h"
#include "civ3/game/ai.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/native/civilization.h"
#include "civ3/game/biq/native/game_rules.h"
#include "civ3/game/biq/native/government.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/campaign_entries.h"
#include "civ3/game/native/city.h"
#include "civ3/game/native/dates.h"
#include "civ3/game/native/folded_methods.h"
#include "civ3/game/native/game_record.h"
#include "civ3/game/native/game_statics.h"
#include "civ3/game/native/hall_of_fame.h"
#include "civ3/game/native/object_lifetimes.h"
#include "civ3/game/native/player.h"
#include "civ3/game/native/replay.h"
#include "civ3/game/native/tile.h"
#include "civ3/game/native/victory.h"
#include "civ3/game/new_game.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/scenario_list.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_click.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/mp_waiting.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/check_box_form.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/choice_grid_input.h"
#include "civ3/ui/native/city_form_life.h"
#include "civ3/ui/native/context_menu_input.h"
#include "civ3/ui/native/credits.h"
#include "civ3/ui/native/drop_list.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/era_splash.h"
#include "civ3/ui/native/game_menu.h"
#include "civ3/ui/native/game_popup.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/ui/native/governor.h"
#include "civ3/ui/native/list_box_form.h"
#include "civ3/ui/native/main_gui.h"
#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/ui/native/name_list.h"
#include "civ3/ui/native/palace_view.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/popup_choices_dispatch.h"
#include "civ3/ui/native/popup_choices_life.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/ui/native/scenario_screen.h"
#include "civ3/ui/native/screen_statics.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/victory_status.h"

namespace civ3::engine { Arena arena_delete(Arena self, uint32_t flags); }
namespace civ3::engine { ControlList control_list_delete(ControlList controls, uint32_t flags); }
namespace civ3::map_object { Continent item_delete(IdItem item, uint32_t flags); }
namespace civ3::ui { CurrentUnitHolder current_unit_holder_delete(CurrentUnitHolder self, uint32_t flags); }

namespace civ3::vtables {

// 0x006653bc (1 slot)
CIV3_VTABLE_DEF(name_list_base_vbase_vtable, CIV3_VSLOT(civ3::ui::name_list_base_delete));

// 0x006653c0 (2 slots)
CIV3_VTABLE_DEF(name_list_base_vtable,
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1) // 0x4
);

// 0x006653c8 (1 slot)
CIV3_VTABLE_DEF(arena_object_vtable, CIV3_VSLOT(civ3::ui::arena_object_delete));

// 0x006653d4 (1 slot)
CIV3_VTABLE_DEF(name_item_vtable, CIV3_VSLOT(civ3::ui::name_item_delete));

// 0x006653e0 (1 slot)
CIV3_VTABLE_DEF(name_node_vtable, CIV3_VSLOT(civ3::ui::name_node_delete));

// 0x00665408 (1 slot)
CIV3_VTABLE_DEF(palette_list_base_virtual_vtable, CIV3_VSLOT(civ3::ui::palette_list_base_delete));

// 0x0066540c (2 slots)
CIV3_VTABLE_DEF(palette_list_base_vtable,
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1) // 0x4
);

// 0x00665414 (1 slot)
CIV3_VTABLE_DEF(palette_item_virtual_vtable, CIV3_VSLOT(civ3::ui::palette_item_delete));

// 0x00665420 (1 slot)
CIV3_VTABLE_DEF(name_list_base_vbase_vtable2, CIV3_VSLOT(civ3::ui::name_list_base2_delete));

// 0x00665424 (2 slots)
CIV3_VTABLE_DEF(name_list_base_vtable2,
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1) // 0x4
);

// 0x0066542c (1 slot)
CIV3_VTABLE_DEF(picture_item_vtable, CIV3_VSLOT(civ3::ui::picture_item_delete));

// 0x00665444 (2 slots)
CIV3_VTABLE_DEF(animation_vtable,
	CIV3_VSLOT(civ3::engine::animation_delete), // 0x0
	CIV3_VSLOT(civ3::engine::animation_update) // 0x4
);

// 0x0066544c (1 slot)
CIV3_VTABLE_DEF(sprite_vtable, CIV3_VSLOT(civ3::engine::sprite_vector_delete));

// 0x00665450 (1 slot)
CIV3_VTABLE_DEF(flc_player_vtable, CIV3_VSLOT(civ3::engine::flc_player_delete));

// 0x00665454 (1 slot)
CIV3_VTABLE_DEF(government_vtable, CIV3_VSLOT(civ3::game::biq_government_delete));

// 0x0066545c (8 slots)
CIV3_VTABLE_DEF(civilization_base_vtable,
	CIV3_VSLOT(civ3::game::civilization_base_has_trait), // 0x0
	CIV3_VSLOT(civ3::game::civilization_get_traits), // 0x4
	CIV3_VSLOT(civ3::game::method_address_of_0x74), // 0x8
	CIV3_VSLOT(civ3::game::civilization_base_get_name), // 0xc
	CIV3_VSLOT(civ3::game::civilization_base_get_leader_name), // 0x10
	CIV3_VSLOT(civ3::game::civilization_base_get_leader_title), // 0x14
	CIV3_VSLOT(civ3::game::civilization_base_get_noun), // 0x18
	CIV3_VSLOT(civ3::game::civilization_base_get_free_tech) // 0x1c
);

// 0x0066547c (2 slots)
CIV3_VTABLE_DEF(animation_base_vtable,
	CIV3_VSLOT(civ3::engine::animation_base_delete), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument) // 0x4
);

// 0x00665484 (1 slot)
CIV3_VTABLE_DEF(animation_list_vtable, CIV3_VSLOT(civ3::engine::animation_list_delete));

// 0x00665488 (1 slot)
CIV3_VTABLE_DEF(unit_art_sheets_vtable, CIV3_VSLOT(civ3::engine::unit_art_sheets_delete));

// 0x0066548c (1 slot)
CIV3_VTABLE_DEF(unit_art_palettes_vtable, CIV3_VSLOT(civ3::engine::unit_art_palettes_delete));

// 0x00665494 (1 slot)
CIV3_VTABLE_DEF(animation_summary_vtable, CIV3_VSLOT(civ3::engine::animation_summary_delete));

// 0x006654a0 (2 slots)
CIV3_VTABLE_DEF(animation_info_base_vtable,
	CIV3_VSLOT(civ3::engine::animation_info_base_delete), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_7) // 0x4
);

// 0x006654ac (8 slots)
CIV3_VTABLE_DEF(unit_type_art_vtable,
	CIV3_VSLOT(civ3::engine::unit_type_art_delete), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_7), // 0x4
	CIV3_VSLOT(civ3::engine::unit_type_art_read_ini), // 0x8
	CIV3_VSLOT_NO_THIS(civ3::game::method_0x18_4), // 0xc
	CIV3_VSLOT(civ3::engine::unit_type_art_centre_x), // 0x10
	CIV3_VSLOT(civ3::engine::unit_type_art_centre_y), // 0x14
	CIV3_VSLOT(civ3::game::method_dword_at_4), // 0x18
	CIV3_VSLOT(civ3::game::method_dword_at_8) // 0x1c
);

// 0x006654cc (1 slot)
CIV3_VTABLE_DEF(unit_art_counts_vtable, CIV3_VSLOT(civ3::engine::unit_art_counts_delete));

// 0x006654d0 (1 slot)
CIV3_VTABLE_DEF(unit_art_lengths_vtable, CIV3_VSLOT(civ3::engine::unit_art_lengths_delete));

// 0x006654d4 (1 slot)
CIV3_VTABLE_DEF(unit_art_sounds_vtable, CIV3_VSLOT(civ3::engine::unit_art_sounds_delete));

// 0x006654d8 (1 slot)
CIV3_VTABLE_DEF(unit_art_flcs_vtable, CIV3_VSLOT(civ3::engine::unit_art_flcs_delete));

// 0x006654e0 (1 slot)
CIV3_VTABLE_DEF(unit_art_names_vtable, CIV3_VSLOT(civ3::engine::unit_art_names_delete));

// 0x006654e8 (8 slots)
CIV3_VTABLE_DEF(animation_info_vtable,
	CIV3_VSLOT(civ3::engine::animation_info_delete), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_7), // 0x4
	CIV3_VPURE(), // 0x8
	CIV3_VSLOT_NO_THIS(civ3::game::method_0x18_4), // 0xc
	CIV3_VSLOT(civ3::game::method_dword_at_0x20_1), // 0x10
	CIV3_VSLOT(civ3::game::method_dword_at_0x24_1), // 0x14
	CIV3_VSLOT(civ3::game::method_dword_at_4), // 0x18
	CIV3_VSLOT(civ3::game::method_dword_at_8) // 0x1c
);

// 0x0066550c (1 slot)
CIV3_VTABLE_DEF(unit_art_vtable, CIV3_VSLOT(civ3::engine::unit_art_delete));

// 0x00665520 (5 slots)
CIV3_VTABLE_DEF(aerial_view_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::aerial_view_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00665538 (92 slots)
CIV3_VTABLE_DEF(aerial_view_vtable,
	CIV3_VSLOT(civ3::ui::aerial_view_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::aerial_view_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::aerial_view_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::aerial_view_left_up), // 0x74
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x78
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::aerial_view_right_up), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::aerial_view_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::aerial_view_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x006656a8 (5 slots)
CIV3_VTABLE_DEF(button_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::button_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006656c0 (93 slots)
CIV3_VTABLE_DEF(button_vtable,
	CIV3_VSLOT(civ3::ui::button_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::control_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::button_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::button_mouse_move), // 0x6c
	CIV3_VSLOT(civ3::ui::button_mouse_leave), // 0x70
	CIV3_VSLOT(civ3::ui::button_click), // 0x74
	CIV3_VSLOT(civ3::ui::button_press), // 0x78
	CIV3_VSLOT(civ3::ui::button_release), // 0x7c
	CIV3_VSLOT(civ3::ui::button_show_tip_now), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::control_ignore), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::control_refresh1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::engine::button_destruct_members) // 0x170
);

// 0x00665898 (5 slots)
CIV3_VTABLE_DEF(city_form_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::city_form_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006658b0 (92 slots)
CIV3_VTABLE_DEF(city_form_vtable,
	CIV3_VSLOT(civ3::ui::city_form_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::city_form_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::city_form_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::city_form_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::city_form_left_up), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::city_form_right_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::city_form_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::city_form_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::window_scroll_tracked), // 0xe4
	CIV3_VSLOT(civ3::ui::city_form_units_scroll), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::city_form_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::ui::city_form_key_up_down), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00665a20 (3 slots)
CIV3_VTABLE_DEF(improvements_list_part_vtable,
	CIV3_VSLOT(civ3::ui::city_list_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_paint) // 0x8
);

// 0x00665a2c (5 slots)
CIV3_VTABLE_DEF(improvements_list_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::city_list_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00665a40 (92 slots)
CIV3_VTABLE_DEF(improvements_list_form_vtable,
	CIV3_VSLOT(civ3::ui::city_list_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_18), // 0x18
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_1c), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_64), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_70), // 0x70
	CIV3_VSLOT(civ3::ui::improvements_list_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::improvements_list_slot_80), // 0x80
	CIV3_VSLOT(civ3::ui::improvements_list_slot_84), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::tagged_list_box_key_down), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e8), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00665bb0 (1 slot)
CIV3_VTABLE_DEF(improvements_list_vtable, CIV3_VSLOT(civ3::ui::city_list_draw_row));

// 0x00665bcc (3 slots)
CIV3_VTABLE_DEF(production_list_part_vtable,
	CIV3_VSLOT(civ3::ui::city_list_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_paint) // 0x8
);

// 0x00665bd8 (5 slots)
CIV3_VTABLE_DEF(production_list_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::city_list_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00665bf0 (92 slots)
CIV3_VTABLE_DEF(production_list_form_vtable,
	CIV3_VSLOT(civ3::ui::city_list_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_18), // 0x18
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_1c), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_64), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_70), // 0x70
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::city_list_right_press), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::tagged_list_box_key_down), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e8), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00665d60 (1 slot)
CIV3_VTABLE_DEF(production_list_vtable, CIV3_VSLOT(civ3::ui::city_list_draw_row));

// 0x00665d64 (3 slots)
CIV3_VTABLE_DEF(city_list_part_vtable,
	CIV3_VSLOT(civ3::ui::city_list_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_paint) // 0x8
);

// 0x00665d70 (5 slots)
CIV3_VTABLE_DEF(city_list_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::city_list_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00665d88 (92 slots)
CIV3_VTABLE_DEF(city_list_form_vtable,
	CIV3_VSLOT(civ3::ui::city_list_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_18), // 0x18
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_1c), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_64), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_70), // 0x70
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::city_list_right_press), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::tagged_list_box_key_down), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e8), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00665ef8 (1 slot)
CIV3_VTABLE_DEF(city_list_vtable, CIV3_VSLOT(civ3::ui::city_list_draw_row));

// 0x00665f08 (5 slots)
CIV3_VTABLE_DEF(city_production_button_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::city_production_button_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00665f20 (93 slots)
CIV3_VTABLE_DEF(city_production_button_vtable,
	CIV3_VSLOT(civ3::ui::city_production_button_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::control_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::city_production_button_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::button_mouse_move), // 0x6c
	CIV3_VSLOT(civ3::ui::button_mouse_leave), // 0x70
	CIV3_VSLOT(civ3::ui::button_click), // 0x74
	CIV3_VSLOT(civ3::ui::button_press), // 0x78
	CIV3_VSLOT(civ3::ui::button_release), // 0x7c
	CIV3_VSLOT(civ3::ui::city_production_button_right_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::control_ignore), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::control_refresh1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::engine::button_destruct_members) // 0x170
);

// 0x00666094 (5 slots)
CIV3_VTABLE_DEF(scroll_bar_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::scroll_bar_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006660a8 (92 slots)
CIV3_VTABLE_DEF(scroll_bar_vtable,
	CIV3_VSLOT(civ3::ui::scroll_bar_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::scroll_bar_draw), // 0x58
	CIV3_VSLOT(civ3::ui::scroll_bar_resize), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::scroll_bar_mouse_move), // 0x6c
	CIV3_VSLOT(civ3::ui::scroll_bar_mouse_leave), // 0x70
	CIV3_VSLOT(civ3::ui::scroll_bar_drop), // 0x74
	CIV3_VSLOT(civ3::ui::scroll_bar_press), // 0x78
	CIV3_VSLOT(civ3::ui::scroll_bar_release), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::scroll_bar_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT(civ3::ui::scroll_bar_arrow_repeat), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::scroll_bar_arrow_click), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00666218 (1 slot)
CIV3_VTABLE_DEF(text_reader_vtable, CIV3_VSLOT(civ3::engine::text_reader_delete));

// 0x00666220 (1 slot)
CIV3_VTABLE_DEF(name_list_vbase_vtable, CIV3_VSLOT(civ3::ui::name_list_vbase_delete));

// 0x00666224 (2 slots)
CIV3_VTABLE_DEF(name_list_vtable,
	CIV3_VSLOT(civ3::ui::name_list_fill_item), // 0x0
	CIV3_VSLOT(civ3::ui::name_list_free_item) // 0x4
);

// 0x0066622c (5 slots)
CIV3_VTABLE_DEF(popup_part_base_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::popup_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666240 (108 slots)
CIV3_VTABLE_DEF(popup_base_vtable,
	CIV3_VSLOT(civ3::ui::popup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_draw_text), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::popup_movable2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::popup_none_shown), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::popup_read_script), // 0x170
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x198
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x1a4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x1a8
	CIV3_VSLOT(civ3::ui::popup_slot_1ac) // 0x1ac
);

// 0x006663f0 (5 slots)
CIV3_VTABLE_DEF(popup_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::game_popup_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666408 (108 slots)
CIV3_VTABLE_DEF(popup_vtable,
	CIV3_VSLOT(civ3::ui::game_popup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_draw_text), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::game_popup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::game_popup_close_with_head), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::popup_movable2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::game_popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT(civ3::ui::game_popup_close_head), // 0xf8
	CIV3_VSLOT(civ3::ui::game_popup_show_head), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::game_popup_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::game_popup_show_civilopedia_entry), // 0x160
	CIV3_VSLOT(civ3::ui::game_popup_open_civilopedia), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::game_popup_read_script), // 0x170
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT(civ3::ui::game_popup_place_beside_head), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT(civ3::ui::game_popup_text_limit), // 0x198
	CIV3_VSLOT(civ3::ui::popup_begin_showing), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x1a4
	CIV3_VSLOT(civ3::ui::game_popup_reset_style), // 0x1a8
	CIV3_VSLOT(civ3::ui::game_popup_read_directive) // 0x1ac
);

// 0x006665b8 (3 slots)
CIV3_VTABLE_DEF(tagged_list_box_part_vtable,
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::tagged_list_box_part_paint) // 0x8
);

// 0x006665c4 (5 slots)
CIV3_VTABLE_DEF(tagged_list_box_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::tagged_list_box_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006665d8 (92 slots)
CIV3_VTABLE_DEF(tagged_list_box_form_vtable,
	CIV3_VSLOT(civ3::ui::tagged_list_box_form_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_18), // 0x18
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_1c), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_64), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_70), // 0x70
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_84), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::tagged_list_box_key_down), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_e8), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::tagged_list_box_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00666748 (1 slot)
CIV3_VTABLE_DEF(tagged_list_box_vtable, CIV3_VSLOT(civ3::ui::city_list_draw_row));

// 0x00666758 (3 slots)
CIV3_VTABLE_DEF(radio_list_part_vtable,
	CIV3_VSLOT(civ3::ui::radio_list_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::radio_list_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::radio_list_part_paint) // 0x8
);

// 0x00666764 (5 slots)
CIV3_VTABLE_DEF(radio_list_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::radio_list_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666778 (92 slots)
CIV3_VTABLE_DEF(radio_list_form_vtable,
	CIV3_VSLOT(civ3::ui::radio_list_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::radio_list_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::radio_list_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::radio_list_slot_70), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::radio_list_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::radio_list_slot_90), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::radio_list_slot_98), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::radio_list_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x006668e8 (3 slots)
CIV3_VTABLE_DEF(popup_choices_part_vtable,
	CIV3_VSLOT(civ3::ui::popup_choices_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::popup_choices_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::popup_choices_part_paint) // 0x8
);

// 0x006668f4 (5 slots)
CIV3_VTABLE_DEF(popup_choices_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::popup_choices_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666908 (92 slots)
CIV3_VTABLE_DEF(popup_choices_form_vtable,
	CIV3_VSLOT(civ3::ui::popup_choices_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT(civ3::ui::popup_choices_slot_18), // 0x18
	CIV3_VSLOT(civ3::ui::popup_choices_slot_1c), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_choices_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::popup_choices_slot_64), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::popup_choices_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::popup_choices_slot_70), // 0x70
	CIV3_VSLOT(civ3::ui::popup_choices_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::popup_choices_slot_78), // 0x78
	CIV3_VSLOT(civ3::ui::popup_choices_slot_7c), // 0x7c
	CIV3_VSLOT(civ3::ui::popup_choices_slot_80), // 0x80
	CIV3_VSLOT(civ3::ui::popup_choices_slot_84), // 0x84
	CIV3_VSLOT(civ3::ui::popup_choices_slot_88), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_choices_slot_90), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::popup_choices_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::popup_choices_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::popup_choices_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::popup_choices_slot_e4), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::popup_choices_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::ui::popup_choices_slot_12c), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00666a78 (1 slot)
CIV3_VTABLE_DEF(popup_choices_vtable, CIV3_VSLOT(civ3::ui::list_box_draw_row));

// 0x00666a7c (3 slots)
CIV3_VTABLE_DEF(out_of_range_vtable,
	CIV3_VDROPPED(0x00426150u, "range_error_members"), // 0x0
	CIV3_VDROPPED(0x00425fc0u, "range_error_members"), // 0x4
	CIV3_VDROPPED(0x004261c0u, "range_error_members") // 0x8
);

// 0x00666a9c (1 slot)
CIV3_VTABLE_DEF(ini_file_vtable, CIV3_VSLOT(civ3::ini_file::scalar_deleting_destructor));

// 0x00666aa4 (1 slot)
CIV3_VTABLE_DEF(advisor_words_vtable, CIV3_VSLOT(civ3::game::advisor_words_delete));

// 0x00666ac0 (1 slot)
CIV3_VTABLE_DEF(triple_list_vtable, CIV3_VSLOT(civ3::game::triple_list_delete));

// 0x00666ac4 (1 slot)
CIV3_VTABLE_DEF(triple_node_vtable, CIV3_VSLOT(civ3::game::triple_node_delete));

// 0x00666b18 (5 slots)
CIV3_VTABLE_DEF(mp_object_vtable,
	CIV3_VSLOT(civ3::net::delete_object), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::net::read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00666b2c (1 slot)
CIV3_VTABLE_DEF(unit_ids_vtable, CIV3_VSLOT(civ3::ui::unit_id_list_delete));

// 0x00666b30 (1 slot)
CIV3_VTABLE_DEF(ring_vtable, CIV3_VSLOT(civ3::rings::delete_with));

// 0x00666b34 (1 slot)
CIV3_VTABLE_DEF(unit_id_node_vtable, CIV3_VSLOT(civ3::ui::unit_id_node_delete));

// 0x00666b3c (5 slots)
CIV3_VTABLE_DEF(mp_joining_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::mp_joining_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666b50 (92 slots)
CIV3_VTABLE_DEF(mp_joining_vtable,
	CIV3_VSLOT(civ3::ui::mp_joining_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::mp_joining_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::mp_joining_on_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::mp_joining_on_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::mp_joining_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00666cc8 (5 slots)
CIV3_VTABLE_DEF(mp_filters_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::mp_filters_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666ce0 (92 slots)
CIV3_VTABLE_DEF(mp_filters_vtable,
	CIV3_VSLOT(civ3::ui::mp_filters_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::mp_filters_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::mp_filters_on_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::mp_filters_on_left_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::mp_filters_on_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::mp_filters_on_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::mp_filters_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00666e50 (3 slots)
CIV3_VTABLE_DEF(mp_filters_picker_vtable,
	CIV3_VSLOT(civ3::ui::picker_open_with_sound), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::ui::mp_filters_ping_chosen) // 0x8
);

// 0x00666e60 (5 slots)
CIV3_VTABLE_DEF(mp_waiting_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::mp_waiting_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666e78 (92 slots)
CIV3_VTABLE_DEF(mp_waiting_vtable,
	CIV3_VSLOT(civ3::ui::mp_waiting_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::mp_waiting_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::mp_waiting_on_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::mp_waiting_on_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::mp_waiting_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00666fec (5 slots)
CIV3_VTABLE_DEF(mp_lobby_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::mp_lobby_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00667000 (92 slots)
CIV3_VTABLE_DEF(mp_lobby_vtable,
	CIV3_VSLOT(civ3::ui::mp_lobby_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::mp_lobby_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::mp_lobby_on_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::mp_lobby_on_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::mp_lobby_on_left_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::mp_lobby_on_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::mp_lobby_on_double_click), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::mp_lobby_on_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::window_scroll_tracked), // 0xe4
	CIV3_VSLOT(civ3::ui::mp_lobby_on_scroll), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::mp_lobby_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00667170 (5 slots)
CIV3_VTABLE_DEF(edit_field_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::edit_field_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00667188 (92 slots)
CIV3_VTABLE_DEF(edit_field_vtable,
	CIV3_VSLOT(civ3::ui::edit_field_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::edit_field_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::edit_field_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::edit_field_press), // 0x78
	CIV3_VSLOT(civ3::ui::edit_field_release), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::edit_field_character), // 0x8c
	CIV3_VSLOT(civ3::ui::edit_field_key), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::text_field_redraw_2), // 0xe4
	CIV3_VSLOT(civ3::ui::window_scroll_notice), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::edit_field_set_focus), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::ui::edit_field_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x006672fc (5 slots)
CIV3_VTABLE_DEF(net_queue_vtable,
	CIV3_VSLOT(civ3::net::queue_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::net::queue_write), // 0x8
	CIV3_VSLOT(civ3::net::queue_read), // 0xc
	CIV3_VSLOT(civ3::net::queue_record_size) // 0x10
);

// 0x00667364 (5 slots)
CIV3_VTABLE_DEF(mp_waiting_popup_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::mp_waiting_popup_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00667378 (108 slots)
CIV3_VTABLE_DEF(mp_waiting_popup_vtable,
	CIV3_VSLOT(civ3::ui::mp_waiting_popup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_draw_text), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::game_popup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::game_popup_close_with_head), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::popup_movable2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::game_popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT(civ3::ui::game_popup_close_head), // 0xf8
	CIV3_VSLOT(civ3::ui::game_popup_show_head), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::game_popup_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::game_popup_show_civilopedia_entry), // 0x160
	CIV3_VSLOT(civ3::ui::game_popup_open_civilopedia), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::game_popup_read_script), // 0x170
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT(civ3::ui::game_popup_place_beside_head), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT(civ3::ui::game_popup_text_limit), // 0x198
	CIV3_VSLOT(civ3::ui::popup_begin_showing), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x1a4
	CIV3_VSLOT(civ3::ui::game_popup_reset_style), // 0x1a8
	CIV3_VSLOT(civ3::ui::game_popup_read_directive) // 0x1ac
);

// 0x00667528 (5 slots)
CIV3_VTABLE_DEF(mp_session_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::mp_session_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00667540 (92 slots)
CIV3_VTABLE_DEF(mp_session_vtable,
	CIV3_VSLOT(civ3::ui::mp_session_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::mp_session_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::mp_session_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::mp_session_mouse_move), // 0x6c
	CIV3_VSLOT(civ3::ui::mp_session_mouse_leave), // 0x70
	CIV3_VSLOT(civ3::ui::mp_session_left_up), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::mp_session_right_up), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::mp_session_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::mp_session_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::window_scroll_tracked), // 0xe4
	CIV3_VSLOT(civ3::ui::mp_session_scrolled), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::net::session_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x006676b0 (3 slots)
CIV3_VTABLE_DEF(mp_setup_slot_vtable,
	CIV3_VSLOT(civ3::ui::mp_setup_slot_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::ui::mp_setup_slot_chosen) // 0x8
);

// 0x006676c0 (5 slots)
CIV3_VTABLE_DEF(gamespy_staging_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::gamespy_staging_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006676d8 (92 slots)
CIV3_VTABLE_DEF(gamespy_staging_vtable,
	CIV3_VSLOT(civ3::ui::gamespy_staging_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VDROPPED(0x00497e50u, "gamespy_staging"), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VDROPPED(0x00499410u, "gamespy_staging"), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VDROPPED(0x00499470u, "gamespy_staging"), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VDROPPED(0x00498c70u, "gamespy_staging"), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VDROPPED(0x004988d0u, "gamespy_staging"), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VDROPPED(0x00497a90u, "gamespy_staging"), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::window_scroll_tracked), // 0xe4
	CIV3_VDROPPED(0x00499790u, "gamespy_staging"), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VDROPPED(0x00498a10u, "gamespy_staging"), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00667848 (3 slots)
CIV3_VTABLE_DEF(gamespy_picker_vtable,
	CIV3_VDROPPED(0x00499100u, "gamespy_staging"), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VDROPPED(0x004990e0u, "gamespy_staging") // 0x8
);

// 0x006688a0 (5 slots)
CIV3_VTABLE_DEF(advisors_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::advisors_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006688b8 (92 slots)
CIV3_VTABLE_DEF(advisors_vtable,
	CIV3_VSLOT(civ3::ui::advisors_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::advisors_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::advisors_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::advisors_pass_on), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::advisors_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::advisors_left_up), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::advisors_right_up), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::advisors_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::advisors_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisors_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00668a2c (5 slots)
CIV3_VTABLE_DEF(notice_popup_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::notice_popup_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00668a40 (108 slots)
CIV3_VTABLE_DEF(notice_popup_vtable,
	CIV3_VSLOT(civ3::ui::notice_popup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_draw_text), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::game_popup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::game_popup_close_with_head), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::popup_movable2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::game_popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT(civ3::ui::notice_popup_close_head), // 0xf8
	CIV3_VSLOT(civ3::ui::game_popup_show_head), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::game_popup_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::game_popup_show_civilopedia_entry), // 0x160
	CIV3_VSLOT(civ3::ui::game_popup_open_civilopedia), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::game_popup_read_script), // 0x170
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT(civ3::ui::game_popup_place_beside_head), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT(civ3::ui::game_popup_text_limit), // 0x198
	CIV3_VSLOT(civ3::ui::popup_begin_showing), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT(civ3::ui::notice_popup_closed), // 0x1a4
	CIV3_VSLOT(civ3::ui::game_popup_reset_style), // 0x1a8
	CIV3_VSLOT(civ3::ui::game_popup_read_directive) // 0x1ac
);

// 0x00668bf4 (5 slots)
CIV3_VTABLE_DEF(file_window_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::file_window_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00668c08 (92 slots)
CIV3_VTABLE_DEF(file_window_vtable,
	CIV3_VSLOT(civ3::ui::file_window_delete), // 0x0
	CIV3_VSLOT(civ3::ui::file_window_show), // 0x4
	CIV3_VSLOT(civ3::ui::file_window_hide), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT(civ3::ui::file_window_make_scroll_bar), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::file_window_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::file_window_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::file_window_clicked), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::file_window_list_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::file_window_list_slot_e8), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT(civ3::ui::file_window_chosen), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT(civ3::ui::file_window_ok), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00668d78 (1 slot)
CIV3_VTABLE_DEF(file_browser_vtable, CIV3_VSLOT(civ3::ui::file_browser_delete));

// 0x00668d98 (5 slots)
CIV3_VTABLE_DEF(campaign_entry_vtable,
	CIV3_VSLOT(civ3::game::campaign_entry_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::campaign_entry_write), // 0x8
	CIV3_VSLOT(civ3::game::campaign_entry_read), // 0xc
	CIV3_VSLOT(civ3::game::campaign_entry_record_size) // 0x10
);

// 0x00668dac (5 slots)
CIV3_VTABLE_DEF(campaign_record_vtable,
	CIV3_VSLOT(civ3::game::campaign_record_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::campaign_record_write), // 0x8
	CIV3_VSLOT(civ3::game::campaign_record_read), // 0xc
	CIV3_VSLOT(civ3::game::campaign_record_record_size) // 0x10
);

// 0x00668dc0 (5 slots)
CIV3_VTABLE_DEF(campaign_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::game::campaign_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00668dd8 (92 slots)
CIV3_VTABLE_DEF(campaign_screen_vtable,
	CIV3_VSLOT(civ3::game::campaign_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::hall_of_fame::screen_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::hall_of_fame::screen_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::hall_of_fame::screen_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT(civ3::hall_of_fame::screen_list_chosen), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_second), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00668f48 (5 slots)
CIV3_VTABLE_DEF(dataio_vtable,
	CIV3_VSLOT(civ3::game::dataio_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VPURE() // 0x10
);

// 0x00668f68 (1 slot)
CIV3_VTABLE_DEF(citizen_art_vtable, CIV3_VSLOT(civ3::game::citizen_art_delete));

// 0x00668f74 (6 slots)
CIV3_VTABLE_DEF(date_vtable,
	CIV3_VSLOT(civ3::game::dataio_only_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::date_write), // 0x8
	CIV3_VSLOT(civ3::game::date_read), // 0xc
	CIV3_VSLOT(civ3::game::date_record_size), // 0x10
	CIV3_VSLOT(civ3::game::date_copy_record) // 0x14
);

// 0x00668f8c (5 slots)
CIV3_VTABLE_DEF(city_ctpg_vtable,
	CIV3_VSLOT(civ3::game::dataio_only_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::city_ctpg_write), // 0x8
	CIV3_VSLOT(civ3::game::city_ctpg_read), // 0xc
	CIV3_VSLOT(civ3::game::city_ctpg_record_size) // 0x10
);

// 0x00668fa0 (1 slot)
CIV3_VTABLE_DEF(city_base_item_vtable, CIV3_VDROPPED(0x004c2330u, "city_base_item_delete"));

// 0x00668fa8 (28 slots)
CIV3_VTABLE_DEF(city_base_vtable,
	CIV3_VSLOT(civ3::game::city_base_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::city_write), // 0x8
	CIV3_VSLOT(civ3::game::city_read), // 0xc
	CIV3_VSLOT(civ3::game::city_record_size), // 0x10
	CIV3_VPURE(), // 0x14
	CIV3_VPURE(), // 0x18
	CIV3_VPURE(), // 0x1c
	CIV3_VPURE(), // 0x20
	CIV3_VPURE(), // 0x24
	CIV3_VPURE(), // 0x28
	CIV3_VPURE(), // 0x2c
	CIV3_VPURE(), // 0x30
	CIV3_VPURE(), // 0x34
	CIV3_VPURE(), // 0x38
	CIV3_VPURE(), // 0x3c
	CIV3_VPURE(), // 0x40
	CIV3_VPURE(), // 0x44
	CIV3_VPURE(), // 0x48
	CIV3_VPURE(), // 0x4c
	CIV3_VPURE(), // 0x50
	CIV3_VPURE(), // 0x54
	CIV3_VPURE(), // 0x58
	CIV3_VPURE(), // 0x5c
	CIV3_VPURE(), // 0x60
	CIV3_VPURE(), // 0x64
	CIV3_VPURE(), // 0x68
	CIV3_VPURE() // 0x6c
);

// 0x00669018 (5 slots)
CIV3_VTABLE_DEF(bitmap_vtable,
	CIV3_VSLOT(civ3::game::dataio_only_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0066902c (5 slots)
CIV3_VTABLE_DEF(city_population_vtable,
	CIV3_VSLOT(civ3::game::city_population_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::city_population_write), // 0x8
	CIV3_VSLOT(civ3::game::city_population_read), // 0xc
	CIV3_VSLOT(civ3::game::city_population_record_size) // 0x10
);

// 0x00669040 (1 slot)
CIV3_VTABLE_DEF(citizens_list_vtable, CIV3_VSLOT(civ3::game::citizens_list_delete));

// 0x00669044 (5 slots)
CIV3_VTABLE_DEF(city_buildings_vtable,
	CIV3_VSLOT(civ3::game::city_buildings_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::city_buildings_write), // 0x8
	CIV3_VSLOT(civ3::game::city_buildings_read), // 0xc
	CIV3_VSLOT(civ3::game::city_buildings_record_size) // 0x10
);

// 0x00669058 (1 slot)
CIV3_VTABLE_DEF(list_item_vtable, CIV3_VSLOT(civ3::game::list_item_delete));

// 0x00669064 (3 slots)
CIV3_VTABLE_DEF(picker_vtable,
	CIV3_VSLOT(civ3::ui::picker_open_with_sound), // 0x0
	CIV3_VSLOT(civ3::ui::picker_show_civilopedia), // 0x4
	CIV3_VSLOT(civ3::ui::picker_click_sound) // 0x8
);

// 0x00669070 (1 slot)
CIV3_VTABLE_DEF(citizen_item_vtable, CIV3_VSLOT(civ3::game::citizen_item_delete));

// 0x00669074 (5 slots)
CIV3_VTABLE_DEF(citizen_vtable,
	CIV3_VSLOT(civ3::game::citizen_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0066a508 (73 slots)
CIV3_VTABLE_DEF(map_renderer_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::map_renderer_delete), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x10
	CIV3_VSLOT(civ3::ui::map_renderer_clean_map), // 0x14
	CIV3_VSLOT(civ3::ui::map_renderer_draw_terrain), // 0x18
	CIV3_VSLOT(civ3::ui::map_renderer_draw_city_and_victory), // 0x1c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_forests), // 0x20
	CIV3_VSLOT(civ3::ui::map_renderer_draw_resources), // 0x24
	CIV3_VSLOT(civ3::ui::map_renderer_draw_mountains), // 0x28
	CIV3_VSLOT(civ3::ui::map_renderer_draw_irrigation), // 0x2c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_buildings), // 0x30
	CIV3_VSLOT(civ3::ui::map_renderer_draw_pollution), // 0x34
	CIV3_VSLOT(civ3::ui::map_renderer_draw_railroads), // 0x38
	CIV3_VSLOT(civ3::ui::map_renderer_draw_rivers), // 0x3c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_roads), // 0x40
	CIV3_VSLOT(civ3::ui::map_renderer_draw_territory), // 0x44
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields), // 0x48
	CIV3_VSLOT(civ3::ui::map_renderer_draw_tile), // 0x4c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_view), // 0x50
	CIV3_VSLOT(civ3::ui::map_renderer_draw_tiles), // 0x54
	CIV3_VSLOT(civ3::ui::map_renderer_draw_airfield), // 0x58
	CIV3_VSLOT(civ3::ui::map_renderer_draw_camp), // 0x5c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_terrain_images), // 0x60
	CIV3_VSLOT(civ3::ui::map_renderer_draw_city), // 0x64
	CIV3_VSLOT(civ3::ui::map_renderer_draw_colony), // 0x68
	CIV3_VSLOT(civ3::ui::map_renderer_draw_flood_plains), // 0x6c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_forests_large), // 0x70
	CIV3_VSLOT(civ3::ui::map_renderer_draw_forests_pines), // 0x74
	CIV3_VSLOT(civ3::ui::map_renderer_draw_forests_small), // 0x78
	CIV3_VSLOT(civ3::ui::map_renderer_draw_fortress), // 0x7c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_barricade), // 0x80
	CIV3_VSLOT(civ3::ui::map_renderer_draw_resource), // 0x84
	CIV3_VSLOT(civ3::ui::map_renderer_draw_goody_hut), // 0x88
	CIV3_VSLOT(civ3::ui::map_renderer_draw_grid), // 0x8c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_range), // 0x90
	CIV3_VSLOT(civ3::ui::map_renderer_draw_hills), // 0x94
	CIV3_VSLOT(civ3::ui::map_renderer_draw_irrigation_picture), // 0x98
	CIV3_VSLOT(civ3::ui::map_renderer_draw_jungles_large), // 0x9c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_jungles_small), // 0xa0
	CIV3_VSLOT(civ3::ui::map_renderer_draw_mine), // 0xa4
	CIV3_VSLOT(civ3::ui::map_renderer_draw_mountains_picture), // 0xa8
	CIV3_VSLOT(civ3::ui::map_renderer_draw_marsh_large), // 0xac
	CIV3_VSLOT(civ3::ui::map_renderer_draw_marsh_small), // 0xb0
	CIV3_VSLOT(civ3::ui::map_renderer_draw_volcano), // 0xb4
	CIV3_VSLOT(civ3::ui::map_renderer_draw_outpost), // 0xb8
	CIV3_VSLOT(civ3::ui::map_renderer_draw_polar_icecaps), // 0xbc
	CIV3_VSLOT(civ3::ui::map_renderer_draw_pollution_picture), // 0xc0
	CIV3_VSLOT(civ3::ui::map_renderer_draw_craters), // 0xc4
	CIV3_VSLOT(civ3::ui::map_renderer_draw_railroads_picture), // 0xc8
	CIV3_VSLOT(civ3::ui::map_renderer_draw_rivers_picture), // 0xcc
	CIV3_VSLOT(civ3::ui::map_renderer_draw_roads_picture), // 0xd0
	CIV3_VSLOT(civ3::ui::map_renderer_draw_ruins), // 0xd4
	CIV3_VSLOT(civ3::ui::map_renderer_draw_none), // 0xd8
	CIV3_VSLOT(civ3::ui::map_renderer_draw_border), // 0xdc
	CIV3_VSLOT(civ3::ui::map_renderer_draw_none), // 0xe0
	CIV3_VSLOT(civ3::ui::map_renderer_draw_radar), // 0xe4
	CIV3_VSLOT(civ3::ui::map_renderer_draw_landmark_terrain), // 0xe8
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields_desert), // 0xec
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields_flood_plain), // 0xf0
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields_grassland), // 0xf4
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields_shield_grassland), // 0xf8
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields_plains), // 0xfc
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields_tundra), // 0x100
	CIV3_VSLOT(civ3::ui::map_renderer_draw_layer_10000), // 0x104
	CIV3_VSLOT(civ3::ui::map_renderer_draw_victory_point), // 0x108
	CIV3_VSLOT(civ3::ui::map_renderer_draw_waterfall), // 0x10c
	CIV3_VSLOT(civ3::ui::map_renderer_toggle_grid), // 0x110
	CIV3_VSLOT(civ3::ui::map_renderer_set_map), // 0x114
	CIV3_VSLOT(civ3::ui::map_renderer_draw_info_tile), // 0x118
	CIV3_VSLOT(civ3::ui::map_renderer_draw_screen), // 0x11c
	CIV3_VSLOT(civ3::ui::map_renderer_load_images) // 0x120
);

// 0x0066a630 (1 slot)
CIV3_VTABLE_DEF(leader_art_vtable, CIV3_VSLOT(civ3::ui::leader_art_delete));

// 0x0066a634 (1 slot)
CIV3_VTABLE_DEF(flc_vtable, CIV3_VSLOT(civ3::engine::flc_delete));

// 0x0066a63c (5 slots)
CIV3_VTABLE_DEF(scenario_vtable,
	CIV3_VSLOT(civ3::scenario::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::biq::write_bic_record), // 0x8
	CIV3_VSLOT(civ3::biq::read_bic_record), // 0xc
	CIV3_VSLOT(civ3::scenario::record_size) // 0x10
);

// 0x0066a650 (1 slot)
CIV3_VTABLE_DEF(rules_vtable, CIV3_VSLOT(civ3::game::biq_rules_scalar_deleting_destructor));

// 0x0066a654 (5 slots)
CIV3_VTABLE_DEF(scenario_base_vtable,
	CIV3_VSLOT(civ3::scenario::base_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::biq::write_bic_record), // 0x8
	CIV3_VSLOT(civ3::biq::read_bic_record), // 0xc
	CIV3_VSLOT(civ3::scenario::record_size) // 0x10
);

// 0x0066a668 (1 slot)
CIV3_VTABLE_DEF(landmass_list_vtable, CIV3_VSLOT(civ3::landmass_list::delete_with));

// 0x0066af8c (6 slots)
CIV3_VTABLE_DEF(civilopedia_government_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_government_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_government_page), // 0x4
	CIV3_VSLOT(civ3::ui::civilopedia_government_link), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_government_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_government_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066afa4 (6 slots)
CIV3_VTABLE_DEF(civilopedia_unit_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_unit_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_unit_page), // 0x4
	CIV3_VSLOT(civ3::ui::civilopedia_unit_link), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_unit_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_unit_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066afbc (6 slots)
CIV3_VTABLE_DEF(civilopedia_tech_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_tech_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_tech_page), // 0x4
	CIV3_VSLOT(civ3::ui::civilopedia_tech_link), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_tech_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_tech_icon), // 0x10
	CIV3_VSLOT(civ3::ui::civilopedia_tech_leave) // 0x14
);

// 0x0066afd4 (6 slots)
CIV3_VTABLE_DEF(civilopedia_invalid_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_invalid_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_invalid_page), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_invalid_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_invalid_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066afec (6 slots)
CIV3_VTABLE_DEF(civilopedia_concept_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_concept_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_concept_page), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_concept_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_concept_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066b004 (6 slots)
CIV3_VTABLE_DEF(civilopedia_entry_vtable,
	CIV3_VDROPPED(0x004d71a0u, "civilopedia_base_delete"), // 0x0
	CIV3_VPURE(), // 0x4
	CIV3_VPURE(), // 0x8
	CIV3_VPURE(), // 0xc
	CIV3_VPURE(), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066b01c (6 slots)
CIV3_VTABLE_DEF(civilopedia_good_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_good_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_good_page), // 0x4
	CIV3_VSLOT(civ3::ui::civilopedia_good_link), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_good_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_good_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066b034 (6 slots)
CIV3_VTABLE_DEF(civilopedia_building_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_building_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_building_page), // 0x4
	CIV3_VSLOT(civ3::ui::civilopedia_building_link), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_building_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_building_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066b04c (6 slots)
CIV3_VTABLE_DEF(civilopedia_terrain_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_terrain_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_terrain_page), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_terrain_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_terrain_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066b064 (6 slots)
CIV3_VTABLE_DEF(civilopedia_worker_job_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_worker_job_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_worker_job_page), // 0x4
	CIV3_VSLOT(civ3::ui::civilopedia_worker_job_link), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_worker_job_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_worker_job_icon), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

// 0x0066b07c (6 slots)
CIV3_VTABLE_DEF(civilopedia_section_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_section_delete), // 0x0
	CIV3_VSLOT(civ3::ui::civilopedia_section_page), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_section_picture), // 0xc
	CIV3_VSLOT(civ3::ui::civilopedia_section_icon), // 0x10
	CIV3_VSLOT(civ3::ui::civilopedia_section_leave) // 0x14
);

// 0x0066b094 (5 slots)
CIV3_VTABLE_DEF(civilopedia_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::civilopedia_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066b0a8 (92 slots)
CIV3_VTABLE_DEF(civilopedia_vtable,
	CIV3_VSLOT(civ3::ui::civilopedia_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::civilopedia_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::civilopedia_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::civilopedia_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::civilopedia_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::civilopedia_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::window_scroll_tracked), // 0xe4
	CIV3_VSLOT(civ3::ui::civilopedia_scrolled), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::civilopedia_follow), // 0x160
	CIV3_VSLOT(civ3::ui::civilopedia_follow_key), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066b22c (5 slots)
CIV3_VTABLE_DEF(right_click_menu_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::right_click_menu_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066b240 (92 slots)
CIV3_VTABLE_DEF(right_click_menu_vtable,
	CIV3_VSLOT(civ3::ui::right_click_menu_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_dismiss), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::context_menu_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::right_click_menu_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::context_menu_mouse_move), // 0x6c
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::context_menu_mouse_down), // 0x78
	CIV3_VSLOT(civ3::ui::context_menu_mouse_up), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::context_menu_right_down), // 0x84
	CIV3_VSLOT(civ3::ui::context_menu_right_up), // 0x88
	CIV3_VSLOT(civ3::ui::context_menu_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066b3b0 (5 slots)
CIV3_VTABLE_DEF(main_screen_cnsl_vtable,
	CIV3_VSLOT(civ3::ui::main_screen_dataio_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::ui::main_screen_record_size) // 0x10
);

// 0x0066b3c4 (5 slots)
CIV3_VTABLE_DEF(main_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::main_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066b3d8 (92 slots)
CIV3_VTABLE_DEF(main_screen_vtable,
	CIV3_VSLOT(civ3::ui::main_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::main_screen_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::main_screen_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::main_screen_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::main_screen_left_up), // 0x74
	CIV3_VSLOT(civ3::ui::main_screen_left_down), // 0x78
	CIV3_VSLOT(civ3::ui::main_screen_left_released), // 0x7c
	CIV3_VSLOT(civ3::ui::main_screen_right_up), // 0x80
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::main_screen_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::main_screen_left_double_click), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::ui::main_screen_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066b548 (1 slot)
CIV3_VTABLE_DEF(current_unit_holder_vtable, CIV3_VSLOT(civ3::ui::current_unit_holder_delete));

// 0x0066b558 (5 slots)
CIV3_VTABLE_DEF(main_gui_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::main_gui_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066b570 (92 slots)
CIV3_VTABLE_DEF(main_gui_vtable,
	CIV3_VSLOT(civ3::ui::main_gui_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::main_gui_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::main_gui_mouse_move), // 0x6c
	CIV3_VSLOT(civ3::ui::main_gui_drop_hand_cursor), // 0x70
	CIV3_VSLOT(civ3::ui::main_gui_left_up), // 0x74
	CIV3_VSLOT(civ3::ui::main_gui_left_down), // 0x78
	CIV3_VSLOT(civ3::ui::main_gui_left_released), // 0x7c
	CIV3_VSLOT(civ3::ui::main_gui_right_up), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::main_gui_button_press), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066b6e0 (1 slot)
CIV3_VTABLE_DEF(map_message_vtable, CIV3_VSLOT(civ3::ui::map_message_delete));

// 0x0066b6ec (5 slots)
CIV3_VTABLE_DEF(rank_view_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::rank_view_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066b700 (92 slots)
CIV3_VTABLE_DEF(rank_view_vtable,
	CIV3_VSLOT(civ3::ui::rank_view_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::rank_view_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::rank_view_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::rank_view_click), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::rank_view_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066b870 (5 slots)
CIV3_VTABLE_DEF(victory_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::game::victory_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066b888 (92 slots)
CIV3_VTABLE_DEF(victory_screen_vtable,
	CIV3_VSLOT(civ3::game::victory_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::victory_screen_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::victory::screen_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::victory::screen_click), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::victory::screen_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066b9fc (5 slots)
CIV3_VTABLE_DEF(credits_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::credits_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066ba10 (92 slots)
CIV3_VTABLE_DEF(credits_vtable,
	CIV3_VSLOT(civ3::ui::credits_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::credits_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::credits_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::credits_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_second), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066bbac (5 slots)
CIV3_VTABLE_DEF(culture_advisor_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::culture_advisor_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066bbc0 (99 slots)
CIV3_VTABLE_DEF(culture_advisor_vtable,
	CIV3_VSLOT(civ3::ui::culture_advisor_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::culture_advisor_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::culture_advisor_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::culture_advisor_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::culture_advisor_left_up), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::culture_advisor_right_up), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::culture_advisor_double_click), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::culture_advisor_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::culture_advisor_scrolled), // 0xe4
	CIV3_VSLOT(civ3::ui::culture_advisor_scrolled), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll_jump), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::culture_advisor_kind), // 0x170
	CIV3_VSLOT(civ3::ui::culture_advisor_keeps_art), // 0x174
	CIV3_VSLOT(civ3::ui::culture_advisor_release), // 0x178
	CIV3_VSLOT(civ3::ui::culture_advisor_show), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::culture_advisor_init), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066bd4c (5 slots)
CIV3_VTABLE_DEF(advisor_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::advisor_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066bd60 (99 slots)
CIV3_VTABLE_DEF(advisor_vtable,
	CIV3_VSLOT(civ3::ui::advisor_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::advisor_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::advisor_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::advisor_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VPURE(), // 0x170
	CIV3_VSLOT(civ3::ui::slot_answers_no), // 0x174
	CIV3_VSLOT(civ3::ui::advisor_may_close), // 0x178
	CIV3_VSLOT(civ3::ui::advisor_shows_itself), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::advisor_reset), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066bef8 (5 slots)
CIV3_VTABLE_DEF(demographics_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::demographics_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066bf10 (92 slots)
CIV3_VTABLE_DEF(demographics_vtable,
	CIV3_VSLOT(civ3::ui::demographics_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::demographics_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::demographics_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::demographics_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066c0c4 (5 slots)
CIV3_VTABLE_DEF(diplomacy_form_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::diplomacy_form_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066c0d8 (93 slots)
CIV3_VTABLE_DEF(diplomacy_form_vtable,
	CIV3_VSLOT(civ3::ui::diplomacy_form_delete), // 0x0
	CIV3_VSLOT(civ3::ui::diplomacy_form_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::diplomacy_form_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::diplomacy_form_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::diplomacy_form_handle_left_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::diplomacy_form_right_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::diplomacy_form_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::diplomacy_form_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::ui::diplomacy_form_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::diplomacy_form_leave) // 0x170
);

// 0x0066c24c (1 slot)
CIV3_VTABLE_DEF(message_list_vtable, CIV3_VSLOT(civ3::ui::message_list_delete));

// 0x0066c250 (1 slot)
CIV3_VTABLE_DEF(message_node_vtable, CIV3_VSLOT(civ3::ui::message_node_delete));

// 0x0066c258 (5 slots)
CIV3_VTABLE_DEF(domestic_advisor_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::domestic_advisor_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066c270 (99 slots)
CIV3_VTABLE_DEF(domestic_advisor_vtable,
	CIV3_VSLOT(civ3::ui::domestic_advisor_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::domestic_advisor_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::domestic_advisor_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::domestic_advisor_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::domestic_advisor_left_up), // 0x74
	CIV3_VSLOT(civ3::ui::domestic_advisor_press), // 0x78
	CIV3_VSLOT(civ3::ui::domestic_advisor_release_drag), // 0x7c
	CIV3_VSLOT(civ3::ui::domestic_advisor_right_up), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::domestic_advisor_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::domestic_advisor_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::domestic_advisor_scrolled), // 0xe4
	CIV3_VSLOT(civ3::ui::domestic_advisor_scrolled), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll_jump), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x170
	CIV3_VSLOT(civ3::ui::domestic_advisor_keeps_art), // 0x174
	CIV3_VSLOT(civ3::ui::domestic_advisor_release), // 0x178
	CIV3_VSLOT(civ3::ui::domestic_advisor_show), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::domestic_advisor_init), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066c3fc (1 slot)
CIV3_VTABLE_DEF(font_vtable, CIV3_VSLOT(civ3::engine::font_delete));

// 0x0066c404 (5 slots)
CIV3_VTABLE_DEF(era_splash_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::era_splash_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066c418 (92 slots)
CIV3_VTABLE_DEF(era_splash_vtable,
	CIV3_VSLOT(civ3::ui::era_splash_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::era_splash_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::era_splash_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::era_splash_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::era_splash_tick), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066c5cc (5 slots)
CIV3_VTABLE_DEF(espionage_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::espionage_screen_base_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066c5e0 (92 slots)
CIV3_VTABLE_DEF(espionage_screen_vtable,
	CIV3_VSLOT(civ3::ui::espionage_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::espionage_screen_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::espionage_screen_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::espionage_screen_on_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::espionage_screen_on_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::espionage_screen_on_left), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::espionage_screen_on_right), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::espionage_screen_on_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::espionage_screen_on_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::espionage_screen_scrolled), // 0xe4
	CIV3_VSLOT(civ3::ui::window_scroll_notice), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066c754 (5 slots)
CIV3_VTABLE_DEF(unused_form_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::unused_form_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066c768 (99 slots)
CIV3_VTABLE_DEF(unused_form_vtable,
	CIV3_VSLOT(civ3::ui::unused_form_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::unused_form_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::advisor_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::advisor_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::screen_no_advisor), // 0x170
	CIV3_VSLOT(civ3::ui::slot_answers_no), // 0x174
	CIV3_VSLOT(civ3::ui::advisor_may_close), // 0x178
	CIV3_VSLOT(civ3::ui::advisor_shows_itself), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::advisor_reset), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066c8f8 (1 slot)
CIV3_VTABLE_DEF(path_finder_vtable, CIV3_VSLOT(civ3::trade_net::path_finder_scalar_deleting_destructor));

// 0x0066c900 (1 slot)
CIV3_VTABLE_DEF(flavors_vtable, CIV3_VSLOT(civ3::biq::flavors::scalar_deleting_destructor));

// 0x0066c908 (5 slots)
CIV3_VTABLE_DEF(foreign_advisor_dataio_vtable,
	CIV3_VSLOT(civ3::ui::foreign_advisor_dataio_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0066c91c (5 slots)
CIV3_VTABLE_DEF(foreign_advisor_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::foreign_advisor_base_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066c930 (99 slots)
CIV3_VTABLE_DEF(foreign_advisor_vtable,
	CIV3_VSLOT(civ3::ui::foreign_advisor_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::foreign_advisor_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::foreign_advisor_on_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::foreign_advisor_on_left), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::foreign_advisor_on_right), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::control_ignore), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::foreign_advisor_on_double), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::foreign_advisor_on_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::window_scroll_tracked), // 0xe4
	CIV3_VSLOT(civ3::ui::foreign_advisor_scrolled), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::foreign_advisor_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::foreign_advisor_kind), // 0x170
	CIV3_VSLOT(civ3::ui::foreign_advisor_in_diplomacy), // 0x174
	CIV3_VSLOT(civ3::ui::foreign_advisor_can_close), // 0x178
	CIV3_VSLOT(civ3::ui::foreign_advisor_show), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::foreign_advisor_reset), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066cad0 (1 slot)
CIV3_VTABLE_DEF(city_id_list_vtable, CIV3_VSLOT(civ3::game::city_id_list_delete));

// 0x0066cad4 (1 slot)
CIV3_VTABLE_DEF(colony_id_list_vtable, CIV3_VSLOT(civ3::game::colony_list_delete));

// 0x0066cad8 (1 slot)
CIV3_VTABLE_DEF(airbase_id_list_vtable, CIV3_VSLOT(civ3::game::airbase_list_delete));

// 0x0066cadc (1 slot)
CIV3_VTABLE_DEF(radar_tower_id_list_vtable, CIV3_VSLOT(civ3::game::radar_tower_list_delete));

// 0x0066cae0 (1 slot)
CIV3_VTABLE_DEF(outpost_id_list_vtable, CIV3_VSLOT(civ3::game::outpost_list_delete));

// 0x0066cae4 (1 slot)
CIV3_VTABLE_DEF(victory_location_id_list_vtable, CIV3_VSLOT(civ3::game::victory_location_list_delete));

// 0x0066cae8 (1 slot)
CIV3_VTABLE_DEF(unit_id_list_vtable, CIV3_VSLOT(civ3::game::unit_list_delete));

// 0x0066caec (1 slot)
CIV3_VTABLE_DEF(tile_units_vtable, CIV3_VSLOT(civ3::game::tile_units_delete));

// 0x0066caf0 (5 slots)
CIV3_VTABLE_DEF(plague_vtable,
	CIV3_VSLOT(civ3::game::plague_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::plague_write), // 0x8
	CIV3_VSLOT(civ3::game::plague_read), // 0xc
	CIV3_VSLOT(civ3::game::plague_record_size) // 0x10
);

// 0x0066cb04 (5 slots)
CIV3_VTABLE_DEF(game_base_vtable,
	CIV3_VSLOT(civ3::game::game_base_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::write), // 0x8
	CIV3_VSLOT(civ3::game::read), // 0xc
	CIV3_VSLOT(civ3::game::record_size) // 0x10
);

// 0x0066cb20 (5 slots)
CIV3_VTABLE_DEF(game_vtable,
	CIV3_VSLOT(civ3::game::game_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::write), // 0x8
	CIV3_VSLOT(civ3::game::read), // 0xc
	CIV3_VSLOT(civ3::game::record_size) // 0x10
);

// 0x0066cb38 (43 slots)
CIV3_VTABLE_DEF(player_vtable,
	CIV3_VSLOT(civ3::players::delete_with), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::player_write), // 0x8
	CIV3_VSLOT(civ3::game::player_read), // 0xc
	CIV3_VSLOT(civ3::game::player_record_size), // 0x10
	CIV3_VSLOT(civ3::players::accepts_converted_city), // 0x14
	CIV3_VSLOT(civ3::players::razes_captured_city), // 0x18
	CIV3_VSLOT(civ3::players::best_government), // 0x1c
	CIV3_VSLOT(civ3::players::update_government), // 0x20
	CIV3_VSLOT(civ3::players::consider_revolution), // 0x24
	CIV3_VSLOT(civ3::players::consider_mobilization), // 0x28
	CIV3_VSLOT(civ3::players::balance_rates), // 0x2c
	CIV3_VSLOT(civ3::players::plan_espionage), // 0x30
	CIV3_VSLOT(civ3::players::unit_to_disband), // 0x34
	CIV3_VSLOT(civ3::players::deal_ends), // 0x38
	CIV3_VSLOT(civ3::players::review_units), // 0x3c
	CIV3_VSLOT(civ3::players::begin_turn), // 0x40
	CIV3_VSLOT(civ3::players::recompute_landmasses), // 0x44
	CIV3_VSLOT(civ3::players::cities_rush_unit), // 0x48
	CIV3_VSLOT(civ3::players::weakest_target_city), // 0x4c
	CIV3_VSLOT(civ3::players::best_unit), // 0x50
	CIV3_VSLOT(civ3::players::tech_value), // 0x54
	CIV3_VSLOT(civ3::players::suggest_research), // 0x58
	CIV3_VSLOT(civ3::players::map_value), // 0x5c
	CIV3_VSLOT(civ3::players::run_unit_orders), // 0x60
	CIV3_VSLOT(civ3::players::best_tech_from), // 0x64
	CIV3_VSLOT(civ3::players::ai_propaganda_target), // 0x68
	CIV3_VSLOT(civ3::players::ai_sabotage_target), // 0x6c
	CIV3_VSLOT(civ3::players::expire_deals), // 0x70
	CIV3_VSLOT(civ3::players::hold_meeting), // 0x74
	CIV3_VSLOT(civ3::players::propose_treaties), // 0x78
	CIV3_VSLOT(civ3::players::negotiate_with), // 0x7c
	CIV3_VSLOT(civ3::players::negotiate_all), // 0x80
	CIV3_VSLOT(civ3::players::attitude_toward), // 0x84
	CIV3_VSLOT(civ3::players::mood_toward), // 0x88
	CIV3_VSLOT(civ3::players::roll_to_declare_war), // 0x8c
	CIV3_VSLOT(civ3::players::would_yield_to_demand), // 0x90
	CIV3_VSLOT(civ3::players::consider_trade), // 0x94
	CIV3_VSLOT(civ3::players::relation_score), // 0x98
	CIV3_VSLOT(civ3::players::eight), // 0x9c
	CIV3_VSLOT(civ3::players::make_alliance_peace), // 0xa0
	CIV3_VSLOT(civ3::players::would_trade_tech), // 0xa4
	CIV3_VSLOT(civ3::players::compare_races) // 0xa8
);

// 0x0066cbe4 (5 slots)
CIV3_VTABLE_DEF(culture_vtable,
	CIV3_VSLOT(civ3::game::culture_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0066cbf8 (7 slots)
CIV3_VTABLE_DEF(espionage_base_vtable,
	CIV3_VSLOT(civ3::game::espionage_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size), // 0x10
	CIV3_VPURE(), // 0x14
	CIV3_VPURE() // 0x18
);

// 0x0066cc14 (7 slots)
CIV3_VTABLE_DEF(player_hash_base_vtable,
	CIV3_VSLOT(civ3::game::player_hash_base_delete), // 0x0
	CIV3_VPURE(), // 0x4
	CIV3_VPURE(), // 0x8
	CIV3_VPURE(), // 0xc
	CIV3_VPURE(), // 0x10
	CIV3_VPURE(), // 0x14
	CIV3_VPURE() // 0x18
);

// 0x0066cc30 (41 slots)
CIV3_VTABLE_DEF(player_base_vtable,
	CIV3_VSLOT(civ3::players::delete_base), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::player_write), // 0x8
	CIV3_VSLOT(civ3::game::player_read), // 0xc
	CIV3_VSLOT(civ3::game::player_record_size), // 0x10
	CIV3_VPURE(), // 0x14
	CIV3_VPURE(), // 0x18
	CIV3_VPURE(), // 0x1c
	CIV3_VPURE(), // 0x20
	CIV3_VPURE(), // 0x24
	CIV3_VPURE(), // 0x28
	CIV3_VPURE(), // 0x2c
	CIV3_VPURE(), // 0x30
	CIV3_VPURE(), // 0x34
	CIV3_VPURE(), // 0x38
	CIV3_VPURE(), // 0x3c
	CIV3_VPURE(), // 0x40
	CIV3_VPURE(), // 0x44
	CIV3_VPURE(), // 0x48
	CIV3_VPURE(), // 0x4c
	CIV3_VPURE(), // 0x50
	CIV3_VPURE(), // 0x54
	CIV3_VPURE(), // 0x58
	CIV3_VPURE(), // 0x5c
	CIV3_VPURE(), // 0x60
	CIV3_VPURE(), // 0x64
	CIV3_VPURE(), // 0x68
	CIV3_VPURE(), // 0x6c
	CIV3_VPURE(), // 0x70
	CIV3_VPURE(), // 0x74
	CIV3_VPURE(), // 0x78
	CIV3_VPURE(), // 0x7c
	CIV3_VPURE(), // 0x80
	CIV3_VPURE(), // 0x84
	CIV3_VPURE(), // 0x88
	CIV3_VPURE(), // 0x8c
	CIV3_VPURE(), // 0x90
	CIV3_VPURE(), // 0x94
	CIV3_VPURE(), // 0x98
	CIV3_VPURE(), // 0x9c
	CIV3_VPURE() // 0xa0
);

// 0x0066ccdc (5 slots)
CIV3_VTABLE_DEF(gamespy_connecting_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::gamespy_connecting_base_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066ccf0 (92 slots)
CIV3_VTABLE_DEF(gamespy_connecting_vtable,
	CIV3_VSLOT(civ3::ui::gamespy_connecting_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::gamespy_connecting_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::gamespy_connecting_on_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::gamespy_connecting_on_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::gamespy_connecting_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066ce78 (5 slots)
CIV3_VTABLE_DEF(governor_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::governor_base_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066ce90 (92 slots)
CIV3_VTABLE_DEF(governor_vtable,
	CIV3_VSLOT(civ3::ui::governor_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::governor_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::governor_on_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::governor_on_left), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::governor_on_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066d000 (3 slots)
CIV3_VTABLE_DEF(governor_picker_vtable,
	CIV3_VSLOT(civ3::ui::governor_picker_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::ui::governor_picker_chosen) // 0x8
);

// 0x0066d010 (5 slots)
CIV3_VTABLE_DEF(history_book_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::history_book_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066d028 (108 slots)
CIV3_VTABLE_DEF(history_book_vtable,
	CIV3_VSLOT(civ3::ui::history_book_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_draw_text), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::game_popup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::game_popup_close_with_head), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::popup_movable2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::game_popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT(civ3::ui::game_popup_close_head), // 0xf8
	CIV3_VSLOT(civ3::ui::game_popup_show_head), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::game_popup_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::game_popup_show_civilopedia_entry), // 0x160
	CIV3_VSLOT(civ3::ui::game_popup_open_civilopedia), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::game_popup_read_script), // 0x170
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT(civ3::ui::game_popup_place_beside_head), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT(civ3::ui::game_popup_text_limit), // 0x198
	CIV3_VSLOT(civ3::ui::popup_begin_showing), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x1a4
	CIV3_VSLOT(civ3::ui::game_popup_reset_style), // 0x1a8
	CIV3_VSLOT(civ3::ui::game_popup_read_directive) // 0x1ac
);

// 0x0066d1dc (5 slots)
CIV3_VTABLE_DEF(hall_of_fame_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::hall_of_fame_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066d1f0 (92 slots)
CIV3_VTABLE_DEF(hall_of_fame_vtable,
	CIV3_VSLOT(civ3::ui::hall_of_fame_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::hall_of_fame::hall_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::hall_of_fame::hall_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::hall_of_fame::hall_left_down), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::hall_of_fame::screen_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::hall_of_fame::hall_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0xe4
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::hall_of_fame::hall_tick), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066d360 (1 slot)
CIV3_VTABLE_DEF(high_score_list_vtable, CIV3_VSLOT(civ3::hall_of_fame::score_list_delete));

// 0x0066d364 (1 slot)
CIV3_VTABLE_DEF(high_score_vtable, CIV3_VSLOT(civ3::hall_of_fame::score_delete));

// 0x0066d36c (5 slots)
CIV3_VTABLE_DEF(victory_status_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::victory_status_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066d380 (92 slots)
CIV3_VTABLE_DEF(victory_status_vtable,
	CIV3_VSLOT(civ3::ui::victory_status_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::victory_status_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::victory_status_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::victory_status_key_down), // 0x8c
	CIV3_VSLOT(civ3::ui::victory_status_raw_key), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::victory_status_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::window_scroll_tracked), // 0xe4
	CIV3_VSLOT(civ3::ui::victory_status_scroll_dragged), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066d4f0 (3 slots)
CIV3_VTABLE_DEF(victory_status_picker_vtable,
	CIV3_VSLOT(civ3::ui::victory_status_picker_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::ui::victory_status_picker_chosen) // 0x8
);

// 0x0066d4fc (1 slot)
CIV3_VTABLE_DEF(history_turn_vtable, CIV3_VSLOT(civ3::game::history_turn_delete));

// 0x0066d500 (5 slots)
CIV3_VTABLE_DEF(history_vtable,
	CIV3_VSLOT(civ3::game::history_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::history::write), // 0x8
	CIV3_VSLOT(civ3::history::read), // 0xc
	CIV3_VSLOT(civ3::history::record_size) // 0x10
);

// 0x0066d520 (1 slot)
CIV3_VTABLE_DEF(font_table_vtable, CIV3_VSLOT(civ3::engine::font_table_delete));

// 0x0066dc1c (7 slots)
CIV3_VTABLE_DEF(player_hash_vtable,
	CIV3_VSLOT(civ3::game::player_hash_delete), // 0x0
	CIV3_VSLOT(civ3::player_hash::allocate), // 0x4
	CIV3_VSLOT(civ3::player_hash::grow), // 0x8
	CIV3_VSLOT(civ3::player_hash::shrink), // 0xc
	CIV3_VSLOT(civ3::game::player_hash_too_full), // 0x10
	CIV3_VSLOT(civ3::game::player_hash_too_sparse), // 0x14
	CIV3_VSLOT(civ3::game::player_hash_key_index) // 0x18
);

// 0x0066dc38 (7 slots)
CIV3_VTABLE_DEF(espionage_vtable_2,
	CIV3_VSLOT(civ3::game::espionage_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size), // 0x10
	CIV3_VSLOT(civ3::espionage::spy_can_act), // 0x14
	CIV3_VDROPPED(0x005a5a40u, "espionage_menus") // 0x18
);

// 0x0066dc54 (7 slots)
CIV3_VTABLE_DEF(espionage_vtable_1,
	CIV3_VSLOT(civ3::game::espionage_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size), // 0x10
	CIV3_VSLOT(civ3::espionage::diplomat_can_act), // 0x14
	CIV3_VDROPPED(0x00503ce0u, "espionage_menus") // 0x18
);

// 0x0066dc70 (1 slot)
CIV3_VTABLE_DEF(city_item_vtable, CIV3_VSLOT(civ3::game::city_item_delete));

// 0x0066dc78 (28 slots)
CIV3_VTABLE_DEF(city_vtable,
	CIV3_VSLOT(civ3::game::city_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::city_write), // 0x8
	CIV3_VSLOT(civ3::game::city_read), // 0xc
	CIV3_VSLOT(civ3::game::city_record_size), // 0x10
	CIV3_VSLOT(civ3::cities::sell_replaced), // 0x14
	CIV3_VSLOT(civ3::cities::ai_manage), // 0x18
	CIV3_VSLOT(civ3::cities::best_attacker), // 0x1c
	CIV3_VSLOT(civ3::cities::best_defender), // 0x20
	CIV3_VSLOT(civ3::cities::best_warship), // 0x24
	CIV3_VSLOT(civ3::cities::ai_keeps), // 0x28
	CIV3_VSLOT(civ3::cities::ai_enough_defenders), // 0x2c
	CIV3_VSLOT(civ3::cities::ai_has_polluted_tile), // 0x30
	CIV3_VSLOT(civ3::cities::worst_worked_tile), // 0x34
	CIV3_VSLOT(civ3::cities::assign_citizens), // 0x38
	CIV3_VSLOT(civ3::cities::instruct_worker), // 0x3c
	CIV3_VSLOT(civ3::cities::best_worker_tile), // 0x40
	CIV3_VSLOT(civ3::cities::ai_tiles_without_jobs), // 0x44
	CIV3_VSLOT(civ3::cities::supported_units), // 0x48
	CIV3_VSLOT(civ3::cities::ai_rush_unit), // 0x4c
	CIV3_VSLOT(civ3::cities::build_costliest), // 0x50
	CIV3_VSLOT(civ3::cities::ai_take_wonder), // 0x54
	CIV3_VSLOT(civ3::cities::ai_set_production), // 0x58
	CIV3_VSLOT(civ3::cities::defenders_wanted), // 0x5c
	CIV3_VSLOT(civ3::game::city_is_metropolis), // 0x60
	CIV3_VSLOT(civ3::game::city_is_city_or_larger), // 0x64
	CIV3_VSLOT(civ3::cities::ai_flags), // 0x68
	CIV3_VSLOT(civ3::cities::ai_counts_unit) // 0x6c
);

// 0x0066dce8 (1 slot)
CIV3_VTABLE_DEF(unit_item_vtable, CIV3_VSLOT(civ3::game::unit_item_delete));

// 0x0066dcf0 (28 slots)
CIV3_VTABLE_DEF(unit_vtable,
	CIV3_VSLOT(civ3::units::delete_unit), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::units::write), // 0x8
	CIV3_VSLOT(civ3::units::read), // 0xc
	CIV3_VSLOT(civ3::units::record_size), // 0x10
	CIV3_VSLOT(civ3::units::escorts_needed), // 0x14
	CIV3_VSLOT(civ3::units::escort_worth), // 0x18
	CIV3_VSLOT(civ3::units::escort_strength), // 0x1c
	CIV3_VSLOT(civ3::units::has_enough_escorts), // 0x20
	CIV3_VSLOT(civ3::units::escorts_with_it), // 0x24
	CIV3_VSLOT(civ3::units::ai_pillage_at), // 0x28
	CIV3_VSLOT(civ3::units::ai_site_value), // 0x2c
	CIV3_VSLOT(civ3::units::ai_tile_value), // 0x30
	CIV3_VSLOT(civ3::units::adjacent_sea), // 0x34
	CIV3_VSLOT(civ3::units::takes_aboard), // 0x38
	CIV3_VSLOT(civ3::units::is_enemy_of_player), // 0x3c
	CIV3_VSLOT(civ3::units::is_enemy_of_unit), // 0x40
	CIV3_VSLOT(civ3::units::ai_upgrade), // 0x44
	CIV3_VSLOT(civ3::units::has_strong_escorts), // 0x48
	CIV3_VSLOT(civ3::units::escorted_step), // 0x4c
	CIV3_VSLOT(civ3::units::escorted_teleport), // 0x50
	CIV3_VSLOT(civ3::units::take_turn), // 0x54
	CIV3_VSLOT(civ3::units::standing_orders), // 0x58
	CIV3_VSLOT(civ3::units::carry_out_orders), // 0x5c
	CIV3_VSLOT(civ3::units::set_target), // 0x60
	CIV3_VSLOT(civ3::units::escorter_here), // 0x64
	CIV3_VSLOT(civ3::units::clear_orders), // 0x68
	CIV3_VSLOT(civ3::units::ai_target_value) // 0x6c
);

// 0x0066dd6c (5 slots)
CIV3_VTABLE_DEF(game_menu_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::game_menu_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066dd80 (108 slots)
CIV3_VTABLE_DEF(game_menu_vtable,
	CIV3_VSLOT(civ3::ui::game_menu_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_draw_text), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::game_popup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::game_popup_close_with_head), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::game_menu_key), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::game_popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT(civ3::ui::game_popup_close_head), // 0xf8
	CIV3_VSLOT(civ3::ui::game_popup_show_head), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::game_popup_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::game_popup_show_civilopedia_entry), // 0x160
	CIV3_VSLOT(civ3::ui::game_popup_open_civilopedia), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::game_popup_read_script), // 0x170
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT(civ3::ui::game_popup_place_beside_head), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT(civ3::ui::game_popup_text_limit), // 0x198
	CIV3_VSLOT(civ3::ui::popup_begin_showing), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x1a4
	CIV3_VSLOT(civ3::ui::game_popup_reset_style), // 0x1a8
	CIV3_VSLOT(civ3::ui::game_popup_read_directive) // 0x1ac
);

// 0x0066df38 (5 slots)
CIV3_VTABLE_DEF(military_advisor_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::military_advisor_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066df50 (99 slots)
CIV3_VTABLE_DEF(military_advisor_vtable,
	CIV3_VSLOT(civ3::ui::military_advisor_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::military_advisor_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::military_advisor_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::military_advisor_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::military_advisor_left_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::military_advisor_right_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::military_advisor_scrolled), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::military_advisor_scroll_set), // 0xe4
	CIV3_VSLOT(civ3::ui::military_advisor_scroll_tracked), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll_jump), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::military_advisor_kind), // 0x170
	CIV3_VSLOT(civ3::ui::military_advisor_closing), // 0x174
	CIV3_VSLOT(civ3::ui::slot_answers_yes), // 0x178
	CIV3_VSLOT(civ3::ui::military_advisor_show), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::military_advisor_reset), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066e0e4 (5 slots)
CIV3_VTABLE_DEF(palace_view_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::palace_view_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066e0f8 (92 slots)
CIV3_VTABLE_DEF(palace_view_vtable,
	CIV3_VSLOT(civ3::ui::palace_view_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::palace_view_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::palace_view_hover), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::palace_view_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::palace_view_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::palace_view_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066e268 (5 slots)
CIV3_VTABLE_DEF(palace_vtable,
	CIV3_VSLOT(civ3::game::dataio_only_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0066e280 (1 slot)
CIV3_VTABLE_DEF(trade_net_vtable, CIV3_VSLOT(civ3::trade_net::scalar_deleting_destructor));

// 0x0066e2dc (5 slots)
CIV3_VTABLE_DEF(player_setup_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::player_setup_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066e2f0 (92 slots)
CIV3_VTABLE_DEF(player_setup_vtable,
	CIV3_VSLOT(civ3::ui::player_setup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::player_setup_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::player_setup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::player_setup_left_up), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::player_setup_right_up), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::player_setup_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::player_setup_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066e460 (3 slots)
CIV3_VTABLE_DEF(player_setup_picker_vtable,
	CIV3_VSLOT(civ3::ui::player_setup_picker_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::ui::player_setup_picker_chosen) // 0x8
);

// 0x0066e614 (5 slots)
CIV3_VTABLE_DEF(preferences_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::game::preferences_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066e628 (92 slots)
CIV3_VTABLE_DEF(preferences_vtable,
	CIV3_VSLOT(civ3::game::preferences_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::game::preferences_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::game::preferences_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::game::preferences_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::game::preferences_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::game::preferences_scrolled), // 0xe4
	CIV3_VSLOT(civ3::ui::window_scroll_notice), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::game::preferences_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066e798 (3 slots)
CIV3_VTABLE_DEF(preferences_picker_vtable,
	CIV3_VSLOT(civ3::game::preferences_speed_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::game::preferences_speed_picked) // 0x8
);

// 0x0066e7e0 (5 slots)
CIV3_VTABLE_DEF(replay_entry_vtable,
	CIV3_VSLOT(civ3::game::replay_entry_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::replay::write_entry), // 0x8
	CIV3_VSLOT(civ3::replay::read_entry), // 0xc
	CIV3_VSLOT(civ3::replay::entry_size) // 0x10
);

// 0x0066e7f4 (5 slots)
CIV3_VTABLE_DEF(replay_turn_vtable,
	CIV3_VSLOT(civ3::game::replay_turn_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::replay::write_turn), // 0x8
	CIV3_VSLOT(civ3::replay::read_turn), // 0xc
	CIV3_VSLOT(civ3::replay::turn_size) // 0x10
);

// 0x0066e808 (5 slots)
CIV3_VTABLE_DEF(replay_vtable,
	CIV3_VSLOT(civ3::game::replay_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::replay::write), // 0x8
	CIV3_VSLOT(civ3::replay::read), // 0xc
	CIV3_VSLOT(civ3::replay::size) // 0x10
);

// 0x0066e820 (5 slots)
CIV3_VTABLE_DEF(replay_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::replay_screen_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066e838 (92 slots)
CIV3_VTABLE_DEF(replay_screen_vtable,
	CIV3_VSLOT(civ3::ui::replay_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::replay_screen_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::replay_screen_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::replay_screen_left_up), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::replay_screen_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::replay_screen_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::replay_screen_tick), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066e9a8 (3 slots)
CIV3_VTABLE_DEF(replay_picker_vtable,
	CIV3_VSLOT(civ3::ui::picker_open_with_sound), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::ui::replay_picker_choose) // 0x8
);

// 0x0066ea24 (9 slots)
CIV3_VTABLE_DEF(civilization_vtable,
	CIV3_VSLOT(civ3::game::civilization_has_trait), // 0x0
	CIV3_VSLOT(civ3::game::civilization_get_traits), // 0x4
	CIV3_VSLOT(civ3::game::method_address_of_0x74), // 0x8
	CIV3_VSLOT(civ3::game::civilization_get_name), // 0xc
	CIV3_VSLOT(civ3::game::civilization_get_leader_name), // 0x10
	CIV3_VSLOT(civ3::game::civilization_get_leader_title), // 0x14
	CIV3_VSLOT(civ3::game::civilization_get_noun), // 0x18
	CIV3_VSLOT(civ3::game::civilization_get_free_tech), // 0x1c
	CIV3_VSLOT(civ3::game::civilization_effective_aggression) // 0x20
);

// 0x0066ea98 (5 slots)
CIV3_VTABLE_DEF(scenario_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::scenario_screen_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066eab0 (92 slots)
CIV3_VTABLE_DEF(scenario_screen_vtable,
	CIV3_VSLOT(civ3::ui::scenario_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::scenario_screen_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::scenario_screen_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT(civ3::scenario_list::choose), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT(civ3::ui::scenario_screen_select), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_second), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066ec28 (5 slots)
CIV3_VTABLE_DEF(science_advisor_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::science_advisor_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066ec40 (99 slots)
CIV3_VTABLE_DEF(science_advisor_vtable,
	CIV3_VSLOT(civ3::ui::science_advisor_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::science_advisor_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::advisor_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::science_advisor_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::science_advisor_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::science_advisor_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::screen_no_advisor), // 0x170
	CIV3_VSLOT(civ3::ui::slot_answers_no), // 0x174
	CIV3_VSLOT(civ3::ui::advisor_may_close), // 0x178
	CIV3_VSLOT(civ3::ui::science_advisor_show), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::science_advisor_reset), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066ee34 (5 slots)
CIV3_VTABLE_DEF(spaceship_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::spaceship_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066ee48 (92 slots)
CIV3_VTABLE_DEF(spaceship_screen_vtable,
	CIV3_VSLOT(civ3::ui::spaceship_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::spaceship_screen_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::spaceship_screen_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::spaceship_screen_click), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::spaceship_screen_right_click), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::spaceship_screen_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::spaceship_screen_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::spaceship_screen_show_entry), // 0x160
	CIV3_VSLOT(civ3::ui::spaceship_screen_open_page), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066f408 (5 slots)
CIV3_VTABLE_DEF(tech_tree_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::tech_tree_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066f420 (99 slots)
CIV3_VTABLE_DEF(tech_tree_vtable,
	CIV3_VSLOT(civ3::ui::tech_tree_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::tech_tree_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::tech_tree_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::tech_tree_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::tech_tree_right_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::tech_tree_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::tech_tree_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll_jump), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::tech_tree_advisor), // 0x170
	CIV3_VSLOT(civ3::ui::slot_answers_no), // 0x174
	CIV3_VSLOT(civ3::ui::tech_tree_can_close), // 0x178
	CIV3_VSLOT(civ3::ui::tech_tree_show), // 0x17c
	CIV3_VSLOT(civ3::ui::tech_tree_free), // 0x180
	CIV3_VSLOT(civ3::ui::tech_tree_reset), // 0x184
	CIV3_VSLOT(civ3::ui::tech_tree_build) // 0x188
);

// 0x0066f5b4 (5 slots)
CIV3_VTABLE_DEF(tile_info_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::tile_info_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066f5c8 (92 slots)
CIV3_VTABLE_DEF(tile_info_vtable,
	CIV3_VSLOT(civ3::ui::tile_info_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::tile_info_click), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::tile_info_click), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::tile_info_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::tile_info_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066f73c (5 slots)
CIV3_VTABLE_DEF(trade_advisor_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::trade_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066f750 (99 slots)
CIV3_VTABLE_DEF(trade_advisor_vtable,
	CIV3_VSLOT(civ3::ui::trade_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::trade_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::trade_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::trade_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::trade_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::trade_right_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::trade_double_click), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::trade_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::trade_scrolled), // 0xe4
	CIV3_VSLOT(civ3::ui::trade_scrolled), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::advisor_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x170
	CIV3_VSLOT(civ3::ui::trade_busy), // 0x174
	CIV3_VSLOT(civ3::ui::slot_answers_yes), // 0x178
	CIV3_VSLOT(civ3::ui::trade_advisor_show), // 0x17c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x180
	CIV3_VSLOT(civ3::ui::trade_reset), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x188
);

// 0x0066f8e0 (1 slot)
CIV3_VTABLE_DEF(deferred_deletions_vtable, CIV3_VSLOT(civ3::game::deferred_deletions_delete));

// 0x0066f8e8 (5 slots)
CIV3_VTABLE_DEF(tutorial_vtable,
	CIV3_VSLOT(civ3::ui::tutorial_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0066f8fc (5 slots)
CIV3_VTABLE_DEF(tutorial_popup_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::tutorial::popup_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066f910 (108 slots)
CIV3_VTABLE_DEF(tutorial_popup_vtable,
	CIV3_VSLOT(civ3::ui::tutorial_popup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::tutorial::popup_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::game_popup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::game_popup_close_with_head), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::popup_movable2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::game_popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT(civ3::ui::game_popup_close_head), // 0xf8
	CIV3_VSLOT(civ3::ui::game_popup_show_head), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::game_popup_poll), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT(civ3::ui::game_popup_show_civilopedia_entry), // 0x160
	CIV3_VSLOT(civ3::ui::game_popup_open_civilopedia), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::game_popup_read_script), // 0x170
	CIV3_VSLOT(civ3::ui::game_popup_hide_head), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT(civ3::ui::game_popup_place_beside_head), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT(civ3::ui::game_popup_text_limit), // 0x198
	CIV3_VSLOT(civ3::ui::popup_begin_showing), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT(civ3::tutorial::popup_close), // 0x1a4
	CIV3_VSLOT(civ3::ui::game_popup_reset_style), // 0x1a8
	CIV3_VSLOT(civ3::ui::game_popup_read_directive) // 0x1ac
);

// 0x0066fac4 (5 slots)
CIV3_VTABLE_DEF(unit_escorters_vtable,
	CIV3_VSLOT(civ3::units::escorters_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::units::escorters_write), // 0x8
	CIV3_VSLOT(civ3::units::escorters_read), // 0xc
	CIV3_VSLOT(civ3::units::escorters_record_size) // 0x10
);

// 0x0066fad8 (1 slot)
CIV3_VTABLE_DEF(unit_base_item_vtable, CIV3_VSLOT(civ3::units::base_delete_from_item));

// 0x0066fae0 (28 slots)
CIV3_VTABLE_DEF(unit_base_vtable,
	CIV3_VSLOT(civ3::units::base_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::units::write), // 0x8
	CIV3_VSLOT(civ3::units::read), // 0xc
	CIV3_VSLOT(civ3::units::record_size), // 0x10
	CIV3_VPURE(), // 0x14
	CIV3_VPURE(), // 0x18
	CIV3_VPURE(), // 0x1c
	CIV3_VPURE(), // 0x20
	CIV3_VPURE(), // 0x24
	CIV3_VPURE(), // 0x28
	CIV3_VPURE(), // 0x2c
	CIV3_VPURE(), // 0x30
	CIV3_VPURE(), // 0x34
	CIV3_VPURE(), // 0x38
	CIV3_VPURE(), // 0x3c
	CIV3_VPURE(), // 0x40
	CIV3_VPURE(), // 0x44
	CIV3_VPURE(), // 0x48
	CIV3_VPURE(), // 0x4c
	CIV3_VPURE(), // 0x50
	CIV3_VPURE(), // 0x54
	CIV3_VPURE(), // 0x58
	CIV3_VPURE(), // 0x5c
	CIV3_VPURE(), // 0x60
	CIV3_VPURE(), // 0x64
	CIV3_VPURE(), // 0x68
	CIV3_VPURE() // 0x6c
);

// 0x0066fdf4 (5 slots)
CIV3_VTABLE_DEF(wonder_movie_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::wonder_movie_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066fe08 (92 slots)
CIV3_VTABLE_DEF(wonder_movie_vtable,
	CIV3_VSLOT(civ3::ui::wonder_movie_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::wonder_splash_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::cities::wonder_movie_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::cities::wonder_movie_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::cities::wonder_movie_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::cities::wonder_movie_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::cities::wonder_movie_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::cities::wonder_movie_idle), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0066ff80 (5 slots)
CIV3_VTABLE_DEF(wonders_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::wonders_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066ff98 (92 slots)
CIV3_VTABLE_DEF(wonders_screen_vtable,
	CIV3_VSLOT(civ3::ui::wonders_screen_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::wonders_screen_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::wonders_screen_wheel), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::wonders_screen_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::wonders_screen_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::wonders_screen_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::wonders_screen_button), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::wonders_screen_scrolled), // 0xe4
	CIV3_VSLOT(civ3::ui::wonders_screen_scrolled), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::form_poll_network), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0067010c (5 slots)
CIV3_VTABLE_DEF(map_io_vtable,
	CIV3_VSLOT(civ3::map::io_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::map::world_write), // 0x8
	CIV3_VSLOT(civ3::map::world_read), // 0xc
	CIV3_VSLOT(civ3::map::world_record_size) // 0x10
);

// 0x00670120 (36 slots)
CIV3_VTABLE_DEF(map_vtable,
	CIV3_VSLOT(civ3::map::allocate_tiles), // 0x0
	CIV3_VSLOT(civ3::map::allocate_tiles_for_size), // 0x4
	CIV3_VSLOT(civ3::map::city_site_value), // 0x8
	CIV3_VSLOT(civ3::map::progress_step), // 0xc
	CIV3_VSLOT(civ3::map::free_tiles), // 0x10
	CIV3_VSLOT(civ3::map::finish_sorted_continents), // 0x14
	CIV3_VSLOT(civ3::map::add_continent), // 0x18
	CIV3_VSLOT(civ3::map::clear_continents), // 0x1c
	CIV3_VSLOT(civ3::map::reorder_continents), // 0x20
	CIV3_VSLOT(civ3::map::scalar_deleting_destructor), // 0x24
	CIV3_VSLOT(civ3::map::zoomed), // 0x28
	CIV3_VSLOT(civ3::map::tile_xy_forward), // 0x2c
	CIV3_VSLOT(civ3::map::tile_xy), // 0x30
	CIV3_VSLOT(civ3::map::tile_unchecked), // 0x34
	CIV3_VSLOT(civ3::map::free_all), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x3c
	CIV3_VSLOT(civ3::map::camp_site_ok), // 0x40
	CIV3_VSLOT(civ3::map::resource_site_ok), // 0x44
	CIV3_VSLOT(civ3::map::hut_site_ok), // 0x48
	CIV3_VSLOT(civ3::map::make_tiles), // 0x4c
	CIV3_VSLOT(civ3::map::prepare_generation), // 0x50
	CIV3_VSLOT(civ3::map::lake_within), // 0x54
	CIV3_VSLOT(civ3::map::river_within), // 0x58
	CIV3_VSLOT(civ3::map::water_within), // 0x5c
	CIV3_VSLOT(civ3::map::has_fresh_water), // 0x60
	CIV3_VSLOT(civ3::map::city_site_blocked), // 0x64
	CIV3_VSLOT(civ3::map::colony_block), // 0x68
	CIV3_VSLOT(civ3::map::colony_block_at), // 0x6c
	CIV3_VSLOT(civ3::map::neighbor_index), // 0x70
	CIV3_VSLOT(civ3::map::generate), // 0x74
	CIV3_VSLOT(civ3::map::reset_terrain), // 0x78
	CIV3_VSLOT(civ3::map::find_landmasses), // 0x7c
	CIV3_VSLOT(civ3::map::fix_terrain), // 0x80
	CIV3_VSLOT(civ3::map::continent_at), // 0x84
	CIV3_VSLOT(civ3::map::continent_count_of), // 0x88
	CIV3_VSLOT(civ3::map::scenario_record_of) // 0x8c
);

// 0x006701b0 (5 slots)
CIV3_VTABLE_DEF(tile_dataio_vtable,
	CIV3_VSLOT(civ3::tile::io_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::tile_write), // 0x8
	CIV3_VSLOT(civ3::game::tile_read), // 0xc
	CIV3_VSLOT(civ3::game::tile_record_size) // 0x10
);

// 0x006701c8 (77 slots)
CIV3_VTABLE_DEF(tile_vtable,
	CIV3_VSLOT(civ3::tile::terrain_flags), // 0x0
	CIV3_VSLOT(civ3::tile::set_land_base), // 0x4
	CIV3_VSLOT(civ3::tile::set_water_base), // 0x8
	CIV3_VSLOT(civ3::tile::set_terrain), // 0xc
	CIV3_VSLOT(civ3::tile::scalar_deleting_destructor), // 0x10
	CIV3_VSLOT(civ3::tile::upgrade), // 0x14
	CIV3_VSLOT(civ3::tile::has_airfield), // 0x18
	CIV3_VSLOT(civ3::tile::has_camp), // 0x1c
	CIV3_VSLOT(civ3::tile::is_chokepoint), // 0x20
	CIV3_VSLOT(civ3::tile::stage), // 0x24
	CIV3_VSLOT(civ3::tile::in_stage), // 0x28
	CIV3_VSLOT(civ3::tile::set_stage), // 0x2c
	CIV3_VSLOT(civ3::tile::is_pine_forest), // 0x30
	CIV3_VSLOT(civ3::tile::has_fortress), // 0x34
	CIV3_VSLOT(civ3::tile::has_barricade), // 0x38
	CIV3_VSLOT(civ3::tile::has_goody_hut), // 0x3c
	CIV3_VSLOT(civ3::tile::is_hills_or_mountains), // 0x40
	CIV3_VSLOT(civ3::tile::has_irrigation), // 0x44
	CIV3_VSLOT(civ3::tile::has_mine), // 0x48
	CIV3_VSLOT(civ3::tile::has_outpost), // 0x4c
	CIV3_VSLOT(civ3::tile::has_pollution), // 0x50
	CIV3_VSLOT(civ3::tile::has_craters), // 0x54
	CIV3_VSLOT(civ3::tile::has_pollution_or_craters), // 0x58
	CIV3_VSLOT(civ3::tile::has_railroad), // 0x5c
	CIV3_VSLOT(civ3::tile::has_river), // 0x60
	CIV3_VSLOT(civ3::tile::has_road), // 0x64
	CIV3_VSLOT(civ3::tile::has_building), // 0x68
	CIV3_VSLOT(civ3::tile::has_feature_16), // 0x6c
	CIV3_VSLOT(civ3::tile::has_feature_15), // 0x70
	CIV3_VSLOT(civ3::tile::is_snowcapped), // 0x74
	CIV3_VSLOT(civ3::tile::is_landmark), // 0x78
	CIV3_VSLOT(civ3::tile::set_landmark), // 0x7c
	CIV3_VSLOT(civ3::tile::has_feature_19), // 0x80
	CIV3_VSLOT(civ3::tile::has_radar), // 0x84
	CIV3_VSLOT(civ3::tile::has_victory_location), // 0x88
	CIV3_VSLOT(civ3::tile::is_water), // 0x8c
	CIV3_VSLOT(civ3::tile::get_unknown_24), // 0x90
	CIV3_VSLOT(civ3::tile::get_rivers), // 0x94
	CIV3_VSLOT(civ3::tile::get_territory), // 0x98
	CIV3_VSLOT(civ3::game::method_dword_at_8), // 0x9c
	CIV3_VSLOT(civ3::engine::dataio_size), // 0xa0
	CIV3_VSLOT(civ3::tile::get_art), // 0xa4
	CIV3_VSLOT(civ3::tile::get_overlays), // 0xa8
	CIV3_VSLOT(civ3::tile::get_features), // 0xac
	CIV3_VSLOT(civ3::tile::get_barbarian_tribe), // 0xb0
	CIV3_VSLOT(civ3::tile::get_city), // 0xb4
	CIV3_VSLOT(civ3::tile::get_landmass), // 0xb8
	CIV3_VSLOT(civ3::tile::get_building), // 0xbc
	CIV3_VSLOT(civ3::tile::get_victory_location), // 0xc0
	CIV3_VSLOT(civ3::tile::base_terrain), // 0xc4
	CIV3_VSLOT(civ3::tile::terrain_type), // 0xc8
	CIV3_VSLOT(civ3::tile::clear_flags), // 0xcc
	CIV3_VSLOT(civ3::tile::clear_rivers), // 0xd0
	CIV3_VSLOT(civ3::tile::remove_river), // 0xd4
	CIV3_VSLOT(civ3::tile::set_art), // 0xd8
	CIV3_VSLOT(civ3::tile::set_barbarian_tribe), // 0xdc
	CIV3_VSLOT(civ3::tile::set_flags), // 0xe0
	CIV3_VSLOT(civ3::tile::set_city), // 0xe4
	CIV3_VSLOT(civ3::tile::set_landmass), // 0xe8
	CIV3_VSLOT(civ3::tile::set_resource), // 0xec
	CIV3_VSLOT(civ3::tile::set_unknown_24), // 0xf0
	CIV3_VSLOT(civ3::tile::add_rivers), // 0xf4
	CIV3_VSLOT(civ3::tile::set_building), // 0xf8
	CIV3_VSLOT(civ3::tile::get_unknown_34), // 0xfc
	CIV3_VSLOT(civ3::tile::set_unknown_34), // 0x100
	CIV3_VSLOT(civ3::tile::set_unit), // 0x104
	CIV3_VSLOT(civ3::tile::set_territory), // 0x108
	CIV3_VSLOT(civ3::tile::set_victory_location), // 0x10c
	CIV3_VSLOT(civ3::tile::has_improvement), // 0x110
	CIV3_VSLOT(civ3::tile::city_owner), // 0x114
	CIV3_VSLOT(civ3::tile::building_owner), // 0x118
	CIV3_VSLOT(civ3::tile::terrain_rule_70), // 0x11c
	CIV3_VSLOT(civ3::tile::terrain_rule_74), // 0x120
	CIV3_VSLOT(civ3::tile::add_improvement), // 0x124
	CIV3_VSLOT(civ3::tile::set_terrain_at), // 0x128
	CIV3_VSLOT(civ3::tile::reset), // 0x12c
	CIV3_VSLOT(civ3::tile::remove_improvement) // 0x130
);

// 0x006702fc (1 slot)
CIV3_VTABLE_DEF(victory_location_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670300 (5 slots)
CIV3_VTABLE_DEF(victory_location_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670314 (1 slot)
CIV3_VTABLE_DEF(colony_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670318 (5 slots)
CIV3_VTABLE_DEF(colony_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0067032c (1 slot)
CIV3_VTABLE_DEF(airfield_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670330 (5 slots)
CIV3_VTABLE_DEF(airfield_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670344 (1 slot)
CIV3_VTABLE_DEF(outpost_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670348 (5 slots)
CIV3_VTABLE_DEF(outpost_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x0067035c (1 slot)
CIV3_VTABLE_DEF(radar_tower_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670360 (5 slots)
CIV3_VTABLE_DEF(radar_tower_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670378 (5 slots)
CIV3_VTABLE_DEF(world_setup_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::world_setup_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00670390 (92 slots)
CIV3_VTABLE_DEF(world_setup_vtable,
	CIV3_VSLOT(civ3::ui::world_setup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::world_setup_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::world_setup_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::world_setup_left_up), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::world_setup_key), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::world_setup_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00670508 (1 slot)
CIV3_VTABLE_DEF(continent_item_vtable, CIV3_VSLOT(civ3::map_object::continent_item_delete));

// 0x0067050c (5 slots)
CIV3_VTABLE_DEF(continent_vtable,
	CIV3_VSLOT(civ3::map_object::vector_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670690 (77 slots)
CIV3_VTABLE_DEF(tile_base_vtable,
	CIV3_VSLOT(civ3::tile::terrain_flags), // 0x0
	CIV3_VSLOT(civ3::tile::set_land_base), // 0x4
	CIV3_VSLOT(civ3::tile::set_water_base), // 0x8
	CIV3_VSLOT(civ3::tile::set_terrain), // 0xc
	CIV3_VSLOT(civ3::tile::base::scalar_deleting_destructor), // 0x10
	CIV3_VSLOT(civ3::tile::upgrade), // 0x14
	CIV3_VSLOT(civ3::tile::has_airfield), // 0x18
	CIV3_VSLOT(civ3::tile::has_camp), // 0x1c
	CIV3_VSLOT(civ3::tile::is_chokepoint), // 0x20
	CIV3_VSLOT(civ3::tile::stage), // 0x24
	CIV3_VSLOT(civ3::tile::in_stage), // 0x28
	CIV3_VSLOT(civ3::tile::set_stage), // 0x2c
	CIV3_VSLOT(civ3::tile::is_pine_forest), // 0x30
	CIV3_VSLOT(civ3::tile::has_fortress), // 0x34
	CIV3_VSLOT(civ3::tile::has_barricade), // 0x38
	CIV3_VSLOT(civ3::tile::has_goody_hut), // 0x3c
	CIV3_VSLOT(civ3::tile::is_hills_or_mountains), // 0x40
	CIV3_VSLOT(civ3::tile::has_irrigation), // 0x44
	CIV3_VSLOT(civ3::tile::has_mine), // 0x48
	CIV3_VSLOT(civ3::tile::has_outpost), // 0x4c
	CIV3_VSLOT(civ3::tile::has_pollution), // 0x50
	CIV3_VSLOT(civ3::tile::has_craters), // 0x54
	CIV3_VSLOT(civ3::tile::has_pollution_or_craters), // 0x58
	CIV3_VSLOT(civ3::tile::base::has_railroad), // 0x5c
	CIV3_VSLOT(civ3::tile::has_river), // 0x60
	CIV3_VSLOT(civ3::tile::base::has_road), // 0x64
	CIV3_VSLOT(civ3::tile::has_building), // 0x68
	CIV3_VSLOT(civ3::tile::has_feature_16), // 0x6c
	CIV3_VSLOT(civ3::tile::has_feature_15), // 0x70
	CIV3_VSLOT(civ3::tile::is_snowcapped), // 0x74
	CIV3_VSLOT(civ3::tile::is_landmark), // 0x78
	CIV3_VSLOT(civ3::tile::set_landmark), // 0x7c
	CIV3_VSLOT(civ3::tile::has_feature_19), // 0x80
	CIV3_VSLOT(civ3::tile::has_radar), // 0x84
	CIV3_VSLOT(civ3::tile::has_victory_location), // 0x88
	CIV3_VSLOT(civ3::tile::is_water), // 0x8c
	CIV3_VSLOT(civ3::tile::get_unknown_24), // 0x90
	CIV3_VSLOT(civ3::tile::get_rivers), // 0x94
	CIV3_VSLOT(civ3::tile::get_territory), // 0x98
	CIV3_VSLOT(civ3::game::method_dword_at_8), // 0x9c
	CIV3_VSLOT(civ3::engine::dataio_size), // 0xa0
	CIV3_VSLOT(civ3::tile::get_art), // 0xa4
	CIV3_VSLOT(civ3::tile::base::get_overlays), // 0xa8
	CIV3_VSLOT(civ3::tile::get_features), // 0xac
	CIV3_VSLOT(civ3::tile::get_barbarian_tribe), // 0xb0
	CIV3_VSLOT(civ3::tile::get_city), // 0xb4
	CIV3_VSLOT(civ3::tile::get_landmass), // 0xb8
	CIV3_VSLOT(civ3::tile::get_building), // 0xbc
	CIV3_VSLOT(civ3::tile::get_victory_location), // 0xc0
	CIV3_VSLOT(civ3::tile::base_terrain), // 0xc4
	CIV3_VSLOT(civ3::tile::terrain_type), // 0xc8
	CIV3_VSLOT(civ3::tile::base::clear_flags), // 0xcc
	CIV3_VSLOT(civ3::tile::clear_rivers), // 0xd0
	CIV3_VSLOT(civ3::tile::remove_river), // 0xd4
	CIV3_VSLOT(civ3::tile::set_art), // 0xd8
	CIV3_VSLOT(civ3::tile::set_barbarian_tribe), // 0xdc
	CIV3_VSLOT(civ3::tile::base::set_flags), // 0xe0
	CIV3_VSLOT(civ3::tile::set_city), // 0xe4
	CIV3_VSLOT(civ3::tile::set_landmass), // 0xe8
	CIV3_VSLOT(civ3::tile::base::set_resource), // 0xec
	CIV3_VSLOT(civ3::tile::set_unknown_24), // 0xf0
	CIV3_VSLOT(civ3::tile::add_rivers), // 0xf4
	CIV3_VSLOT(civ3::tile::set_building), // 0xf8
	CIV3_VSLOT(civ3::tile::get_unknown_34), // 0xfc
	CIV3_VSLOT(civ3::tile::set_unknown_34), // 0x100
	CIV3_VSLOT(civ3::tile::set_unit), // 0x104
	CIV3_VSLOT(civ3::tile::set_territory), // 0x108
	CIV3_VSLOT(civ3::tile::set_victory_location), // 0x10c
	CIV3_VSLOT(civ3::tile::has_improvement), // 0x110
	CIV3_VSLOT(civ3::tile::base::city_owner), // 0x114
	CIV3_VSLOT(civ3::tile::base::building_owner), // 0x118
	CIV3_VSLOT(civ3::tile::terrain_rule_70), // 0x11c
	CIV3_VSLOT(civ3::tile::terrain_rule_74), // 0x120
	CIV3_VSLOT(civ3::tile::add_improvement), // 0x124
	CIV3_VSLOT(civ3::tile::base::set_terrain_at), // 0x128
	CIV3_VSLOT(civ3::tile::base::reset), // 0x12c
	CIV3_VSLOT(civ3::tile::remove_improvement) // 0x130
);

// 0x006707d0 (36 slots)
CIV3_VTABLE_DEF(map_base_vtable,
	CIV3_VSLOT(civ3::map::allocate_tiles), // 0x0
	CIV3_VSLOT(civ3::map::allocate_tiles_for_size), // 0x4
	CIV3_VPURE(), // 0x8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xc
	CIV3_VSLOT(civ3::map::free_tiles), // 0x10
	CIV3_VSLOT(civ3::map::sort_continents), // 0x14
	CIV3_VPURE(), // 0x18
	CIV3_VPURE(), // 0x1c
	CIV3_VPURE(), // 0x20
	CIV3_VSLOT(civ3::map::base_scalar_deleting_destructor), // 0x24
	CIV3_VSLOT(civ3::ui::slot_answers_no), // 0x28
	CIV3_VSLOT(civ3::map::tile_xy_forward), // 0x2c
	CIV3_VSLOT(civ3::map::tile_xy), // 0x30
	CIV3_VSLOT(civ3::map::tile_unchecked), // 0x34
	CIV3_VSLOT(civ3::map::base_free), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x3c
	CIV3_VSLOT(civ3::map::camp_site_ok), // 0x40
	CIV3_VSLOT(civ3::map::resource_site_ok), // 0x44
	CIV3_VSLOT(civ3::map::hut_site_ok), // 0x48
	CIV3_VSLOT(civ3::map::base_make_tiles), // 0x4c
	CIV3_VSLOT(civ3::map::base_prepare_generation), // 0x50
	CIV3_VSLOT(civ3::map::lake_within), // 0x54
	CIV3_VSLOT(civ3::map::river_within), // 0x58
	CIV3_VSLOT(civ3::map::water_within), // 0x5c
	CIV3_VSLOT(civ3::map::has_fresh_water), // 0x60
	CIV3_VSLOT(civ3::map::city_site_blocked), // 0x64
	CIV3_VSLOT(civ3::map::colony_block), // 0x68
	CIV3_VSLOT(civ3::map::colony_block_at), // 0x6c
	CIV3_VSLOT(civ3::map::neighbor_index), // 0x70
	CIV3_VSLOT(civ3::map::generate), // 0x74
	CIV3_VSLOT(civ3::map::reset_terrain), // 0x78
	CIV3_VSLOT(civ3::map::find_landmasses), // 0x7c
	CIV3_VSLOT(civ3::map::fix_terrain), // 0x80
	CIV3_VPURE(), // 0x84
	CIV3_VPURE(), // 0x88
	CIV3_VPURE() // 0x8c
);

// 0x00670868 (73 slots)
CIV3_VTABLE_DEF(map_renderer_base_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::map_renderer_base_delete), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x10
	CIV3_VSLOT(civ3::ui::slot_answers_no), // 0x14
	CIV3_VSLOT(civ3::ui::map_renderer_draw_terrain), // 0x18
	CIV3_VSLOT(civ3::ui::map_renderer_draw_city_and_victory), // 0x1c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_forests), // 0x20
	CIV3_VSLOT(civ3::ui::map_renderer_draw_resources), // 0x24
	CIV3_VSLOT(civ3::ui::map_renderer_draw_mountains), // 0x28
	CIV3_VSLOT(civ3::ui::map_renderer_draw_irrigation), // 0x2c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_buildings), // 0x30
	CIV3_VSLOT(civ3::ui::map_renderer_draw_pollution), // 0x34
	CIV3_VSLOT(civ3::ui::map_renderer_draw_railroads), // 0x38
	CIV3_VSLOT(civ3::ui::map_renderer_draw_rivers), // 0x3c
	CIV3_VSLOT(civ3::ui::map_renderer_draw_roads), // 0x40
	CIV3_VSLOT(civ3::ui::map_renderer_draw_territory), // 0x44
	CIV3_VSLOT(civ3::ui::map_renderer_draw_yields), // 0x48
	CIV3_VSLOT(civ3::ui::map_renderer_draw_tile), // 0x4c
	CIV3_VSLOT(civ3::ui::map_renderer_base_draw_layers), // 0x50
	CIV3_VPURE(), // 0x54
	CIV3_VPURE(), // 0x58
	CIV3_VPURE(), // 0x5c
	CIV3_VPURE(), // 0x60
	CIV3_VPURE(), // 0x64
	CIV3_VPURE(), // 0x68
	CIV3_VPURE(), // 0x6c
	CIV3_VPURE(), // 0x70
	CIV3_VPURE(), // 0x74
	CIV3_VPURE(), // 0x78
	CIV3_VPURE(), // 0x7c
	CIV3_VPURE(), // 0x80
	CIV3_VPURE(), // 0x84
	CIV3_VPURE(), // 0x88
	CIV3_VPURE(), // 0x8c
	CIV3_VPURE(), // 0x90
	CIV3_VPURE(), // 0x94
	CIV3_VPURE(), // 0x98
	CIV3_VPURE(), // 0x9c
	CIV3_VPURE(), // 0xa0
	CIV3_VPURE(), // 0xa4
	CIV3_VPURE(), // 0xa8
	CIV3_VPURE(), // 0xac
	CIV3_VPURE(), // 0xb0
	CIV3_VPURE(), // 0xb4
	CIV3_VPURE(), // 0xb8
	CIV3_VPURE(), // 0xbc
	CIV3_VPURE(), // 0xc0
	CIV3_VPURE(), // 0xc4
	CIV3_VPURE(), // 0xc8
	CIV3_VPURE(), // 0xcc
	CIV3_VPURE(), // 0xd0
	CIV3_VPURE(), // 0xd4
	CIV3_VPURE(), // 0xd8
	CIV3_VPURE(), // 0xdc
	CIV3_VPURE(), // 0xe0
	CIV3_VPURE(), // 0xe4
	CIV3_VPURE(), // 0xe8
	CIV3_VPURE(), // 0xec
	CIV3_VPURE(), // 0xf0
	CIV3_VPURE(), // 0xf4
	CIV3_VPURE(), // 0xf8
	CIV3_VPURE(), // 0xfc
	CIV3_VPURE(), // 0x100
	CIV3_VPURE(), // 0x104
	CIV3_VPURE(), // 0x108
	CIV3_VPURE(), // 0x10c
	CIV3_VSLOT(civ3::ui::map_renderer_base_toggle), // 0x110
	CIV3_VSLOT(civ3::ui::map_renderer_set_map), // 0x114
	CIV3_VSLOT(civ3::ui::map_renderer_draw_info_tile), // 0x118
	CIV3_VSLOT(civ3::ui::map_renderer_base_forward), // 0x11c
	CIV3_VPURE() // 0x120
);

// 0x00670994 (1 slot)
CIV3_VTABLE_DEF(arena_vtable, CIV3_VSLOT(civ3::engine::arena_delete));

// 0x006709a8 (21 slots)
CIV3_VTABLE_DEF(sound_device_vtable,
	CIV3_VSLOT(civ3::engine::sound_device_delete), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x8
	CIV3_VPURE(), // 0xc
	CIV3_VPURE(), // 0x10
	CIV3_VPURE(), // 0x14
	CIV3_VPURE(), // 0x18
	CIV3_VPURE(), // 0x1c
	CIV3_VPURE(), // 0x20
	CIV3_VPURE(), // 0x24
	CIV3_VPURE(), // 0x28
	CIV3_VPURE(), // 0x2c
	CIV3_VPURE(), // 0x30
	CIV3_VPURE(), // 0x34
	CIV3_VPURE(), // 0x38
	CIV3_VPURE(), // 0x3c
	CIV3_VPURE(), // 0x40
	CIV3_VPURE(), // 0x44
	CIV3_VPURE(), // 0x48
	CIV3_VPURE(), // 0x4c
	CIV3_VPURE() // 0x50
);

// 0x00670a00 (43 slots)
CIV3_VTABLE_DEF(sound_wave_manager_vtable,
	CIV3_VSLOT(civ3::engine::sound_wave_manager_delete), // 0x0
	CIV3_VSLOT(civ3::engine::sound_wave_device_create), // 0x4
	CIV3_VSLOT(civ3::engine::sound_wave_device_delete), // 0x8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xc
	CIV3_VSLOT(civ3::engine::sound_wave_device_initialize), // 0x10
	CIV3_VSLOT(civ3::engine::sound_wave_device_shutdown), // 0x14
	CIV3_VDROPPED(0x005f9020u, "unused_exe_sound"), // 0x18
	CIV3_VDROPPED(0x005f9060u, "unused_exe_sound"), // 0x1c
	CIV3_VDROPPED(0x005f9120u, "unused_exe_sound"), // 0x20
	CIV3_VDROPPED(0x005f9160u, "unused_exe_sound"), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_noop_argument), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x34
	CIV3_VDROPPED(0x005f9010u, "unused_exe_sound"), // 0x38
	CIV3_VDROPPED(0x005f9140u, "unused_exe_sound"), // 0x3c
	CIV3_VDROPPED(0x005f9150u, "unused_exe_sound"), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x48
	CIV3_VDROPPED(0x005f8ff0u, "unused_exe_sound"), // 0x4c
	CIV3_VDROPPED(0x005f9000u, "unused_exe_sound"), // 0x50
	CIV3_VDROPPED(0x005f91c0u, "unused_exe_sound"), // 0x54
	CIV3_VDROPPED(0x005f91e0u, "unused_exe_sound"), // 0x58
	CIV3_VDROPPED(0x005f9050u, "unused_exe_sound"), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VDROPPED(0x005f9180u, "unused_exe_sound"), // 0x64
	CIV3_VDROPPED(0x005f9190u, "unused_exe_sound"), // 0x68
	CIV3_VDROPPED(0x005f91a0u, "unused_exe_sound"), // 0x6c
	CIV3_VDROPPED(0x005f9030u, "unused_exe_sound"), // 0x70
	CIV3_VSLOT(civ3::engine::sound_wave_device_direct_sound), // 0x74
	CIV3_VDROPPED(0x005f9590u, "unused_exe_sound"), // 0x78
	CIV3_VDROPPED(0x005f95c0u, "unused_exe_sound"), // 0x7c
	CIV3_VDROPPED(0x005f95a0u, "unused_exe_sound"), // 0x80
	CIV3_VDROPPED(0x005f95e0u, "unused_exe_sound"), // 0x84
	CIV3_VDROPPED(0x005f9600u, "unused_exe_sound"), // 0x88
	CIV3_VDROPPED(0x005f9620u, "unused_exe_sound"), // 0x8c
	CIV3_VDROPPED(0x005f9650u, "unused_exe_sound"), // 0x90
	CIV3_VDROPPED(0x005f9670u, "unused_exe_sound"), // 0x94
	CIV3_VDROPPED(0x005f9690u, "unused_exe_sound"), // 0x98
	CIV3_VDROPPED(0x005f96b0u, "unused_exe_sound"), // 0x9c
	CIV3_VDROPPED(0x005f96d0u, "unused_exe_sound"), // 0xa0
	CIV3_VDROPPED(0x005f96f0u, "unused_exe_sound"), // 0xa4
	CIV3_VDROPPED(0x005f9710u, "unused_exe_sound") // 0xa8
);

// 0x00670aac (1 slot)
CIV3_VTABLE_DEF(sound_member_vtable, CIV3_VDROPPED(0x005f9b00u, "unused_exe_sound"));

// 0x00670ab0 (25 slots)
CIV3_VTABLE_DEF(sound_midi_manager_vtable,
	CIV3_VSLOT(civ3::engine::sound_midi_manager_delete), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xc
	CIV3_VSLOT(civ3::engine::sound_midi_device_initialize), // 0x10
	CIV3_VSLOT(civ3::engine::sound_midi_device_shutdown), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x1c
	CIV3_VSLOT(civ3::engine::flc_delta_fli), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_noop_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_noop_argument), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_noop_argument), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x54
	CIV3_VDROPPED(0x005f98c0u, "unused_exe_sound"), // 0x58
	CIV3_VDROPPED(0x005f98d0u, "unused_exe_sound"), // 0x5c
	CIV3_VDROPPED(0x005f98e0u, "unused_exe_sound") // 0x60
);

// 0x00670b18 (27 slots)
CIV3_VTABLE_DEF(sound_input_manager_vtable,
	CIV3_VSLOT(civ3::engine::sound_input_manager_delete), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xc
	CIV3_VDROPPED(0x005f99e0u, "unused_exe_sound"), // 0x10
	CIV3_VSLOT(civ3::engine::sound_input_device_shutdown), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x1c
	CIV3_VSLOT(civ3::engine::flc_delta_fli), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_noop_argument), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::engine::debug_trace), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x54
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x58
	CIV3_VDROPPED(0x005f98d0u, "unused_exe_sound"), // 0x5c
	CIV3_VDROPPED(0x005f9a90u, "unused_exe_sound"), // 0x60
	CIV3_VDROPPED(0x005f9a50u, "unused_exe_sound"), // 0x64
	CIV3_VDROPPED(0x005f9a70u, "unused_exe_sound") // 0x68
);

// 0x00670c20 (33 slots)
CIV3_VTABLE_DEF(sound_proxy_vtable,
	CIV3_VSLOT(civ3::engine::sound_proxy_delete), // 0x0
	CIV3_VSLOT(civ3::engine::sound_set_fade_time), // 0x4
	CIV3_VDROPPED(0x005fa1c0u, "unused_exe_sound"), // 0x8
	CIV3_VDROPPED(0x005fa2e0u, "unused_exe_sound"), // 0xc
	CIV3_VSLOT(civ3::engine::sound_proxy_load), // 0x10
	CIV3_VSLOT(civ3::engine::sound_proxy_unload), // 0x14
	CIV3_VDROPPED(0x005fa350u, "unused_exe_sound"), // 0x18
	CIV3_VSLOT(civ3::engine::sound_proxy_play), // 0x1c
	CIV3_VSLOT(civ3::engine::sound_proxy_stop), // 0x20
	CIV3_VSLOT(civ3::engine::sound_fade_out), // 0x24
	CIV3_VSLOT(civ3::engine::sound_start_fade), // 0x28
	CIV3_VSLOT(civ3::engine::sound_fade_in), // 0x2c
	CIV3_VDROPPED(0x005fa520u, "unused_exe_sound"), // 0x30
	CIV3_VSLOT(civ3::engine::sound_fade_parameters), // 0x34
	CIV3_VDROPPED(0x005fa3a0u, "unused_exe_sound"), // 0x38
	CIV3_VPURE(), // 0x3c
	CIV3_VSLOT(civ3::engine::sound_set_volume), // 0x40
	CIV3_VSLOT(civ3::engine::sound_set_pan), // 0x44
	CIV3_VSLOT(civ3::engine::sound_set_loop), // 0x48
	CIV3_VSLOT(civ3::engine::sound_set_start_delay), // 0x4c
	CIV3_VSLOT(civ3::engine::sound_set_type), // 0x50
	CIV3_VSLOT(civ3::engine::sound_set_fade_up_time), // 0x54
	CIV3_VSLOT(civ3::engine::sound_loop), // 0x58
	CIV3_VSLOT(civ3::engine::sound_proxy_is_playing), // 0x5c
	CIV3_VSLOT(civ3::engine::sound_loaded), // 0x60
	CIV3_VSLOT(civ3::game::method_dword_at_0x4c), // 0x64
	CIV3_VSLOT(civ3::game::method_dword_at_0x48), // 0x68
	CIV3_VPURE(), // 0x6c
	CIV3_VPURE(), // 0x70
	CIV3_VDROPPED(0x005fa580u, "unused_exe_sound"), // 0x74
	CIV3_VSLOT(civ3::engine::sound_type), // 0x78
	CIV3_VSLOT(civ3::engine::sound_mark_live), // 0x7c
	CIV3_VSLOT(civ3::engine::sound_unlink) // 0x80
);

// 0x00670ca8 (61 slots)
CIV3_VTABLE_DEF(sound_wave_vtable,
	CIV3_VSLOT(civ3::engine::sound_wave_delete), // 0x0
	CIV3_VSLOT(civ3::engine::sound_set_fade_time), // 0x4
	CIV3_VDROPPED(0x005fa1c0u, "unused_exe_sound"), // 0x8
	CIV3_VDROPPED(0x005fa2e0u, "unused_exe_sound"), // 0xc
	CIV3_VSLOT(civ3::engine::sound_wave_load), // 0x10
	CIV3_VSLOT(civ3::engine::sound_wave_unload), // 0x14
	CIV3_VDROPPED(0x005fa350u, "unused_exe_sound"), // 0x18
	CIV3_VSLOT(civ3::engine::sound_play), // 0x1c
	CIV3_VSLOT(civ3::engine::sound_proxy_stop), // 0x20
	CIV3_VSLOT(civ3::engine::sound_fade_out), // 0x24
	CIV3_VSLOT(civ3::engine::sound_start_fade), // 0x28
	CIV3_VSLOT(civ3::engine::sound_fade_in), // 0x2c
	CIV3_VDROPPED(0x005fa520u, "unused_exe_sound"), // 0x30
	CIV3_VSLOT(civ3::engine::sound_fade_parameters), // 0x34
	CIV3_VDROPPED(0x005fa3a0u, "unused_exe_sound"), // 0x38
	CIV3_VDROPPED(0x005fae00u, "unused_exe_sound"), // 0x3c
	CIV3_VSLOT(civ3::engine::sound_stream_set_volume), // 0x40
	CIV3_VSLOT(civ3::engine::sound_set_pan), // 0x44
	CIV3_VSLOT(civ3::engine::sound_set_loop), // 0x48
	CIV3_VSLOT(civ3::engine::sound_set_start_delay), // 0x4c
	CIV3_VSLOT(civ3::engine::sound_set_type), // 0x50
	CIV3_VSLOT(civ3::engine::sound_set_fade_up_time), // 0x54
	CIV3_VSLOT(civ3::engine::sound_loop), // 0x58
	CIV3_VSLOT(civ3::engine::sound_is_playing), // 0x5c
	CIV3_VSLOT(civ3::engine::sound_proxy_is_loaded), // 0x60
	CIV3_VSLOT(civ3::game::method_dword_at_0x4c), // 0x64
	CIV3_VSLOT(civ3::game::method_dword_at_0x48), // 0x68
	CIV3_VSLOT(civ3::engine::sound_set_flags), // 0x6c
	CIV3_VSLOT(civ3::engine::sound_flags), // 0x70
	CIV3_VDROPPED(0x005fa580u, "unused_exe_sound"), // 0x74
	CIV3_VSLOT(civ3::engine::sound_type), // 0x78
	CIV3_VSLOT(civ3::engine::sound_mark_live), // 0x7c
	CIV3_VSLOT(civ3::engine::sound_unlink), // 0x80
	CIV3_VSLOT(civ3::engine::sound_wave_preload), // 0x84
	CIV3_VSLOT(civ3::engine::sound_wave_configure), // 0x88
	CIV3_VSLOT(civ3::engine::sound_wave_deferred_load), // 0x8c
	CIV3_VSLOT(civ3::engine::sound_wave_open), // 0x90
	CIV3_VDROPPED(0x005fa780u, "unused_exe_sound"), // 0x94
	CIV3_VDROPPED(0x005fa6c0u, "unused_exe_sound"), // 0x98
	CIV3_VSLOT(civ3::engine::sound_set_pitch), // 0x9c
	CIV3_VDROPPED(0x005fa2e0u, "unused_exe_sound"), // 0xa0
	CIV3_VDROPPED(0x005fae90u, "unused_exe_sound"), // 0xa4
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xa8
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xac
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xb0
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xb4
	CIV3_VDROPPED(0x005fadc0u, "unused_exe_sound"), // 0xb8
	CIV3_VDROPPED(0x005fade0u, "unused_exe_sound"), // 0xbc
	CIV3_VDROPPED(0x005fae10u, "unused_exe_sound"), // 0xc0
	CIV3_VDROPPED(0x005fae30u, "unused_exe_sound"), // 0xc4
	CIV3_VSLOT(civ3::engine::sound_length), // 0xc8
	CIV3_VDROPPED(0x005fa8a0u, "unused_exe_sound"), // 0xcc
	CIV3_VDROPPED(0x005fa7a0u, "unused_exe_sound"), // 0xd0
	CIV3_VDROPPED(0x005fa7c0u, "unused_exe_sound"), // 0xd4
	CIV3_VDROPPED(0x005faeb0u, "unused_exe_sound"), // 0xd8
	CIV3_VDROPPED(0x005faee0u, "unused_exe_sound"), // 0xdc
	CIV3_VDROPPED(0x005faf00u, "unused_exe_sound"), // 0xe0
	CIV3_VDROPPED(0x005faf20u, "unused_exe_sound"), // 0xe4
	CIV3_VDROPPED(0x005faf40u, "unused_exe_sound"), // 0xe8
	CIV3_VSLOT(civ3::engine::sound_set_frequency), // 0xec
	CIV3_VDROPPED(0x005fa970u, "unused_exe_sound") // 0xf0
);

// 0x00670da0 (61 slots)
CIV3_VTABLE_DEF(sound_playlist_proxy_vtable,
	CIV3_VDROPPED(0x005faf90u, "unused_exe_sound"), // 0x0
	CIV3_VSLOT(civ3::engine::sound_set_fade_time), // 0x4
	CIV3_VDROPPED(0x005fa1c0u, "unused_exe_sound"), // 0x8
	CIV3_VDROPPED(0x005fa2e0u, "unused_exe_sound"), // 0xc
	CIV3_VSLOT(civ3::engine::sound_wave_load), // 0x10
	CIV3_VSLOT(civ3::engine::sound_wave_unload), // 0x14
	CIV3_VDROPPED(0x005fa350u, "unused_exe_sound"), // 0x18
	CIV3_VSLOT(civ3::engine::sound_play), // 0x1c
	CIV3_VSLOT(civ3::engine::sound_proxy_stop), // 0x20
	CIV3_VSLOT(civ3::engine::sound_fade_out), // 0x24
	CIV3_VSLOT(civ3::engine::sound_start_fade), // 0x28
	CIV3_VSLOT(civ3::engine::sound_fade_in), // 0x2c
	CIV3_VDROPPED(0x005fa520u, "unused_exe_sound"), // 0x30
	CIV3_VSLOT(civ3::engine::sound_fade_parameters), // 0x34
	CIV3_VDROPPED(0x005fa3a0u, "unused_exe_sound"), // 0x38
	CIV3_VDROPPED(0x005fae00u, "unused_exe_sound"), // 0x3c
	CIV3_VSLOT(civ3::engine::sound_stream_set_volume), // 0x40
	CIV3_VSLOT(civ3::engine::sound_set_pan), // 0x44
	CIV3_VSLOT(civ3::engine::sound_set_loop), // 0x48
	CIV3_VSLOT(civ3::engine::sound_set_start_delay), // 0x4c
	CIV3_VSLOT(civ3::engine::sound_set_type), // 0x50
	CIV3_VSLOT(civ3::engine::sound_set_fade_up_time), // 0x54
	CIV3_VSLOT(civ3::engine::sound_loop), // 0x58
	CIV3_VSLOT(civ3::engine::sound_is_playing), // 0x5c
	CIV3_VSLOT(civ3::engine::sound_proxy_is_loaded), // 0x60
	CIV3_VSLOT(civ3::game::method_dword_at_0x4c), // 0x64
	CIV3_VSLOT(civ3::game::method_dword_at_0x48), // 0x68
	CIV3_VSLOT(civ3::engine::sound_set_flags), // 0x6c
	CIV3_VSLOT(civ3::engine::sound_flags), // 0x70
	CIV3_VDROPPED(0x005fa580u, "unused_exe_sound"), // 0x74
	CIV3_VSLOT(civ3::engine::sound_type), // 0x78
	CIV3_VSLOT(civ3::engine::sound_mark_live), // 0x7c
	CIV3_VSLOT(civ3::engine::sound_unlink), // 0x80
	CIV3_VSLOT(civ3::engine::sound_wave_preload), // 0x84
	CIV3_VSLOT(civ3::engine::sound_wave_configure), // 0x88
	CIV3_VSLOT(civ3::engine::sound_wave_deferred_load), // 0x8c
	CIV3_VSLOT(civ3::engine::sound_wave_open), // 0x90
	CIV3_VDROPPED(0x005fa780u, "unused_exe_sound"), // 0x94
	CIV3_VDROPPED(0x005fa6c0u, "unused_exe_sound"), // 0x98
	CIV3_VSLOT(civ3::engine::sound_set_pitch), // 0x9c
	CIV3_VDROPPED(0x005fa2e0u, "unused_exe_sound"), // 0xa0
	CIV3_VDROPPED(0x005fae90u, "unused_exe_sound"), // 0xa4
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xa8
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xac
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xb0
	CIV3_VDROPPED(0x005faea0u, "unused_exe_sound"), // 0xb4
	CIV3_VDROPPED(0x005fadc0u, "unused_exe_sound"), // 0xb8
	CIV3_VDROPPED(0x005fade0u, "unused_exe_sound"), // 0xbc
	CIV3_VDROPPED(0x005fae10u, "unused_exe_sound"), // 0xc0
	CIV3_VDROPPED(0x005fae30u, "unused_exe_sound"), // 0xc4
	CIV3_VSLOT(civ3::engine::sound_length), // 0xc8
	CIV3_VDROPPED(0x005fa8a0u, "unused_exe_sound"), // 0xcc
	CIV3_VDROPPED(0x005fa7a0u, "unused_exe_sound"), // 0xd0
	CIV3_VDROPPED(0x005fa7c0u, "unused_exe_sound"), // 0xd4
	CIV3_VDROPPED(0x005faeb0u, "unused_exe_sound"), // 0xd8
	CIV3_VDROPPED(0x005faee0u, "unused_exe_sound"), // 0xdc
	CIV3_VDROPPED(0x005faf00u, "unused_exe_sound"), // 0xe0
	CIV3_VDROPPED(0x005faf20u, "unused_exe_sound"), // 0xe4
	CIV3_VDROPPED(0x005faf40u, "unused_exe_sound"), // 0xe8
	CIV3_VSLOT(civ3::engine::sound_set_frequency), // 0xec
	CIV3_VDROPPED(0x005fa970u, "unused_exe_sound") // 0xf0
);

// 0x00670e98 (78 slots)
CIV3_VTABLE_DEF(sound_stream_vtable,
	CIV3_VSLOT(civ3::engine::sound_stream_delete), // 0x0
	CIV3_VSLOT(civ3::engine::sound_set_fade_time), // 0x4
	CIV3_VDROPPED(0x005fa1c0u, "unused_exe_sound"), // 0x8
	CIV3_VDROPPED(0x005fa2e0u, "unused_exe_sound"), // 0xc
	CIV3_VDROPPED(0x005fb740u, "unused_exe_sound"), // 0x10
	CIV3_VSLOT(civ3::engine::sound_stream_unload), // 0x14
	CIV3_VDROPPED(0x005fa350u, "unused_exe_sound"), // 0x18
	CIV3_VSLOT(civ3::engine::sound_stream_play), // 0x1c
	CIV3_VSLOT(civ3::engine::sound_proxy_stop), // 0x20
	CIV3_VSLOT(civ3::engine::sound_fade_out), // 0x24
	CIV3_VSLOT(civ3::engine::sound_start_fade), // 0x28
	CIV3_VSLOT(civ3::engine::sound_fade_in), // 0x2c
	CIV3_VDROPPED(0x005fa520u, "unused_exe_sound"), // 0x30
	CIV3_VSLOT(civ3::engine::sound_fade_parameters), // 0x34
	CIV3_VDROPPED(0x005fa3a0u, "unused_exe_sound"), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x3c
	CIV3_VSLOT(civ3::engine::sound_stream_set_volume), // 0x40
	CIV3_VSLOT(civ3::engine::sound_set_pan), // 0x44
	CIV3_VSLOT(civ3::engine::sound_set_loop), // 0x48
	CIV3_VSLOT(civ3::engine::sound_set_start_delay), // 0x4c
	CIV3_VSLOT(civ3::engine::sound_set_type), // 0x50
	CIV3_VSLOT(civ3::engine::sound_set_fade_up_time), // 0x54
	CIV3_VSLOT(civ3::engine::sound_loop), // 0x58
	CIV3_VSLOT(civ3::engine::sound_proxy_is_playing), // 0x5c
	CIV3_VSLOT(civ3::engine::sound_loaded), // 0x60
	CIV3_VSLOT(civ3::game::method_dword_at_0x4c), // 0x64
	CIV3_VSLOT(civ3::game::method_dword_at_0x48), // 0x68
	CIV3_VDROPPED(0x005fb170u, "unused_exe_sound"), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x70
	CIV3_VDROPPED(0x005fa580u, "unused_exe_sound"), // 0x74
	CIV3_VSLOT(civ3::engine::sound_type), // 0x78
	CIV3_VSLOT(civ3::engine::sound_mark_live), // 0x7c
	CIV3_VSLOT(civ3::engine::sound_unlink), // 0x80
	CIV3_VDROPPED(0x005fb720u, "unused_exe_sound"), // 0x84
	CIV3_VDROPPED(0x005fb460u, "unused_exe_sound"), // 0x88
	CIV3_VDROPPED(0x005fb480u, "unused_exe_sound"), // 0x8c
	CIV3_VDROPPED(0x005fb4c0u, "unused_exe_sound"), // 0x90
	CIV3_VDROPPED(0x005fb4a0u, "unused_exe_sound"), // 0x94
	CIV3_VDROPPED(0x005fa6c0u, "unused_exe_sound"), // 0x98
	CIV3_VDROPPED(0x005fb5c0u, "unused_exe_sound"), // 0x9c
	CIV3_VDROPPED(0x005fb560u, "unused_exe_sound"), // 0xa0
	CIV3_VDROPPED(0x005fb580u, "unused_exe_sound"), // 0xa4
	CIV3_VDROPPED(0x005fb5a0u, "unused_exe_sound"), // 0xa8
	CIV3_VDROPPED(0x005fb920u, "unused_exe_sound"), // 0xac
	CIV3_VDROPPED(0x005fb940u, "unused_exe_sound"), // 0xb0
	CIV3_VDROPPED(0x005fb5e0u, "unused_exe_sound"), // 0xb4
	CIV3_VDROPPED(0x005fb420u, "unused_exe_sound"), // 0xb8
	CIV3_VDROPPED(0x005fb660u, "unused_exe_sound"), // 0xbc
	CIV3_VDROPPED(0x005fb7d0u, "unused_exe_sound"), // 0xc0
	CIV3_VDROPPED(0x005fb7a0u, "unused_exe_sound"), // 0xc4
	CIV3_VDROPPED(0x005fb880u, "unused_exe_sound"), // 0xc8
	CIV3_VDROPPED(0x005fb3c0u, "unused_exe_sound"), // 0xcc
	CIV3_VDROPPED(0x005fb3a0u, "unused_exe_sound"), // 0xd0
	CIV3_VDROPPED(0x005fb400u, "unused_exe_sound"), // 0xd4
	CIV3_VDROPPED(0x005fb9a0u, "unused_exe_sound"), // 0xd8
	CIV3_VDROPPED(0x005fb320u, "unused_exe_sound"), // 0xdc
	CIV3_VDROPPED(0x005fb340u, "unused_exe_sound"), // 0xe0
	CIV3_VDROPPED(0x005fb380u, "unused_exe_sound"), // 0xe4
	CIV3_VDROPPED(0x005fb360u, "unused_exe_sound"), // 0xe8
	CIV3_VDROPPED(0x005fb4e0u, "unused_exe_sound"), // 0xec
	CIV3_VDROPPED(0x005fb520u, "unused_exe_sound"), // 0xf0
	CIV3_VDROPPED(0x005fb500u, "unused_exe_sound"), // 0xf4
	CIV3_VDROPPED(0x005fb540u, "unused_exe_sound"), // 0xf8
	CIV3_VDROPPED(0x005fb9c0u, "unused_exe_sound"), // 0xfc
	CIV3_VDROPPED(0x005fb600u, "unused_exe_sound"), // 0x100
	CIV3_VDROPPED(0x005fb620u, "unused_exe_sound"), // 0x104
	CIV3_VDROPPED(0x005fb640u, "unused_exe_sound"), // 0x108
	CIV3_VDROPPED(0x005fb3e0u, "unused_exe_sound"), // 0x10c
	CIV3_VDROPPED(0x005fb440u, "unused_exe_sound"), // 0x110
	CIV3_VDROPPED(0x005fb8e0u, "unused_exe_sound"), // 0x114
	CIV3_VDROPPED(0x005fb900u, "unused_exe_sound"), // 0x118
	CIV3_VDROPPED(0x005fb8a0u, "unused_exe_sound"), // 0x11c
	CIV3_VDROPPED(0x005fb8c0u, "unused_exe_sound"), // 0x120
	CIV3_VDROPPED(0x005fb980u, "unused_exe_sound"), // 0x124
	CIV3_VDROPPED(0x005fb960u, "unused_exe_sound"), // 0x128
	CIV3_VDROPPED(0x005fb9e0u, "unused_exe_sound"), // 0x12c
	CIV3_VSLOT(civ3::engine::sound_stream_set_external_position), // 0x130
	CIV3_VDROPPED(0x005fb300u, "unused_exe_sound") // 0x134
);

// 0x00670fd0 (3 slots)
CIV3_VTABLE_DEF(sound_base_vtable,
	CIV3_VSLOT(civ3::engine::sound_base_delete), // 0x0
	CIV3_VDROPPED(0x005fa1c0u, "unused_exe_sound"), // 0x4
	CIV3_VDROPPED(0x005fa1c0u, "unused_exe_sound") // 0x8
);

// 0x00670fe0 (78 slots)
CIV3_VTABLE_DEF(sound_amb_vtable,
	CIV3_VSLOT(civ3::engine::sound_amb_delete), // 0x0
	CIV3_VSLOT(civ3::engine::sound_set_fade_time), // 0x4
	CIV3_VDROPPED(0x005fa1c0u, "unused_exe_sound"), // 0x8
	CIV3_VDROPPED(0x005fa2e0u, "unused_exe_sound"), // 0xc
	CIV3_VSLOT(civ3::engine::sound_amb_load), // 0x10
	CIV3_VSLOT(civ3::engine::sound_amb_release), // 0x14
	CIV3_VDROPPED(0x005fa350u, "unused_exe_sound"), // 0x18
	CIV3_VSLOT(civ3::engine::sound_stream_play), // 0x1c
	CIV3_VSLOT(civ3::engine::sound_proxy_stop), // 0x20
	CIV3_VSLOT(civ3::engine::sound_fade_out), // 0x24
	CIV3_VSLOT(civ3::engine::sound_start_fade), // 0x28
	CIV3_VSLOT(civ3::engine::sound_fade_in), // 0x2c
	CIV3_VDROPPED(0x005fa520u, "unused_exe_sound"), // 0x30
	CIV3_VSLOT(civ3::engine::sound_fade_parameters), // 0x34
	CIV3_VDROPPED(0x005fa3a0u, "unused_exe_sound"), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x3c
	CIV3_VSLOT(civ3::engine::sound_stream_set_volume), // 0x40
	CIV3_VSLOT(civ3::engine::sound_set_pan), // 0x44
	CIV3_VSLOT(civ3::engine::sound_set_loop), // 0x48
	CIV3_VSLOT(civ3::engine::sound_set_start_delay), // 0x4c
	CIV3_VSLOT(civ3::engine::sound_set_type), // 0x50
	CIV3_VSLOT(civ3::engine::sound_set_fade_up_time), // 0x54
	CIV3_VSLOT(civ3::engine::sound_loop), // 0x58
	CIV3_VSLOT(civ3::engine::sound_proxy_is_playing), // 0x5c
	CIV3_VSLOT(civ3::engine::sound_loaded), // 0x60
	CIV3_VSLOT(civ3::game::method_dword_at_0x4c), // 0x64
	CIV3_VSLOT(civ3::game::method_dword_at_0x48), // 0x68
	CIV3_VDROPPED(0x005fb170u, "unused_exe_sound"), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x70
	CIV3_VDROPPED(0x005fa580u, "unused_exe_sound"), // 0x74
	CIV3_VSLOT(civ3::engine::sound_type), // 0x78
	CIV3_VSLOT(civ3::engine::sound_mark_live), // 0x7c
	CIV3_VSLOT(civ3::engine::sound_unlink), // 0x80
	CIV3_VDROPPED(0x005fb720u, "unused_exe_sound"), // 0x84
	CIV3_VDROPPED(0x005fb460u, "unused_exe_sound"), // 0x88
	CIV3_VDROPPED(0x005fb480u, "unused_exe_sound"), // 0x8c
	CIV3_VDROPPED(0x005fb4c0u, "unused_exe_sound"), // 0x90
	CIV3_VDROPPED(0x005fb4a0u, "unused_exe_sound"), // 0x94
	CIV3_VDROPPED(0x005fa6c0u, "unused_exe_sound"), // 0x98
	CIV3_VDROPPED(0x005fb5c0u, "unused_exe_sound"), // 0x9c
	CIV3_VDROPPED(0x005fb560u, "unused_exe_sound"), // 0xa0
	CIV3_VDROPPED(0x005fb580u, "unused_exe_sound"), // 0xa4
	CIV3_VDROPPED(0x005fb5a0u, "unused_exe_sound"), // 0xa8
	CIV3_VDROPPED(0x005fb920u, "unused_exe_sound"), // 0xac
	CIV3_VDROPPED(0x005fb940u, "unused_exe_sound"), // 0xb0
	CIV3_VDROPPED(0x005fb5e0u, "unused_exe_sound"), // 0xb4
	CIV3_VDROPPED(0x005fb420u, "unused_exe_sound"), // 0xb8
	CIV3_VDROPPED(0x005fb660u, "unused_exe_sound"), // 0xbc
	CIV3_VDROPPED(0x005fb7d0u, "unused_exe_sound"), // 0xc0
	CIV3_VSLOT(civ3::engine::sound_amb_open), // 0xc4
	CIV3_VDROPPED(0x005fb880u, "unused_exe_sound"), // 0xc8
	CIV3_VDROPPED(0x005fb3c0u, "unused_exe_sound"), // 0xcc
	CIV3_VDROPPED(0x005fb3a0u, "unused_exe_sound"), // 0xd0
	CIV3_VDROPPED(0x005fb400u, "unused_exe_sound"), // 0xd4
	CIV3_VDROPPED(0x005fb9a0u, "unused_exe_sound"), // 0xd8
	CIV3_VDROPPED(0x005fb320u, "unused_exe_sound"), // 0xdc
	CIV3_VDROPPED(0x005fb340u, "unused_exe_sound"), // 0xe0
	CIV3_VDROPPED(0x005fb380u, "unused_exe_sound"), // 0xe4
	CIV3_VDROPPED(0x005fb360u, "unused_exe_sound"), // 0xe8
	CIV3_VDROPPED(0x005fb4e0u, "unused_exe_sound"), // 0xec
	CIV3_VDROPPED(0x005fb520u, "unused_exe_sound"), // 0xf0
	CIV3_VDROPPED(0x005fb500u, "unused_exe_sound"), // 0xf4
	CIV3_VDROPPED(0x005fb540u, "unused_exe_sound"), // 0xf8
	CIV3_VDROPPED(0x005fb9c0u, "unused_exe_sound"), // 0xfc
	CIV3_VDROPPED(0x005fb600u, "unused_exe_sound"), // 0x100
	CIV3_VDROPPED(0x005fb620u, "unused_exe_sound"), // 0x104
	CIV3_VDROPPED(0x005fb640u, "unused_exe_sound"), // 0x108
	CIV3_VDROPPED(0x005fb3e0u, "unused_exe_sound"), // 0x10c
	CIV3_VDROPPED(0x005fb440u, "unused_exe_sound"), // 0x110
	CIV3_VDROPPED(0x005fb8e0u, "unused_exe_sound"), // 0x114
	CIV3_VDROPPED(0x005fb900u, "unused_exe_sound"), // 0x118
	CIV3_VDROPPED(0x005fb8a0u, "unused_exe_sound"), // 0x11c
	CIV3_VDROPPED(0x005fb8c0u, "unused_exe_sound"), // 0x120
	CIV3_VDROPPED(0x005fb980u, "unused_exe_sound"), // 0x124
	CIV3_VDROPPED(0x005fb960u, "unused_exe_sound"), // 0x128
	CIV3_VDROPPED(0x005fb9e0u, "unused_exe_sound"), // 0x12c
	CIV3_VSLOT(civ3::engine::sound_stream_set_external_position), // 0x130
	CIV3_VDROPPED(0x005fb300u, "unused_exe_sound") // 0x134
);

// 0x006711b4 (1 slot)
CIV3_VTABLE_DEF(palette_list_virtual_vtable, CIV3_VSLOT(civ3::engine::palette_list_delete));

// 0x006711b8 (2 slots)
CIV3_VTABLE_DEF(palette_list_vtable,
	CIV3_VSLOT(civ3::engine::palette_list_fill_item), // 0x0
	CIV3_VSLOT(civ3::engine::palette_list_free_item) // 0x4
);

// 0x006711c8 (1 slot)
CIV3_VTABLE_DEF(palette_vtable, CIV3_VSLOT(civ3::engine::palette_make));

// 0x006711d0 (5 slots)
CIV3_VTABLE_DEF(surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::engine::surface_delete), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero) // 0x10
);

// 0x006711e4 (3 slots)
CIV3_VTABLE_DEF(surface_base_vtable,
	CIV3_VPURE(), // 0x0
	CIV3_VPURE(), // 0x4
	CIV3_VPURE() // 0x8
);

// 0x00671200 (5 slots)
CIV3_VTABLE_DEF(form_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::engine::form_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00671218 (92 slots)
CIV3_VTABLE_DEF(form_vtable,
	CIV3_VSLOT(civ3::engine::form_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0067138c (14 slots)
CIV3_VTABLE_DEF(window_jgl_hook_vtable,
	CIV3_VSLOT(civ3::engine::engine_sink_size), // 0x0
	CIV3_VSLOT(civ3::engine::engine_sink_paint), // 0x4
	CIV3_VSLOT(civ3::engine::engine_sink_hit_test), // 0x8
	CIV3_VSLOT(civ3::engine::engine_sink_key), // 0xc
	CIV3_VSLOT(civ3::engine::engine_sink_char), // 0x10
	CIV3_VSLOT(civ3::engine::engine_sink_mouse_move), // 0x14
	CIV3_VSLOT(civ3::engine::engine_sink_wheel), // 0x18
	CIV3_VSLOT(civ3::engine::engine_sink_left_down), // 0x1c
	CIV3_VSLOT(civ3::engine::engine_sink_left_up), // 0x20
	CIV3_VSLOT(civ3::engine::engine_sink_right_down), // 0x24
	CIV3_VSLOT(civ3::engine::engine_sink_right_up), // 0x28
	CIV3_VSLOT(civ3::engine::engine_sink_activate), // 0x2c
	CIV3_VSLOT(civ3::engine::engine_sink_timer), // 0x30
	CIV3_VSLOT(civ3::engine::engine_sink_network) // 0x34
);

// 0x006713c8 (88 slots)
CIV3_VTABLE_DEF(window_vtable,
	CIV3_VSLOT(civ3::engine::window_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize_base), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x120
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x124
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::window_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::window_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::window_draw_background), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up) // 0x15c
);

// 0x00671528 (1 slot)
CIV3_VTABLE_DEF(control_list_vtable, CIV3_VSLOT(civ3::engine::control_list_delete));

// 0x0067152c (1 slot)
CIV3_VTABLE_DEF(window_hooks_vtable, CIV3_VSLOT(civ3::engine::window_hooks_delete));

// 0x00671538 (5 slots)
CIV3_VTABLE_DEF(control_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::control_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00671550 (93 slots)
CIV3_VTABLE_DEF(control_vtable,
	CIV3_VSLOT(civ3::ui::control_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::control_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::button_drag), // 0x6c
	CIV3_VSLOT(civ3::ui::button_forward_held), // 0x70
	CIV3_VSLOT(civ3::ui::button_click), // 0x74
	CIV3_VSLOT(civ3::ui::button_press), // 0x78
	CIV3_VSLOT(civ3::ui::button_release), // 0x7c
	CIV3_VSLOT(civ3::ui::button_show_tip_now), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::control_ignore), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_zero_argument), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::control_refresh1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::control_reset) // 0x170
);

// 0x006716d4 (3 slots)
CIV3_VTABLE_DEF(list_part_vtable,
	CIV3_VSLOT(civ3::ui::list_part_delete), // 0x0
	CIV3_VPURE(), // 0x4
	CIV3_VPURE() // 0x8
);

// 0x006716e8 (1 slot)
CIV3_VTABLE_DEF(text_index_vtable, CIV3_VSLOT(civ3::engine::text_index_delete));

// 0x006716f0 (1 slot)
CIV3_VTABLE_DEF(region_entry_vtable, CIV3_VSLOT(civ3::ui::region_entry_delete));

// 0x006716f4 (1 slot)
CIV3_VTABLE_DEF(region_map_vtable, CIV3_VSLOT(civ3::ui::table_delete));

// 0x006716fc (1 slot)
CIV3_VTABLE_DEF(string_pool_vtable, CIV3_VSLOT(civ3::engine::string_pool_delete));

// 0x00671710 (3 slots)
CIV3_VTABLE_DEF(choice_grid_part_vtable,
	CIV3_VDROPPED(0x00615cb0u, "grid_complete"), // 0x0
	CIV3_VSLOT(civ3::ui::choice_grid_attach_thunk), // 0x4
	CIV3_VSLOT(civ3::ui::choice_grid_part_paint) // 0x8
);

// 0x0067171c (5 slots)
CIV3_VTABLE_DEF(choice_grid_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VDROPPED(0x00615c90u, "grid_complete"), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00671730 (92 slots)
CIV3_VTABLE_DEF(choice_grid_form_vtable,
	CIV3_VDROPPED(0x00615b80u, "grid_complete"), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::choice_grid_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::choice_grid_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::choice_grid_slot_6c), // 0x70
	CIV3_VSLOT(civ3::ui::choice_grid_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::choice_grid_slot_78), // 0x78
	CIV3_VSLOT(civ3::ui::choice_grid_slot_7c), // 0x7c
	CIV3_VSLOT(civ3::ui::choice_grid_slot_80), // 0x80
	CIV3_VSLOT(civ3::ui::choice_grid_slot_84), // 0x84
	CIV3_VSLOT(civ3::ui::choice_grid_slot_88), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::choice_grid_slot_90), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::choice_grid_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::choice_grid_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::choice_grid_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x006718a0 (1 slot)
CIV3_VTABLE_DEF(choice_grid_names_vbase_vtable, CIV3_VSLOT(civ3::ui::choice_grid_names_delete));

// 0x006718a4 (2 slots)
CIV3_VTABLE_DEF(choice_grid_names_vtable,
	CIV3_VSLOT(civ3::engine::text_list_fill_item), // 0x0
	CIV3_VSLOT(civ3::engine::text_list_free_item) // 0x4
);

// 0x006718c4 (3 slots)
CIV3_VTABLE_DEF(list_box_part_vtable,
	CIV3_VSLOT(civ3::ui::list_box_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::list_box_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::list_box_part_paint) // 0x8
);

// 0x006718d0 (5 slots)
CIV3_VTABLE_DEF(list_box_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::list_box_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006718e8 (92 slots)
CIV3_VTABLE_DEF(list_box_form_vtable,
	CIV3_VSLOT(civ3::ui::list_box_delete_thunk), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT(civ3::ui::list_box_slot_18), // 0x18
	CIV3_VSLOT(civ3::ui::list_box_slot_1c), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::list_box_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::list_box_slot_64), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::list_box_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::list_box_slot_70), // 0x70
	CIV3_VSLOT(civ3::ui::list_box_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::list_box_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::list_box_slot_84), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::list_box_slot_90), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::list_box_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::list_box_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::list_box_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::list_box_slot_e8), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::list_box_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00671a58 (1 slot)
CIV3_VTABLE_DEF(list_box_vtable, CIV3_VSLOT(civ3::ui::list_box_draw_row));

// 0x00671aac (5 slots)
CIV3_VTABLE_DEF(context_menu_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::context_menu_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00671ac0 (92 slots)
CIV3_VTABLE_DEF(context_menu_vtable,
	CIV3_VSLOT(civ3::ui::context_menu_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_dismiss), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::context_menu_draw), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::context_menu_mouse_move), // 0x6c
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::context_menu_mouse_down), // 0x78
	CIV3_VSLOT(civ3::ui::context_menu_mouse_up), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::context_menu_right_down), // 0x84
	CIV3_VSLOT(civ3::ui::context_menu_right_up), // 0x88
	CIV3_VSLOT(civ3::ui::context_menu_key_down), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00671c4c (3 slots)
CIV3_VTABLE_DEF(check_box_part_vtable,
	CIV3_VSLOT(civ3::ui::check_box_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::check_box_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::check_box_part_paint) // 0x8
);

// 0x00671c58 (5 slots)
CIV3_VTABLE_DEF(check_box_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::check_box_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00671c70 (92 slots)
CIV3_VTABLE_DEF(check_box_vtable,
	CIV3_VSLOT(civ3::ui::check_box_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::check_box_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::check_box_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::check_box_slot_70), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::check_box_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::check_box_slot_90), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::check_box_slot_98), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::check_box_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00671df0 (3 slots)
CIV3_VTABLE_DEF(text_field_group_part_vtable,
	CIV3_VSLOT(civ3::engine::text_field_button_delete), // 0x0
	CIV3_VSLOT(civ3::engine::text_field_make_thunk), // 0x4
	CIV3_VSLOT(civ3::engine::text_field_button_paint_thunk) // 0x8
);

// 0x00671dfc (5 slots)
CIV3_VTABLE_DEF(text_field_group_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::engine::text_field_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00671e10 (92 slots)
CIV3_VTABLE_DEF(text_field_group_form_vtable,
	CIV3_VSLOT(civ3::engine::text_field_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::engine::text_field_paint_thunk), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::engine::text_field_set_focus_thunk), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::text_field_focus_next_thunk), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00671f94 (1 slot)
CIV3_VTABLE_DEF(timer_vtable, CIV3_VSLOT(civ3::engine::timer_delete));

// 0x00671f9c (3 slots)
CIV3_VTABLE_DEF(engine_picker_vtable,
	CIV3_VSLOT(civ3::ui::picker_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x8
);

// 0x00671fa8 (3 slots)
CIV3_VTABLE_DEF(drop_list_part_vtable,
	CIV3_VSLOT(civ3::ui::drop_list_part_delete), // 0x0
	CIV3_VSLOT(civ3::ui::drop_list_part_attach), // 0x4
	CIV3_VSLOT(civ3::ui::drop_list_part_paint) // 0x8
);

// 0x00671fb4 (5 slots)
CIV3_VTABLE_DEF(drop_list_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::drop_list_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00671fc8 (92 slots)
CIV3_VTABLE_DEF(drop_list_form_vtable,
	CIV3_VSLOT(civ3::ui::drop_list_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT(civ3::ui::drop_list_slot_18), // 0x18
	CIV3_VSLOT(civ3::ui::drop_list_slot_1c), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::drop_list_slot_58), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT(civ3::ui::drop_list_slot_64), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::drop_list_slot_6c), // 0x6c
	CIV3_VSLOT(civ3::ui::drop_list_slot_70), // 0x70
	CIV3_VSLOT(civ3::ui::drop_list_slot_74), // 0x74
	CIV3_VSLOT(civ3::ui::drop_list_slot_78), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT(civ3::ui::drop_list_slot_84), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT(civ3::ui::drop_list_slot_90), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT(civ3::ui::drop_list_slot_98), // 0x98
	CIV3_VSLOT(civ3::ui::drop_list_slot_9c), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::drop_list_slot_e4), // 0xe4
	CIV3_VSLOT(civ3::ui::drop_list_slot_e8), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT(civ3::ui::drop_list_slot_f0), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x00672138 (1 slot)
CIV3_VTABLE_DEF(drop_list_vtable, CIV3_VSLOT(civ3::ui::list_box_draw_row));

// 0x00672148 (5 slots)
CIV3_VTABLE_DEF(picker_popup_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::picker_popup_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00672160 (108 slots)
CIV3_VTABLE_DEF(picker_popup_vtable,
	CIV3_VSLOT(civ3::ui::picker_popup_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::ui::popup_draw_text), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x6c
	CIV3_VSLOT(civ3::ui::engine_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::picker_popup_chosen), // 0x74
	CIV3_VSLOT(civ3::ui::popup_click_region), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::popup_movable2), // 0x8c
	CIV3_VSLOT(civ3::ui::popup_take_answer), // 0x90
	CIV3_VSLOT(civ3::ui::popup_movable1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::popup_answer), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT(civ3::ui::popup_none_shown), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::ui::popup_draw_picture), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::ui::popup_hit_test), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface), // 0x16c
	CIV3_VSLOT(civ3::ui::popup_read_script), // 0x170
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x174
	CIV3_VSLOT(civ3::ui::popup_set_choices_radio_sprites), // 0x178
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e0), // 0x17c
	CIV3_VSLOT(civ3::ui::popup_set_choices_word_14e4), // 0x180
	CIV3_VSLOT(civ3::ui::popup_prepare), // 0x184
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x188
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x18c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x190
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x194
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x198
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x19c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x1a0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x1a4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x1a8
	CIV3_VSLOT(civ3::ui::popup_slot_1ac) // 0x1ac
);

// 0x00672310 (5 slots)
CIV3_VTABLE_DEF(picker_field_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::picker_field_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00672328 (92 slots)
CIV3_VTABLE_DEF(picker_field_vtable,
	CIV3_VSLOT(civ3::ui::picker_field_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::ui::picker_field_mouse_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::picker_field_press), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT(civ3::ui::picker_field_toggle), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x006724ac (1 slot)
CIV3_VTABLE_DEF(mapped_file_vtable, CIV3_VSLOT(civ3::engine::mapped_file_delete));

// 0x006724b4 (1 slot)
CIV3_VTABLE_DEF(line_renderer_vtable, CIV3_VSLOT(civ3::engine::opengl_delete));

// 0x006724c4 (1 slot)
CIV3_VTABLE_DEF(movie_player_vtable, CIV3_VSLOT(civ3::engine::movie_player_delete));

// 0x006724e0 (5 slots)
CIV3_VTABLE_DEF(progress_window_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::engine::progress_window_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x006724f8 (92 slots)
CIV3_VTABLE_DEF(progress_window_vtable,
	CIV3_VSLOT(civ3::engine::progress_window_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VSLOT(civ3::engine::progress_window_paint), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::progress_window_draw_frame), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// 0x0067268c (1 slot)
CIV3_VTABLE_DEF(file_dialog_vtable, CIV3_VSLOT(civ3::file_dialog::destroy));

// 0x0067276c (5 slots)
CIV3_VTABLE_DEF(debug_window_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::engine::debug_window_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00672780 (92 slots)
CIV3_VTABLE_DEF(debug_window_vtable,
	CIV3_VSLOT(civ3::engine::debug_window_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::window_close), // 0x8
	CIV3_VSLOT(civ3::engine::window_resize), // 0xc
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x14
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x18
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x1c
	CIV3_VSLOT_NO_THIS(civ3::engine::engine_method_zero), // 0x20
	CIV3_VSLOT_NO_THIS(civ3::game::method_first_argument), // 0x24
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x28
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_4), // 0x2c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x30
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x34
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x38
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x3c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x40
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x44
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x48
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x4c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_3), // 0x50
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x54
	CIV3_VDROPPED(0x006337d0u, "unused_debug_window"), // 0x58
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x5c
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0x60
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0x64
	CIV3_VSLOT(civ3::engine::window_route_move), // 0x68
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_2), // 0x8c
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x90
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0x94
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x98
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x9c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xa8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xac
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xb8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xbc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xc4
	CIV3_VSLOT_NO_THIS(civ3::game::method_zero_1), // 0xc8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xcc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xec
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0xf0
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf4
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xf8
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct), // 0xfc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x100
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x104
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x108
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x10c
	CIV3_VSLOT(civ3::engine::window_run_modal), // 0x110
	CIV3_VSLOT(civ3::ui::window_end_modal), // 0x114
	CIV3_VSLOT_NO_THIS(civ3::game::method_one), // 0x118
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x11c
	CIV3_VSLOT(civ3::game::method_this), // 0x120
	CIV3_VSLOT(civ3::ui::window_refresh), // 0x124
	CIV3_VSLOT(civ3::game::form_slot_present), // 0x128
	CIV3_VSLOT(civ3::engine::window_focus_next), // 0x12c
	CIV3_VSLOT(civ3::ui::window_focus), // 0x130
	CIV3_VSLOT(civ3::engine::form_draw_frame), // 0x134
	CIV3_VSLOT(civ3::engine::form_draw_frame_parts), // 0x138
	CIV3_VSLOT(civ3::engine::form_draw_to_screen), // 0x13c
	CIV3_VSLOT(civ3::engine::window_draw_frame_to_screen), // 0x140
	CIV3_VSLOT(civ3::engine::window_hit_frame), // 0x144
	CIV3_VSLOT(civ3::engine::window_route_key), // 0x148
	CIV3_VSLOT(civ3::engine::window_character), // 0x14c
	CIV3_VSLOT(civ3::engine::window_route_left_down), // 0x150
	CIV3_VSLOT(civ3::engine::window_route_left_up), // 0x154
	CIV3_VSLOT(civ3::engine::window_route_right_down), // 0x158
	CIV3_VSLOT(civ3::engine::window_route_right_up), // 0x15c
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x160
	CIV3_VSLOT_NO_THIS(civ3::game::method_one_2), // 0x164
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x168
	CIV3_VSLOT(civ3::engine::form_resize_surface) // 0x16c
);

// Vtable aliases (linker-folded tables sharing one address)
CIV3_VTABLE_ALIAS(palette_node_virtual_vtable, name_node_vtable);

// Virtual-base offset tables (vbtables)
CIV3_VBTABLE_DEF(name_list_base_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(offsetof(NameListLayout, name)) - static_cast<int32_t>(sizeof(vptr))); // 0x006653cc
CIV3_VBTABLE_DEF(name_item_vbtable, 0, static_cast<int32_t>(offsetof(NameItemLayout, base_vtable))); // 0x006653d8
CIV3_VBTABLE_DEF(name_node_vbtable, 0, static_cast<int32_t>(offsetof(NameNodeLayout, base_vtable))); // 0x006653e4
CIV3_VBTABLE_DEF(palette_item_vbtable, 0, static_cast<int32_t>(offsetof(PaletteListItemLayout, base))); // 0x00665418
CIV3_VBTABLE_DEF(picture_item_vbtable, 0, offsetof(PictureItemLayout, base)); // 0x00665430
CIV3_VBTABLE_DEF(improvements_list_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::part_at) - static_cast<int32_t>(sizeof(vptr))); // 0x00665bb4
CIV3_VBTABLE_DEF(queue_list_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::part_at) - static_cast<int32_t>(sizeof(vptr))); // 0x00665bc0
CIV3_VBTABLE_DEF(city_list_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::part_at) - static_cast<int32_t>(sizeof(vptr))); // 0x00665efc
CIV3_VBTABLE_DEF(tagged_list_box_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::part_at) - static_cast<int32_t>(sizeof(vptr))); // 0x0066674c
CIV3_VBTABLE_DEF(name_list_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(offsetof(NameListLayout, base_vtable)) - static_cast<int32_t>(sizeof(vptr))); // 0x0066b550
CIV3_VBTABLE_DEF(palette_list_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(offsetof(PaletteListLayout, arena_base)) - static_cast<int32_t>(offsetof(PaletteListLayout, vbtable))); // 0x006711c0
CIV3_VBTABLE_DEF(choice_grid_names_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(offsetof(NameListLayout, base_vtable)) - static_cast<int32_t>(sizeof(vptr))); // 0x006718ac
CIV3_VBTABLE_DEF(choice_grid_vbtable, 0, static_cast<int32_t>(ChoiceGrid::form_at), static_cast<int32_t>(ChoiceGrid::part_at)); // 0x006718b4
CIV3_VBTABLE_DEF(list_box_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(ListBox::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(ListBox::base_at) - static_cast<int32_t>(sizeof(vptr))); // 0x00671a5c
CIV3_VBTABLE_DEF(popup_choices_field_vbtable, 0, static_cast<int32_t>(PopupChoicesStorage::form_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, text_fields)), static_cast<int32_t>(PopupChoicesStorage::part_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, text_fields))); // 0x00671a6c
CIV3_VBTABLE_DEF(popup_choices_grid_vbtable, 0, static_cast<int32_t>(PopupChoicesStorage::form_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, grid)), static_cast<int32_t>(PopupChoicesStorage::part_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, grid))); // 0x00671a78
CIV3_VBTABLE_DEF(popup_choices_check_vbtable, 0, static_cast<int32_t>(PopupChoicesStorage::form_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, check)), static_cast<int32_t>(PopupChoicesStorage::part_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, check))); // 0x00671a84
CIV3_VBTABLE_DEF(popup_choices_radio_vbtable, 0, static_cast<int32_t>(PopupChoicesStorage::form_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, radio)), static_cast<int32_t>(PopupChoicesStorage::part_at) - static_cast<int32_t>(offsetof(PopupChoicesStorageLayout, radio))); // 0x00671a90
CIV3_VBTABLE_DEF(popup_choices_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(PopupChoicesStorage::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(PopupChoicesStorage::part_at) - static_cast<int32_t>(sizeof(vptr))); // 0x00671a9c
CIV3_VBTABLE_DEF(radio_list_vbtable, 0, static_cast<int32_t>(RadioList::form_at), static_cast<int32_t>(RadioList::base_at)); // 0x00671c3c
CIV3_VBTABLE_DEF(check_box_vbtable, 0, static_cast<int32_t>(CheckBox::form_at), static_cast<int32_t>(CheckBox::base_at)); // 0x00671de0
CIV3_VBTABLE_DEF(text_field_group_vbtable, 0, static_cast<int32_t>(TextFieldGroup::form_at), static_cast<int32_t>(TextFieldGroup::part_at)); // 0x00671f80
CIV3_VBTABLE_DEF(drop_list_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(DropList::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(DropList::base_at) - static_cast<int32_t>(sizeof(vptr))); // 0x0067213c

// Vbtable aliases
CIV3_VBTABLE_ALIAS(palette_node_vbtable, name_node_vbtable);

} // namespace civ3::vtables
