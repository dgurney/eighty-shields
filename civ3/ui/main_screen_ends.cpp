// The main screen's ends (civ3/include/civ3/ui/main_screen.h): its
// constructor, which the game's static initialisers run
// (main_screen_initialize), and at the game's exit (main_screen_destroy,
// main_screen_delete) its destructor, the main interface's, the animator's
// and those of its members that have their own code: the map's messages,
// the interface's command buttons, the redraw list's points and the
// progress window's. Each member goes in the reverse of its construction,
// as the compiler's destructors take them.
#include "civ3/guest/view.h"
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(main_gui_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(map_view_destruct);
CIV3_HAND_WRITTEN(popup_reset);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(arena_destruct);
CIV3_HAND_WRITTEN(popup_list_destruct);
CIV3_HAND_WRITTEN(method_noop_2);
CIV3_HAND_WRITTEN(main_gui_destruct);
CIV3_HAND_WRITTEN(animator_destruct);
CIV3_HAND_WRITTEN(map_list_destroy_range);
CIV3_HAND_WRITTEN(map_message_destruct);
CIV3_HAND_WRITTEN(animation_destruct);

namespace {

namespace g = civ3::globals;
namespace e = civ3::entries;
using civ3::gaddr;

uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
void wr(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }

// The array of `n` objects of `size` bytes at `at` destroyed back to front,
// each by `destructor` (the compiler's `eh vector destructor iterator`).
void destroy_array(rc::Cpu& c, uint32_t at, uint32_t size, uint32_t n, uint32_t destructor) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(at), size, n, destructor);
}

// A sprite (0x2c bytes): its vtable, then its release.
void destroy_sprite(rc::Cpu& c, uint32_t at) {
	wr(c, at, g::sprite_vtable);
	civ3::call_method(c, civ3_sprite_release, at);
}

// A button's destructor as the compiler inlines it: its form's vtables, its
// members', then its base's.
void destroy_button_inline(rc::Cpu& c, uint32_t at) {
	wr(c, at, g::button_vtable);
	wr(c, at + 0x274, g::button_part_vtable);
	civ3::call_method(c, civ3_button_destruct_members, at);
	civ3::call_method(c, civ3_button_base_destruct, at);
}

// An MSVC vector of 4-byte elements (first, last and end at 4, 8 and 0xc
// past its allocator) erased whole, each element by `destroy_range`
// (stdcall, [first, last)), its storage freed and its pointers cleared. The
// erase's move of the elements after the range does nothing, as the range
// ends at the last.
void erase_vector(rc::Cpu& c, uint32_t vector, rc::HostFn destroy_range) {
	const uint32_t first = rd(c, vector + 4);
	civ3::call_method(c, destroy_range, vector, {first, rd(c, vector + 8)});
	wr(c, vector + 8, first);
}
void free_vector(rc::Cpu& c, uint32_t vector) {
	civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(rd(c, vector + 4)));
	wr(c, vector + 4, 0);
	wr(c, vector + 8, 0);
	wr(c, vector + 0xc, 0);
}

// The main interface's members (main_screen.h's MainGuiLayout), by offset.
namespace gui {
constexpr uint32_t button_size = 0x6d4, command_button_size = 0x6dc, sprite_size = 0x2c;
using L = civ3::MainGuiLayout;
constexpr uint32_t popup = 0x574, command_buttons = offsetof(L, command_buttons), command_count = 0x2a;
constexpr uint32_t timers[] = {0x16cb0, offsetof(L, timer)};
// Its pictures as it frees them, a sprite or an array of `n` sprites
// (n = 0 for one), from its last to its first.
struct Pictures {
	uint32_t at, n;
};
constexpr Pictures pictures[] = {
	{0x16c54, 0},  {0x16c28, 0}, {0x16bfc, 0}, {0x16b78, 3},  {0x16af4, 3},  {0x16ac8, 0}, {0x16a9c, 0},
	{0x16a70, 0},  {0x14a78, 0xba}, {0x149f4, 3}, {0x14970, 3}, {0x148ec, 3}, {0x14868, 3}, {0x147e4, 3},
	{0x14264, 0x20}, {0x141e0, 3}, {0x1415c, 3}, {offsetof(L, images), 0}, {offsetof(L, player_list_divider), 0},
	{offsetof(L, game_end_image), 0},
};
constexpr uint32_t form_138f0 = 0x138f0, game_popup = 0x1123c, navigator = offsetof(L, navigator);
constexpr uint32_t buttons_7 = 0xd64c, navigator_buttons = offsetof(L, navigator_buttons);
// The four buttons of its own, from the last: the Civilopedia's, the
// map's, the menu's and the advisors'.
constexpr uint32_t own_buttons[] = {offsetof(L, civilopedia_button), offsetof(L, map_button), offsetof(L, menu_button),
                                    offsetof(L, advisors_button)};
} // namespace gui

