// The network game's staging screen (the global mp_session, a form of
// vtable 0x00667540 that 0x00496010 constructs): the players' slots, the
// setup's choices, its log of lines, and what it has still to send each
// machine, as far as the setup's messages and transfers read and write it
// (civ3/net/setup_*.cpp). Its slots' widgets and drawing are the setup
// screen's (mp_setup_screen, #283).
#pragma once

#include "civ3/net/mp_player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {

// The screen's results (`result`), which mp_session_run returns as the
// screen's modal loop ends (Window::end_modal_slot): the game started, this
// machine dropped, the host gone, the session full, another version.
enum SessionResult : int32_t { started = 1, kicked = 2, host_left = 3, full = 4, bad_version = 5 };

// A flag per record (0 to 8).
using RecordFlags = uint8_t[mp_player::records];

struct MpSessionLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x00000, 0x00667540: a Form's slots (Window::Slot)
	uint8_t pad0[0xccc - 0x4];
	// Whether the game starts from a saved game that every machine has: set
	// where one arrives (kind 6) or is found (kind 0x6f), cleared where the
	// rules or a scenario do.
	uint8_t from_save;                 // 0x00ccc
	uint8_t unknown_ccd;               // 0x00ccd, cleared where a new setup's saved game differs (0x0049079e) [what: not known]
	uint8_t joining;                   // 0x00cce, globals::mp_session_joining
	// Whether the game starts from a scenario that the host sends each
	// machine that joins (kind 0x4d).
	uint8_t sends_scenario;            // 0x00ccf
	uint8_t pad1[0x25110 - 0xcd0];
	uint8_t send_setup;                // 0x25110, the setup due to every machine at the next send (mp_session_poll)
	uint8_t pad2[0x25584 - 0x25111];
	// The slots' widgets, by record, each 0x6d4 bytes, of which only the
	// vtable's slots are called here.
	uint8_t slot_widgets[0x6d4 * mp_player::records]; // 0x25584
	// The slots' pickers of a civilization, by record less one, each in
	// 0x34c0 bytes (civ_picker).
	uint8_t civ_pickers[0x34c0 * mp_player::machines]; // 0x292f8
	uint8_t pad4[0x5def8 - 0x438f8];
	// The chat's field (a TextField, chat_field), up to the scroll bar.
	uint8_t chat_field[0x5f89c - 0x5def8]; // 0x5def8
	embed<ScrollBar> log_scroll;       // 0x5f89c, the log's scroll bar
	uint8_t pad6[0x6201c - 0x60c5c];
	// The marker of this machine's slot, at (0x3c9, 0x56 + 0x23 * slot),
	// 0x18 by 0x17.
	int32_t local_marker[4];           // 0x6201c, left, top, right, bottom
	uint8_t pad7[0x620fc - 0x6202c];
	int32_t result;                    // 0x620fc, a SessionResult
	uint8_t pad8[0x62104 - 0x62100];
	RecordFlags owes_files;            // 0x62104, the files a machine that joined is owed, at the records' send (mp_send_records)
	uint8_t counting_down;             // 0x6210d, the game's start counts down (kind 3)
	uint8_t setup_changed;             // 0x6210e, the setup's saved game or scenario changed, so every machine's files are due again
	uint8_t pad9;
	uint8_t redraw;                    // 0x62110, the screen is drawn again at its next tick
	uint8_t leaving;                   // 0x62111, this machine is leaving the session
	uint8_t custom_rules;              // 0x62112, the rules the host sent are the scenario's own rather than the defaults
	RecordFlags owes_scenario;         // 0x62113, the scenario due to each machine at the next send (mp_session_poll)
	RecordFlags owes_save_query;       // 0x6211c, the saved game's query due to each machine at the next send
	// The log's lines, a ring of 256: each line's text, its colour, and a
	// dword that the log's draw reads [what: set to -1 with each line].
	char log_lines[0x100][0x104];      // 0x62125
	uint8_t pad10[0x72528 - 0x72525];
	uint32_t log_colours[0x100];       // 0x72528
	int32_t log_unknown[0x100];        // 0x72928
	uint8_t pad11[0x72e2c - 0x72d28];
	char setup_load_path[0x104];       // 0x72e2c, the setup's saved game as its last message gave it
	char text[0x104];                  // 0x72f30, a line made before it goes to the log or a message
	uint8_t pad12[0x73f30 - 0x73034];
	int32_t log_first;                 // 0x73f30, the ring's first line shown
	int32_t log_next;                  // 0x73f34, the ring's next line
	int32_t log_count;                 // 0x73f38, the lines in it, at most 0xff
	uint8_t pad13[0x73f48 - 0x73f3c];
	uint32_t countdown_began;          // 0x73f48, timeGetTime's at kind 3
	uint32_t last_poll;                // 0x73f4c, timeGetTime's at the poll's end
	uint8_t pad14[0x73f54 - 0x73f50];
	int32_t countdown_seconds;         // 0x73f54, the countdown's seconds sounded, -1 before
	RecordFlags owes_record;           // 0x73f58, each record due to every machine at the next send
	uint8_t pad15[0x73f68 - 0x73f61];
	uint32_t last_send;                // 0x73f68, timeGetTime's at the last send (every five seconds)
	RecordFlags joined;                // 0x73f6c, a machine's own record has come since it joined
	uint8_t pad16[0x73f78 - 0x73f75];
	uint32_t joined_at[mp_player::records]; // 0x73f78, timeGetTime's at each machine's joining and record, -1 once it leaves
	RecordFlags ready;                 // 0x73f9c, a machine has the game's files (kind 0x69)
	uint8_t pad17[0x73fa8 - 0x73fa5];
	uint8_t lock[0x18];                // 0x73fa8, a CRITICAL_SECTION over the records
	int32_t unknown_73fc0;             // 0x73fc0, cleared where the rules or a scenario arrive [what: not known]
};
static_assert(offsetof(MpSessionLayout, from_save) == 0xccc);
static_assert(offsetof(MpSessionLayout, sends_scenario) == 0xccf);
static_assert(offsetof(MpSessionLayout, send_setup) == 0x25110);
static_assert(offsetof(MpSessionLayout, slot_widgets) == 0x25584);
static_assert(offsetof(MpSessionLayout, civ_pickers) == 0x292f8);
static_assert(offsetof(MpSessionLayout, pad4) == 0x438f8);
static_assert(offsetof(MpSessionLayout, chat_field) == 0x5def8);
static_assert(offsetof(MpSessionLayout, pad6) == 0x5f89c + sizeof(ScrollBarLayout));
static_assert(offsetof(MpSessionLayout, log_scroll) == 0x5f89c);
static_assert(offsetof(MpSessionLayout, local_marker) == 0x6201c);
static_assert(offsetof(MpSessionLayout, result) == 0x620fc);
static_assert(offsetof(MpSessionLayout, owes_files) == 0x62104);
static_assert(offsetof(MpSessionLayout, counting_down) == 0x6210d);
static_assert(offsetof(MpSessionLayout, redraw) == 0x62110);
static_assert(offsetof(MpSessionLayout, custom_rules) == 0x62112);
static_assert(offsetof(MpSessionLayout, owes_scenario) == 0x62113);
static_assert(offsetof(MpSessionLayout, owes_save_query) == 0x6211c);
static_assert(offsetof(MpSessionLayout, log_lines) == 0x62125);
static_assert(offsetof(MpSessionLayout, log_colours) == 0x72528);
static_assert(offsetof(MpSessionLayout, log_unknown) == 0x72928);
static_assert(offsetof(MpSessionLayout, setup_load_path) == 0x72e2c);
static_assert(offsetof(MpSessionLayout, text) == 0x72f30);
static_assert(offsetof(MpSessionLayout, log_first) == 0x73f30);
static_assert(offsetof(MpSessionLayout, countdown_began) == 0x73f48);
static_assert(offsetof(MpSessionLayout, countdown_seconds) == 0x73f54);
static_assert(offsetof(MpSessionLayout, owes_record) == 0x73f58);
static_assert(offsetof(MpSessionLayout, last_send) == 0x73f68);
static_assert(offsetof(MpSessionLayout, joined) == 0x73f6c);
static_assert(offsetof(MpSessionLayout, joined_at) == 0x73f78);
static_assert(offsetof(MpSessionLayout, ready) == 0x73f9c);
static_assert(offsetof(MpSessionLayout, lock) == 0x73fa8);
static_assert(offsetof(MpSessionLayout, unknown_73fc0) == 0x73fc0);

