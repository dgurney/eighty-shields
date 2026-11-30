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
struct MpSetupSlot : Picker {
	Vtable class_vtable() const override;
	uint32_t open_choices() override;
	void choice_changed() override;
	int32_t id;                        // 0x34bc, 0 from the constructor
	CIV3_FIELDS(id)

	static const uint32_t size;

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

	// The pickers' own slots (civ3/ui/mp_setup_pickers.cpp): a picker's open
	// (slot 0 of mp_setup_slot_vtable, 0x00484a00), the others closed and a
	// civilization's choices made anew; and its choice (slot 8, 0x00484dc0):
	// the settings taken (0x0048fc80), and the game mode's: a standard game,
	// a scenario, a saved game asked of every machine, or the tournament.
	void open_slot();
};
inline constexpr uint32_t MpSetupSlot::size = sizeof(MpSetupSlot);

// The screen (constructor 0x00496010, vtables mp_session_vtable and, of its
// surface, mp_session_surface_vtable), 0x73fc8 bytes, as far as its code
// reads it.
struct MpSession : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	void input_leave(int32_t, int32_t) override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	Sprite limits_sprites[3];   // 0x00574, the Game Limits button's images, from the Civilopedia's description box
	Button limits_button;       // 0x005f8, "Game Limits"
	// The game's mode as the game mode's picker last chose it [guess: a
	// scenario's, a loaded game's, or a new one's].
	uint8_t from_save;               // 0x00ccc
	uint8_t unknown_ccd;               // 0x00ccd, 1 from the set-up
	// Whether the main menu joins a session by its name
	// (globals::mp_session_name) rather than hosts one: the set-up joins
	// it, and shows its popup where that fails.
	uint8_t session_joining;           // 0x00cce
	uint8_t sends_scenario;               // 0x00ccf
	MpSetupSlot settings[11];   // 0x00cd0, the game's settings (MpSetupSlot::Id 0 to 10)
	// Whether this machine hosts the session, as the run found it
	// (mp_host's is_host, 0x0047b550).
	uint8_t hosting;                   // 0x25110
	uint8_t pad_25111[3];
	Button close_button;        // 0x25114, the X
	Sprite background;          // 0x257e8, art\Multiplayer\x_setup background.pcx
	// From art\Multiplayer\x_all buttons.pcx: the players' ready buttons'
	// three images, and two more sets of three; the last two of the third
	// from art\Espionage\x_espionage parts2.pcx.
	Sprite ready_sprites[3];    // 0x25814
	Sprite unknown_sprites_25898[3]; // 0x25898
	Sprite unknown_sprites_2591c[3]; // 0x2591c
	Surface surface;            // 0x259a0 [what: not known]
	// The players' ready buttons, one a slot; the host's seven, the second
	// to the eighth, are made where this machine hosts.
	Button ready_buttons[8];    // 0x25c58
	MpSetupSlot civs[8];        // 0x292f8, the players' civilizations (MpSetupSlot::first_civ on)
	MpSetupSlot players[8];     // 0x438f8, the players' slots (MpSetupSlot::first_player on)
	TextField chat_field;       // 0x5def8, the line the player types a message in
	ScrollBar messages_bar;     // 0x5f89c, the messages' scroll bar
	ScrollBar rules_bar;        // 0x60c5c, the game rules' scroll bar, 0 to 4
	// Where the screen marks the local player's row [guess], made by the
	// run for the local machine's slot.
	UiRect own_row;             // 0x6201c
	// The screen's spots, as the set-up places them [what: each one's].
	UiRect unknown_rects[5];    // 0x6202c
	// The strip left of each slot's row (x 370 to 392, MpSession::run_session), where
	// a loaded game's or a scenario's player numbers are drawn
	// (MpSession::draw_numbers) and whose clicks change a Computer's or a
	// person's number (MpSession::left_up, MpSession::on_right_up).
	UiRect number_spots[8];     // 0x6207c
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
	FixedString<0x104> messages[256];  // 0x62125
	uint8_t pad_72525[3];
	int32_t message_colors[256];       // 0x72528
	int32_t message_lines[256];        // 0x72928
	// The session's name, which the main menu gives a join, and its flag
	// (session_name_flag below) [what: the flag].
	FixedString<0x104> session_name;   // 0x72d28
	FixedString<0x104> setup_load_path; // 0x72e2c, most recent setup file
	// The text that the screen builds its labels and messages in.
	FixedString<0x1000> text;          // 0x72f30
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
	CIV3_FIELDS(limits_sprites, limits_button, from_save, unknown_ccd, session_joining, sends_scenario, settings, hosting,
	            close_button, background, ready_sprites, unknown_sprites_25898, unknown_sprites_2591c, surface,
	            ready_buttons, civs, players, chat_field, messages_bar, rules_bar, own_row, unknown_rects, number_spots,
	            result, unknown_62100, unknown_62101, unknown_62102, unknown_62103, owes_files, counting_down, setup_changed, unknown_6210f, redraw,
	            leaving, custom_rules, owes_scenario, owes_save_query, messages, message_colors, message_lines,
	            session_name, setup_load_path, text, first_message, last_message, messages_scroll, unknown_73f3c,
	            rules_scroll, unknown_73f44, countdown_began, last_poll, unknown_73f50, countdown_seconds, owes_record,
	            session_name_flag, opened_at, joined, joined_at, ready, lock, unknown_73fc0,
	            unknown_73fc4)

	// Mouse input starts one rectangle before the number spots, so slot zero
	// uses the preceding rectangle (the last of unknown_rects, which the
	// number spots follow) and slot one uses the first number spot.
	UiRect* local_number_spot(int32_t slot) { return std::data(unknown_rects) + 4 + slot; }

	// The timer setting is the third picker (original offset 0x7650).
	Picker* speed_picker() { return &settings[MpSetupSlot::turn_timer]; }
	Window* slot_widget(uint32_t slot) { return &ready_buttons[static_cast<int32_t>(slot - 1)]; }
	static constexpr uint32_t log_black = 0x80000000;
	static constexpr uint32_t messages_count = 256, message_size = 0x104;
	// Its rows: the eight slots, 0x23 pixels apart.
	static constexpr int32_t row_height = 0x23;

	// (0x0048b7e0, mp_session_poll) The staging screen's tick while no game runs
	// (GamePopup::poll): the network's messages taken in (the layer's receive,
	// 0x00495b00, which ends the tick where it says so), the slots' widgets of
	// the machines gone closed, the screen drawn again every three seconds, and
	// every five what is due to each machine sent (records, scenarios, the
	// setup, the saved game's queries) with the records to all; then one of the
	// setup's messages handled, and the countdown's lines, sounds and end.
	// Always 1.
	int32_t poll();
	// (0x00490400, mp_session_handle) A setup message (net/setup_messages.h) acted
	// on.
	void handle(net::MessageHead* message);
	// (0x00491460, mp_session_add_line) `text` added to the log's ring in
	// `colour`, and the log's scroll bar shown to its end, or hidden while the
	// lines shown are fewer than five.
	void add_line(const char* text, uint32_t colour);
	// (0x004917c0, mp_session_add_player) On the host, a machine's joining as
	// `name` with DirectPlay id `id`: the first free slot from 2 (1 for the
	// host's own id) made its record, "<name> has joined the game." in the log
	// and to the other machines, and the records due; where no slot is free or
	// the countdown runs, the machine told the session is full by the layer
	// (0x0049b290) instead.
	void add_player(const char* name, uint32_t id);
	// (0x00491be0, mp_session_player_left) A machine of id `id` gone: "<name>
	// has left the game." in the log or to the other machines, and its slot to
	// every machine (kind 5). `name` is not read.
	void player_left(const char* name, uint32_t id);
	// (0x00491590, mp_session_remove_player) The record of `slot` emptied and
	// its widget closed; the screen ended where it is this machine's (kicked)
	// or the host's (host_left, every record emptied).
	void remove_player(int32_t slot);
	// (0x00492c10, mp_session_send_chat) The chat's field, where it is not
	// empty, sent as "<name>:>  <text>" to every machine with its record, and
	// the field emptied.
	void send_chat();
	// (0x0048aaf0, mp_session_make_speed_picker) On the host, the picker of the
	// game's speed made anew: Slow, Normal and Fast, and None but in a game of
	// type 2, the setup's speed chosen.
	void make_speed_picker();
	// (0x0048fa60, mp_send_game_setup) On the host, the setup with this
	// version (mp_setup.h) to every machine. The argument is not read.
	void send_game_setup(int32_t unused);
	// (0x0048fb30, mp_send_player) The record of `slot` to every machine, by
	// this machine where it is its own or on the host, where the record has an
	// id or a kind other than remote. The second argument is not read.
	void send_player(int32_t slot, int32_t unused);
	// (0x0048f7d0, mp_send_records) `mode` 2 marks the records due; 1 sends
	// them only where they were; otherwise, and then, the host's setup and
	// every record to every machine, and on the host the files owed to those
	// that joined (the rules for a new map, the scenario for a scenario's).
	void send_records(int32_t mode);
	// (0x00493300, mp_send_save_file) The saved game `path`, compressed into
	// iskeuvha.tmp, to the machine of record `to`, and this machine ready.
	void send_save_file(int32_t to, const char* path);
	// (0x004935b0, mp_send_scenario_file) The scenario's file, compressed into
	// MPScenario.tmp, to the machine of record `to`, and this machine ready.
	void send_scenario_file(int32_t to);
	// (0x00493730, mp_receive_rules_file) The host's rules written to
	// MPRules.tmp: for the scenario's own rules (`defaults` 0) loaded as the
	// scenario, else, for a scenario of default rules, the defaults loaded;
	// with the log's line of which.
	void receive_rules_file(const uint8_t* data, uint32_t size, int32_t defaults);
	// (0x004938d0, mp_receive_scenario_file) The host's scenario written to
	// MPScenario.tmp and loaded as `path` (with MPRules.tmp's rules where the
	// host sent the scenario's own), and the log's line of it.
	void receive_scenario_file(const uint8_t* data, uint32_t size, const char* path);
	// (0x00493a30, mp_receive_save_file) The host's saved game written to
	// MPSave.tmp and loaded, the default rules loaded again where neither the
	// save nor the scenario before it had a setup of kind 2, on a machine that
	// does not host; the game's preferences kept.
	void receive_save_file(const uint8_t* data, uint32_t size);
	void close_setup_pickers();
	// (0x00493ea0, mp_session_take_leader_civs) Each slot's civilization (1 to
	// the civilizations less one and the map's count) from its leader where a
	// person or the AI plays it, its picker chosen so, and this machine's
	// record due.
	void take_leader_civs();
	// (0x00494000, mp_setup_take_rules_flags) The setup's rules from the GAME
	// record's, unless it keeps the default rules and victory conditions; and
	// every rule on for a saved game's start.
	void take_rules_flags();
	// (0x00494070, mp_records_take_save_players) For a saved game's start, this
	// machine's record takes the saved game's player whose leader's name is
	// its own, and is due.
	void take_save_players();
	// (0x0048dde0, mp_setup_start_game) The game started from the setup: its
	// limits and rules, a saved game's players out of the game where their slots
	// are, or a new game's civilizations drawn for the random slots, the map
	// generated or the scenario's set up, and the players started.
	void start_game();

	// (0x00485870, mp_player_records_clear) Every one of the 32 players' records
	// (globals::mp_player_records) as its constructor leaves it. A method of the
	// staging screen that reads nothing of it.
	void clear_player_records();

	void destruct();
	// Its reset and run from the main menu (civ3/ui/mp_setup_run.cpp): the
	// reset (0x004858f0) makes and fills the screen; the run (0x00486710)
	// makes it again for the game's type, runs it, and keeps its choices: the
	// new game's rules, the preferences' setup, the network object's type and
	// timer; then forgets a join, and resets the game where it was not
	// started. The run's result (MpSession::result).
	uint8_t reset_session();
	int32_t run_session();
	// Its art (0x00485a90): the background, the ready buttons' and others'
	// images, and Game Limits' from the Civilopedia's description box.
	void load_art();
	// Its set-up (0x00485d30): its state cleared, its spots placed, the chat's
	// field, the scroll bars, the messages emptied, Game* Limits, the host's
	// rules, a join's connect (0 where it fails, after its popup), a mode's
	// victory rule and the close box. 1, or 0.
	uint8_t set_up();
	// The host's ready buttons (0x004865d0), and the local player's row's mark
	// (0x00486650).
	void make_ready_buttons();
	void place_own_row();
	// The pickers' choices: the civilizations' (0x0048f5c0), random chosen;
	// the game's settings (0x0048ac90), with the players' and the defaults;
	// the players' slots (0x0048b340, whose argument nothing reads): open,
	// closed, the AI, and in a hotseat or e-mail game the record's leader or
	// "Add Human Player". The turn timer's (0x0048aaf0) is MpSession::make_speed_picker.
	void fill_civs();
	void fill_settings();
	void fill_players(int32_t unused);
	void draw_session_frame();
	void draw_numbers();
	void draw_rules();
	void draw_messages();
	// The settings as the host sees them while not ready (0x00487590): the
	// settings' pickers, or a scenario's or saved game's texts for the map's;
	// the players' and civilizations' pickers, the hosts' rows as texts, and
	// a saved game's players.
	void draw_host_settings();
	// The settings as texts (0x00488ca0), as the other machines and a ready
	// host see them, with the players' rows: a hotseat or e-mail game's, a
	// saved network game's, or a new network game's, whose own row keeps its
	// civilization's picker while it is not ready.
	void draw_settings();
	// Its input (civ3/ui/mp_setup_input.cpp), its vtable's slots
	// (MpSession::Slot): the wheel over the rules or the messages (0x00493210),
	// the mouse's move (0x0048f250), with the rules' hit (0x0048e450), which a
	// hover marks and a click turns on or off, and the mouse's leave
	// (0x0048f210, which leaves 0xffffff00 in eax); a scroll bar's change
	// (0x004931b0) and a key (0x0048b690): Return sends the chat's line,
	// Escape drops this machine's player and leaves. 1.
	void wheel(int32_t delta, int32_t x, int32_t y);
	void move(int32_t x, int32_t y);
	void rules_hit(int32_t x, int32_t y, int32_t hovering);
	uint32_t mouse_leave(int32_t x, int32_t y);
	void scrolled(int32_t bar, int32_t position);
	uint32_t on_key(int32_t character, int32_t key);
	// The left click (slot 0x74, 0x0048bdf0): the pickers closed; then, by its
	// place, the names of this machine's player's leader, its readiness,
	// its number, the game's name, Launch after the checks below (a network
	// game's setup and records sent to each machine, or a hotseat or e-mail
	// game started), a rule, or an AI's or a person's number.
	void left_up(int32_t x, int32_t y);
	// The right click (slot 0x80, 0x0048d200): the local player's number, or
	// an AI's or a person's, back by one.
	void on_right_up(int32_t x, int32_t y);
	// A button's command (slot 0xd4, 0x00491db0): Game Limits (0x10), the
	// close box (0x11), which drops this machine's player and leaves, or the
	// host's kick of the player in a row (0 to 7).
	void command(int32_t id);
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
	uint8_t check_exit(uint8_t tell);
	uint8_t check_ready(uint8_t tell);
	uint8_t check_turnless_ai();
	uint8_t check_numbers();
	uint8_t check_races();
	uint8_t check_people();
	uint8_t check_player_count();
	uint8_t check_all_received();
	void fit_world_size();
	// The settings taken on a picker's choice (0x0048fc80), and a loaded
	// game's players taken (0x0048dd40).
	void settings_changed(int32_t id);
	void take_loaded_players();
	// (0x00493b40) The scenario at `path` loaded for the session, and sent to
	// the other machines' people: whether it loaded.
	uint8_t load_scenario(const char* path);
	// A slot's leader of a scenario (0x00490280).
	void take_leader(int32_t slot);
	// The names of a record's leader (0x0048e6a0, "Customize Your Tribe"),
	// asked until they are not empty and no other machine's player has the
	// same name; then the machine's name in the session set to it.
	void name_leader(int32_t record);
};

} // namespace civ3

