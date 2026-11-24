// The end of the game's screens that the end (game_end, civ3/game/victory.cpp)
// makes on its frame: the victory screen, the leaders' pictures with their
// remarks, and the Historical Ranking, the warrior's strike that lights the
// player's rank (civ3/ui/victory_screen.cpp, civ3/ui/rank_view.cpp). The end
// inlines their constructors (form_construct, then their sprites, FLCs and
// FLC players, then their vtables) and the victory screen's destructor.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The victory screen (vtables 0x0066b888 and its surface part's 0x0066b870),
// 0x8fc bytes.
struct VictoryScreenLayout {
	embed<Form> form;                  // 0x000
	int32_t winner;                    // 0x574, the end's winner
	int32_t kind;                      // 0x578, VictoryScreen::Kind, from the end's kind (victory_screen_show)
	int32_t done;                      // 0x57c, ends its run's loop
	uint32_t last_change;              // 0x580, the time (timeGetTime's) the remark showing came
	uint32_t next_change;              // 0x584, the time its paint picks the next remark at
	int32_t leader_count;              // 0x588, the leaders' pictures loaded
	int32_t leaders[8];                // 0x58c, the player each picture is of, -1 for none; 0 the screen player's place
	char remark[0x100];                // 0x5ac, the remark showing
	int32_t speaker;                   // 0x6ac, its leader's place, 1 up
	int32_t hovered;                   // 0x6b0, close_box while the mouse is over the close box, else -1
	int32_t remark_lines;              // 0x6b4, the lines the remark wraps to
	int32_t bubble_x;                  // 0x6b8, the remark's bubble's place on the screen
	int32_t bubble_y;                  // 0x6bc
	embed<Sprite> picture;             // 0x6c0, the kind's, centred; the close box is placed by its size
	embed<Sprite> leader_pictures[8];  // 0x6ec, by place: the civilizations' leaders, by mood
	embed<Sprite> loved;               // 0x84c, the winner's civilization's LOVED_ icon, over each leader of a culture victory
	embed<Sprite> bubble_bottom;       // 0x878, the remark's bubble: Art\VictoryScreen\textbubble_bot.pcx
	embed<Sprite> bubble_middle;       // 0x8a4, a line's, textbubble_mid.pcx
	embed<Sprite> bubble_top;          // 0x8d0, textbubble_top.pcx, whose width the remark wraps in
};
static_assert(offsetof(VictoryScreenLayout, winner) == 0x574);
static_assert(offsetof(VictoryScreenLayout, kind) == 0x578);
static_assert(offsetof(VictoryScreenLayout, done) == 0x57c);
static_assert(offsetof(VictoryScreenLayout, last_change) == 0x580);
static_assert(offsetof(VictoryScreenLayout, next_change) == 0x584);
static_assert(offsetof(VictoryScreenLayout, leader_count) == 0x588);
static_assert(offsetof(VictoryScreenLayout, leaders) == 0x58c);
static_assert(offsetof(VictoryScreenLayout, remark) == 0x5ac);
static_assert(offsetof(VictoryScreenLayout, speaker) == 0x6ac);
static_assert(offsetof(VictoryScreenLayout, hovered) == 0x6b0);
static_assert(offsetof(VictoryScreenLayout, remark_lines) == 0x6b4);
static_assert(offsetof(VictoryScreenLayout, bubble_x) == 0x6b8);
static_assert(offsetof(VictoryScreenLayout, bubble_y) == 0x6bc);
static_assert(offsetof(VictoryScreenLayout, picture) == 0x6c0);
static_assert(offsetof(VictoryScreenLayout, leader_pictures) == 0x6ec);
static_assert(offsetof(VictoryScreenLayout, loved) == 0x84c);
static_assert(offsetof(VictoryScreenLayout, bubble_bottom) == 0x878);
static_assert(offsetof(VictoryScreenLayout, bubble_middle) == 0x8a4);
static_assert(offsetof(VictoryScreenLayout, bubble_top) == 0x8d0);
static_assert(sizeof(VictoryScreenLayout) == 0x8fc);

