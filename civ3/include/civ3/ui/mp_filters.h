// The lobby's filters (the global `mp_filters`): a screen of check boxes of
// the kinds of games to list, by their players, type, state and rules, and a
// picker of the largest ping, which the lobby's filters button runs
// (0x00481756). OK or RETURN keeps the choices, in conquests.ini
// (TypeFilters, PlayerFilters, RulesFilters, StateFilters and PingFilters)
// and in the globals of the filters (mp_filter_*), which the screen reads
// back as it is set up; Cancel and ESC leave them.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The screen (vtables 0x00666ce0 and, of its surface, 0x00666cc8).
struct MpFiltersLayout {
	embed<Form> form;                  // 0x0000
	embed<Sprite> background;          // 0x0574, art\Multiplayer\x_filters background.pcx
	embed<Button> ok_button;           // 0x05a0
	embed<Button> cancel_button;       // 0x0c74
	// The ping's picker (its vtable 0x00666e50: its open's sound and the
	// choice kept as the ping, slot 8), and a dword of its class, 0 from
	// the constructor and the set-up.
	embed<Picker> ping_picker;         // 0x1348
	int32_t ping_picker_unknown;       // 0x4804
	char ok_tip[0x104];                // 0x4808, the OK button's tooltip, "OK"
	char cancel_tip[0x104];            // 0x490c, the Cancel button's, "Cancel"
	// The check boxes' places, by the box (MpFilters::Box): the box's
	// sprite at the top left, its label 0x16 to the right.
	embed<UiRect> boxes[15];           // 0x4a10
	// Whether each box is checked.
	uint8_t checked[15];               // 0x4b00
	uint8_t pad_4b0f;
	// The ping's choice, the picker's id: 0 to 2.
	int32_t ping;                      // 0x4b10
	// The box under the pointer, or -1 for none.
	int32_t hovered;                   // 0x4b14
};
static_assert(offsetof(MpFiltersLayout, background) == 0x574);
static_assert(offsetof(MpFiltersLayout, ok_button) == 0x5a0);
static_assert(offsetof(MpFiltersLayout, cancel_button) == 0xc74);
static_assert(offsetof(MpFiltersLayout, ping_picker) == 0x1348);
static_assert(offsetof(MpFiltersLayout, ping_picker_unknown) == 0x4804);
static_assert(offsetof(MpFiltersLayout, ok_tip) == 0x4808);
static_assert(offsetof(MpFiltersLayout, cancel_tip) == 0x490c);
static_assert(offsetof(MpFiltersLayout, boxes) == 0x4a10);
static_assert(offsetof(MpFiltersLayout, checked) == 0x4b00);
static_assert(offsetof(MpFiltersLayout, ping) == 0x4b10);
static_assert(offsetof(MpFiltersLayout, hovered) == 0x4b14);
static_assert(sizeof(MpFiltersLayout) == 0x4b18);

struct MpFilters : View<MpFilters, MpFiltersLayout> {
	using View::View;
	CIV3_FIELDS(form, background, ok_button, cancel_button, ping_picker, ping_picker_unknown, ok_tip, cancel_tip, boxes,
	            checked, ping, hovered)

	// The boxes, by their index in `boxes` and `checked`, and the bit of
	// its ini key and global that each is: PlayerFilters' two, TypeFilters'
	// three, StateFilters' three and RulesFilters' seven.
	static constexpr uint32_t boxes_count = 15;
	static constexpr uint32_t players_first = 0, types_first = 2, states_first = 5, rules_first = 8;
};

CIV3_GLOBAL(the_mp_filters, mp_filters, MpFilters);

