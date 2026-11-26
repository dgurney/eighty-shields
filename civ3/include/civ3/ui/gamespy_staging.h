// GameSpy's staging room (the global `gamespy_staging`): the screen where an
// Internet game's players gathered in GameSpy's room before its session. The
// lobby opens it only for the Internet's games that GameSpy lists and hosts
// (mp_lobby_run's results 1 and 3), which the dropped SDK never gives
// (civ3/libs/gamespy.cpp), so all of it but its object's making and end is
// unreachable (tools/tester/data/areas.toml, [libraries.gamespy_staging]).
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A picker of the room's (vtable 0x00667848), with a dword of its class, 0
// from its constructor and destructor.
struct GamespyPickerLayout {
	embed<Picker> picker;              // 0x0000
	int32_t unknown_34bc;              // 0x34bc
};
static_assert(offsetof(GamespyPickerLayout, unknown_34bc) == 0x34bc);
static_assert(sizeof(GamespyPickerLayout) == 0x34c0);

struct GamespyPicker : View<GamespyPicker, GamespyPickerLayout> {
	using View::View;
	CIV3_FIELDS(picker, unknown_34bc)

	static constexpr uint32_t size = 0x34c0;
};

// The room (vtables 0x006676d8 and, of its surface, 0x006676c0), as far as
// its constructor and destructor make and end it.
struct GamespyStagingLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	embed<Button> button;              // 0x0574
	embed<Sprite> sprite_c48;          // 0x0c48
	embed<Sprite> sprites_c74[3];      // 0x0c74
	embed<Sprite> sprites_cf8[3];      // 0x0cf8
	embed<Sprite> sprites_d7c[3];      // 0x0d7c
	embed<Sprite> sprite_e00;          // 0x0e00
	embed<GamespyPicker> pickers[2];   // 0x0e2c
	uint8_t chat_field[TextField::size]; // 0x77ac, a TextField
	uint8_t scroll[0x13c0];            // 0x9150, a ScrollBar
	embed<Button> buttons[8];          // 0xa510
};
static_assert(offsetof(GamespyStagingLayout, button) == 0x574);
static_assert(offsetof(GamespyStagingLayout, sprite_c48) == 0xc48);
static_assert(offsetof(GamespyStagingLayout, sprites_c74) == 0xc74);
static_assert(offsetof(GamespyStagingLayout, sprites_cf8) == 0xcf8);
static_assert(offsetof(GamespyStagingLayout, sprites_d7c) == 0xd7c);
static_assert(offsetof(GamespyStagingLayout, sprite_e00) == 0xe00);
static_assert(offsetof(GamespyStagingLayout, pickers) == 0xe2c);
static_assert(offsetof(GamespyStagingLayout, chat_field) == 0x77ac);
static_assert(offsetof(GamespyStagingLayout, scroll) == 0x9150);
static_assert(offsetof(GamespyStagingLayout, buttons) == 0xa510);

struct GamespyStaging : View<GamespyStaging, GamespyStagingLayout> {
	using View::View;
	CIV3_FIELDS(form, button, sprite_c48, sprites_c74, sprites_cf8, sprites_d7c, sprite_e00, pickers, chat_field, scroll,
	            buttons)

	TextField chat_text() const { return member_at<TextField>(static_cast<uint32_t>(offsetof(GamespyStagingLayout, chat_field))); }
	ScrollBar scroll_bar() const { return member_at<ScrollBar>(static_cast<uint32_t>(offsetof(GamespyStagingLayout, scroll))); }
};

CIV3_GLOBAL(the_gamespy_staging, gamespy_staging, GamespyStaging);

namespace ui {

// A picker's constructor (0x00496880) and destructor (0x004968a0): the
// picker's, its class's vtable and its dword.
GamespyPicker gamespy_picker_construct(rc::Cpu& c, GamespyPicker self);
void gamespy_picker_destruct(rc::Cpu& c, GamespyPicker self);
// The room's constructor (0x00496740): its form's, its buttons', its
// sprites', its pickers', its chat's field and its scroll bar, then its
// vtables. Its `this`.
GamespyStaging gamespy_staging_construct(rc::Cpu& c, GamespyStaging self);
// The destructor (0x004968e0): the same, back.
void gamespy_staging_destruct(rc::Cpu& c, GamespyStaging self);
// The deleting destructor (its vtable's slot 0, 0x004968c0) and the same
// from its surface's (0x004997e0), and the static constructor (0x00496720)
// and destructor (0x00496b70) of the global.
GamespyStaging gamespy_staging_delete(rc::Cpu& c, GamespyStaging self, int32_t flags);
GamespyStaging gamespy_staging_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags);
int32_t gamespy_staging_static_initialize(rc::Cpu& c);
void gamespy_staging_static_destroy(rc::Cpu& c);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::gamespy_picker_construct, gamespy_picker_construct);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_picker_destruct, gamespy_picker_destruct);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_staging_construct, gamespy_staging_construct);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_staging_destruct, gamespy_staging_destruct);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_staging_delete, gamespy_staging_delete);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_staging_delete_from_surface, gamespy_staging_delete_from_surface);
CIV3_NATIVE(cdecl, civ3::ui::gamespy_staging_static_initialize, gamespy_staging_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::gamespy_staging_static_destroy, gamespy_staging_static_destroy);