struct VictoryScreen : View<VictoryScreen, VictoryScreenLayout> {
	using View::View;
	CIV3_FIELDS(form, winner, kind, done, last_change, next_change, leader_count, leaders, remark, speaker, hovered,
	            remark_lines, bubble_x, bubble_y, picture, leader_pictures, loved, bubble_bottom, bubble_middle, bubble_top)

	static constexpr uint32_t surface_at = Form::surface_at;
	static constexpr int32_t close_box = 0x1f;
	// Its kinds, which its run sets from the end's (victory_screen_show) and
	// which pick its picture (victory_screen_pictures) and the leaders'
	// places and moods: the screen player's victory of each kind, a
	// retirement (the screen player's or another's) or a defeat. A wonders'
	// victory shows defeat.pcx, as a retirement and a defeat do, and a
	// victory points' one the domination's picture.
	enum Kind : int32_t {
		conquest = 0,
		culture = 1,
		diplomatic = 2,
		space_race = 3,
		domination = 4,
		score = 5,
		retirement = 6,
		defeat = 7,
		wonders = 8,
		victory_points = 9,
	};
	static constexpr uint32_t leader_slots = 8;
};

// The Historical Ranking (art\RankView; vtables 0x0066b700 and its surface
// part's 0x0066b6ec), 0xb98 bytes: the warrior strikes the high striker,
// its light climbs the bulbs to the screen player's score and the warrior
// cheers, scratches its head or falls. It runs in three phases of its own
// timer: the bulbs running up and down for three seconds, the strike, and
// the result.
struct RankViewLayout {
	embed<Form> form;                  // 0x000
	embed<Sprite> background;          // 0x574, Ranking_background.pcx, centred on the screen
	embed<Sprite> banners[2];          // 0x5a0, banner.pcx's two: the label's, at rest and lit
	embed<Sprite> bulbs[14];           // 0x5f8, bulb01.pcx up, each the whole picture with that bulb lit
	embed<Flc> flcs[4];                // 0x860, the warrior's: smash, scratch, victory, death
	embed<FlcPlayer> players[4];       // 0xa70, each of its FLC
	uint8_t phase_done;                // 0xb80, ends the phase's loop
	uint8_t closed;                    // 0xb81, Escape ends them all
	uint8_t smash_sounded;             // 0xb82, the strike's sound played
	uint8_t result_sounded;            // 0xb83, the scratch's or the fall's
	uint8_t victory_sounded;           // 0xb84, the cheer's
	uint8_t pad0[3];
	uint32_t phase_started;            // 0xb88, timeGetTime's
	int32_t phase;                     // 0xb8c, 0 to 2, 3 once it ends
	int32_t hovered;                   // 0xb90, close_box while the mouse is over the close box, else -1
	int32_t bulb_sounded;              // 0xb94, the bulb last sounded (its pitch), -1 for none
};
static_assert(offsetof(RankViewLayout, background) == 0x574);
static_assert(offsetof(RankViewLayout, banners) == 0x5a0);
static_assert(offsetof(RankViewLayout, bulbs) == 0x5f8);
static_assert(offsetof(RankViewLayout, flcs) == 0x860);
static_assert(offsetof(RankViewLayout, players) == 0xa70);
static_assert(offsetof(RankViewLayout, phase_done) == 0xb80);
static_assert(offsetof(RankViewLayout, closed) == 0xb81);
static_assert(offsetof(RankViewLayout, smash_sounded) == 0xb82);
static_assert(offsetof(RankViewLayout, result_sounded) == 0xb83);
static_assert(offsetof(RankViewLayout, victory_sounded) == 0xb84);
static_assert(offsetof(RankViewLayout, phase_started) == 0xb88);
static_assert(offsetof(RankViewLayout, phase) == 0xb8c);
static_assert(offsetof(RankViewLayout, hovered) == 0xb90);
static_assert(offsetof(RankViewLayout, bulb_sounded) == 0xb94);
static_assert(sizeof(RankViewLayout) == 0xb98);

struct RankView : View<RankView, RankViewLayout> {
	using View::View;
	CIV3_FIELDS(form, background, banners, bulbs, flcs, players, phase_done, closed, smash_sounded, result_sounded,
	            victory_sounded, phase_started, phase, hovered, bulb_sounded)

