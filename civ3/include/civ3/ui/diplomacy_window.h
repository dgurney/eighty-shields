// The diplomacy screen (civ3/include/civ3/ui/diplomacy_form.h) as a
// window: the methods of its vtable that open and leave it, poll it and
// take its keys, and what only they call.
#pragma once

#include "civ3/ui/diplomacy_form.h"

namespace civ3 {
namespace ui {

// A poll (0x0051b5e0, slot 0x118): the network's; a network game one of
// whose two players has left the game closes the screen; then the
// advisor's words, which fade out a step each 50 ms once they have stood
// their time, and at the last step are said anew, with the screen's sound
// and its paint. 1.
int32_t diplomacy_form_poll(rc::Cpu& c, DiplomacyForm self);

// The window opened (0x00505bb0, slot 0x4): the menu bar dismissed, the
// map's music faded, and for another party than the barbarians its
// culture group's tune started: the early or the late one by the player's
// era, of war or of peace.
void diplomacy_form_open(rc::Cpu& c, DiplomacyForm self, uint32_t how);

// The window left (0x00505da0, slot 0x170, which diplomacy_form_close and
// the network's messages call): no longer open, its modal run ended and
// its window closed, the map's music back and the tune faded, the
// leader's art closed unless `keep_art`. In a network game also the table
// cleared, a meeting's deals ended, and the lists of what can be traded
// and said made anew.
void diplomacy_form_leave(rc::Cpu& c, DiplomacyForm self, uint8_t keep_art);

// Whether the player leaves a meeting, or with war declared, on `other`
// (0x0050dbc0): a popup says that it cannot where a treaty binds the two
// [guess: an alliance], else asks.
bool diplomacy_form_confirm_war(rc::Cpu& c, DiplomacyForm self, int32_t other);

// The player whom `me` talks to, as a popup asks (0x0050df80, for the
// player's own command): of the others in the game that it has met, each
// with its formal name and whether the two are at war; the one chosen, or
// -1 where there is none to choose.
int32_t diplomacy_form_choose_player(rc::Cpu& c, DiplomacyForm self, int32_t me);

// The chat's line sent (0x0051c590), unless it is empty: the field
// emptied, and the line as a network message to the player's own slot and
// to the other's.
void diplomacy_form_send_chat(rc::Cpu& c, DiplomacyForm self);

// A key (0x005072f0, slot 0x8c). Escape and Return close the screen, a
// meeting or a declared war only once the player confirms it; with a person
// in a network game Escape ends the audience for both and Return sends the
// chat's line, as the character 0x60 does anywhere in a network game, and
// with those keys the characters h, a and n send an expression of the
// player's instead [guess]. 1.
int32_t diplomacy_form_key(rc::Cpu& c, DiplomacyForm self, int32_t character, int32_t key);

// A right click (0x0050b830, slot 0x80), then the screen's paint. While the
// two trade, on a row of the lists of what can be traded (ours alone with
// a person): the Civilopedia at the treaties' concept for the first three
// categories and their items, at the resources' concepts for theirs, at a
// resource's or a technology's page for its item. On an offer of gold on
// the table: a popup asks its amount anew; none takes the offer off the
// table, one beyond the side's treasury (of a lump sum [guess]) is
// refused, another replaces it, and the player's choices are made anew.
void diplomacy_form_right_click(rc::Cpu& c, DiplomacyForm self, int32_t x, int32_t y);

// A key's press or release (0x00507290, slot 0x148): Tab's, the voice
// chat's key, starts the player's transmission to the other and ends it;
// then the window's.
void diplomacy_form_route_key(rc::Cpu& c, DiplomacyForm self, int32_t key, uint32_t down);

// Its pictures and names read (0x00504da0), as a game starts: each picture
// that the scenario resolves to another path than the one read last (the
// screen's three, the two arrows, a network game's, the categories' icons
// and the advisor's box) into its sprites; then from Text\diplomacy.txt
// the names of the AI's moods, of the categories and of the treaties',
// alliances', embargoes', maps', contacts' and gold's items, in lists made
// anew, until a section is missing.
void diplomacy_form_load_art(rc::Cpu& c, DiplomacyForm self);

// The deleting destructors of the form (0x00504670, slot 0x0) and of its
// surface's part (0x0051c990, the form's 0x274).
DiplomacyForm diplomacy_form_delete(rc::Cpu& c, DiplomacyForm self, uint32_t flags);
DiplomacyForm diplomacy_form_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags);

// The deleting destructors of the screen's own copy of the TripleList's
// class, the player's choices: a node's (0x0051c8d0), and the list's
// (0x0051c8f0), which deletes its nodes.
TripleNode message_node_delete(rc::Cpu& c, TripleNode self, uint32_t flags);
TripleList message_list_delete(rc::Cpu& c, TripleList self, uint32_t flags);
// The screen set as at its start (0x00505670, which its constructor, the
// tables' load and a save's load call): no other party, meeting (1), every
// flag, hover and first row cleared, the offers and the player's choices
// deleted, the other's words none; the categories tradable on both sides,
// the lists' items on neither, as many as each kind's table holds.
void diplomacy_form_reset(rc::Cpu& c, DiplomacyForm self);

// The meeting ended (0x00517150): no longer meeting, and the deals between
// the two that it left ended on both sides, or in a network game sent to
// end.
void diplomacy_form_end_meeting(rc::Cpu& c, DiplomacyForm self);

// A choice appended to the list (0x0051c860): a node of the message, its
// argument and its lines, of the screen's node class. A failed allocation
// leaves no node, whose links the original writes even so.
void message_list_append(rc::Cpu& c, TripleList self, int32_t message, int32_t arg, int32_t lines);

// The screen's idle (0x0051b4e0, which the window's run takes): the
// global form's parts drawn since it last ran put on the screen
// (0x0051b270). Where the window is shown, the leader's art first drawn
// anew into its surface and that copied onto the form's; then the
// messages pumped. The whole window where it was drawn whole, else each
// part drawn again (the player's choices, taller in a trade, their list,
// ours, both shorter by the chat in a network game with a person, the
// table, the advisor's words and the expressions, whose height is the
// radio buttons') and always the leader's. The flags cleared; 1.
int32_t diplomacy_form_show_drawn(rc::Cpu& c, DiplomacyForm self);
int32_t diplomacy_form_idle(rc::Cpu& c);

} // namespace ui

