#include "civ3/guest/override.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/engine/ini_file.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/game/ai.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/tile.h"
#include "civ3/game/victory.h"
#include "civ3/game/new_game.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/score.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/regions.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/audio.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/game/path_finder.h"

namespace civ3::map_object { Continent item_delete(IdItem item, uint32_t flags); }

namespace civ3::vtables {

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

// 0x00666a7c (3 slots)
CIV3_VTABLE_DEF(out_of_range_vtable,
	CIV3_VDROPPED(0x00426150u, "range_error_members"), // 0x0
	CIV3_VDROPPED(0x00425fc0u, "range_error_members"), // 0x4
	CIV3_VDROPPED(0x004261c0u, "range_error_members") // 0x8
);

// 0x00666a9c (1 slot)
CIV3_VTABLE_DEF(ini_file_vtable, CIV3_VSLOT(civ3::ini_file::scalar_deleting_destructor));

// 0x00666ac0 (1 slot)
CIV3_VTABLE_DEF(triple_list_vtable, CIV3_VSLOT(civ3::game::triple_list_delete));

// 0x00666ac4 (1 slot)
CIV3_VTABLE_DEF(triple_node_vtable, CIV3_VSLOT(civ3::game::triple_node_delete));

// 0x00666b30 (1 slot)
CIV3_VTABLE_DEF(ring_vtable, CIV3_VSLOT(civ3::rings::delete_with));

// 0x00668dc0 (5 slots)
CIV3_VTABLE_DEF(campaign_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::game::campaign_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00668f68 (1 slot)
CIV3_VTABLE_DEF(citizen_art_vtable, CIV3_VSLOT(civ3::game::citizen_art_delete));

// 0x00668fa0 (1 slot)
CIV3_VTABLE_DEF(city_base_item_vtable, CIV3_VDROPPED(0x004c2330u, "city_base_item_delete"));

// 0x00669040 (1 slot)
CIV3_VTABLE_DEF(citizens_list_vtable, CIV3_VSLOT(civ3::game::citizens_list_delete));

// 0x00669070 (1 slot)
CIV3_VTABLE_DEF(citizen_item_vtable, CIV3_VSLOT(civ3::game::citizen_item_delete));

// 0x0066a650 (1 slot)
CIV3_VTABLE_DEF(rules_vtable, CIV3_VSLOT(civ3::game::biq_rules_scalar_deleting_destructor));

// 0x0066a668 (1 slot)
CIV3_VTABLE_DEF(landmass_list_vtable, CIV3_VSLOT(civ3::landmass_list::delete_with));

// 0x0066b870 (5 slots)
CIV3_VTABLE_DEF(victory_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::game::victory_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066c8f8 (1 slot)
CIV3_VTABLE_DEF(path_finder_vtable, CIV3_VSLOT(civ3::trade_net::path_finder_scalar_deleting_destructor));

// 0x0066c900 (1 slot)
CIV3_VTABLE_DEF(flavors_vtable, CIV3_VSLOT(civ3::biq::flavors::scalar_deleting_destructor));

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

// 0x0066caec (1 slot)
CIV3_VTABLE_DEF(tile_units_vtable, CIV3_VSLOT(civ3::game::tile_units_delete));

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

// 0x0066d360 (1 slot)
CIV3_VTABLE_DEF(high_score_list_vtable, CIV3_VSLOT(civ3::hall_of_fame::score_list_delete));

// 0x0066d364 (1 slot)
CIV3_VTABLE_DEF(high_score_vtable, CIV3_VSLOT(civ3::hall_of_fame::score_delete));

// 0x0066d4fc (1 slot)
CIV3_VTABLE_DEF(history_turn_vtable, CIV3_VSLOT(civ3::game::history_turn_delete));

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

// 0x0066dc70 (1 slot)
CIV3_VTABLE_DEF(city_item_vtable, CIV3_VSLOT(civ3::game::city_item_delete));

// 0x0066dce8 (1 slot)
CIV3_VTABLE_DEF(unit_item_vtable, CIV3_VSLOT(civ3::game::unit_item_delete));

// 0x0066e280 (1 slot)
CIV3_VTABLE_DEF(trade_net_vtable, CIV3_VSLOT(civ3::trade_net::scalar_deleting_destructor));

// 0x0066e614 (5 slots)
CIV3_VTABLE_DEF(preferences_surface_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::game::preferences_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066e798 (3 slots)
CIV3_VTABLE_DEF(preferences_picker_vtable,
	CIV3_VSLOT(civ3::game::preferences_speed_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::game::preferences_speed_picked) // 0x8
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

// 0x0066f8e0 (1 slot)
CIV3_VTABLE_DEF(deferred_deletions_vtable, CIV3_VSLOT(civ3::game::deferred_deletions_delete));

// 0x0066fad8 (1 slot)
CIV3_VTABLE_DEF(unit_base_item_vtable, CIV3_VSLOT(civ3::units::base_delete_from_item));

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

// 0x006702fc (1 slot)
CIV3_VTABLE_DEF(victory_location_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670314 (1 slot)
CIV3_VTABLE_DEF(colony_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x0067032c (1 slot)
CIV3_VTABLE_DEF(airfield_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670344 (1 slot)
CIV3_VTABLE_DEF(outpost_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x0067035c (1 slot)
CIV3_VTABLE_DEF(radar_tower_item_vtable, CIV3_VSLOT(civ3::map_object::item_delete));

// 0x00670508 (1 slot)
CIV3_VTABLE_DEF(continent_item_vtable, CIV3_VSLOT(civ3::map_object::continent_item_delete));

// 0x00670aac (1 slot)
CIV3_VTABLE_DEF(sound_member_vtable, CIV3_VDROPPED(0x005f9b00u, "unused_exe_sound"));

// 0x0067268c (1 slot)
CIV3_VTABLE_DEF(file_dialog_vtable, CIV3_VSLOT(civ3::file_dialog::destroy));

CIV3_VBTABLE_DEF(queue_list_vbtable, -static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::form_at) - static_cast<int32_t>(sizeof(vptr)), static_cast<int32_t>(TaggedListBox::part_at) - static_cast<int32_t>(sizeof(vptr))); // 0x00665bc0

} // namespace civ3::vtables