struct MpSession : View<MpSession, MpSessionLayout> {
	using View::View;
	CIV3_FIELDS(vtable, from_save, unknown_ccd, joining, sends_scenario, send_setup, slot_widgets, civ_pickers,
	            log_scroll, local_marker, result, owes_files, counting_down, setup_changed, redraw, leaving,
	            custom_rules, owes_scenario, owes_save_query, log_lines, log_colours, log_unknown, setup_load_path,
	            text, log_first, log_next, log_count, countdown_began, last_poll, countdown_seconds, owes_record,
	            last_send, joined, joined_at, ready, lock, unknown_73fc0)

	static constexpr uint32_t slot_widget_size = 0x6d4;
	// The picker of the game's speed.
	static constexpr uint32_t speed_picker_at = 0x7650;
	TextField chat_field() const { return {mem, chat_field_addr()}; }
	uint32_t chat_field_addr() const { return addr + static_cast<uint32_t>(offsetof(MpSessionLayout, chat_field)); }
	// The widget of record k's slot, and the picker of a civilization of
	// record k (1 to 8).
	uint32_t slot_widget(uint32_t k) const { return slot_widgets().addr + k * slot_widget_size; }
	static constexpr uint32_t civ_picker_size = 0x34c0;
	Picker civ_picker(uint32_t k) const { return {mem, civ_pickers().addr + (k - 1) * civ_picker_size}; }
	// The colour of the log's lines of the session's own (RGB555's black, the
	// colour flag set).
	static constexpr uint32_t log_black = 0x80000000;
};

inline MpSession the_mp_session(const rc::Cpu& c) { return {c.mem, globals::mp_session}; }

} // namespace civ3::net