// The main screen's (main_screen.h's MainScreenLayout).
namespace screen {
using L = civ3::MainScreenLayout;
constexpr uint32_t surface = 0x274, cnsl = offsetof(L, cnsl), map_messages = offsetof(L, map_messages),
                   map_message_count = 0x32, map_message_size = sizeof(civ3::MapMessageLayout),
                   current_unit_holder = 0x4d70, timer_4d88 = 0x4d88, timer_4e24 = 0x4e24,
                   turn_window = offsetof(L, turn_window), main_gui = offsetof(L, main_gui),
                   selectable = offsetof(L, selectable), turn_timer = offsetof(L, turn_timer),
                   map_list = offsetof(L, map_list), animator = offsetof(L, animator);
} // namespace screen

} // namespace

// The main interface's destructor (0x004edf50): its vtables, its command
// buttons reset (main_gui_reset_commands), its popup reset where it has
// one, then its members from the last.
CIV3_THISCALL(main_gui_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, g::main_gui_vtable);
	wr(c, self + 0x274, g::main_gui_part_vtable);
	civ3::direct<civ3::ui::main_gui_reset_commands>(c, civ3::MainGui(c, self));
	if (const uint32_t popup = rd(c, self + gui::popup)) {
		civ3::call_method(c, civ3_popup_reset, popup);
		wr(c, self + gui::popup, 0);
	}
	destroy_array(c, self + gui::command_buttons, gui::command_button_size, gui::command_count, e::command_button_destruct);
	for (const uint32_t at : gui::timers) civ3::call_method(c, civ3_timer_destruct, self + at);
	for (const gui::Pictures& p : gui::pictures) {
		if (p.n) destroy_array(c, self + p.at, gui::sprite_size, p.n, e::sprite_destruct);
		else destroy_sprite(c, self + p.at);
	}
	civ3::call_method(c, civ3_form_destruct, self + gui::form_138f0);
	civ3::ui::destruct_game_popup<civ3::ui::GamePopupInlines{.choices = civ3::ui::Inline::once}>(
		c, 0, civ3::GamePopup(c, self + gui::game_popup));
	civ3::call_method(c, civ3_map_view_destruct, self + gui::navigator);
	destroy_array(c, self + gui::buttons_7, gui::button_size, 7, e::button_destruct);
	destroy_array(c, self + gui::navigator_buttons, gui::button_size, 8, e::button_destruct);
	for (const uint32_t at : gui::own_buttons) destroy_button_inline(c, self + at);
	civ3::call_method(c, civ3_form_destruct, self);
	return c.eax;
}

// A command button's destructor (0x004ee430), a button's inlined.
CIV3_THISCALL(command_button_destruct, 0) {
	destroy_button_inline(c, c.ecx);
	return c.eax;
}

// The progress window's destructor (0x004ee420), the form's (a tail jump).
CIV3_THISCALL(progress_window_destruct, 0) { return civ3::call_method(c, civ3_form_destruct, c.ecx); }

// A map message's destructor (0x004ee4d0): its vtable, then its timer's
// (a tail jump); and its deleting destructor (0x004ee530).
CIV3_THISCALL(map_message_destruct, 0) {
	wr(c, c.ecx, g::map_message_vtable);
	return civ3::call_method(c, civ3_timer_destruct, c.ecx + offsetof(civ3::MapMessageLayout, timer));
}
CIV3_THISCALL(map_message_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_map_message_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self));
	return self;
}

