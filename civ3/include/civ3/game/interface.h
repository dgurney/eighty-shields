#pragma once

#include <cstdint>

#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/new_game.h"
#include "civ3/game/tile_effect.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"

namespace civ3 {
struct Palace;
}

// What the game's rules ask of the interface, and the only way they reach
// it. The interface (civ3/ui/) implements it once and installs it at
// start-up, before any rule runs; a rule test may install its own.
//
// Each entry stands for the calls the original makes at that point, made in
// the same order and blocking as they do: a popup or screen pumps events and
// can re-enter the rules before it returns, an animation plays all its
// passes, and a progress step draws before the rule goes on.
namespace civ3::game {

// The interface's screens and windows that the rules open, refresh or ask
// about.
enum class Screen : uint8_t {
	main,         // the map and its controls (main_screen)
	main_gui,     // the main screen's buttons, log and notices (main_gui)
	city,         // the city screen (city_form)
	diplomacy,    // the diplomacy screen (diplomacy_form)
	advisors,     // the advisors' screens (advisors_form)
	aerial,       // the city view (aerial_view)
	spaceship,    // the spaceship advisor's screen
	popup,        // the game's popup (get_popup_form)
	busy_cursor,  // the long tasks' busy cursor's form
};

// What a notice's click opens (main_gui_show_notice's action).
enum class NoticeAction : uint8_t { none, culture_advisor, foreign_advisor };

// The map tiles that the main screen shows.
struct ScreenTiles {
	int32_t left, top, right, bottom;
};

// Which popup form a rule builds: the game's one popup (get_popup_form), one
// of its own (construct_game_popup), which it closes by its destructor or by
// its deleting destructor as the rule's original does, or one of the
// interface's lasting ones: the unit lists of a teleport, a stealth attack's
// target and a stack's selection, and the tutorial's lesson. A frame slot
// (own_slot) is the storage of a rule's own popup that open() constructs,
// and constructs again after its end, over what the last one left, as a
// rule whose original builds two popups in one frame slot does.
enum class PopupKind : uint8_t { shared, own, own_slot, telepad, stealth_target, unit_selection, tutorial_lesson };
enum class PopupEnd : uint8_t { destruct, destroy };

// The pictures a popup's picture grid shows: the embassy's.
enum class PopupPicture : uint8_t { embassy };

// The interface's popup form that a Popup builds; only the interface sees
// inside it.
struct PopupForm;

class Interface;

// How the Save and Load dialogs end their file window, each inlining its
// destructor differently: the load cancelled, the save, the load.
enum class FileWindowEnd : uint8_t { cancelled, saved, loaded };

// What choose_build answers: the popup's answer and the build chosen.
struct BuildChoice {
	int32_t answer, type, id;
};

// A popup that a rule builds in steps. Each step reaches the interface as it
// is made; nothing is held back for the show.
class Popup {
public:
	// What a popup's flags ask of it.
	enum Flag : uint32_t {
		cancel = 0x40,                 // a Cancel button
		hidden = 0x100,                // laid out but not shown nor run [guess]
		stays_open = 0x200,            // not closed after its modal loop [guess]
		big = 0x400,                   // its line heights not scaled up on a large screen
		not_now = 0x4000,              // not shown in a network game's AI turn [guess]
		quiet = 0x8000,                // not shown at all: the show returns 0
		no_ok = 0x10000,               // no OK button
		no_frame = 0x20000,            // [guess]
		buttons_hidden = 0x80000,      // its buttons neither made nor drawn
		in_owner = 0x100000,           // shown in its owner, while it has one
		modal_flags = 0x200000,        // run with the modal loop's flag 1 [guess]
		no_hook = 0x400000,            // the choices' hook not called
		text_framed = 0x800000,        // its text drawn with the flag 0x1000 [guess]
		no_texts = 0x1000000,          // no text on its OK and Cancel buttons
	};

