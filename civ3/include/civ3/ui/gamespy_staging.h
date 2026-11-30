// GameSpy's staging room (the global `gamespy_staging`): the screen where an
// Internet game's players gathered in GameSpy's room before its session. The
// lobby opens it only for the Internet's games that GameSpy lists and hosts
// (mp_lobby_run's results 1 and 3), which the dropped SDK never gives
// (civ3/libs/gamespy.cpp), so all of it but its object's making and end is
// unreachable and left out.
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
struct GamespyPicker : Picker {
	Vtable class_vtable() const override;
	uint32_t open_choices() override;
	void choice_changed() override;
	int32_t unknown_34bc;              // 0x34bc
	CIV3_FIELDS(unknown_34bc)

	static const uint32_t size;
};
inline constexpr uint32_t GamespyPicker::size = sizeof(GamespyPicker);

// The room (vtables 0x006676d8 and, of its surface, 0x006676c0), as far as
// its constructor and destructor make and end it.
struct GamespyStaging : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;

	Button button;              // 0x0574
	Sprite sprite_c48;          // 0x0c48
	Sprite sprites_c74[3];      // 0x0c74
	Sprite sprites_cf8[3];      // 0x0cf8
	Sprite sprites_d7c[3];      // 0x0d7c
	Sprite sprite_e00;          // 0x0e00
	GamespyPicker pickers[2];   // 0x0e2c
	uint8_t chat_field[TextField::size]; // 0x77ac, a TextField
	ScrollBar scroll;            // 0x9150, a ScrollBar
	Button buttons[8];          // 0xa510
	CIV3_FIELDS(button, sprite_c48, sprites_c74, sprites_cf8, sprites_d7c, sprite_e00, pickers, chat_field, scroll,
	            buttons)

	TextField* chat_text() const { return civ3::member_at<TextField*>(*this, static_cast<uint32_t>(offsetof(GamespyStaging, chat_field))); }
	ScrollBar* scroll_bar() const { return civ3::member_at<ScrollBar*>(*this, static_cast<uint32_t>(offsetof(GamespyStaging, scroll))); }
};

namespace ui {

// A picker's constructor (0x00496880) and destructor (0x004968a0): the
// picker's, its class's vtable and its dword.
GamespyPicker* gamespy_picker_construct(GamespyPicker* self);
void gamespy_picker_destruct(GamespyPicker* self);
// The room's constructor (0x00496740): its form's, its buttons', its
// sprites', its pickers', its chat's field and its scroll bar, then its
// vtables. Its `this`.
GamespyStaging* gamespy_staging_construct(GamespyStaging* self);
// The destructor (0x004968e0): the same, back.
void gamespy_staging_destruct(GamespyStaging* self);
// The deleting destructor (its vtable's slot 0, 0x004968c0) and the same
// from its surface's (0x004997e0), and the static constructor (0x00496720)
// and destructor (0x00496b70) of the global.
GamespyStaging* gamespy_staging_delete(GamespyStaging* self, int32_t flags);
GamespyStaging* gamespy_staging_delete_from_surface(Surface* surface, int32_t flags);
int32_t gamespy_staging_static_initialize();
void gamespy_staging_static_destroy();

} // namespace ui
} // namespace civ3

