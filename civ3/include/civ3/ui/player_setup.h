// The player setup screen (constructor player_setup_screen_construct,
// vtables player_setup_vtable and, of its surface,
// player_setup_surface_vtable), which game_set_up makes on its stack: the
// player's civilization, its leader and the custom leader's names, the
// difficulty, the aggression, the rules, the limits and the victory
// conditions, and each other player's civilization in a picker of its own.
#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/map.h"
#include "civ3/game/new_game.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/picker.h"
#include "civ3/guest/view.h"

namespace civ3 {

CIV3_GLOBAL_INIT(player_setup_leader_era, player_setup_leader_era, int32_t, -1);
CIV3_GLOBAL_INIT(player_setup_leader_mood, player_setup_leader_mood, int32_t, 90);

// A picker of the screen's other players (constructor
// player_setup_picker_construct, vtable player_setup_picker_vtable): which
// player it is and where the screen made it.
struct PlayerSetupPickerLayout {
	embed<Picker> picker;              // 0x0000
	gaddr<struct PlayerSetup> screen;  // 0x34bc, the screen it is on
	int32_t player;                    // 0x34c0, the other player's index, from 0 (the second player)
	int32_t unknown_34c4;              // 0x34c4
	int32_t x;                         // 0x34c8
	int32_t y;                         // 0x34cc
	int32_t width;                     // 0x34d0
	int32_t height;                    // 0x34d4, 100
};
static_assert(offsetof(PlayerSetupPickerLayout, screen) == 0x34bc);
static_assert(offsetof(PlayerSetupPickerLayout, player) == 0x34c0);
static_assert(offsetof(PlayerSetupPickerLayout, height) == 0x34d4);
static_assert(sizeof(PlayerSetupPickerLayout) == 0x34d8);

struct PlayerSetupPicker : View<PlayerSetupPicker, PlayerSetupPickerLayout> {
	using View::View;
	CIV3_FIELDS(picker, screen, player, unknown_34c4, x, y, width, height)