	// The form opened (get_popup_form, construct_game_popup) where the
	// original opens it.
	explicit Popup(PopupKind kind);
	// Only the host's record of the form goes: a form of the rule's own is
	// closed by end, where the original closes it.
	~Popup();
	Popup(const Popup&) = delete;
	Popup& operator=(const Popup&) = delete;

	// Its text from a script's entry (the popup's text slot, 0x170):
	// `script`'s section `key`, the default choice, a text field's
	// default and the popup's flags.
	int32_t text(gaddr<const char> script, gaddr<const char> key, int32_t choice, gaddr<const char> field, uint32_t flags);
	// The same from the game's own script (script_path, game.txt's).
	int32_t text(gaddr<const char> key, int32_t choice, gaddr<const char> field, uint32_t flags);
	// The same through the base popup's text reader rather than its form's
	// own, as the original calls it explicitly at some sites.
	void base_text(gaddr<const char> key, uint32_t flags);
	int32_t add_text(gaddr<const char> text, bool first);
	int32_t add_choice(gaddr<const char> text, int32_t value);
	// A text field of `size` bytes under `label`, `text` in it; what was
	// entered in it once shown.
	void add_field(gaddr<const char> label, gaddr<const char> text, int32_t size);
	gaddr<char> entered();
	void title(gaddr<const char> text);
	// A sprite of the rule's own as its grid's picture under `id`, kept as
	// the popup's picture where it has none yet; that picture dropped where
	// it is the sprite, before the sprite goes.
	void sprite_picture(Sprite* picture, int32_t id);
	void drop_picture(Sprite* picture);
	// Its flags joined by `flags`; its advisor's head moved to where the
	// popup wants to be.
	void add_flags(uint32_t flags);
	void place();
	// A picture of its picture grid, under `kind`.
	void picture(PopupPicture picture, int32_t id, int32_t kind);
	// Shown until answered: the choice, or -1 where cancelled.
	int32_t show();
	// An own_slot's popup constructed in its storage.
	void open();
	// Its own form closed as the rule's original closes it.
	void end(PopupEnd how);

private:
	Interface& ui_;
	PopupForm* form_;
};

class Interface {
public:
	virtual ~Interface() = default;

	// ---------------------------------------------------------------- queries

	// The player whose screen it is: the human of a single-player game, the
	// one at the screen of a hot-seat game. The main screen keeps it, the
	// first word of its saved CNSL record.
	virtual int32_t screen_player() = 0;
	virtual void set_screen_player(int32_t player) = 0;
	// Whether the main screen shows a tile, a unit, within a margin of tiles.
	virtual bool tile_on_screen(int32_t x, int32_t y, int32_t margin_x, int32_t margin_y) = 0;
	virtual bool unit_on_screen(Unit* u, int32_t margin_x, int32_t margin_y) = 0;
	// Whether the screen player would see `u` at (x, y).
	virtual bool watches(int32_t x, int32_t y, Unit* u) = 0;
	virtual ScreenTiles screen_tiles() = 0;
	virtual Unit* selected_unit() = 0;
	virtual bool shown(Screen screen) = 0;
	// The city that the city view shows.
	virtual City* aerial_city() = 0;

	// ---------------------------------------------------- popups and screens

