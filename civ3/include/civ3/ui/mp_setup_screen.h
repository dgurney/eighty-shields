// The network game's setup screen (the global mp_session, "MULTIPLAYER
// SETUP"), on which the players of a network, hotseat or e-mail game choose
// the game's settings, their slots, civilizations and rules before Launch,
// and send each other messages, and its pickers (MpSetupSlot); its
// life, its run from the main menu, its drawing, its input and its checks
// before Launch (civ3/ui/mp_setup_*.cpp); and the in-game screen that a
// network game's start runs (mp_setup_screen).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_setup.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A picker of the screen (constructor 0x004961e0, vtable
// mp_setup_slot_vtable): its id, by which the screen's choice handler
// (slot 8, 0x00484dc0) and its open (slot 0, 0x00484a00) tell the pickers
// apart (MpSetupSlot::Id).
struct MpSetupSlotLayout {
	embed<Picker> picker;              // 0x0000
	int32_t id;                        // 0x34bc, 0 from the constructor
};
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
	// The critical section that the main menu initializes while the
	// session sets up; session_lock stands for it.
	uint8_t lock[0x18];                // 0x73fa8
	int32_t unknown_73fc0;             // 0x73fc0, 0 where the game mode's handler changes the mode
	int32_t unknown_73fc4;             // 0x73fc4
};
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
CIV3_GLOBAL_ALIAS(mp_session_joining, mp_session, the_mp_session().native().session_joining);
CIV3_GLOBAL_ALIAS(mp_session_name, mp_session, the_mp_session().native().session_name);
CIV3_GLOBAL_ALIAS(mp_session_name_flag, mp_session, the_mp_session().native().session_name_flag);

} // namespace civ3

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

