#include "civ3/guest/override.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/ui/interface_statics.h"
#include "civ3/game/player.h"
#include "civ3/game/victory.h"
#include "civ3/ui/scenario_list.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/unit.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/game/audio.h"
#include "civ3/ui/preferences_screen.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/victory_status.h"

namespace civ3::vtables {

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

// 0x00668dc0 (5 slots)
CIV3_VTABLE_DEF(campaign_screen_part_vtable,
	CIV3_VSLOT(civ3::game::surface_slot_init), // 0x0
	CIV3_VSLOT(civ3::game::surface_slot_create), // 0x4
	CIV3_VSLOT(civ3::game::surface_slot_release), // 0x8
	CIV3_VSLOT(civ3::ui::campaign_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x00668f68 (1 slot)
CIV3_VTABLE_DEF(citizen_art_vtable, CIV3_VSLOT(civ3::ui::citizen_art_delete));

// 0x00668dd8 (92 slots)
CIV3_VTABLE_DEF(campaign_screen_vtable,
	CIV3_VSLOT(civ3::ui::campaign_screen_delete), // 0x0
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
	CIV3_VSLOT(civ3::ui::victory_screen_part_delete), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066b888 (92 slots)
CIV3_VTABLE_DEF(victory_screen_vtable,
	CIV3_VSLOT(civ3::ui::victory_screen_delete), // 0x0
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
	CIV3_VSLOT(civ3::ui::victory_screen_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x74
	CIV3_VSLOT(civ3::ui::victory_screen_click), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::victory_screen_key_down), // 0x8c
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
	CIV3_VSLOT(civ3::ui::preferences_delete_from_surface), // 0xc
	CIV3_VSLOT(civ3::game::method_this_from_surface) // 0x10
);

// 0x0066e798 (3 slots)
CIV3_VTABLE_DEF(preferences_picker_vtable,
	CIV3_VSLOT(civ3::ui::preferences_speed_open), // 0x0
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_1), // 0x4
	CIV3_VSLOT(civ3::ui::preferences_speed_picked) // 0x8
);

// 0x0066e628 (92 slots)
CIV3_VTABLE_DEF(preferences_vtable,
	CIV3_VSLOT(civ3::ui::preferences_delete), // 0x0
	CIV3_VSLOT(civ3::ui::window_open), // 0x4
	CIV3_VSLOT(civ3::ui::preferences_close), // 0x8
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
	CIV3_VSLOT(civ3::ui::preferences_paint), // 0x58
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
	CIV3_VSLOT(civ3::ui::preferences_key), // 0x8c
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
	CIV3_VSLOT(civ3::ui::preferences_command), // 0xd4
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xd8
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_3), // 0xdc
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0xe0
	CIV3_VSLOT(civ3::ui::preferences_scrolled), // 0xe4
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
	CIV3_VSLOT(civ3::ui::preferences_poll), // 0x118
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
	CIV3_VSLOT(civ3::ui::wonder_movie_mouse_move), // 0x6c
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x70
	CIV3_VSLOT(civ3::ui::wonder_movie_click), // 0x74
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x78
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x7c
	CIV3_VSLOT(civ3::ui::wonder_movie_click), // 0x80
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x84
	CIV3_VSLOT_NO_THIS(civ3::game::method_noop_2), // 0x88
	CIV3_VSLOT(civ3::ui::wonder_movie_key), // 0x8c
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
	CIV3_VSLOT(civ3::ui::wonder_movie_button), // 0xd4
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
	CIV3_VSLOT(civ3::ui::wonder_movie_idle), // 0x118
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

} // namespace civ3::vtables