namespace net {

// DirectPlay Voice's errors that the game answers itself.
inline constexpr uint32_t dverr_not_initialized = 0x80150169, dverr_invalid_target = 0x80150087;
// IDirectPlayVoiceClient::SetTransmitTargets.
inline constexpr uint32_t voice_set_transmit_targets = 0x2c;

// The voice chat's transmission aimed at the session's player `id`
// (0x0049bd20): an error where the voice chat is not up, or the id is
// none, the player's own or no peer's; else the client's error, or 0.
uint32_t voice_transmit_to(rc::Cpu& c, uint32_t id);

} // namespace net
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_poll, diplomacy_form_poll);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_open, diplomacy_form_open);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_leave, diplomacy_form_leave);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_confirm_war, diplomacy_form_confirm_war);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_choose_player, diplomacy_form_choose_player);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_send_chat, diplomacy_form_send_chat);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_key, diplomacy_form_key);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_route_key, diplomacy_form_route_key);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_right_click, diplomacy_form_right_click);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_load_art, diplomacy_form_load_art);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_delete, diplomacy_form_delete);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_surface_delete, diplomacy_form_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::message_node_delete, message_node_delete);
CIV3_NATIVE(thiscall, civ3::ui::message_list_delete, message_list_delete);
CIV3_NATIVE(thiscall, civ3::ui::message_list_append, message_list_append);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_end_meeting, diplomacy_form_end_meeting);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_reset, diplomacy_form_reset);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_show_drawn, diplomacy_form_show_drawn);
CIV3_NATIVE(cdecl, civ3::ui::diplomacy_form_idle, diplomacy_form_idle);
CIV3_NATIVE(cdecl, civ3::net::voice_transmit_to, voice_transmit_to);
