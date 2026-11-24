// The staging screen's setup (#238): its poll and the handler of the setup's
// messages, what they send (net/setup_messages.h), the files a game
// transfers, the records' and the setup's changes that the handler and the
// setup screen share, and the game's start from the setup. The sources are
// civ3/net/session_poll.cpp, setup_handle.cpp, setup_senders.cpp,
// transfers.cpp, setup_records.cpp, setup_start.cpp and resynch.cpp.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_session.h"
#include "civ3/net/senders.h"
#include "civ3/net/setup_messages.h"
#include "civ3/guest/view.h"

namespace civ3::net {

// ---------------------------------------------------------------- the poll and the handler

// (0x0048b7e0, mp_session_poll) The staging screen's tick while no game runs
// (game_popup_poll): the network's messages taken in (the layer's receive,
// 0x00495b00, which ends the tick where it says so), the slots' widgets of
// the machines gone closed, the screen drawn again every three seconds, and
// every five what is due to each machine sent (records, scenarios, the
// setup, the saved game's queries) with the records to all; then one of the
// setup's messages handled, and the countdown's lines, sounds and end.
// Always 1.
int32_t session_poll(rc::Cpu& c, MpSession self);
// (0x00490400, mp_session_handle) A setup message (net/setup_messages.h) acted
// on.
void session_handle(rc::Cpu& c, MpSession self, MessageHead message);

// ---------------------------------------------------------------- the log and the players

// (0x00491460, mp_session_add_line) `text` added to the log's ring in
// `colour`, and the log's scroll bar shown to its end, or hidden while the
// lines shown are fewer than five.
void session_add_line(rc::Cpu& c, MpSession self, gaddr<const char> text, uint32_t colour);
// (0x004917c0, mp_session_add_player) On the host, a machine's joining as
// `name` with DirectPlay id `id`: the first free slot from 2 (1 for the
// host's own id) made its record, "<name> has joined the game." in the log
// and to the other machines, and the records due; where no slot is free or
// the countdown runs, the machine told the session is full by the layer
// (0x0049b290) instead.
void session_add_player(rc::Cpu& c, MpSession self, gaddr<const char> name, uint32_t id);
// (0x00491be0, mp_session_player_left) A machine of id `id` gone: "<name>
// has left the game." in the log or to the other machines, and its slot to
// every machine (kind 5). `name` is not read.
void session_player_left(rc::Cpu& c, MpSession self, gaddr<const char> name, uint32_t id);
// (0x00491590, mp_session_remove_player) The record of `slot` emptied and
// its widget closed; the screen ended where it is this machine's (kicked)
// or the host's (host_left, every record emptied).
void session_remove_player(rc::Cpu& c, MpSession self, int32_t slot);
// (0x00492c10, mp_session_send_chat) The chat's field, where it is not
// empty, sent as "<name>:>  <text>" to every machine with its record, and
// the field emptied.
void session_send_chat(rc::Cpu& c, MpSession self);
// (0x0048aaf0, mp_session_make_speed_picker) On the host, the picker of the
// game's speed made anew: Slow, Normal and Fast, and None but in a game of
// type 2, the setup's speed chosen.
void session_make_speed_picker(rc::Cpu& c, MpSession self);

// ---------------------------------------------------------------- the senders

// (0x0048fa60, mp_send_game_setup) On the host, the setup with this
// version (mp_setup.h) to every machine. The argument is not read.
void send_game_setup(rc::Cpu& c, MpSession self, int32_t unused);
// (0x0048fb30, mp_send_player) The record of `slot` to every machine, by
// this machine where it is its own or on the host, where the record has an
// id or a kind other than remote. The second argument is not read.
void send_player(rc::Cpu& c, MpSession self, int32_t slot, int32_t unused);
// (0x0048f7d0, mp_send_records) `mode` 2 marks the records due; 1 sends
// them only where they were; otherwise, and then, the host's setup and
// every record to every machine, and on the host the files owed to those
// that joined (the rules for a new map, the scenario for a scenario's).
void send_records(rc::Cpu& c, MpSession self, int32_t mode);

// ---------------------------------------------------------------- the files

// (0x00493300, mp_send_save_file) The saved game `path`, compressed into
// iskeuvha.tmp, to the machine of record `to`, and this machine ready.
void send_save_file(rc::Cpu& c, MpSession self, int32_t to, gaddr<const char> path);
// (0x00493480, mp_send_rules_file) The rules (conquests.biq, or civ3F.bix
// for the scenario's default rules of kind 2), compressed into MPRules.tmp,
// to the machine of record `to`.
void send_rules_file(rc::Cpu& c, int32_t to);
// (0x004935b0, mp_send_scenario_file) The scenario's file, compressed into
// MPScenario.tmp, to the machine of record `to`, and this machine ready.
void send_scenario_file(rc::Cpu& c, MpSession self, int32_t to);
// (0x00493730, mp_receive_rules_file) The host's rules written to
// MPRules.tmp: for the scenario's own rules (`defaults` 0) loaded as the
// scenario, else, for a scenario of default rules, the defaults loaded;
// with the log's line of which.
void receive_rules_file(rc::Cpu& c, MpSession self, gaddr<const uint8_t> data, uint32_t size, int32_t defaults);
// (0x004938d0, mp_receive_scenario_file) The host's scenario written to
// MPScenario.tmp and loaded as `path` (with MPRules.tmp's rules where the
// host sent the scenario's own), and the log's line of it.
void receive_scenario_file(rc::Cpu& c, MpSession self, gaddr<const uint8_t> data, uint32_t size,
                           gaddr<const char> path);
// (0x00493a30, mp_receive_save_file) The host's saved game written to
// MPSave.tmp and loaded, the default rules loaded again where neither the
// save nor the scenario before it had a setup of kind 2, on a machine that
// does not host; the game's preferences kept.
void receive_save_file(rc::Cpu& c, MpSession self, gaddr<const uint8_t> data, uint32_t size);
// (0x0059aa50, scenario_file_is_tournament) Whether MPScenario.tmp's
// Adler-32 is one of five scenarios' [guess: the tournament's].
bool scenario_file_is_tournament(rc::Cpu& c);
// (0x0059b3b0, scenario_write_temp) The scenario written to `path`, or to
// bic__out.tmp without one, its LEAD records left out unless it has its
// own default rules that it loaded.
void scenario_write_temp(rc::Cpu& c, Scenario self, gaddr<const char> path);
// (0x0059b420, scenario_load_temp) The scenario loaded from `path`, or from
// bic__in_.tmp without one.
void scenario_load_temp(rc::Cpu& c, Scenario self, gaddr<const char> path);

// ---------------------------------------------------------------- the records and the setup

// (0x00493e10, mp_records_take_leaders) Each LEAD record's name, where it has
// one, and gender into the record of its player (1 on).
void records_take_leaders(rc::Cpu& c);
void close_setup_pickers(rc::Cpu& c, MpSession session);
// (0x00493ea0, mp_session_take_leader_civs) Each slot's civilization (1 to
// the civilizations less one and the map's count) from its leader where a
// person or the AI plays it, its picker chosen so, and this machine's
// record due.
void session_take_leader_civs(rc::Cpu& c, MpSession self);
// (0x00493f40, mp_setup_take_game_rules) The scenario's GAME record's limits
// and victory conditions into the setup.
void setup_take_game_rules(rc::Cpu& c);
// (0x00494000, mp_setup_take_rules_flags) The setup's rules from the GAME
// record's, unless it keeps the default rules and victory conditions; and
// every rule on for a saved game's start.
void setup_take_rules_flags(rc::Cpu& c, MpSession self);
// (0x00494050, mp_setup_take_difficulty) The human leader's difficulty into
// the setup, where it has one.
void setup_take_difficulty(rc::Cpu& c);
// (0x00494070, mp_records_take_save_players) For a saved game's start, this
// machine's record takes the saved game's player whose leader's name is
// its own, and is due.
void records_take_save_players(rc::Cpu& c, MpSession self);

// ---------------------------------------------------------------- the game

// (0x0048dde0, mp_setup_start_game) The game started from the setup: its
// limits and rules, a saved game's players out of the game where their slots
// are, or a new game's civilizations drawn for the random slots, the map
// generated or the scenario's set up, and the players started.
void setup_start_game(rc::Cpu& c, MpSession self);
// (0x00468690, mp_restart) The network object's steps, messages, turn and
// queues reset for a resynchronisation's saved game.
void mp_restart(rc::Cpu& c, MpObject self);
// (0x00478eb0, mp_apply_resynch) A resynchronisation's saved game loaded,
// this machine's rules, screen player and preferences kept around it.
void apply_resynch(rc::Cpu& c, MpObject self, ResynchMessage message);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::session_poll, mp_session_poll);
CIV3_NATIVE(thiscall, civ3::net::session_handle, mp_session_handle);
CIV3_NATIVE(thiscall, civ3::net::session_add_line, mp_session_add_line);
CIV3_NATIVE(thiscall, civ3::net::session_add_player, mp_session_add_player);
CIV3_NATIVE(thiscall, civ3::net::session_player_left, mp_session_player_left);
CIV3_NATIVE(thiscall, civ3::net::session_remove_player, mp_session_remove_player);
CIV3_NATIVE(thiscall, civ3::net::session_send_chat, mp_session_send_chat);
CIV3_NATIVE(thiscall, civ3::net::session_make_speed_picker, mp_session_make_speed_picker);
CIV3_NATIVE(thiscall, civ3::net::send_game_setup, mp_send_game_setup);
CIV3_NATIVE(thiscall, civ3::net::send_player, mp_send_player);
CIV3_NATIVE(thiscall, civ3::net::send_records, mp_send_records);
CIV3_NATIVE(thiscall, civ3::net::send_save_file, mp_send_save_file);
CIV3_NATIVE(stdcall, civ3::net::send_rules_file, mp_send_rules_file);
CIV3_NATIVE(thiscall, civ3::net::send_scenario_file, mp_send_scenario_file);
CIV3_NATIVE(thiscall, civ3::net::receive_rules_file, mp_receive_rules_file);
CIV3_NATIVE(thiscall, civ3::net::receive_scenario_file, mp_receive_scenario_file);
CIV3_NATIVE(thiscall, civ3::net::receive_save_file, mp_receive_save_file);
CIV3_NATIVE(cdecl, civ3::net::scenario_file_is_tournament, scenario_file_is_tournament);
CIV3_NATIVE(thiscall, civ3::net::scenario_write_temp, scenario_write_temp);
CIV3_NATIVE(thiscall, civ3::net::scenario_load_temp, scenario_load_temp);
CIV3_NATIVE(cdecl, civ3::net::records_take_leaders, mp_records_take_leaders);
CIV3_NATIVE(thiscall, civ3::net::session_take_leader_civs, mp_session_take_leader_civs);
CIV3_NATIVE(cdecl, civ3::net::setup_take_game_rules, mp_setup_take_game_rules);
CIV3_NATIVE(thiscall, civ3::net::setup_take_rules_flags, mp_setup_take_rules_flags);
CIV3_NATIVE(cdecl, civ3::net::setup_take_difficulty, mp_setup_take_difficulty);
CIV3_NATIVE(thiscall, civ3::net::records_take_save_players, mp_records_take_save_players);
CIV3_NATIVE(thiscall, civ3::net::setup_start_game, mp_setup_start_game);
CIV3_NATIVE(thiscall, civ3::net::mp_restart, mp_restart);
CIV3_NATIVE(thiscall, civ3::net::apply_resynch, mp_apply_resynch);