namespace civ3::ui {

// Its life (civ3/ui/mp_setup_session.cpp): its constructor (0x00496010,
// its form, sprites, buttons, pickers, surface, chat field and scroll
// bars), its destructor (0x00496220), its deleting destructor (slot 0 of
// mp_session_vtable, 0x004966d0, and the same from its surface's slot 3,
// 0x004961d0), its pickers' constructor (0x004961e0) and destructor
// (0x00496200), and a player's record's constructor (0x00495fa0).
MpSession* mp_session_construct(MpSession* self);
MpSetupSlot* mp_setup_slot_construct(MpSetupSlot* self);
void mp_setup_slot_destruct(MpSetupSlot* self);
mp_player::Record* mp_player_record_construct(mp_player::Record* self);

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
void mp_player_record_swap(mp_player::Record* self, mp_player::Record* other);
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
// Popup::destruct inlines its members. Only its deleting destructor and the
// start's unwinding call it; the start inlines its own (mp_setup_start.cpp).
void mp_waiting_popup_destruct(GamePopup* self);
// Its deleting destructor (0x00495a50), and its surface part's thunk
// (0x00495f70, Form::surface_at into it), which its vtables hold.
GamePopup* mp_waiting_popup_delete(GamePopup* self, int32_t flags);
GamePopup* mp_waiting_popup_surface_delete(Surface* surface, int32_t flags);

} // namespace civ3::ui

