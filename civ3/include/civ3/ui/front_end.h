// The front end: the title screen, the main menu and the setup screens a new
// game starts from.
#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/frame.h"
#include "civ3/game/map.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct CampaignScreen;

CIV3_GLOBAL_INIT(main_menu_choice, main_menu_choice, int32_t, -1);
CIV3_GLOBAL(main_menu_shown, main_menu_shown, uint8_t);
CIV3_GLOBAL(version_text, version_text, char[0x20]);
CIV3_GLOBAL(version_remark, version_remark, char[0x100]);
CIV3_GLOBAL(version_line, version_line, char[0x100]);
CIV3_GLOBAL(title_background_sprite, title_background_sprite, Sprite);
CIV3_GLOBAL(title_button_sprites, title_button_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(ok_button_sprites, ok_button_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(close_button_sprites, close_button_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(check_box_sprites, check_box_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(round_button_sprites, round_button_sprites, embed<Sprite>[9]);
CIV3_GLOBAL(radio_button_sprites, radio_button_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(advisor_close_sprites, advisor_close_sprites, embed<Sprite>[3]);
CIV3_GLOBAL(font_table, font_table, DrawingFontTable);
CIV3_GLOBAL_INIT(the_popup_frame, popup_frame, SurfaceFrame,
                 {{global_ptr<&art_assets::popup_border_top_left>(), global_ptr<&art_assets::popup_border_top_right>(),
                   global_ptr<&art_assets::popup_border_bottom_left>(),
                   global_ptr<&art_assets::popup_border_bottom_right>()},
                  {global_ptr<&art_assets::popup_border_top>(), global_ptr<&art_assets::popup_border_bottom>()},
                  {global_ptr<&art_assets::popup_border_left>(), global_ptr<&art_assets::popup_border_right>()},
                  global_ptr<&art_assets::popup_background_surface>(),
                  7});

// The world setup screen (constructor world_setup_construct, vtables
// world_setup_vtable and, of its surface, world_setup_surface_vtable),
// which main_menu_new_game makes on its stack: its art, its controls and
// its choices, by the screen's buttons.
struct WorldSetupLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	// Its fonts: the title's (24), the headings' (14) and the choices' (14).
	gaddr<DrawingFont> title_font;     // 0x0574
	gaddr<DrawingFont> heading_font;   // 0x0578
	gaddr<DrawingFont> choice_font;    // 0x057c
	embed<Sprite> background;          // 0x0580
	// The large pictures of each choice and its buttons, plain, under the
	// mouse and chosen, of the landmass and water's nine (by water across
	// and landmass down) and of the climates', temperatures' and ages'
	// three.
	embed<Sprite> landmass_pictures[9]; // 0x05ac
	embed<Sprite> landmass_buttons[27]; // 0x0738
	embed<Sprite> climate_pictures[3]; // 0x0bdc
	embed<Sprite> climate_buttons[9];  // 0x0c60
	embed<Sprite> temperature_pictures[3]; // 0x0dec
	embed<Sprite> temperature_buttons[9]; // 0x0e70
	embed<Sprite> age_pictures[3];     // 0x0ffc
	embed<Sprite> age_buttons[9];      // 0x1080
	embed<TextField> seed_field;        // 0x120c, the seed's field
	embed<Button> ok_button;           // 0x2bb0, Continue (0)
	embed<Button> back_button;         // 0x3284, Back (-1)
	// Its hit map, a surface whose pixels are the spots of its choices
	// (255 off them).
	embed<Surface> hit_map;            // 0x3958
	int32_t world_size;                // 0x3c10, 5 random
	int32_t barbarian_activity;        // 0x3c14, one above the setting's (0 none)
	int32_t ocean_coverage;            // 0x3c18
	int32_t landmass;                  // 0x3c1c
	int32_t aridity;                   // 0x3c20
	int32_t temperature;               // 0x3c24
	int32_t age;                       // 0x3c28
	int32_t hovered;                   // 0x3c2c, the hit map's spot under the mouse, -1 for none
	int32_t result;                    // 0x3c30, -1 cancelled
	char ok_tip[0x100];                // 0x3c34
	char back_tip[0x100];              // 0x3d34
};
static_assert(offsetof(WorldSetupLayout, title_font) == 0x574);
static_assert(offsetof(WorldSetupLayout, background) == 0x580);
static_assert(offsetof(WorldSetupLayout, landmass_pictures) == 0x5ac);
static_assert(offsetof(WorldSetupLayout, landmass_buttons) == 0x738);
static_assert(offsetof(WorldSetupLayout, climate_pictures) == 0xbdc);
static_assert(offsetof(WorldSetupLayout, climate_buttons) == 0xc60);
static_assert(offsetof(WorldSetupLayout, temperature_pictures) == 0xdec);
static_assert(offsetof(WorldSetupLayout, temperature_buttons) == 0xe70);
static_assert(offsetof(WorldSetupLayout, age_pictures) == 0xffc);
static_assert(offsetof(WorldSetupLayout, age_buttons) == 0x1080);
static_assert(offsetof(WorldSetupLayout, seed_field) == 0x120c);
static_assert(offsetof(WorldSetupLayout, ok_button) == 0x2bb0);
static_assert(offsetof(WorldSetupLayout, back_button) == 0x3284);
static_assert(offsetof(WorldSetupLayout, hit_map) == 0x3958);
static_assert(offsetof(WorldSetupLayout, world_size) == 0x3c10);
static_assert(offsetof(WorldSetupLayout, barbarian_activity) == 0x3c14);
static_assert(offsetof(WorldSetupLayout, age) == 0x3c28);
static_assert(offsetof(WorldSetupLayout, hovered) == 0x3c2c);
static_assert(offsetof(WorldSetupLayout, result) == 0x3c30);
static_assert(offsetof(WorldSetupLayout, ok_tip) == 0x3c34);
static_assert(offsetof(WorldSetupLayout, back_tip) == 0x3d34);

struct WorldSetup : View<WorldSetup, WorldSetupLayout> {
	using View::View;
	CIV3_FIELDS(form, title_font, heading_font, choice_font, background, landmass_pictures, landmass_buttons,
	            climate_pictures, climate_buttons, temperature_pictures, temperature_buttons, age_pictures, age_buttons, seed_field, ok_button,
	            back_button, hit_map, world_size, barbarian_activity, ocean_coverage, landmass, aridity,
	            temperature, age, hovered, result, ok_tip, back_tip)

	TextField seed() const { return seed_field(); }

	// The hit map's spots: the world sizes (5 random), the barbarians'
	// activities, the landmass and water's nine and random, then the
	// climates', the temperatures' and the ages' three, the climate's
	// random after its three, which makes all three random.
	static constexpr int32_t spot_barbarians = 6, spot_landmass = 12, spot_landmass_random = 21, spot_climate = 22,
	                         spot_temperature = 26, spot_age = 30, spot_end = 34;
	// The choice that is random.
	static constexpr int32_t random_choice = 3;
	// A button's sprites in its array, by its state.
	enum ButtonState : uint32_t { plain = 0, under_mouse = 1, chosen = 2 };
};

CIV3_GLOBAL(quit_game, quit_game, int32_t);
struct PlayerSetup;

namespace ui {

// Whether the Conquests screen's choice can be played: its scenario's
// file (campaign_path, at its 0x1aa8) opens for reading.
bool campaign_chosen(rc::Cpu& c, CampaignScreen self);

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
void player_setup_load_art(rc::Cpu& c, PlayerSetup self, uint8_t new_game);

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

// The world setup screen's life: its constructor (its form, its sprites,
// its seed's field, its two buttons and its hit map), its destructor, its
// deleting destructor (the vtable's slot 0, and the same from its
// surface's vtable's slot 3), and the release of its art as its run ends
// (its hit map and its sprites, the climate's and the temperature's
// buttons but their first state's three released three times each and the
// other states' not at all; its cursor refreshed).
WorldSetup world_setup_construct(rc::Cpu& c, WorldSetup self);
void world_setup_destruct(rc::Cpu& c, WorldSetup self);
WorldSetup world_setup_delete(rc::Cpu& c, WorldSetup self, int32_t flags);
WorldSetup world_setup_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags);
uint32_t world_setup_release_art(rc::Cpu& c, WorldSetup self);

// The screen drawn (slot 0x58): its background and title, its choices
// (the landmass and water, the barbarians, the world sizes, the
// temperature, the climate and the age), the seed's heading and its field.
// Each choice draws its heading, its large picture where it has one, its
// buttons, each plain, under the mouse or chosen, with its text, and its
// spots on the hit map.
void world_setup_draw(rc::Cpu& c, WorldSetup self);
void world_setup_draw_sizes(rc::Cpu& c, WorldSetup self);
void world_setup_draw_barbarians(rc::Cpu& c, WorldSetup self);
void world_setup_draw_landmass(rc::Cpu& c, WorldSetup self);
void world_setup_draw_climate(rc::Cpu& c, WorldSetup self);
void world_setup_draw_temperature(rc::Cpu& c, WorldSetup self);
void world_setup_draw_age(rc::Cpu& c, WorldSetup self);

// The world setup screen's input (its vtable's 0x6c, 0x74, 0x8c and 0xd4):
// the spot under the mouse kept, with the sound of a new one; a click's
// choice (a world size or the barbarians' with one sound, the others with
// another; a random climate, temperature or age makes the other two random,
// and a chosen one after a random one makes them the middle); Return
// accepts (0) and Escape cancels (-1), as do the Continue (0) and Back (-1)
// buttons, each with its sound, closing the screen.
void world_setup_mouse_move(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y);
void world_setup_left_up(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y);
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
CIV3_NATIVE(thiscall, civ3::ui::world_setup_construct, world_setup_construct);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_destruct, world_setup_destruct);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_delete, world_setup_delete);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_delete_from_surface, world_setup_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_release_art, world_setup_release_art);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_draw, world_setup_draw);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_draw_sizes, world_setup_draw_sizes);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_draw_barbarians, world_setup_draw_barbarians);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_draw_landmass, world_setup_draw_landmass);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_draw_climate, world_setup_draw_climate);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_draw_temperature, world_setup_draw_temperature);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_draw_age, world_setup_draw_age);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_mouse_move, world_setup_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_left_up, world_setup_left_up);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_key, world_setup_key);
CIV3_NATIVE(thiscall, civ3::ui::world_setup_command, world_setup_command);
CIV3_NATIVE(cdecl, civ3::ui::main_menu_new_game, main_menu_new_game);
CIV3_NATIVE(cdecl, civ3::ui::title_load_art, title_load_art);
CIV3_NATIVE(cdecl, civ3::ui::game_start, game_start);
CIV3_NATIVE(thiscall, civ3::ui::campaign_chosen, campaign_chosen);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_load_art, player_setup_load_art);