	static constexpr uint32_t surface_at = Form::surface_at;
	static constexpr int32_t close_box = 0x1f;
	static constexpr int32_t bulb_count = 14;
	// Its FLCs' and players' places.
	enum Warrior : uint32_t { smash = 0, scratch = 1, victory = 2, death = 3 };
};

namespace ui {

// The victory screen's run (thiscall, `kind` a Game::EndKind, `winner` a
// player): its kind for the screen player, its set-up, the first remark's
// time, then its loop until a click or a key ends it; its pictures go.
// Its set-up (0x005cdea0): the screen's rectangle, the kind's picture, the
// bubble's three, and a picture of each leader in the game but the
// barbarians (the screen player's in place 0), by its mood toward the
// winner (Text\PediaIcons.txt's entries); in a culture victory the
// winner's LOVED_ icon, keyed. Its draw (slot 0x58): the leaders, the
// remark and its bubble, which come and fade on its own timer, a new one
// drawn at random (rand) from the labels its speaker's fate gives.
void victory_screen_show(rc::Cpu& c, VictoryScreen self, int32_t kind, int32_t winner);
void victory_screen_set_up(rc::Cpu& c, VictoryScreen self);
void victory_screen_draw(rc::Cpu& c, VictoryScreen self);

// The Historical Ranking's run (thiscall): its set-up (0x00589370: the
// screen's rectangle, its pictures and the warrior's FLCs), its three
// phases' loops until Escape ends them, its pictures and FLCs released.
// Its draw (slot 0x58) draws the phase's picture by the time since it
// began: rank_view_draw_wait (the bulbs run up and down, then end the
// phase after three seconds), rank_view_draw_smash (the warrior strikes,
// the light rises to the screen player's bulb, the score's bulbs with the
// leader's titles), rank_view_draw_result (the bulb blinks, and the warrior
// reacts: falls below bulb 5, scratches its head below 9, else cheers).
// Its input: the close box (0x3b8, 0x2ce on the screen) as the mouse moves
// over it; a click on it ends the phase (a click elsewhere keeps it going);
// Enter ends the phase and Escape the ranking.
void rank_view_show(rc::Cpu& c, RankView self);
void rank_view_set_up(rc::Cpu& c, RankView self);
void rank_view_draw(rc::Cpu& c, RankView self);
void rank_view_draw_wait(rc::Cpu& c, RankView self, int32_t elapsed);
void rank_view_draw_smash(rc::Cpu& c, RankView self, int32_t elapsed);
void rank_view_draw_result(rc::Cpu& c, RankView self, int32_t elapsed);
void rank_view_mouse_move(rc::Cpu& c, RankView self, int32_t x, int32_t y);
void rank_view_click(rc::Cpu& c, RankView self, int32_t x, int32_t y);
uint32_t rank_view_key_down(rc::Cpu& c, RankView self, uint32_t character, uint32_t key);
// Its destructor (0x004f1a60, which the end inlines): its FLC players, FLCs
// and sprites, the last first, then its form.
void rank_view_destruct(rc::Cpu& c, RankView self);
gaddr<RankView> rank_view_delete(rc::Cpu& c, RankView self, uint32_t flags);
gaddr<RankView> rank_view_part_delete(rc::Cpu& c, Surface part, uint32_t flags);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::victory_screen_show, victory_screen_show);
CIV3_NATIVE(thiscall, civ3::ui::victory_screen_set_up, victory_screen_set_up);
CIV3_NATIVE(thiscall, civ3::ui::victory_screen_draw, victory_screen_draw);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_show, rank_view_show);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_set_up, rank_view_set_up);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_draw, rank_view_draw);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_draw_wait, rank_view_draw_wait);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_draw_smash, rank_view_draw_smash);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_draw_result, rank_view_draw_result);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_mouse_move, rank_view_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_click, rank_view_click);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_key_down, rank_view_key_down);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_destruct, rank_view_destruct);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_delete, rank_view_delete);
CIV3_NATIVE(thiscall, civ3::ui::rank_view_part_delete, rank_view_part_delete);