namespace ui {

// The constructor (0x0047b5c0): its form's, its background's, its buttons'
// and its picker's, the picker's vtable, and its own. Its `this`. The
// static constructor (0x0047b5a0) constructs the global with it and gives
// atexit its destructor (0x0047b770).
MpFilters mp_filters_construct(rc::Cpu& c, MpFilters self);
// The destructor (0x0047b680): its vtables, its picker's, its buttons'
// (inlined), its background's and its form's.
void mp_filters_destruct(rc::Cpu& c, MpFilters self);
// The background read (0x0047b780), from the scenario's art or the game's.
void mp_filters_load_background(rc::Cpu& c, MpFilters self);
// The set-up (0x0047b850): its window, centred on the screen over the main
// screen; the boxes' places, their checks from the filters' globals and none
// under the pointer; the ping's picker's choices, emptied first; the OK and
// Cancel buttons.
void mp_filters_setup(rc::Cpu& c, MpFilters self);
// The screen run (0x0047beb0): read, set up, opened with the ping chosen,
// the popups closed, its modal loop, and the background let go.
void mp_filters_run(rc::Cpu& c, MpFilters self);
// The choices kept (0x0047d580): the boxes' checks as the ini's keys and the
// filters' globals, and the ping.
void mp_filters_apply(rc::Cpu& c, MpFilters self);

// The screen drawn (slot 0x58): the background, the headings and the boxes.
void mp_filters_draw(rc::Cpu& c, MpFilters self);
// Its title and headings (0x0047bf90), and its buttons drawn.
void mp_filters_draw_headings(rc::Cpu& c, MpFilters self);
// Its boxes (0x0047c280), each checked, unchecked or under the pointer,
// with its label.
void mp_filters_draw_boxes(rc::Cpu& c, MpFilters self);
// The pointer's move (slot 0x6c): the box under it, drawn with a sound
// where it changes. The box of TypeFilters' first bit is never drawn and
// takes the pointer without a change.
void mp_filters_on_mouse_move(rc::Cpu& c, MpFilters self, int32_t x, int32_t y);
// A click (slot 0x74): the box under it checked or unchecked, with a click
// and the screen drawn.
void mp_filters_on_left_click(rc::Cpu& c, MpFilters self, int32_t x, int32_t y);
// A key (slot 0x8c): ESC ends the screen, RETURN keeps the choices and ends
// it. 1.
int32_t mp_filters_on_key(rc::Cpu& c, MpFilters self, int32_t unused, int32_t key);
// A button's press (slot 0xd4): OK (0) keeps the choices and Cancel (1)
// does not; either ends the screen, with the sound of its button.
void mp_filters_on_button(rc::Cpu& c, MpFilters self, int32_t id);
// The ping's picker's choice (its vtable's slot 8), with the sound of a
// pick: the choice kept as the ping where it changed. It reads the global's
// picker and ping, not its `this`, as the original does. The choice.
int32_t mp_filters_ping_chosen(rc::Cpu& c, Picker self);
// A poll (slot 0x118): the GameSpy peer's think, where there is one. 1.
int32_t mp_filters_poll(rc::Cpu& c, MpFilters self);

// The deleting destructor (its vtable's slot 0): the destructor, and the
// memory freed where `flags` has 1. Its `this`. The same from its surface's
// vtable (0x00666cc8, slot 0xc), the object 0x274 before the surface.
MpFilters mp_filters_delete(rc::Cpu& c, MpFilters self, int32_t flags);
MpFilters mp_filters_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags);
// The static constructor of the global, in the C runtime's table of
// initialisers: the constructor, and atexit given the static destructor,
// whose result it returns; and that destructor, which exit calls.
int32_t mp_filters_static_initialize(rc::Cpu& c);
void mp_filters_static_destroy(rc::Cpu& c);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::mp_filters_construct, mp_filters_construct);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_destruct, mp_filters_destruct);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_load_background, mp_filters_load_background);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_setup, mp_filters_setup);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_run, mp_filters_run);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_apply, mp_filters_apply);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_draw, mp_filters_draw);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_draw_headings, mp_filters_draw_headings);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_draw_boxes, mp_filters_draw_boxes);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_on_mouse_move, mp_filters_on_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_on_left_click, mp_filters_on_left_click);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_on_key, mp_filters_on_key);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_on_button, mp_filters_on_button);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_poll, mp_filters_poll);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_ping_chosen, mp_filters_ping_chosen);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_delete, mp_filters_delete);
CIV3_NATIVE(thiscall, civ3::ui::mp_filters_delete_from_surface, mp_filters_delete_from_surface);
CIV3_NATIVE(cdecl, civ3::ui::mp_filters_static_initialize, mp_filters_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::mp_filters_static_destroy, mp_filters_static_destroy);
