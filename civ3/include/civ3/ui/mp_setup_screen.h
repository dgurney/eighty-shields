// The network game's setup screen (civ3/include/civ3/net/mp_setup.h): its
// life, its run from the main menu, its drawing, its input and its checks
// before Launch (civ3/ui/mp_setup_*.cpp); and the in-game screen that a
// network game's start runs (mp_setup_screen).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_setup.h"
#include "civ3/ui/game_popup.h"
#include "civ3/guest/view.h"

namespace civ3::ui {

// Its life (civ3/ui/mp_setup_session.cpp): its constructor (0x00496010,
// its form, sprites, buttons, pickers, surface, chat field and scroll
// bars), its destructor (0x00496220), its deleting destructor (slot 0 of
// mp_session_vtable, 0x004966d0, and the same from its surface's slot 3,
// 0x004961d0), its pickers' constructor (0x004961e0) and destructor
// (0x00496200), and a player's record's constructor (0x00495fa0).
MpSession mp_session_construct(MpSession self);
void mp_session_destruct(MpSession self);
MpSession mp_session_delete(MpSession self, int32_t flags);
MpSession mp_session_delete_from_surface(Surface surface, int32_t flags);
MpSetupSlot mp_setup_slot_construct(MpSetupSlot self);
void mp_setup_slot_destruct(MpSetupSlot self);
mp_player::Record mp_player_record_construct(mp_player::Record self);

// The most players the screen takes (0x004966b0, which its callers call
// with the screen in ecx, unread): the map's, at most the scenario's
// civilizations less random.
int32_t mp_session_player_limit();

// The static objects' initialisers and destructors (0x00484620 to
// 0x004846c0): the screen's, an empty one's, the players' records' and the
// slots of names'.
uint32_t mp_session_static_initialize();
void mp_session_static_destroy();
uint32_t mp_empty_static_initialize();
void mp_empty_static_destroy();
uint32_t mp_player_records_static_initialize();
void mp_player_records_static_destroy();
void mp_slots_static_initialize();

// A record's place traded with another's (0x004847f0), and the records put
// in order before the game starts (0x00494220): the played slots before
// the open and closed, the scenario's players and leaders with them, or a
// saved game's records at their players' places.
void mp_player_record_swap(mp_player::Record self, mp_player::Record other);
void mp_sort_player_records();

// The game's start after Launch (0x00494630, civ3/ui/mp_setup_start.cpp),
// its two arguments unread: a new game made from the setup (its rules and
// limits, its map, its players, each host's start seen) or a saved one's
// players taken; then the wait for the other machines under a popup, and
// the turns started. 1 unless the game is to quit.
uint32_t mp_setup_screen(int32_t, int32_t);
// A new multiplayer game's players (0x005a1b20): the game reset, the
// records' custom names, civilizations (random ones drawn), start
// locations by the sea, colours, a scenario's alliances and embassies.
void mp_start_players();
// The start's waiting popup's destructor (0x00495870): the game popup's, as
// popup_destruct inlines its members. Only its deleting destructor and the
// start's unwinding call it; the start inlines its own (mp_setup_start.cpp).
void mp_waiting_popup_destruct(GamePopup self);
// Its deleting destructor (0x00495a50), and its surface part's thunk
// (0x00495f70, Form::surface_at into it), which its vtables hold.
GamePopup mp_waiting_popup_delete(GamePopup self, int32_t flags);
GamePopup mp_waiting_popup_surface_delete(Surface surface, int32_t flags);

// Its reset and run from the main menu (civ3/ui/mp_setup_run.cpp): the
// reset (0x004858f0) makes and fills the screen; the run (0x00486710)
// makes it again for the game's type, runs it, and keeps its choices: the
// new game's rules, the preferences' setup, the network object's type and
// timer; then forgets a join, and resets the game where it was not
// started. The run's result (MpSessionLayout::result).
uint8_t mp_session_reset(MpSession self);
int32_t mp_session_run(MpSession self);
// Its art (0x00485a90): the background, the ready buttons' and others'
// images, and Game Limits' from the Civilopedia's description box.
void mp_session_load_art(MpSession self);
// Its set-up (0x00485d30): its state cleared, its spots placed, the chat's
// field, the scroll bars, the messages emptied, Game Limits, the host's
// rules, a join's connect (0 where it fails, after its popup), a mode's
// victory rule and the close box. 1, or 0.
uint8_t mp_session_set_up(MpSession self);
// The host's ready buttons (0x004865d0), and the local player's row's mark
// (0x00486650).
void mp_session_make_ready_buttons(MpSession self);
void mp_session_place_own_row(MpSession self);
// The pickers' choices: the civilizations' (0x0048f5c0), random chosen;
// the game's settings (0x0048ac90), with the players' and the defaults;
// the players' slots (0x0048b340, whose argument nothing reads): open,
// closed, the AI, and in a hotseat or e-mail game the record's leader or
// "Add Human Player". The turn timer's (0x0048aaf0) is net::session_make_speed_picker.
void mp_session_fill_civs(MpSession self);
void mp_session_fill_settings(MpSession self);
void mp_session_fill_players(MpSession self, int32_t unused);

// Its drawing (civ3/ui/mp_setup_draw.cpp): the paint (slot 0x58 of
// mp_session_vtable, 0x00486990): the frame, the settings as the host or
// the others see them, and the messages; the frame (0x00486a70): the
// background, the titles and headings, the game's name, the buttons'
// texts, the local row's mark and the other hosts', the rules and the
// players' numbers; the players' numbers (0x0048a500); the rules' list,
// five rows of it from the scroll bar's place (0x0048a820); and the
// messages, the newest at the foot (0x00492df0).
void mp_session_draw(MpSession self);
void mp_session_draw_frame(MpSession self);
void mp_session_draw_numbers(MpSession self);
void mp_session_draw_rules(MpSession self);
void mp_session_draw_messages(MpSession self);
// The settings as the host sees them while not ready (0x00487590): the
// settings' pickers, or a scenario's or saved game's texts for the map's;
// the players' and civilizations' pickers, the hosts' rows as texts, and
// a saved game's players.
void mp_session_draw_host_settings(MpSession self);
// The settings as texts (0x00488ca0), as the other machines and a ready
// host see them, with the players' rows: a hotseat or e-mail game's, a
// saved network game's, or a new network game's, whose own row keeps its
// civilization's picker while it is not ready.
void mp_session_draw_settings(MpSession self);

// Its input (civ3/ui/mp_setup_input.cpp), its vtable's slots
// (MpSession::Slot): the wheel over the rules or the messages (0x00493210),
// the mouse's move (0x0048f250), with the rules' hit (0x0048e450), which a
// hover marks and a click turns on or off, and the mouse's leave
// (0x0048f210, which leaves 0xffffff00 in eax); a scroll bar's change
// (0x004931b0) and a key (0x0048b690): Return sends the chat's line,
// Escape drops this machine's player and leaves. 1.
void mp_session_wheel(MpSession self, int32_t delta, int32_t x, int32_t y);
void mp_session_mouse_move(MpSession self, int32_t x, int32_t y);
void mp_session_rules_hit(MpSession self, int32_t x, int32_t y, int32_t hovering);
uint32_t mp_session_mouse_leave(MpSession self, int32_t x, int32_t y);
void mp_session_scrolled(MpSession self, int32_t bar, int32_t position);
uint32_t mp_session_key_down(MpSession self, int32_t character, int32_t key);

// The left click (slot 0x74, 0x0048bdf0): the pickers closed; then, by its
// place, the names of this machine's player's leader, its readiness,
// its number, the game's name, Launch after the checks below (a network
// game's setup and records sent to each machine, or a hotseat or e-mail
// game started), a rule, or an AI's or a person's number.
void mp_session_left_up(MpSession self, int32_t x, int32_t y);
// The right click (slot 0x80, 0x0048d200): the local player's number, or
// an AI's or a person's, back by one.
void mp_session_right_up(MpSession self, int32_t x, int32_t y);
// A button's command (slot 0xd4, 0x00491db0): Game Limits (0x10), the
// close box (0x11), which drops this machine's player and leaves, or the
// host's kick of the player in a row (0 to 7).
void mp_session_command(MpSession self, int32_t id);

// The checks before Launch (civ3/ui/mp_setup_checks.cpp), each a popup of
// the script's key where the slots do not allow the game, and whether they
// do: every machine's setup received, not in a scenario or loaded game, nor
// within 7 s of Launch (0x00496610, MP_NO_EXIT where `tell`); every host
// ready (0x00493140, MP_NOT_EVERYONE_READY where `tell`); no AI in a game
// of type 2 (0x00493c60, MP_NO_AI_IN_TURNLESS); no two players of the same
// number (0x00493d80); no two players of the same civilization
// (0x00493cc0, MP_NO_SAME_RACES); no person's slot in a network game, and
// no other machine in a hotseat or e-mail game (0x0048dc10,
// MP_HOTSEAT_PLAYER_IN_NORMAL_GAME, MP_OTHER_PLAYERS_CONNECTED); not more
// players than the scenario's leaders or eight (0x0048dba0,
// MP_TOO_MANY_PLAYERS); and every machine's setup received but by e-mail
// (0x004965a0, MP_NO_EXIT). And the world's size made large enough for
// the players (0x00495f00).
uint8_t mp_session_check_exit(MpSession self, uint8_t tell);
uint8_t mp_session_check_ready(MpSession self, uint8_t tell);
uint8_t mp_session_check_turnless_ai(MpSession self);
uint8_t mp_session_check_numbers(MpSession self);
uint8_t mp_session_check_races(MpSession self);
uint8_t mp_session_check_people(MpSession self);
uint8_t mp_session_check_player_count(MpSession self);
uint8_t mp_session_check_all_received(MpSession self);
void mp_session_fit_world_size(MpSession self);

// The pickers' own slots (civ3/ui/mp_setup_pickers.cpp): a picker's open
// (slot 0 of mp_setup_slot_vtable, 0x00484a00), the others closed and a
// civilization's choices made anew; and its choice (slot 8, 0x00484dc0):
// the settings taken (0x0048fc80), and the game mode's: a standard game,
// a scenario, a saved game asked of every machine, or the tournament.
// A loaded game's players taken (0x0048dd40), and a slot's leader of a
// scenario (0x00490280).
void mp_setup_slot_open(MpSetupSlot self);
void mp_setup_slot_chosen(MpSetupSlot self);
void mp_session_settings_changed(MpSession self, int32_t id);
void mp_session_take_loaded_players(MpSession self);
// (0x00493b40) The scenario at `path` loaded for the session, and sent to
// the other machines' people: whether it loaded.
uint8_t mp_session_load_scenario(MpSession self, gaddr<const char> path);
void mp_session_take_leader(MpSession self, int32_t slot);
// The names of a record's leader (0x0048e6a0, "Customize Your Tribe"),
// asked until they are not empty and no other machine's player has the
// same name; then the machine's name in the session set to it.
void mp_session_name_leader(MpSession self, int32_t record);

} // namespace civ3::ui

