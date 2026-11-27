// The network game's setup screen (the global mp_session, "MULTIPLAYER
// SETUP"), on which the players of a network, hotseat or e-mail game choose
// the game's settings, their slots, civilizations and rules before Launch,
// and send each other messages; its pickers (MpSetupSlot); and the eight
// slots of names that the main menu resets (civ3/ui/front_end.cpp).
//
// And the network game's setup (globals::mp_setup): the game's type and kind, the
// map's and the rules' choices, the saved game that the host loads, the
// session's address, the victory conditions and the version, which the host
// sends whole to every machine (net::SetupGameMessage) and the game's start
// takes (mp_setup_start_game, civ3/net/setup_start.cpp). After it, its eight
// slots as the main menu resets them (civ3/ui/front_end.cpp): each a name
// (globals::mp_slot_names, 0x104 bytes each) and two words.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3 {

// A picker of the screen (constructor 0x004961e0, vtable
// mp_setup_slot_vtable): its id, by which the screen's choice handler
// (slot 8, 0x00484dc0) and its open (slot 0, 0x00484a00) tell the pickers
// apart (MpSetupSlot::Id).
struct MpSetupSlotLayout {
	embed<Picker> picker;              // 0x0000
	int32_t id;                        // 0x34bc, 0 from the constructor
};
// Original MpSetupSlotLayout.id = 0x34bc.
// Original MpSetupSlotLayout size = 0x34c0.
struct MpSetupSlot : View<MpSetupSlot, MpSetupSlotLayout> {
	using View::View;
	CIV3_FIELDS(picker, id)

	static constexpr uint32_t size = sizeof(MpSetupSlotLayout);

	// The pickers' ids: the game's settings in the screen's left column (0
	// to 10), the players' slots (11 to 18) and their civilizations (19 to
	// 26).
	enum Id : int32_t {
		game_type = 0,
		game_mode = 1,
		turn_timer = 2,
		world_size = 3,
		barbarians = 4,
		land_mass = 5,
		water = 6,
		climate = 7,
		temperature = 8,
		age = 9,
		difficulty = 10,
		first_player = 11,
		first_civ = 19,
	};
};