	// The steps of a Popup; popup_script is the game's own script.
	virtual gaddr<const char> popup_script() = 0;
	virtual PopupForm* popup_open(PopupKind kind) = 0;
	virtual int32_t popup_text(PopupForm* form, gaddr<const char> script, gaddr<const char> key, int32_t choice, gaddr<const char> field, uint32_t flags) = 0;
	virtual void popup_base_text(PopupForm* form, gaddr<const char> key, uint32_t flags) = 0;
	virtual int32_t popup_add_text(PopupForm* form, gaddr<const char> text, bool first) = 0;
	virtual int32_t popup_add_choice(PopupForm* form, gaddr<const char> text, int32_t value) = 0;
	virtual void popup_add_field(PopupForm* form, gaddr<const char> label, gaddr<const char> text, int32_t size) = 0;
	virtual gaddr<char> popup_entered(PopupForm* form) = 0;
	virtual void popup_title(PopupForm* form, gaddr<const char> text) = 0;
	virtual void popup_add_flags(PopupForm* form, uint32_t flags) = 0;
	virtual void popup_sprite_picture(PopupForm* form, Sprite* picture, int32_t id) = 0;
	virtual void popup_drop_picture(PopupForm* form, Sprite* picture) = 0;
	// A tech's picture drawn into a sprite of the rule's own, as the tech
	// tree draws it.
	virtual void tech_picture(int32_t tech, Sprite* sprite) = 0;
	// The scroll bars' default size, large, as a popup with a list sets it.
	virtual void large_scroll_bars() = 0;
	// The research's choice of the next tech, on the research's stack: its
	// context menu made; its list of techs made; the menu created; the list
	// over the main screen with its first tech (a civilopedia link), which
	// it selects, the scroll bars small, and the list as the first text
	// parameter's; the other techs added; the tech chosen; the list and the
	// menu ended.
	virtual void research_menu_open() = 0;
	virtual void research_list_open() = 0;
	virtual void research_menu_create() = 0;
	virtual void research_list_first(gaddr<const char> text, int32_t link) = 0;
	virtual void research_list_add(gaddr<const char> text, int32_t link) = 0;
	virtual int32_t research_list_chosen() = 0;
	virtual void research_list_close() = 0;
	virtual void research_menu_close() = 0;
	virtual void popup_place(PopupForm* form) = 0;
	// The tutorial's lesson taken down where it shows.
	virtual void take_down_lesson() = 0;
	virtual void popup_picture(PopupForm* form, PopupPicture picture, int32_t id, int32_t kind) = 0;
	virtual int32_t popup_show(PopupForm* form) = 0;
	virtual void popup_end(PopupForm* form, PopupEnd how) = 0;
	virtual void popup_reopen(PopupForm* form) = 0;
	virtual void popup_release(PopupForm* form) = 0;
	virtual void close_popups(bool force) = 0;
	// The game's fatal and other error boxes (error_message).
	virtual uint32_t error(gaddr<const char> key, int32_t code) = 0;

