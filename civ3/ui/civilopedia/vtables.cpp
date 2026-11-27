#include "civ3/guest/override.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/civilopedia_section.h"

namespace civ3::vtables {

// 0x0066b004 (6 slots)
CIV3_VTABLE_DEF(civilopedia_entry_vtable,
	CIV3_VDROPPED(0x004d71a0u, "civilopedia_base_delete"), // 0x0
	CIV3_VPURE(), // 0x4
	CIV3_VPURE(), // 0x8
	CIV3_VPURE(), // 0xc
	CIV3_VPURE(), // 0x10
	CIV3_VSLOT_NO_THIS(civ3::engine::biq_record_destruct) // 0x14
);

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

} // namespace civ3::vtables