// The screen (constructor 0x00496010, vtables mp_session_vtable and, of its
// surface, mp_session_surface_vtable), 0x73fc8 bytes, as far as its code
// reads it.
struct MpSessionLayout {
	embed<Form> form;                  // 0x00000
	embed<Sprite> limits_sprites[3];   // 0x00574, the Game Limits button's images, from the Civilopedia's description box
	embed<Button> limits_button;       // 0x005f8, "Game Limits"
	// The game's mode as the game mode's picker last chose it [guess: a
	// scenario's, a loaded game's, or a new one's].
	uint8_t from_save;               // 0x00ccc
	uint8_t unknown_ccd;               // 0x00ccd, 1 from the set-up
	// Whether the main menu joins a session by its name
	// (globals::mp_session_name) rather than hosts one: the set-up joins
	// it, and shows its popup where that fails.
	uint8_t session_joining;           // 0x00cce
	uint8_t sends_scenario;               // 0x00ccf
	embed<MpSetupSlot> settings[11];   // 0x00cd0, the game's settings (MpSetupSlot::Id 0 to 10)
	// Whether this machine hosts the session, as the run found it
	// (mp_host's is_host, 0x0047b550).
	uint8_t hosting;                   // 0x25110
	uint8_t pad_25111[3];
	embed<Button> close_button;        // 0x25114, the X
	embed<Sprite> background;          // 0x257e8, art\Multiplayer\x_setup background.pcx
	// From art\Multiplayer\x_all buttons.pcx: the players' ready buttons'
	// three images, and two more sets of three; the last two of the third
	// from art\Espionage\x_espionage parts2.pcx.
	embed<Sprite> ready_sprites[3];    // 0x25814
	embed<Sprite> unknown_sprites_25898[3]; // 0x25898
	embed<Sprite> unknown_sprites_2591c[3]; // 0x2591c
	embed<Surface> surface;            // 0x259a0 [what: not known]
	// The players' ready buttons, one a slot; the host's seven, the second
	// to the eighth, are made where this machine hosts.
	embed<Button> ready_buttons[8];    // 0x25c58
	embed<MpSetupSlot> civs[8];        // 0x292f8, the players' civilizations (MpSetupSlot::first_civ on)
	embed<MpSetupSlot> players[8];     // 0x438f8, the players' slots (MpSetupSlot::first_player on)
	embed<TextField> chat_field;       // 0x5def8, the line the player types a message in
	embed<ScrollBar> messages_bar;     // 0x5f89c, the messages' scroll bar
	embed<ScrollBar> rules_bar;        // 0x60c5c, the game rules' scroll bar, 0 to 4
	// Where the screen marks the local player's row [guess], made by the
	// run for the local machine's slot.
	embed<UiRect> own_row;             // 0x6201c
	// The screen's spots, as the set-up places them [what: each one's].
	embed<UiRect> unknown_rects[5];    // 0x6202c
	// The strip left of each slot's row (x 370 to 392, mp_session_run), where
	// a loaded game's or a scenario's player numbers are drawn
	// (mp_session_draw_numbers) and whose clicks change a Computer's or a
	// person's number (mp_session_left_up, mp_session_right_up).
	embed<UiRect> number_spots[8];     // 0x6207c
	// The run's result: 0 left, 1 started, 2 to 5 kicked, cancelled, full
	// and a bad version (front_end.cpp).
	int32_t result;                    // 0x620fc
	// Hovers [guess: the local row's mark (62100), the two buttons' texts
	// in the frame (62101, 62102), the local player's number (62103)],
	// cleared by the set-up.
	uint8_t unknown_62100;             // 0x62100
	uint8_t unknown_62101;             // 0x62101
	uint8_t unknown_62102;             // 0x62102
	uint8_t unknown_62103;             // 0x62103
	uint8_t owes_files[9];          // 0x62104, by slot (1 to 8), cleared by the set-up
	uint8_t counting_down;             // 0x6210d
	uint8_t setup_changed;             // 0x6210e
	uint8_t unknown_6210f;             // 0x6210f
	// Whether the screen changed since it was last drawn: the hovers, the
	// scroll bars, a message's lines counted [guess: which its poll redraws
	// it for].
	uint8_t redraw;                    // 0x62110
	uint8_t leaving;             // 0x62111
	uint8_t custom_rules;             // 0x62112
	uint8_t owes_scenario[9];          // 0x62113, by slot, cleared by the set-up
	uint8_t owes_save_query[9];          // 0x6211c, by slot, cleared by the set-up
	// The messages, a ring of 256: each one's text, colour (0 the default)
	// and lines as the last draw wrapped it (-1 not yet drawn).
	char messages[256][0x104];         // 0x62125
	uint8_t pad_72525[3];
	int32_t message_colors[256];       // 0x72528
	int32_t message_lines[256];        // 0x72928
	// The session's name, which the main menu gives a join, and its flag
	// (session_name_flag below) [what: the flag].
	char session_name[0x104];          // 0x72d28
	char setup_load_path[0x104];       // 0x72e2c, most recent setup file
	// The text that the screen builds its labels and messages in.
	char text[0x1000];                 // 0x72f30
	// The messages' ring: the first, the last and the scroll bar's place.
	int32_t first_message;             // 0x73f30
	int32_t last_message;              // 0x73f34
	int32_t messages_scroll;           // 0x73f38
	int32_t unknown_73f3c;             // 0x73f3c, -1 from the set-up
	int32_t rules_scroll;              // 0x73f40, the rules' scroll bar's place
	int32_t unknown_73f44;             // 0x73f44, -1 from the set-up
	int32_t countdown_began;             // 0x73f48, -1 from the set-up
	int32_t last_poll;             // 0x73f4c
	int32_t unknown_73f50;             // 0x73f50, -1 from the set-up
	int32_t countdown_seconds;             // 0x73f54, -1 from the set-up
	uint8_t owes_record[9];          // 0x73f58, by slot, 1 from the set-up
	uint8_t pad_73f61[3];
	int32_t session_name_flag;         // 0x73f64
	uint32_t opened_at;                // 0x73f68, timeGetTime's as the set-up ran
	uint8_t joined[9];          // 0x73f6c, by slot; the host's (1) set where this machine hosts
	uint8_t pad_73f75[3];
	int32_t joined_at[9];          // 0x73f78, by slot, -1 from the set-up
	uint8_t ready[9];          // 0x73f9c, by slot, 1 from the set-up
	uint8_t pad_73fa5[3];
	// The lock that the main menu holds while the session sets up
	// (front_end.cpp), a critical section.
	uint8_t lock[0x18];                // 0x73fa8
	int32_t unknown_73fc0;             // 0x73fc0, 0 where the game mode's handler changes the mode
	int32_t unknown_73fc4;             // 0x73fc4
};
// Original MpSessionLayout.limits_sprites = 0x574.
// Original MpSessionLayout.limits_button = 0x5f8.
// Original MpSessionLayout.from_save = 0xccc.
// Original MpSessionLayout.session_joining = 0xcce.
// Original MpSessionLayout.settings = 0xcd0.
// Original MpSessionLayout.hosting = 0x25110.
// Original MpSessionLayout.close_button = 0x25114.
// Original MpSessionLayout.background = 0x257e8.
// Original MpSessionLayout.ready_sprites = 0x25814.
// Original MpSessionLayout.unknown_sprites_25898 = 0x25898.
// Original MpSessionLayout.unknown_sprites_2591c = 0x2591c.
// Original MpSessionLayout.surface = 0x259a0.
// Original MpSessionLayout.ready_buttons = 0x25c58.
// Original MpSessionLayout.civs = 0x292f8.
// Original MpSessionLayout.players = 0x438f8.
// Original MpSessionLayout.chat_field = 0x5def8.
// Original MpSessionLayout.messages_bar = 0x5f89c.
// Original MpSessionLayout.rules_bar = 0x60c5c.
// Original MpSessionLayout.own_row = 0x6201c.
// Original MpSessionLayout.unknown_rects = 0x6202c.
// Original MpSessionLayout.number_spots = 0x6207c.
// Original MpSessionLayout.result = 0x620fc.
// Original MpSessionLayout.owes_files = 0x62104.
// Original MpSessionLayout.counting_down = 0x6210d.
// Original MpSessionLayout.redraw = 0x62110.
// Original MpSessionLayout.owes_scenario = 0x62113.
// Original MpSessionLayout.owes_save_query = 0x6211c.
// Original MpSessionLayout.messages = 0x62125.
// Original MpSessionLayout.message_colors = 0x72528.
// Original MpSessionLayout.message_lines = 0x72928.
// Original MpSessionLayout.session_name = 0x72d28.
// Original MpSessionLayout.setup_load_path = 0x72e2c.
// Original MpSessionLayout.text = 0x72f30.
// Original MpSessionLayout.first_message = 0x73f30.
// Original MpSessionLayout.unknown_73f3c = 0x73f3c.
// Original MpSessionLayout.rules_scroll = 0x73f40.
// Original MpSessionLayout.countdown_seconds = 0x73f54.
// Original MpSessionLayout.owes_record = 0x73f58.
// Original MpSessionLayout.session_name_flag = 0x73f64.
// Original MpSessionLayout.lock = 0x73fa8.
// Original MpSessionLayout.opened_at = 0x73f68.
// Original MpSessionLayout.joined = 0x73f6c.
// Original MpSessionLayout.joined_at = 0x73f78.
// Original MpSessionLayout.ready = 0x73f9c.
// Original MpSessionLayout.unknown_73fc0 = 0x73fc0.
// Original MpSessionLayout size = 0x73fc8.
struct MpSession : View<MpSession, MpSessionLayout> {
	using View::View;
	CIV3_FIELDS(form, limits_sprites, limits_button, from_save, unknown_ccd, session_joining, sends_scenario, settings, hosting,
	            close_button, background, ready_sprites, unknown_sprites_25898, unknown_sprites_2591c, surface,
	            ready_buttons, civs, players, chat_field, messages_bar, rules_bar, own_row, unknown_rects, number_spots,
	            result, unknown_62100, unknown_62101, unknown_62102, unknown_62103, owes_files, counting_down, setup_changed, unknown_6210f, redraw,
	            leaving, custom_rules, owes_scenario, owes_save_query, messages, message_colors, message_lines,
	            session_name, setup_load_path, text, first_message, last_message, messages_scroll, unknown_73f3c,
	            rules_scroll, unknown_73f44, countdown_began, last_poll, unknown_73f50, countdown_seconds, owes_record,
	            session_name_flag, opened_at, joined, joined_at, ready, lock, unknown_73fc0,
	            unknown_73fc4)