	// A civilopedia link that a popup's text shows: its parameter.
	virtual int32_t civilopedia_link(int32_t record, int32_t kind) = 0;
	virtual void open_civilopedia(gaddr<const char> key, bool remember) = 0;
	virtual void open_city(City* city, int32_t opener) = 0;
	virtual void open_advisor(int32_t advisor) = 0;
	virtual void open_espionage(int32_t row) = 0;
	// The audience with `civ` and what it settles on the two offers.
	// The flags go as bytes: an AI's queued deal keeps whatever it was given.
	virtual void diplomacy(int32_t message, int32_t arg, int32_t civ, uint8_t no_audience, uint8_t meeting, uint8_t their_proposal,
	                       TripleList* our_offers, TripleList* their_offers) = 0;
	// Asks a name of a leader or unit.
	virtual void name_unit(Unit* u, bool leader) = 0;
	virtual int32_t confirm_population_unit(int32_t type, City* city) = 0;
	// The popup of a city's build (type, id) done and its picker of the next
	// build: the popup's answer and the build chosen. The popup and picker
	// last until choose_build_end, after the city takes the choice.
	virtual BuildChoice choose_build(City* city, int32_t type, int32_t id) = 0;
	virtual void choose_build_end() = 0;
	virtual void wonder_movie(int32_t building, City* city) = 0;
	// The popup that a city needs `building` to grow, which may change what
	// it builds; in a network game the request of it.
	virtual void needs_improvement(City* city, int32_t building) = 0;
	// Whether the diplomacy screen is open.
	virtual bool in_diplomacy() = 0;
	virtual void era_splash(int32_t era) = 0;
	// The person's offer of a revolution to each government that `tech`
	// allows (NEW_GOVERNMENT_AVAILABLE); in a network game its pending
	// message.
	virtual void new_government_available(int32_t tech) = 0;
	virtual void palace_view(Palace* palace) = 0;
	// The palace view's places of a style: the most parts its last load
	// read, 0 until it first loads.
	virtual int32_t palace_view_parts() = 0;
	// The end of a game: the victory or defeat screen, the rankings, the
	// replay, the demographics and the victory status, in their order.
	virtual void end_screens(int32_t kind, int32_t winner) = 0;
	// The player setup screen of a new game, on its stack: made; run until
	// done (1) or cancelled, its civilization chosen into `civ_out`, the
	// others' into `civs` and the custom leader into `leader`; ended.
	virtual void player_setup_open() = 0;
	virtual int32_t player_setup_run(gaddr<int32_t> civ_out, gaddr<int32_t> civs, CustomLeader* leader, bool new_game) = 0;
	virtual void player_setup_close() = 0;
	// The file window of the Save and Load dialogs, on their stacks: made;
	// made over the main screen with a caption label's text; its file and
	// extension; shown for a save or a load until a file is chosen (its
	// path, or null where cancelled); its form reset; ended.
	virtual void file_window_open() = 0;
	virtual void file_window_create(uint32_t caption) = 0;
	virtual void file_window_set_file(gaddr<const char> path) = 0;
	virtual void file_window_add_extension(gaddr<const char> extension) = 0;
	virtual gaddr<char> file_window_choose(bool save) = 0;
	virtual void file_window_reset() = 0;
	virtual void file_window_close(FileWindowEnd how) = 0;
	// Whether a game runs, rather than the front end's menus.
	virtual bool in_game() = 0;
	// After a load in a game: the main screen's map view and the advisors'
	// laid out anew and updated, each a step of the progress.
	virtual void lay_out_loaded_views() = 0;
	// The victory movie, or with `race` the space race's.
	virtual void victory_movie(bool race) = 0;
	// The popups' list of the players a ballot shows (6), or none (0), while
	// a vote's popup shows.
	virtual void popup_player_list(int32_t list) = 0;

	// ------------------------------------------------------------- messages

	// A message on the map at (x, y), from the script's `key`, pausing where
	// `pause`.
	virtual void map_message(int32_t x, int32_t y, gaddr<const char> key, int32_t pause) = 0;
	virtual void notice(gaddr<const char> key, NoticeAction action) = 0;
	// Another player's wonder begun, as the travelers report it.
	virtual void wonder_started(int32_t player, int32_t building) = 0;
	virtual void log(gaddr<const char> text, int32_t x, int32_t y) = 0;
	virtual void hut_message(int32_t player, int32_t x, int32_t y, int32_t tribe, int32_t kind, Word value, int32_t extra) = 0;
	virtual void disorder_report(City* city, bool deferred) = 0;
	virtual void civ_destroyed(int32_t dead, int32_t killer) = 0;
	// The steps of a long task (a load, a map's generation, a game's start):
	// a task that starts where no busy cursor is up (busy) begins the
	// progress dialog and puts the busy cursor back at its end.
	virtual bool busy() = 0;
	virtual void progress_begin(uint32_t steps) = 0;
	virtual void progress(uint32_t step, gaddr<const char> text) = 0;
	virtual void end_busy() = 0;

	// -------------------------------------------------------------- redraws

