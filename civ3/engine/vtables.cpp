#include "civ3/guest/override.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/engine/files.h"
#include "civ3/engine/ini_file.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/text.h"
#include "civ3/engine/movies.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/ai.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/campaign_entries.h"
#include "civ3/game/dates.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/tile.h"
#include "civ3/game/victory.h"
#include "civ3/game/new_game.h"
#include "civ3/game/scenario_life.h"
#include "civ3/ui/scenario_list.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/screen_statics.h"

namespace civ3::engine { Arena* arena_delete(Arena* self, uint32_t flags); }

namespace civ3::vtables {

// 0x00665444 (2 slots)
CIV3_VTABLE_DEF(animation_vtable,
	CIV3_VSLOT(civ3::engine::animation_delete), // 0x0
	CIV3_VSLOT(civ3::engine::animation_update) // 0x4
);

// 0x0066544c (1 slot)
CIV3_VTABLE_DEF(sprite_vtable, CIV3_VSLOT(civ3::engine::sprite_vector_delete));

// 0x00665450 (1 slot)
CIV3_VTABLE_DEF(flc_player_vtable, CIV3_VSLOT(civ3::engine::flc_player_delete));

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

// 0x00666218 (1 slot)
CIV3_VTABLE_DEF(text_reader_vtable, CIV3_VSLOT(civ3::engine::text_reader_delete));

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

// 0x00668f48 (5 slots)
CIV3_VTABLE_DEF(dataio_vtable,
	CIV3_VSLOT(civ3::game::dataio_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VPURE() // 0x10
);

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

// 0x00669044 (5 slots)
CIV3_VTABLE_DEF(city_buildings_vtable,
	CIV3_VSLOT(civ3::game::city_buildings_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::game::city_buildings_write), // 0x8
	CIV3_VSLOT(civ3::game::city_buildings_read), // 0xc
	CIV3_VSLOT(civ3::game::city_buildings_record_size) // 0x10
);

// 0x00669074 (5 slots)
CIV3_VTABLE_DEF(citizen_vtable,
	CIV3_VSLOT(civ3::game::citizen_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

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

// 0x0066a654 (5 slots)
CIV3_VTABLE_DEF(scenario_base_vtable,
	CIV3_VSLOT(civ3::scenario::base_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::biq::write_bic_record), // 0x8
	CIV3_VSLOT(civ3::biq::read_bic_record), // 0xc
	CIV3_VSLOT(civ3::scenario::record_size) // 0x10
);

// 0x0066c3fc (1 slot)
CIV3_VTABLE_DEF(font_vtable, CIV3_VSLOT(civ3::engine::font_delete));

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

// 0x0066e268 (5 slots)
CIV3_VTABLE_DEF(palace_vtable,
	CIV3_VSLOT(civ3::game::dataio_only_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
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

// 0x0066fac4 (5 slots)
CIV3_VTABLE_DEF(unit_escorters_vtable,
	CIV3_VSLOT(civ3::units::escorters_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::units::escorters_write), // 0x8
	CIV3_VSLOT(civ3::units::escorters_read), // 0xc
	CIV3_VSLOT(civ3::units::escorters_record_size) // 0x10
);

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

// 0x0067010c (5 slots)
CIV3_VTABLE_DEF(map_io_vtable,
	CIV3_VSLOT(civ3::map::io_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::map::world_write), // 0x8
	CIV3_VSLOT(civ3::map::world_read), // 0xc
	CIV3_VSLOT(civ3::map::world_record_size) // 0x10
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

// 0x00670300 (5 slots)
CIV3_VTABLE_DEF(victory_location_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670318 (5 slots)
CIV3_VTABLE_DEF(colony_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670330 (5 slots)
CIV3_VTABLE_DEF(airfield_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670348 (5 slots)
CIV3_VTABLE_DEF(outpost_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

// 0x00670360 (5 slots)
CIV3_VTABLE_DEF(radar_tower_vtable,
	CIV3_VSLOT(civ3::map_object::scalar_deleting_destructor), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
);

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

// 0x006716e8 (1 slot)
CIV3_VTABLE_DEF(text_index_vtable, CIV3_VSLOT(civ3::engine::text_index_delete));

// 0x006716fc (1 slot)
CIV3_VTABLE_DEF(string_pool_vtable, CIV3_VSLOT(civ3::engine::string_pool_delete));

// 0x00671f94 (1 slot)
CIV3_VTABLE_DEF(timer_vtable, CIV3_VSLOT(civ3::engine::timer_delete));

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

// 0x0067276c (5 slots)
CIV3_VTABLE_DEF(debug_window_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::engine::debug_window_surface_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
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

} // namespace civ3::vtables
