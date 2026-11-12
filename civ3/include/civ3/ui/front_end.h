// The front end: the title screen, the main menu and the setup screens a new
// game starts from.
#pragma once

#include "civ3/game/map.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// The world setup screen, as far as its hand-written methods read it: its
// choices, by the screen's buttons.
struct WorldSetupLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000
	uint8_t pad0[0x2b40 - 0x4];
	uint32_t seed_text;                // 0x2b40, the seed's text field's text
	uint8_t pad1[0x3c10 - 0x2b44];
	int32_t world_size;                // 0x3c10, 5 random
	int32_t barbarian_activity;        // 0x3c14, one above the setting's (0 none)
	int32_t ocean_coverage;            // 0x3c18
	int32_t landmass;                  // 0x3c1c
	int32_t aridity;                   // 0x3c20
	int32_t temperature;               // 0x3c24
	int32_t age;                       // 0x3c28
	int32_t hovered;                   // 0x3c2c, the hit map's spot under the mouse, -1 for none
	int32_t result;                    // 0x3c30, -1 cancelled
};
static_assert(offsetof(WorldSetupLayout, seed_text) == 0x2b40);
static_assert(offsetof(WorldSetupLayout, world_size) == 0x3c10);
static_assert(offsetof(WorldSetupLayout, barbarian_activity) == 0x3c14);
static_assert(offsetof(WorldSetupLayout, age) == 0x3c28);
static_assert(offsetof(WorldSetupLayout, hovered) == 0x3c2c);
static_assert(offsetof(WorldSetupLayout, result) == 0x3c30);

struct WorldSetup : View<WorldSetup, WorldSetupLayout> {
	using View::View;
	CIV3_FIELDS(vtable, seed_text, world_size, barbarian_activity, ocean_coverage, landmass, aridity, temperature,
	            age, hovered, result)

	// Its hit map, a surface whose pixels are the spots of its choices
	// (255 off them).
	static constexpr uint32_t hit_map_at = 0x3958;
	// The hit map's spots: the world sizes (5 random), the barbarians'
	// activities, the landmass and water's nine and random, then the
	// climates', the temperatures' and the ages' three and random each.
	static constexpr int32_t spot_barbarians = 6, spot_landmass = 12, spot_landmass_random = 21, spot_climate = 22,
	                         spot_temperature = 26, spot_age = 30, spot_end = 34;
	// The choice that is random.
	static constexpr int32_t random_choice = 3;

	// Its two controls that it hides as it opens [guess: the scenario's].
	static constexpr uint32_t hidden_at[2] = {0x2bb0, 0x3284};
};

namespace ui {

// The main menu (0x0054f5d0), from the start of the game: the
// volumes from the preferences, the version and its remark (Text\version.txt),
// the labels; then until a game starts or the game quits: the title drawn
// (its background, the version, the copyright), the choice (a quick start
// where `quick`, the network's where a game is being joined, else the
// menu's; none or 10 quits, 1) kept as the setup's top menu, the screens'
// state reset [guess], and the choice run: a new game (0), one of the
// default rules asked first (1, the GrandChoice preference), a quick
// start (2), a saved game (3), a scenario (4, 5), the conquests (6), the
// hall of fame [guess] (7), a network game (8: its type, the session or
// lobby, or a hotseat or e-mail game's names) and the credits (9). It
// returns the game's quit code.
int32_t game_start(rc::Cpu& c, uint8_t quick);

// The interface's art loaded as the title screen first shows
// (0x0054b180): the popups' background hook set, then each
// picture whose path (as the scenario resolves it) differs from the one
// it last read: the popups' and menus' background (a surface the popups
// take), the title's background, its three buttons and their alpha, the
// OK and close buttons' states (and the popups' table of them), the check
// boxes' states; the controls' styles and sizes [guess]; the popups' own
// art (popup_load_art); and the combo boxes' top bar and buttons. A
// failed read of the background or a combo box's picture ends it.
void title_load_art(rc::Cpu& c);

// The player setup screen's art (0x005819d0), its form at
// `self`: the pictures of art\playersetup cut (the background, by whose
// size the window is put in the middle of the screen, and nothing more
// where that fails; the leader's frame, the custom leader's button, and
// the Civilopedia's description box), its fonts and surfaces; its choices
// from the new game's settings (the civilization the last game's actual
// one for a new game, `new_game`, or random where it is none or not
// playable; the rules masked; the game's flags' low 18 bits set), the
// civilizations listed; its Continue, Back, Description and Game Limits
// buttons; a scenario's human leader [guess] and turn limit; and the
// chosen civilization's leader animated.
void player_setup_load_art(rc::Cpu& c, uint32_t self, uint8_t new_game);

// The world setup screen's art (0x005dcf70): the pictures of
// art\worldsetup cut (the background, by whose size the window is put in
// the middle of the screen, and nothing more where that fails; the
// landmass and water's nine and their buttons; the climate's, the
// temperature's and the age's three each and their buttons), its fonts,
// its own surface filled; its choices from the new game's settings (the
// last game's actual ones for a new game, `new_game`); its Continue and
// Back buttons; and the seed's field, its colours by the screen's pixel
// format. The world is not read.
void world_setup_load_art(rc::Cpu& c, WorldSetup self, WorldCharacteristics world, uint8_t new_game);

// The world setup screen run (0x005dcd50): its art and window
// for `world` (world_setup_load_art, `new_game`: a new game's rather than
// a scenario's), opened, run; then its choices kept in the new game's
// settings (conquests.ini's World*): the seed's text copied (10 bytes) and
// its number, or, for a text with anything but zeroes that is none, a hash
// of it (h * 33 + c); a random world size (5) drawn from rand; and each
// choice, clamped, made the world's. Its art released; it returns its
// result (-1 cancelled).
int32_t world_setup_run(rc::Cpu& c, WorldSetup self, WorldCharacteristics world, uint8_t new_game);

// The world setup screen's input (its vtable's 0x6c, 0x74, 0x8c and 0xd4):
// the spot under the mouse kept, with the sound of a new one; a click's
// choice (a world size or the barbarians' with one sound, the others with
// another; a random climate, temperature or age makes the other two random,
// and a chosen one after a random one makes them the middle); Return
// accepts (0) and Escape cancels (-1), as do the Continue (0) and Back (-1)
// buttons, each with its sound, closing the screen.
void world_setup_mouse_move(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y);
void world_setup_left_down(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y);
uint32_t world_setup_key(rc::Cpu& c, WorldSetup self, int32_t character, int32_t key);
void world_setup_command(rc::Cpu& c, WorldSetup self, int32_t id);

// A new game from the main menu (0x0054ea40), of `mode` (0 a
// new game, 1, 3 a scenario's, 2 a quick start): the first two, and a
// scenario without its own world (the scenario's 0x84c), run the world
// setup screen, and again each time the setup (game_set_up) is cancelled;
// the others clamp the new game's settings into the map's world, a random
// world size (5) drawn from rand. Whether it was cancelled (the world
// setup, or the setup without the screen).
bool main_menu_new_game(rc::Cpu& c, int32_t mode);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::world_setup_load_art, world_setup_load_art);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_run, world_setup_run);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_mouse_move, world_setup_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_left_down, world_setup_left_down);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_key, world_setup_key);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_command, world_setup_command);
CIV3_NATIVE(cdecl, civ3::ui::main_menu_new_game, main_menu_new_game);
CIV3_NATIVE(cdecl, civ3::ui::title_load_art, title_load_art);
CIV3_NATIVE(cdecl, civ3::ui::game_start, game_start);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_load_art, player_setup_load_art);