	virtual void redraw_screen() = 0;       // request_redraw
	virtual void redraw_map() = 0;          // the animator's map_redraw
	virtual void redraw_sight() = 0;        // the animator's sight_redraw
	// The map view's tiles within a city's culture level of (x, y), all its
	// tiles, or its next draw.
	virtual void refresh_map(int32_t x, int32_t y, int32_t level) = 0;
	virtual void redraw_all_tiles() = 0;
	// The map view's refresh flags or'ed with `bits` (1 its next draw).
	virtual void refresh_map_view(uint32_t bits) = 0;
	// A tile's animated effect taken off the animator as the tile goes.
	virtual void remove_tile_effect(TileEffect* effect) = 0;
	// A map's renderer's sprites freed as the map is destructed.
	virtual void free_map_renderer(Map* map) = 0;
	// The renderer the map record holds, constructed with the map and
	// destructed with the scenario.
	virtual void construct_map_renderer(Map* map) = 0;
	virtual void destruct_map_renderer(Map* map) = 0;
	virtual void redraw_tile(int32_t x, int32_t y) = 0;
	virtual void redraw_explored_tile(int32_t x, int32_t y) = 0;
	virtual void draw_tile(int32_t x, int32_t y) = 0;
	virtual void extend_dirty(int32_t x, int32_t y) = 0;
	virtual void refresh(Screen screen) = 0;
	// The city screen refreshed where it is open, and redone after a draft
	// where it shows.
	virtual void city_changed() = 0;
	virtual void city_drafted() = 0;
	virtual void spaceship_changed(bool locked) = 0;
	// The main screen's view moved to a tile.
	virtual bool show_tile(int32_t x, int32_t y) = 0;
	virtual void center_on(int32_t x, int32_t y, int32_t force, bool always) = 0;
	// The main screen scrolled to where it was kept scrolled (a load's
	// view where no unit is selected), forced.
	virtual void scroll_back() = 0;
	virtual void select_unit(Unit* unit, uint32_t regroup) = 0;
	// A new unit of `owner` put in the screen's cycle of units to select,
	// while the screen player's turn waits and it is the owner.
	virtual void new_selectable_unit(int32_t owner, int32_t id) = 0;

	// ----------------------------------------------------------- animations

	virtual void play_unit(Unit* u, int32_t kind, bool pump) = 0;
	virtual void run_animations() = 0;
	virtual void wait(int32_t ms, bool pump) = 0;
	virtual void collect_units() = 0;
	virtual int32_t add_moving(Unit* u) = 0;
	virtual void drop_moving(Unit* u) = 0;
	virtual void forget_unit(Unit* u) = 0;
	virtual void set_animating(bool on) = 0;
	virtual bool animating() = 0;
	virtual void show_battle(bool on) = 0;
	// A shown battle's end: the main screen told, the battle no longer shown.
	virtual void end_shown_battle() = 0;
	// The units and effects that a strike's animation draws, and their lists
	// emptied.
	virtual void add_battle_unit(Unit* u) = 0;
	virtual void add_battle_effect(Animation* effect) = 0;
	virtual void clear_battle_units() = 0;
	virtual void clear_battle_effects() = 0;
	// The animations still moving; one step of them drawn; the moves that
	// arrived ended.
	virtual int32_t moving_count() = 0;
	virtual void update_animations() = 0;
	virtual void end_moves() = 0;
	// The map's shaking switched, as an explosion does before and after.
	virtual void toggle_shaking() = 0;
	// The cursor kept through the animator's next run.
	virtual void keep_cursor() = 0;

	// ------------------------------------------------------------ the turns