	// Mouse input starts one rectangle before the number spots, so slot zero
	// uses the preceding rectangle and slot one uses the first number spot.
	UiRect local_number_spot(int32_t slot) const {
		return unknown_rects()[4u + static_cast<uint32_t>(slot)];
	}

	// The timer setting is the third picker (original offset 0x7650).
	Picker speed_picker() const { return settings()[MpSetupSlot::turn_timer].picker(); }
	Window slot_widget(uint32_t slot) const { return ready_buttons()[slot - 1].control().form().window(); }
	static constexpr uint32_t log_black = 0x80000000;
	static constexpr uint32_t messages_count = 256, message_size = 0x104;
	// Its rows: the eight slots, 0x23 pixels apart.
	static constexpr int32_t row_height = 0x23;
	// Its vtable's slots of its own: the wheel, the mouse's move and
	// leave, its clicks, a key, a button's command and a scroll bar's
	// change (bar, position).
	enum Slot : uint32_t {
		wheel = 0x64,
		mouse_move = 0x6c,
		mouse_leave = 0x70,
		left_up = 0x74,
		right_up = 0x80,
		key_down = 0x8c,
		command = 0xd4,
		scrolled_slot = 0xe8,
	};
	CIV3_VIRTUAL(scrolled, scrolled_slot, void(int32_t, int32_t))
};

