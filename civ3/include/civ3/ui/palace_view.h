// The palace's view (the global palace_view, civ3/include/civ3/game/palace.h's
// PalaceView): the screen on which a player builds a level of its palace, a
// part of one of five styles at a place of the picture (civ3/ui/palace_view.cpp).
#pragma once

#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/palace.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The network's message of a player's palace (mp_send_palace's, of kind
// 0x62): the head that mp_message_make fills, then the palace's fields as
// the sender's palace holds them.
struct PalaceMessageLayout {
	uint8_t head[0x30];                // 0x00
	int32_t player;                    // 0x30
	uint32_t achievements;             // 0x34
	int32_t parts[32];                 // 0x38
	int32_t levels_offered;            // 0xb8
	int32_t levels_built;              // 0xbc
	uint32_t built;                    // 0xc0
};
static_assert(offsetof(PalaceMessageLayout, player) == 0x30);
static_assert(offsetof(PalaceMessageLayout, parts) == 0x38);
static_assert(offsetof(PalaceMessageLayout, levels_offered) == 0xb8);
static_assert(offsetof(PalaceMessageLayout, built) == 0xc0);
static_assert(sizeof(PalaceMessageLayout) == 0xc4);

struct PalaceMessage : View<PalaceMessage, PalaceMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, achievements, parts, levels_offered, levels_built, built)

	static constexpr net::MessageKind kind = net::MessageKind::palace;
};

} // namespace civ3

namespace civ3::ui {

// (0x0057c8a0) The view of `palace`, shown and run: the right-click menu
// dismissed first in a network game, the screen player's culture group's
// style the first time, the view loaded (palace_view_load) and, where it
// loaded, its parts to choose drawn and the view opened and run; then a key
// that closed it posted on to the game's window.
void palace_view_show(rc::Cpu& c, PalaceView self, Palace palace);
// (0x0057b540) The style none, so that the next showing takes the screen
// player's.
void palace_view_reset(rc::Cpu& c, PalaceView self);
// (0x0057b550) Its surface of the parts to choose made at the screen's size
// and filled with 0xff, its window the screen's size, its picture
// (art\PalaceView\bkgr.pcx) read, and of each style from Text\PalaceView.txt
// its parts' sprites (PVFNAME_), the places each needs built first
// (PVRULES_, a string of 0 and 1 a part) and its button's three pictures
// (PVICONS_); then the parts' places (PV_SPRITE_XLOCS and _YLOCS) and its
// close button at the picture's top right. 0, or 1 where its window, a
// section, a picture or a line is missing or wrong, which leaves what was
// read so far.
int32_t palace_view_load(rc::Cpu& c, PalaceView self);
// (0x0057bff0) What the load made let go of, and the form reset.
void palace_view_unload(rc::Cpu& c, PalaceView self);
// (0x0057c0d0, its slot 0x58) Its paint: unless it loaded, closed; else the
// picture centred on the screen, the parts built at their places in their
// styles, the part under the mouse shaded over its place where it may be
// built, the close button made; with levels to build and places left, the
// styles' buttons made (the style shown's pictured as pressed) and the first
// time for the screen player PALACE_INSTRUCTIONS on a game popup on the
// frame; else the styles' buttons closed.
void palace_view_paint(rc::Cpu& c, PalaceView self);
// (0x0057ca80, its slot 0x6c) The pointer at (x, y): the part to choose
// under it, its sound where it may be built and the view repainted, where it
// changed.
void palace_view_hover(rc::Cpu& c, PalaceView self, int32_t x, int32_t y);
// (0x0057c990, its slot 0x74) A click at (x, y): on the part under the
// mouse, with levels to build, a level built there in the style shown (and
// told the other players in a network game); its parts to choose drawn anew
// and the view repainted.
void palace_view_click(rc::Cpu& c, PalaceView self, int32_t x, int32_t y);
// (0x0057c7c0, its slot 0x8c) A key: Return and Escape close it, as do F1 to
// F8, F10 and F11, which it keeps to post on as it closes; 1.
uint32_t palace_view_key(rc::Cpu& c, PalaceView self, int32_t character, int32_t key);
// (0x0057c750, its slot 0xd4) A button: the close button's sound and the
// view unloaded and closed; a style's, its sound and the style shown, with
// its parts to choose drawn and the view repainted where it has levels to
// build.
void palace_view_command(rc::Cpu& c, PalaceView self, int32_t id);
// (0x00475830) The network object's message of a player's palace
// (palace_view_click's level built), to all, where the connection is up.
void mp_send_palace(rc::Cpu& c, MpObject self, int32_t player, uint32_t achievements, gaddr<const int32_t> parts,
                    int32_t levels_offered, int32_t levels_built, uint32_t built);

} // namespace civ3::ui

namespace civ3::palaces {

// (0x0057cd10) All the levels earned taken as offered.
void upgrade(rc::Cpu& c, Palace self);
// (0x0057cd30) Whether a level earned is still to be offered: fewer offered
// than earned, and than the places of the view's styles (at least 17).
bool can_upgrade(rc::Cpu& c, Palace self);
// (0x0057cd70) As a new game finds it: no achievements, no parts built and
// no levels; the levels offered are left.
void reset(rc::Cpu& c, Palace self);

} // namespace civ3::palaces

CIV3_NATIVE(thiscall, civ3::ui::palace_view_show, palace_view_show);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_reset, palace_view_reset);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_load, palace_view_load);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_unload, palace_view_unload);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_paint, palace_view_paint);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_hover, palace_view_hover);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_click, palace_view_click);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_key, palace_view_key);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_command, palace_view_command);
CIV3_NATIVE(thiscall, civ3::ui::mp_send_palace, mp_send_palace);
CIV3_NATIVE(thiscall, civ3::palaces::upgrade, palace_upgrade);
CIV3_NATIVE(thiscall, civ3::palaces::can_upgrade, palace_can_upgrade);
CIV3_NATIVE(thiscall, civ3::palaces::reset, palace_reset);
