#pragma once

#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/palace.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

// The palace's view (the global palace_view, PalaceView): the screen on which a player builds a level of its palace, a
// part of one of five styles at a place of the picture (civ3/ui/palace_view.cpp).
namespace civ3 {

// A part's place on the Palace View's picture, from PV_SPRITE_XLOCS and
// PV_SPRITE_YLOCS.
struct PalacePlace {
	int32_t x, y;
	CIV3_FIELDS(x, y)
};
static_assert(sizeof(PalacePlace) == 8);

// Palace View form; assets loaded on show (0x0057b550) and freed on close (0x0057bff0).
struct PalaceView : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	Palace* palace;              // 0x0574
	int32_t close_box[4];              // 0x0578, left, top, right, bottom
	Button close_button;        // 0x0588, id 5
	Button style_buttons[5];    // 0x0c5c, ids 0..4
	Sprite style_pictures[15];  // 0x2e80, up / hover / active per style
	Sprite picture;             // 0x3114, art\PalaceView\bkgr.pcx
	Sprite* style_sprites[5];    // 0x3140
	Surface surface;            // 0x3154, hit-test surface of selectable parts
	PalacePlace* places;         // 0x340c, per part
	int32_t style;                     // 0x3410, active style or -1
	int32_t part_counts[5];            // 0x3414, up to 32 per style
	uint32_t* part_needs[5];     // 0x3428, per style, a mask per part of the parts it needs
	int32_t most_parts;                // 0x343c, max part count across styles
	int32_t hover;                     // 0x3440, hovered part index or -1
	int32_t pending_key;               // 0x3444, advisor hotkey forwarded on close
	uint8_t loaded;                    // 0x3448
	uint8_t pad0[0x344c - 0x3449];
	CIV3_FIELDS(palace, close_box, close_button, style_buttons, style_pictures, picture, style_sprites, surface,
	            places, style, part_counts, part_needs, most_parts, hover, pending_key, loaded)

	static constexpr uint32_t sprite_size = sizeof(Sprite);
	static constexpr uint32_t styles = 5;
	static constexpr int32_t close_id = 5;
};

// The network's message of a player's palace (mp_send_palace's, of kind
// 0x62): the head that mp_message_make fills, then the palace's fields as
// the sender's palace holds them.
struct PalaceMessage {
	uint8_t head[0x30];                // 0x00
	int32_t player;                    // 0x30
	uint32_t achievements;             // 0x34
	int32_t parts[32];                 // 0x38
	int32_t levels_offered;            // 0xb8
	int32_t levels_built;              // 0xbc
	uint32_t built;                    // 0xc0
	CIV3_FIELDS(head, player, achievements, parts, levels_offered, levels_built, built)

	static constexpr net::MessageKind kind = net::MessageKind::palace;
};
static_assert(offsetof(PalaceMessage, player) == 0x30);
static_assert(offsetof(PalaceMessage, parts) == 0x38);
static_assert(offsetof(PalaceMessage, levels_offered) == 0xb8);
static_assert(offsetof(PalaceMessage, built) == 0xc0);
static_assert(sizeof(PalaceMessage) == 0xc4);

} // namespace civ3

namespace civ3::ui {

// (0x0057c8a0) The view of `palace`, shown and run: the right-click menu
// dismissed first in a network game, the screen player's culture group's
// style the first time, the view loaded (palace_view_load) and, where it
// loaded, its parts to choose drawn and the view opened and run; then a key
// that closed it posted on to the game's window.
void palace_view_show(PalaceView* self, Palace* palace);
// (0x0057b540) The style none, so that the next showing takes the screen
// player's.
void palace_view_reset(PalaceView* self);
// (0x0057b550) Its surface of the parts to choose made at the screen's size
// and filled with 0xff, its window the screen's size, its picture
// (art\PalaceView\bkgr.pcx) read, and of each style from Text\PalaceView.txt
// its parts' sprites (PVFNAME_), the places each needs built first
// (PVRULES_, a string of 0 and 1 a part) and its button's three pictures
// (PVICONS_); then the parts' places (PV_SPRITE_XLOCS and _YLOCS) and its
// close button at the picture's top right. 0, or 1 where its window, a
// section, a picture or a line is missing or wrong, which leaves what was
// read so far.
int32_t palace_view_load(PalaceView* self);
// (0x0057bff0) What the load made let go of, and the form reset.
void palace_view_unload(PalaceView* self);
// (0x0057c0d0, its slot 0x58) Its paint: unless it loaded, closed; else the
// picture centred on the screen, the parts built at their places in their
// styles, the part under the mouse shaded over its place where it may be
// built, the close button made; with levels to build and places left, the
// styles' buttons made (the style shown's pictured as pressed) and the first
// time for the screen player PALACE_INSTRUCTIONS on a game popup on the
// frame; else the styles' buttons closed.
void palace_view_paint(PalaceView* self);
// (0x0057ca80, its slot 0x6c) The pointer at (x, y): the part to choose
// under it, its sound where it may be built and the view repainted, where it
// changed.
void palace_view_hover(PalaceView* self, int32_t x, int32_t y);
// (0x0057c990, its slot 0x74) A click at (x, y): on the part under the
// mouse, with levels to build, a level built there in the style shown (and
// told the other players in a network game); its parts to choose drawn anew
// and the view repainted.
void palace_view_click(PalaceView* self, int32_t x, int32_t y);
// (0x0057c7c0, its slot 0x8c) A key: Return and Escape close it, as do F1 to
// F8, F10 and F11, which it keeps to post on as it closes; 1.
uint32_t palace_view_key(PalaceView* self, int32_t character, int32_t key);
// (0x0057c750, its slot 0xd4) A button: the close button's sound and the
// view unloaded and closed; a style's, its sound and the style shown, with
// its parts to choose drawn and the view repainted where it has levels to
// build.
void palace_view_command(PalaceView* self, int32_t id);
// (0x00475830) The network object's message of a player's palace
// (palace_view_click's level built), to all, where the connection is up.
void mp_send_palace(MpObject* self, int32_t player, uint32_t achievements, const int32_t* parts, int32_t levels_offered, int32_t levels_built, uint32_t built);

} // namespace civ3::ui

namespace civ3::ui {

PalaceView* palace_view_delete(PalaceView* self, uint32_t flags);
PalaceView* palace_view_delete_from_surface(Surface* surface, uint32_t flags);

civ3::PalaceView* palace_view_construct(civ3::PalaceView* self);
uint32_t palace_view_destruct(civ3::PalaceView* self);
uint32_t palace_view_destroy();

} // namespace civ3::ui