// The redraw list's points' destroy of [first, last) (0x004ed380): each
// point's x and y words set to -1, its destructor's.
CIV3_STDCALL(map_list_destroy_range, 2) {
	for (uint32_t p = A(0); p != A(1); p += 4) {
		rc::wr16(c.mem, p, 0xffff);
		rc::wr16(c.mem, p + 2, 0xffff);
	}
	return c.eax;
}

// The animator's destructor (0x004ee8c0): its vectors of a strike's units,
// of the animations and of a strike's effects erased (their elements'
// destroy is method_noop_2's), its animation's destructor, then their
// storage freed in their members' reverse order.
CIV3_THISCALL(animator_destruct, 0) {
	const uint32_t self = c.ecx;
	const uint32_t units = self + offsetof(civ3::AnimatorLayout, battle_units),
	               animations = self + offsetof(civ3::AnimatorLayout, animations),
	               effects = self + offsetof(civ3::AnimatorLayout, battle_effects);
	for (const uint32_t v : {units, animations, effects}) erase_vector(c, v, civ3_method_noop_2);
	civ3::call_method(c, civ3_animation_destruct, self + offsetof(civ3::AnimatorLayout, marker));
	for (const uint32_t v : {units, effects, animations}) free_vector(c, v);
	return c.eax;
}

// The main screen's constructor (0x004df0d0): its form, its CNSL record,
// the map's 50 messages, the unit holder (its vtable, no unit), two timers,
// the turn's window, the interface, the selectable units' list (empty), the
// turn's timer, the redraw list (empty) and the animator; then its
// vtables, no unit selected (main_screen_select_unit), its fields set, the
// selectable units' nodes deleted (there are none) and the CNSL record's
// fourcc and block, its 0x4dbc to 0x4e98.
CIV3_THISCALL(main_screen_construct, 0) {
	// Below the four registers it saves and its two locals.
	constexpr uint32_t depth = 0x24;
	const uint32_t self = c.ecx;
	const civ3::MainScreen s(c, self);
	civ3::method_at(c, depth, civ3_form_construct, self);
	civ3::method_at(c, depth, civ3_dataio_construct, self + screen::cnsl);
	civ3::direct_at<civ3::crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(self + screen::map_messages),
	                                                          screen::map_message_size, int32_t{screen::map_message_count},
	                                                          e::map_message_construct, e::map_message_destruct);
	wr(c, self + screen::current_unit_holder, g::current_unit_holder_vtable);
	s.current_unit() = 0;
	civ3::method_at(c, depth, civ3_timer_construct, self + screen::timer_4d88);
	civ3::method_at(c, depth, civ3_timer_construct, self + screen::timer_4e24);
	civ3::method_at(c, depth, civ3_form_construct, self + screen::turn_window);
	civ3::method_at(c, depth, civ3_main_gui_construct, self + screen::main_gui);
	const civ3::UnitIdList units(c, self + screen::selectable);
	units.vtable() = g::unit_ids_vtable;
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	civ3::method_at(c, depth, civ3_timer_construct, self + screen::turn_timer);
	// The redraw list's vector: its allocator, an empty class's byte that
	// nothing reads, is 0 (the original copies a byte of its frame that
	// nothing sets), and its pointers null.
	const uint32_t list = self + screen::map_list;
	rc::wr8(c.mem, list, 0);
	civ3::dead_stack_copied(c, list, 1);
	for (const uint32_t at : {4u, 8u, 0xcu}) wr(c, list + at, 0);
	s.mouse_x() = 0;
	s.mouse_y() = 0;
	civ3::direct_at<civ3::ui::animator_construct>(c, depth, civ3::Animator(c, self + screen::animator));
	s.vtable() = g::main_screen_vtable;
	wr(c, self + screen::surface, g::main_screen_part_vtable);
	wr(c, self + screen::cnsl, g::main_screen_cnsl_vtable);
	civ3::direct_at<civ3::ui::main_screen_select_unit>(c, depth, s, 0, 0);
	s.site_unit() = -1;
	s.site_x() = -1;
	s.site_y() = -1;
	civ3::guest_fill(c.mem, s.site_sides().addr, 0, 21 * 4);
	s.left_held() = 0;
	for (uint32_t k = 0; k < 4; ++k) s.drag()[k] = -1;
	s.dragging() = 0;
	s.turn_waiting() = 0;
	s.loading() = 0;
	s.blink() = 0;
	s.mode_5() = 0;
	s.unknown_4e94() = 0;
	s.joining() = 0;
	s.joining_ctrl() = 0;
	s.goto_shown() = 0;
	s.city_site_drawn() = 0;
	s.double_clicked() = 0;
	s.clicked_city() = 0;
	s.clicked_unit() = 0;
	s.clicked_box_part() = -1;
	for (uint32_t k = 0; k < 4; ++k) s.dirty_area()[k] = -1;
	s.mode() = 0;
	for (uint32_t node = units.first(); node;) {
		const uint32_t next = civ3::UnitIdNode(c, node).next();
		civ3::virtual_at(c, depth, node, 0, {1});
		node = next;
	}
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	s.cycle_cursor() = 0;
	s.completed_unit_cycle() = 0;
	s.cnsl().fourcc() = civ3::record_code(c.mem + g::str_cnsl, true);
	// Its block, from the screen's player to the scroll's two dwords. It
	// holds hold_timer, an EngineTimer, whole, as the CNSL vtable's write
	// and read (DataIO's own, 0x004fcb60 and 0x004fcbb0) copy it, so that a
	// load overwrites the live timer with what was saved: its vtable word
	// (the image's timer_vtable); at rest, as timer_reset leaves it, 0 but
	// the resolution of 5; while a held left button waits
	// (main_screen_mouse.cpp), the image's addresses of
	// main_screen_hold_timer and of the main screen as its method and
	// receiver, the tile, the wait and the platform's timer id.
	s.cnsl().set_block_at(c, depth, s, CIV3_SAVED_ADDRESSES(civ3::MainScreen, screen_player, scroll_x, 8, hold_timer));
	return self;
}