	static constexpr uint32_t size = sizeof(PlayerSetupPickerLayout);
};

struct PlayerSetupLayout {
	embed<Form> form;                  // 0x00000
	uint32_t leader_time;              // 0x00574, timeGetTime of the leader's last frame
	char ok_tip[0x100];                // 0x00578
	char back_tip[0x100];              // 0x00678
	embed<Surface> leader_surface;     // 0x00778, the leader's head is drawn on
	embed<LeaderArt> leader;           // 0x00a30
	// Its fonts: the title's (24), the headings' (16) and the texts' (14).
	gaddr<DrawingFont> title_font;     // 0x00ea4
	gaddr<DrawingFont> heading_font;   // 0x00ea8
	gaddr<DrawingFont> text_font;      // 0x00eac
	embed<Sprite> background;          // 0x00eb0
	embed<Sprite> leader_frame;        // 0x00edc
	embed<Sprite> description_box[3];  // 0x00f08
	embed<Sprite> custom_leader_buttons[3]; // 0x00f8c
	embed<Button> ok_button;           // 0x01010, Continue (0)
	embed<Button> back_button;         // 0x016e4, Back (-1)
	embed<Button> description_button;  // 0x01db8, Description (1)
	embed<Button> limits_button;       // 0x0248c, Game Limits (2)
	// Its hit map, a surface whose pixels are the spots of its choices.
	embed<Surface> hit_map;            // 0x02b60
	int32_t civilization;              // 0x02e18, the player's, the scenario's count for random
	uint32_t rules;                    // 0x02e1c, Game::flags' bits
	int32_t difficulty;                // 0x02e20
	int32_t aggression;                // 0x02e24
	int32_t turn_limit;                // 0x02e28
	int32_t unknown_2e2c;              // 0x02e2c
	// The victory conditions: the victory point limit to the gold for a
	// capture, in the scenario's order (GameSetup's 0x7c to 0xac).
	int32_t victory[13];               // 0x02e30
	gaddr<int32_t> civs;               // 0x02e64, the other players' civilizations, 0 for none
	int32_t hovered;                   // 0x02e68
	int32_t open_picker;               // 0x02e6c, -1 for none
	embed<CustomLeader> custom_leader; // 0x02e70
	embed<PlayerSetupPicker> pickers[32]; // 0x02f28
	int32_t result;                    // 0x6ca28, 0 accepted
	// The scenario's civilizations that a player may still take (a byte of
	// operator new's each, 1 or 0), and the other players that the scenario
	// fixes, a bit each.
	gaddr<uint8_t> free_civs;          // 0x6ca2c
	uint32_t fixed_players;            // 0x6ca30
};
static_assert(offsetof(PlayerSetupLayout, leader_time) == 0x574);
static_assert(offsetof(PlayerSetupLayout, leader_surface) == 0x778);
static_assert(offsetof(PlayerSetupLayout, leader) == 0xa30);
static_assert(offsetof(PlayerSetupLayout, title_font) == 0xea4);
static_assert(offsetof(PlayerSetupLayout, background) == 0xeb0);
static_assert(offsetof(PlayerSetupLayout, description_box) == 0xf08);
static_assert(offsetof(PlayerSetupLayout, custom_leader_buttons) == 0xf8c);
static_assert(offsetof(PlayerSetupLayout, ok_button) == 0x1010);
static_assert(offsetof(PlayerSetupLayout, limits_button) == 0x248c);
static_assert(offsetof(PlayerSetupLayout, hit_map) == 0x2b60);
static_assert(offsetof(PlayerSetupLayout, civilization) == 0x2e18);
static_assert(offsetof(PlayerSetupLayout, victory) == 0x2e30);
static_assert(offsetof(PlayerSetupLayout, civs) == 0x2e64);
static_assert(offsetof(PlayerSetupLayout, custom_leader) == 0x2e70);
static_assert(offsetof(PlayerSetupLayout, pickers) == 0x2f28);
static_assert(offsetof(PlayerSetupLayout, result) == 0x6ca28);
static_assert(offsetof(PlayerSetupLayout, fixed_players) == 0x6ca30);
static_assert(sizeof(PlayerSetupLayout) == 0x6ca34);

struct PlayerSetup : View<PlayerSetup, PlayerSetupLayout> {
	using View::View;
	CIV3_FIELDS(form, leader_time, ok_tip, back_tip, leader_surface, leader, title_font, heading_font, text_font,
	            background, leader_frame, description_box, custom_leader_buttons, ok_button, back_button,
	            description_button, limits_button, hit_map, civilization, rules, difficulty, aggression, turn_limit,
	            unknown_2e2c, victory, civs, hovered, open_picker, custom_leader, pickers, result, free_civs,
	            fixed_players)
};

CIV3_GLOBAL(player_setup_current, player_setup_current, gaddr<PlayerSetup>);

namespace ui {

// The screen's life: its constructor (its form, its leader, its sprites,
// its four buttons, its hit map and its 32 pickers), its destructor, its
// deleting destructor (the vtable's slot 0, and the same from its
// surface's vtable's slot 3), and its pickers' constructor.
PlayerSetup player_setup_screen_construct(rc::Cpu& c, PlayerSetup self);
void player_setup_screen_destruct(rc::Cpu& c, PlayerSetup self);
PlayerSetup player_setup_delete(rc::Cpu& c, PlayerSetup self, int32_t flags);
PlayerSetup player_setup_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags);
PlayerSetupPicker player_setup_picker_construct(rc::Cpu& c, PlayerSetupPicker self);

// The screen run (0x005816d0) for the players' civilizations `civs` (the
// second player's first) and the custom leader `leader`: its art for a new
// game's or a scenario's settings, opened and run with its leader animated
// (player_setup_animate); the scenario's players put in their places
// (player_setup_place_players); then its choices kept in the game and the
// new game's settings, the player's civilization at `civ_out`, the leader
// copied back, and its art let go of. 1 where it was accepted, else -1.
int32_t player_setup_screen_run(rc::Cpu& c, PlayerSetup self, gaddr<int32_t> civ_out, gaddr<int32_t> civs,
                                gaddr<CustomLeaderLayout> leader, uint8_t new_game);

// The idle work of the run (0x00585280, cdecl): the current screen's
// leader drawn on and put on the screen (but for random), the messages
// pumped and the screen presented. It returns 1.
uint32_t player_setup_animate(rc::Cpu& c);

// The other players moved up over the gaps the screen left among them,
// the scenario's players swapped with them; and in a scenario of several
// human leaders, a random civilization made one of theirs and the
// scenario's leaders put in the screen's order (0x00584a50).
void player_setup_place_players(rc::Cpu& c, PlayerSetup self);

// The other players' civilizations where they are none chosen (-1): the
// new game's (the last game's actual ones, `new_game`), or the random one
// where that is not playable or taken already, or none past the seventh
// player without the setup's map of more than eight (0x00582e50).
void player_setup_list_civs(rc::Cpu& c, PlayerSetup self, uint8_t new_game);

// The civilizations a player may take (0x00585710): all but those of the
// scenario's leaders that are not the human's; the player's random where
// its own is not one, or not playable.
void player_setup_make_civ_list(rc::Cpu& c, PlayerSetup self);

// The other players' civilizations as the scenario's leaders fix them
// (0x005857e0), the human's skipped: their own, random (-2) or, where the
// leader has none (-3), the screen's where it is playable and no leader's.
void player_setup_count_civs(rc::Cpu& c, PlayerSetup self);

// The rules (the new game's, or the scenario's where it has its own) and
// the victory conditions, the scenario's (0x005858d0).
void player_setup_read_rules(rc::Cpu& c, PlayerSetup self);

// The other players' pickers made, in columns of up to eight, each with
// its civilization, random and none (0x00582f80); those the scenario fixes
// disabled.
void player_setup_fill_lists(rc::Cpu& c, PlayerSetup self);

// Its drawing (civ3/ui/player_setup_draw.cpp), on its surface and its hit
// map, whose spots are the screen's choices: the civilizations (1 to the
// count, random the count's), the custom leader (the count + 1), the
// difficulties (from the count + 2), the rules (19 from the count + the
// difficulties + 2, the last all of them), the other players' all random
// (the count + the difficulties + 0x15) and the aggressions (5 from + 0x16).
// The screen's paint (the vtable's slot 0x58, 0x00582220): its background,
// title and each part below.
void player_setup_draw(rc::Cpu& c, PlayerSetup self);
// The player's civilizations in two columns, each with its round button,
// random among them, and the custom leader's button and title line
// (0x005822b0); the leader's frame where none is chosen.
void player_setup_draw_civilizations(rc::Cpu& c, PlayerSetup self);
// The leader's title, name and civilization, with its flavours, from the
// custom leader where it has them, else the civilization's (where it is one
// below `limit`), else "?" (0x005826f0).
void player_setup_draw_leader_title(rc::Cpu& c, PlayerSetup self, int32_t limit);
// The aggression's five choices (0x00582950).
void player_setup_draw_aggression(rc::Cpu& c, PlayerSetup self);
// The difficulties across the screen, with the easiest's and the hardest's
// labels; those the human leader's difficulty rules out left off
// (0x00582b70).
void player_setup_draw_difficulty(rc::Cpu& c, PlayerSetup self);
// The other players' all random, chosen where each is random, unless the
// scenario fixes them all (0x005831c0).
void player_setup_draw_all_random(rc::Cpu& c, PlayerSetup self);
// The rules' check boxes, those the scenario's own rules or victory
// conditions leave to the player, and all of them (0x00583470).
void player_setup_draw_rules(rc::Cpu& c, PlayerSetup self);
// The rules that all of them sets (0x00585af0).
uint32_t player_setup_all_rules(rc::Cpu& c);

// Its input (civ3/ui/player_setup_input.cpp): the mouse's move over its
// spots (slot 0x6c), a left click on one (slot 0x74), a right click, the
// Civilopedia's page of the civilization under it (slot 0x80), Return and
// Escape (slot 0x8c, 1), and its buttons (slot 0xd4): Continue (0), Back
// (-1), Description (1), the Civilopedia's page of the chosen civilization,
// and Game Limits (2), the limits' popup and each limit's entry.
void player_setup_mouse_move(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y);
void player_setup_left_up(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y);
void player_setup_right_up(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y);
uint32_t player_setup_key_down(rc::Cpu& c, PlayerSetup self, int32_t character, int32_t key);
void player_setup_command(rc::Cpu& c, PlayerSetup self, int32_t id);
// The custom leader's names and gender in the game's popup, from the
// chosen civilization's where it has none (0x00584c70).
void player_setup_name_leader(rc::Cpu& c, PlayerSetup self);
// A picker's slot 0 (0x005852f0): its choices made anew (its own, none,
// random and the civilizations no other player has), the open picker
// closed, and it opened; and its slot 8, a choice (0x005856a0): the
// player's civilization, a refresh of the screen.
void player_setup_picker_open(rc::Cpu& c, PlayerSetupPicker self);
void player_setup_picker_chosen(rc::Cpu& c, PlayerSetupPicker self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::player_setup_screen_construct, player_setup_screen_construct);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_screen_destruct, player_setup_screen_destruct);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_delete, player_setup_delete);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_delete_from_surface, player_setup_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_picker_construct, player_setup_picker_construct);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_screen_run, player_setup_screen_run);
CIV3_NATIVE(cdecl, civ3::ui::player_setup_animate, player_setup_animate);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_place_players, player_setup_place_players);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_list_civs, player_setup_list_civs);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_make_civ_list, player_setup_make_civ_list);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_count_civs, player_setup_count_civs);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_read_rules, player_setup_read_rules);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_fill_lists, player_setup_fill_lists);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_draw, player_setup_draw);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_draw_civilizations, player_setup_draw_civilizations);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_draw_leader_title, player_setup_draw_leader_title);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_draw_aggression, player_setup_draw_aggression);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_draw_difficulty, player_setup_draw_difficulty);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_draw_all_random, player_setup_draw_all_random);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_draw_rules, player_setup_draw_rules);
CIV3_NATIVE(cdecl, civ3::ui::player_setup_all_rules, player_setup_all_rules);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_mouse_move, player_setup_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_left_up, player_setup_left_up);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_right_up, player_setup_right_up);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_key_down, player_setup_key_down);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_command, player_setup_command);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_name_leader, player_setup_name_leader);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_picker_open, player_setup_picker_open);
CIV3_NATIVE(thiscall, civ3::ui::player_setup_picker_chosen, player_setup_picker_chosen);
