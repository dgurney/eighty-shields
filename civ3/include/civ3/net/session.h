// The staging screen's setup: its poll and the handler of the setup's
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

// ---------------------------------------------------------------- the log and the players

// ---------------------------------------------------------------- the senders

// ---------------------------------------------------------------- the files

// (0x00493480, mp_send_rules_file) The rules (conquests.biq, or civ3F.bix
// for the scenario's default rules of kind 2), compressed into MPRules.tmp,
// to the machine of record `to`.
void send_rules_file(int32_t to);
// (0x0059aa50, scenario_file_is_tournament) Whether MPScenario.tmp's
// Adler-32 is one of five scenarios' [guess: the tournament's].
bool scenario_file_is_tournament();
// (0x0059b3b0, scenario_write_temp) The scenario written to `path`, or to
// bic__out.tmp without one, its LEAD records left out unless it has its
// own default rules that it loaded.
void scenario_write_temp(Scenario* self, const char* path);
// (0x0059b420, scenario_load_temp) The scenario loaded from `path`, or from
// bic__in_.tmp without one.
void scenario_load_temp(Scenario* self, const char* path);

// ---------------------------------------------------------------- the records and the setup

// (0x00493e10, mp_records_take_leaders) Each LEAD record's name, where it has
// one, and gender into the record of its player (1 on).
void records_take_leaders();
// (0x00493f40, mp_setup_take_game_rules) The scenario's GAME record's limits
// and victory conditions into the setup.
void setup_take_game_rules();
// (0x00494050, mp_setup_take_difficulty) The human leader's difficulty into
// the setup, where it has one.
void setup_take_difficulty();

// ---------------------------------------------------------------- the game

// (0x00468690, mp_restart) The network object's steps, messages, turn and
// queues reset for a resynchronisation's saved game.
void mp_restart(MpObject* self);
// (0x00478eb0, mp_apply_resynch) A resynchronisation's saved game loaded,
// this machine's rules, screen player and preferences kept around it.
void apply_resynch(MpObject* self, ResynchMessage* message);

} // namespace civ3::net

