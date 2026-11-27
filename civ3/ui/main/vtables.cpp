#include "civ3/guest/override.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/new_game.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/unit.h"
#include "civ3/net/session.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/popup.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/main_gui.h"
#include "civ3/ui/screen_statics.h"

namespace civ3::ui { CurrentUnitHolder current_unit_holder_delete(CurrentUnitHolder self, uint32_t flags); }

namespace civ3::vtables {

// 0x0066cae8 (1 slot)
CIV3_VTABLE_DEF(unit_id_list_vtable, CIV3_VSLOT(civ3::game::unit_list_delete));

// 0x0066f8fc (5 slots)
CIV3_VTABLE_DEF(tutorial_popup_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::tutorial::popup_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00666b2c (1 slot)
CIV3_VTABLE_DEF(unit_ids_vtable, CIV3_VSLOT(civ3::ui::unit_id_list_delete));

// 0x00666b34 (1 slot)
CIV3_VTABLE_DEF(unit_id_node_vtable, CIV3_VSLOT(civ3::ui::unit_id_node_delete));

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

// 0x0066c24c (1 slot)
CIV3_VTABLE_DEF(message_list_vtable, CIV3_VSLOT(civ3::ui::message_list_delete));

// 0x0066c250 (1 slot)
CIV3_VTABLE_DEF(message_node_vtable, CIV3_VSLOT(civ3::ui::message_node_delete));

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

// 0x0066f8e8 (5 slots)
CIV3_VTABLE_DEF(tutorial_vtable,
	CIV3_VSLOT(civ3::ui::tutorial_delete), // 0x0
	CIV3_VSLOT(civ3::engine::dataio_serialize), // 0x4
	CIV3_VSLOT(civ3::engine::dataio_write), // 0x8
	CIV3_VSLOT(civ3::engine::dataio_read), // 0xc
	CIV3_VSLOT(civ3::map_object::record_size) // 0x10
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

} // namespace civ3::vtables