// The main screen's destructor (0x004df360): its vtables; the redraw list
// erased, its points set to -1, the animator's end, its points destroyed
// again (none are left) and its storage freed; the turn's timer; the
// selectable units' nodes each deleted (their slot 0, with 1); then the
// interface, the turn's window, two timers, the unit holder's vtable and
// unit, the map's messages, the CNSL record and the form.
CIV3_THISCALL(main_screen_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, g::main_screen_vtable);
	wr(c, self + screen::surface, g::main_screen_part_vtable);
	wr(c, self + screen::cnsl, g::main_screen_cnsl_vtable);
	const uint32_t list = self + screen::map_list;
	const uint32_t first = rd(c, list + 4);
	civ3::call(c, civ3_map_list_destroy_range, {first, rd(c, list + 8)});
	wr(c, list + 8, first);
	civ3::call_method(c, civ3_animator_destruct, self + screen::animator);
	for (uint32_t p = rd(c, list + 4); p != rd(c, list + 8); p += 4) {
		rc::wr16(c.mem, p, 0xffff);
		rc::wr16(c.mem, p + 2, 0xffff);
	}
	free_vector(c, list);
	civ3::call_method(c, civ3_timer_destruct, self + screen::turn_timer);
	const civ3::UnitIdList units(c, self + screen::selectable);
	units.vtable() = g::unit_ids_vtable;
	for (uint32_t node = units.first(); node;) {
		const uint32_t next = civ3::UnitIdNode(c, node).next();
		civ3::call_virtual(c, node, 0, {1});
		node = next;
	}
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	civ3::call_method(c, civ3_main_gui_destruct, self + screen::main_gui);
	civ3::call_method(c, civ3_form_destruct, self + screen::turn_window);
	civ3::call_method(c, civ3_timer_destruct, self + screen::timer_4e24);
	civ3::call_method(c, civ3_timer_destruct, self + screen::timer_4d88);
	wr(c, self + screen::current_unit_holder, g::current_unit_holder_vtable);
	wr(c, self + screen::current_unit_holder + 4, 0);
	destroy_array(c, self + screen::map_messages, screen::map_message_size, screen::map_message_count,
	              e::map_message_destruct);
	civ3::call_method(c, civ3_dataio_destruct, self + screen::cnsl);
	civ3::call_method(c, civ3_form_destruct, self);
	return c.eax;
}
