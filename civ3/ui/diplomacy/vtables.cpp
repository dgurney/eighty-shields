#include "civ3/guest/override.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/diplomacy_click.h"
#include "civ3/ui/leader_art.h"

namespace civ3::vtables {

// 0x0066a630 (1 slot)
CIV3_VTABLE_DEF(leader_art_vtable, CIV3_VSLOT(civ3::ui::leader_art_delete));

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

} // namespace civ3::vtables