	// A game's start from the front end's menus (game_start): whether the
	// player left the game; then the game running.
	virtual int32_t front_end(bool loaded) = 0;
	virtual void game_running() = 0;
	// The screens at the start of a game's turns: the main screen's turns,
	// the advisors' map, the history book, the main screen at the selected
	// unit or else (x, y), and the debug screen of a scenario.
	virtual void start_turns() = 0;
	virtual void lay_out_advisor_map() = 0;
	virtual void history_book_start() = 0;
	virtual void show_main_screen(int32_t x, int32_t y) = 0;
	virtual void debug_start() = 0;
	// The turn's timer (main_screen_timer_tick every 30 seconds).
	virtual void start_turn_timer() = 0;
	virtual void stop_turn_timer() = 0;
	// Whether the screen player's turn waits for the person's orders (the
	// main screen's, which the network layer reads too), and its end.
	virtual bool turn_waiting() = 0;
	virtual void set_turn_waiting(bool waiting) = 0;
	// The history book of the turn, where enough years have passed for the
	// screen player's era.
	virtual void history_book(int32_t era) = 0;
	// A person's turn of a hotseat game: the main screen hidden for its
	// password, the map's messages ended, then the main screen, the turn's
	// panels and the log shown for the person.
	virtual void hide_main() = 0;
	virtual void end_messages() = 0;
	virtual void show_turn_screens() = 0;
	virtual void end_human_turn() = 0;
	// The units of a player who sits out its turn skipped.
	virtual void skip_if_sitting_out(int32_t player) = 0;
	virtual void pause_input() = 0;
	virtual void resume_input() = 0;
	// The main screen and its turn window closed at a game's end.
	virtual void leave_main() = 0;

	// The interface's records that a saved game holds (the main screen's
	// CNSL, the foreign advisor's FAXX), and whether a load is being resumed
	// (the main screen's loading).
	virtual DataIO* console_record() = 0;
	virtual DataIO* foreign_advisor_record() = 0;
	virtual bool loading() = 0;
	virtual void set_loading(bool loading) = 0;
	// The science advisor's tree set to show what a spy stole: the thief and
	// the player it stole from.
	virtual void set_tech_tree_theft(int32_t thief, int32_t victim) = 0;
	// Bits joined to the list parts' image defaults' flags (WinMain's 4)
	// [what: their meaning].
	virtual void add_list_defaults_flags(uint32_t bits) = 0;

	// ------------------------------------------------- the game's lifecycle

	// A network game's host's setup, its saved game chosen, sent from the
	// staging screen (mp_send_game_setup) to every machine.
	virtual void send_session_setup() = 0;

	// Each at its point of the original's start-up, load, new game and exit.
	// Once the start-up has read the text labels: the popups' OK and
	// Cancel, the start-up's art and the interface's fonts.
	virtual void start_fonts() = 0;
	// The screens made at the scenario's start-up, and later the advisors'
	// words.
	virtual void start_up_screens(Scenario* scenario) = 0;
	virtual void start_up_advisor_words() = 0;
	// A scenario's art and texts read, each with its step of the load's
	// progress; `keep` keeps the civilopedia's entries.
	virtual void load_scenario_art(bool keep) = 0;
	// The art and texts let go of as the scenario's run ends.
	virtual void free_scenario_art() = 0;
	// On a load: the palace view reset, and later the diplomacy screen and
	// the advisors.
	virtual void reset_palace_view() = 0;
	virtual void reset_screens() = 0;
	// The popups' script file, as the scenario's folders resolve it.
	virtual void set_popup_script(gaddr<const char> path) = 0;
	// The scenario screen that a scenario's load opens on its stack: made
	// for Conquests!' folder (`scenarios` 0) or the Scenarios folders, run
	// until a file is chosen (its path, empty where none is), and ended.
	virtual void scenario_screen_open(int32_t scenarios) = 0;
	virtual gaddr<char> scenario_screen_run() = 0;
	virtual void scenario_screen_close() = 0;
	// A load's reset of the animator, before the units'.
	virtual void reset_animations() = 0;
	// Whether the main screen's turns have started: its cities' font, which
	// start_turns makes.
	virtual bool turns_started() = 0;
	virtual void new_game() = 0;            // main_screen_new_game
	// A new game's reset of the main screen, after its selection's: no site
	// unit, its units reset, no dirty area.
	virtual void reset_main_screen() = 0;
	// The map's grid switched on where it does not show.
	virtual void show_grid() = 0;
};

// The interface the rules call; set_interface installs it. The game's start-up
// and the rule tests' runner install the interface's own (civ3/ui/) through
// one function of the interface's.
Interface& the_interface();
void set_interface(Interface& ui);


} // namespace civ3::game
