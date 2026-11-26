// The diplomacy screen's drawing and its answer to the mouse's moves
// (civ3/ui/diplomacy_draw.cpp, diplomacy_table.cpp, diplomacy_mouse.cpp).
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/diplomacy_form.h"

namespace civ3::ui {

// An item's name in the screen's lists (0x0050e4a0), added to `out`: the
// label its list gives, if any, else by its kind a resource's, a tech's, a
// city's or a unit's (its own, else its type's, with its nation's in
// brackets); none for others or for a city or a unit the lists lack. The
// last two of the item's words go unread.
void diplomacy_form_print_tradable_item_name(rc::Cpu& c, DiplomacyForm self, gaddr<char> out, int32_t kind, int32_t id,
                                             gaddr<const char> label, uint32_t, uint32_t);
// The civilization record's slot that gives its name (civilization_get_name).
inline constexpr uint32_t civilization_get_name_slot = 0xc;

// An item of a deal as text (0x0050e6a0), added to `out`: "Alliance",
// "Embargo" or "Contact" and the third player's civilization, an amount of
// gold (with the item's name in brackets unless it is the item 1), or else
// the item's name in the screen's lists.
void deal_item_text(rc::Cpu& c, DiplomacyForm self, gaddr<char> out, int32_t kind, int32_t id, int32_t amount);

// The entry 0x44 of the player's colours at half its brightness, as a pixel
// of the screen's format (0x0055a460).
uint32_t player_dim_color(rc::Cpu& c, Player p);

// The screen drawn (0x00507470, its vtable's slot 0x58, C3X's
// DiploForm_m22_Draw): cleared, then with a person its picture, the table,
// our list and, outside a hotseat game, the expressions; with an AI the
// picture of its mode (the table too for a proposal, the table and both
// lists for a trade), the foreign advisor's head by era and advice, the
// advisor's words, the other's words and the player's choices. The leader's
// art is copied in where the window is shown.
void diplomacy_form_draw(rc::Cpu& c, DiplomacyForm self);

// The foreign advisor's box (0x005182f0): its picture, the advisor's words in
// their shade of grey, and "More" in red at its right.
void diplomacy_form_draw_advice(rc::Cpu& c, DiplomacyForm self);

// The other party's words (0x005184f0): its civilization's formal name with
// its mood toward the player in brackets (and, with the debug bits' 4
// outside a network game, its attitude), in its colour, or grey once a
// trade has ended; then what it says.
void diplomacy_form_draw_their_message(rc::Cpu& c, DiplomacyForm self);

// The player's choices of what to say (0x005187a0), their last line on the
// ninth row: grey once a trade has ended; the one under the mouse, or else
// the last where it takes one line, blue, or red where it ends the talk or
// brings war; the others black.
void diplomacy_form_draw_our_choices(rc::Cpu& c, DiplomacyForm self);

// The table (0x00519500). While the two trade: with a person the buttons'
// words and who has accepted; the tabs; the offers of both sides from their
// first rows shown, the one under the mouse blue (a treaty's on both
// sides), with their arrows; how long the deal lasts where an offer lasts;
// and the two sides' heads ("We Offer"). While it shows the deals in force:
// the tabs, each deal's items of both sides side by side, greyer the fewer
// turns they are bound for, with those turns in brackets, the deal under
// the mouse blue once it can be ended; the arrows and the heads.
void diplomacy_form_draw_table(rc::Cpu& c, DiplomacyForm self);

// A network game's expressions (0x0051c3e0): the three radio buttons, the
// one under the mouse and the one chosen marked, and with `labels` their
// names and the title.
void diplomacy_form_draw_expressions(rc::Cpu& c, DiplomacyForm self, bool labels);

// The mouse moved (0x0050c190, the vtable's slot 0x6c): what it is over
// found anew (a choice, a row of each list, a row of the table, an
// expression), the Civilopedia's cursor set over an item that has an entry
// where the preferences ask for it, the force feedback's effects played, and
// the parts whose row changed drawn again (the whole screen in a network
// game).
void diplomacy_form_mouse_move(rc::Cpu& c, DiplomacyForm self, int32_t x, int32_t y);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::deal_item_text, deal_item_text);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_print_tradable_item_name, diplomacy_form_print_tradable_item_name);
CIV3_NATIVE(thiscall, civ3::ui::player_dim_color, player_dim_color);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw, diplomacy_form_draw);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_advice, diplomacy_form_draw_advice);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_their_message, diplomacy_form_draw_their_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_our_choices, diplomacy_form_draw_our_choices);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_table, diplomacy_form_draw_table);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_expressions, diplomacy_form_draw_expressions);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_mouse_move, diplomacy_form_mouse_move);