CIV3_GLOBAL(the_mp_session, mp_session, MpSession);
CIV3_GLOBAL_ALIAS(mp_session_joining, mp_session, the_mp_session(GlobalMemory{}).native().session_joining);
CIV3_GLOBAL_ALIAS(mp_session_name, mp_session, the_mp_session(GlobalMemory{}).native().session_name);
CIV3_GLOBAL_ALIAS(mp_session_name_flag, mp_session, the_mp_session(GlobalMemory{}).native().session_name_flag);
CIV3_GLOBAL_ALIAS(mp_lock, mp_session, the_mp_session(GlobalMemory{}).native().lock);

namespace mp_setup {

inline constexpr uint32_t slots = 8;
CIV3_GLOBAL(slot_names, mp_slot_names, char[slots][0x104]);
CIV3_GLOBAL(slot_words, mp_slot_words, uint32_t[2][slots]);

// The slots emptied: the name and the two words.
inline void clear_slots(rc::Cpu& c) {
	for (uint32_t k = 0; k < slots; ++k) {
		slot_names(c)[k].bytes()[0] = 0;
		slot_words(c)[0][k] = 0;
		slot_words(c)[1][k] = 0;
	}
}

// The game's type (globals::mp_game_type): the main menu's hotseat and e-mail
// games; the others are the lobby's.
enum Type : int32_t { hotseat = 3, email = 4 };
// What the game starts from (`game_kind`, globals::mp_game_kind): a new map,
// a scenario of the host's, a saved game, or a scenario that the host checks
// as one of the tournament's (scenario_file_is_tournament, 0x0059aa50)
// [guess: from LOAD_TOURNAMENT_ERROR]. It is the game mode picker's choice
// (0x00484ea5), whose choices are these four (0x0048ad72 to 0x0048add4, the
// labels 0x198 to 0x1a4 that the screen draws for it, 0x00488d6c), and new
// map where the scenario's load fails (0x00485109) or the saved game's choice
// is cancelled (0x0048570c).
enum Kind : int32_t { new_map = 0, scenario = 1, saved_game = 2, tournament = 3 };

struct MpSetupLayout {
	int32_t game_type;                 // 0x000, globals::mp_game_type, a Type
	int32_t game_kind;                 // 0x004, globals::mp_game_kind, a Kind
	// The rules' kind that the session's description gives its game
	// (MpGame::rules, 0x0048f9a5): the lobby's run clears it (0x0047f42d), the
	// staging screen's handler sets it (0x004850e9, 0x004850f4).
	int32_t game_rules;                // 0x008
	// The new map's choices, which the game's start clamps into the map's
	// world characteristics (0x0048e1cb to 0x0048e31b): its climate,
	// barbarians, landmass, water, temperature, age and size (a WSIZ record);
	// and the random state the map is generated from and that the
	// resynchronisation's saved game gives the game's generator.
	int32_t aridity;                   // 0x00c, 0 to 3
	int32_t barbarians;                // 0x010, -1 to 4
	int32_t landmass;                  // 0x014, 0 to 3
	int32_t ocean_coverage;            // 0x018, 0 to 4; 4 for a tournament (0x0048bba0)
	int32_t temperature;               // 0x01c, 0 to 3
	int32_t age;                       // 0x020, 0 to 3
	int32_t world_size;                // 0x024, 0 to 4
	uint32_t seed;                     // 0x028
	// The rules' file, conquests.biq from the reset (0x00484942).
	char rules_file[0x104];            // 0x02c
	// globals::mp_load_path: the saved game the host loads, of at most 0xff
	// characters, as the setup's next field follows it.
	char load_path[0x100];             // 0x130
	uint32_t rules;                    // 0x230, the game's flags (Game::flags) at its start
	// globals::mp_turn_timer: the staging screen's choice of Slow, Normal,
	// Fast or None (0x0048ac72), None kept as -1.
	int32_t turn_timer;                // 0x234
	int32_t machine_count;             // 0x238, globals::mp_machine_count, the machines in the session, the host's among them
	// globals::mp_session_address, of at most 0xff characters too (the
	// session's description copies 0x103 of them, 0x0048f981, which can take
	// the difficulty's bytes after them).
	char session_address[0x100];       // 0x23c
	int32_t difficulty;                // 0x33c, a DIFF record
	int32_t turn_limit;                // 0x340, 0 for the game's own, 540
	int32_t victory_points;            // 0x344, 0 for the game's own, 50000
	int32_t time_limit;                // 0x348, in minutes, 0 for none
	uint32_t ai_patrol;                // 0x34c, Game::ai_patrol at the countdown's end (0x0048bc5b)
	// The host's version (globals::version_major and the others, which
	// mp_send_game_setup writes), which a machine's setup message is checked
	// against (0x00490831): its major and minor numbers, and its letter.
	int32_t version_major;             // 0x350
	int32_t version_minor;             // 0x354
	uint8_t version_letter;            // 0x358
	uint8_t pad1[0x35c - 0x359];
	// The GAME record's victory conditions (from 0x009c4150, 0x00493f7c),
	// each 0 for the game's own (the start's defaults), into Game::unknown_340,
	// the gold for capturing a flag unit and the AI's aggression.
	int32_t victory[11];               // 0x35c
	int32_t gold_for_capture;          // 0x388
	int32_t aggression;                // 0x38c
};
static_assert(offsetof(MpSetupLayout, game_kind) == 0x004);
static_assert(offsetof(MpSetupLayout, aridity) == 0x00c);
static_assert(offsetof(MpSetupLayout, world_size) == 0x024);
static_assert(offsetof(MpSetupLayout, seed) == 0x028);
static_assert(offsetof(MpSetupLayout, rules_file) == 0x02c);
static_assert(offsetof(MpSetupLayout, load_path) == 0x130);
static_assert(offsetof(MpSetupLayout, rules) == 0x230);
static_assert(offsetof(MpSetupLayout, turn_timer) == 0x234);
static_assert(offsetof(MpSetupLayout, machine_count) == 0x238);
static_assert(offsetof(MpSetupLayout, session_address) == 0x23c);
static_assert(offsetof(MpSetupLayout, difficulty) == 0x33c);
static_assert(offsetof(MpSetupLayout, turn_limit) == 0x340);
static_assert(offsetof(MpSetupLayout, time_limit) == 0x348);
static_assert(offsetof(MpSetupLayout, ai_patrol) == 0x34c);
static_assert(offsetof(MpSetupLayout, version_major) == 0x350);
static_assert(offsetof(MpSetupLayout, version_letter) == 0x358);
static_assert(offsetof(MpSetupLayout, victory) == 0x35c);
static_assert(offsetof(MpSetupLayout, gold_for_capture) == 0x388);
static_assert(offsetof(MpSetupLayout, aggression) == 0x38c);
static_assert(sizeof(MpSetupLayout) == 0x390);

struct MpSetup : View<MpSetup, MpSetupLayout> {
	using View::View;
	CIV3_FIELDS(game_type, game_kind, game_rules, aridity, barbarians, landmass, ocean_coverage, temperature, age, world_size, seed,
	            rules_file, load_path, rules, turn_timer, machine_count, session_address, difficulty, turn_limit, victory_points,
	            time_limit, ai_patrol, version_major, version_minor, version_letter, victory, gold_for_capture, aggression)
};

CIV3_GLOBAL(the_mp_setup, mp_setup, MpSetup);
CIV3_GLOBAL_ALIAS(mp_load_path, mp_setup, the_mp_setup(::civ3::GlobalMemory{}).native().load_path);
CIV3_GLOBAL_ALIAS(mp_session_address, mp_setup, the_mp_setup(::civ3::GlobalMemory{}).native().session_address);

} // namespace mp_setup
} // namespace civ3
