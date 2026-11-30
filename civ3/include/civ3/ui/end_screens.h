// End-of-game screens: VictoryScreen and Historical Ranking (RankView).
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/view.h"

namespace civ3 {

// Victory screen (0x8fc bytes; vtables 0x0066b888 / 0x0066b870).
struct VictoryScreen : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	int32_t winner;                    // 0x574
	int32_t kind;                      // 0x578, VictoryScreen::Kind
	int32_t done;                      // 0x57c
	uint32_t last_change;              // 0x580, timeGetTime of current remark
	uint32_t next_change;              // 0x584, timeGetTime for next remark
	int32_t leader_count;              // 0x588
	int32_t leaders[8];                // 0x58c, player index per slot (-1 = none; slot 0 = screen player)
	FixedString<0x100> remark;         // 0x5ac
	int32_t speaker;                   // 0x6ac, 1-based leader slot
	int32_t hovered;                   // 0x6b0, close_box or -1
	int32_t remark_lines;              // 0x6b4
	int32_t bubble_x;                  // 0x6b8
	int32_t bubble_y;                  // 0x6bc
	Sprite picture;             // 0x6c0
	Sprite leader_pictures[8];  // 0x6ec
	Sprite loved;               // 0x84c, winner's LOVED_ icon (culture victory)
	Sprite bubble_bottom;       // 0x878, Art\VictoryScreen\textbubble_bot.pcx
	Sprite bubble_middle;       // 0x8a4, textbubble_mid.pcx
	Sprite bubble_top;          // 0x8d0, textbubble_top.pcx
	CIV3_FIELDS(winner, kind, done, last_change, next_change, leader_count, leaders, remark, speaker, hovered,
	            remark_lines, bubble_x, bubble_y, picture, leader_pictures, loved, bubble_bottom, bubble_middle, bubble_top)

	static constexpr int32_t close_box = 0x1f;
	// Mapped from Game::EndKind; wonders uses defeat.pcx and victory_points uses domination art.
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

// Historical Ranking high-striker screen (0xb98 bytes; vtables 0x0066b700 / 0x0066b6ec).
struct RankView : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	Sprite background;          // 0x574, Ranking_background.pcx
	Sprite banners[2];          // 0x5a0, banner.pcx (dim / lit)
	Sprite bulbs[14];           // 0x5f8, bulb01.pcx..bulb14.pcx
	Flc flcs[4];                // 0x860, indexed by RankView::Warrior
	FlcPlayer players[4];       // 0xa70
	uint8_t phase_done;                // 0xb80
	uint8_t closed;                    // 0xb81
	uint8_t smash_sounded;             // 0xb82
	uint8_t result_sounded;            // 0xb83
	uint8_t victory_sounded;           // 0xb84
	uint8_t pad0[3];
	uint32_t phase_started;            // 0xb88, timeGetTime
	int32_t phase;                     // 0xb8c, 0..2 (3 = finished)
	int32_t hovered;                   // 0xb90, close_box or -1
	int32_t bulb_sounded;              // 0xb94, last sounded bulb index or -1
	CIV3_FIELDS(background, banners, bulbs, flcs, players, phase_done, closed, smash_sounded, result_sounded,
	            victory_sounded, phase_started, phase, hovered, bulb_sounded)

	static constexpr int32_t close_box = 0x1f;
	static constexpr int32_t bulb_count = 14;
	enum Warrior : uint32_t { smash = 0, scratch = 1, victory = 2, death = 3 };
};

namespace ui {

void victory_screen_show(VictoryScreen* self, int32_t kind, int32_t winner);
// 0x005cdea0
void victory_screen_set_up(VictoryScreen* self);
void victory_screen_draw(VictoryScreen* self);
// Its slots 0x6c, 0x78 and 0x8c: the close box lit under the mouse and
// clicked, Return's next remark and Escape's close.
void victory_screen_mouse_move(VictoryScreen* self, int32_t x, int32_t y);
void victory_screen_click(VictoryScreen* self, int32_t x, int32_t y);
int32_t victory_screen_key_down(VictoryScreen* self, uint32_t character, uint32_t key);
// 0x004f1990 / 0x004f1b20 / 0x004f73d0
void victory_screen_destruct(VictoryScreen* self);
VictoryScreen* victory_screen_delete(VictoryScreen* self, uint32_t flags);
VictoryScreen* victory_screen_part_delete(Surface* surface, uint32_t flags);

// The screens of a game's end of `kind` won by `winner`, in the end's
// order, each run until it closes; then the high scores written and shown
// where the game has its own rules, a campaign's win added, and the music
// faded where the preferences fade it.
void end_screens_show(int32_t kind, int32_t winner);

void rank_view_show(RankView* self);
// 0x00589370
void rank_view_set_up(RankView* self);
void rank_view_draw(RankView* self);
void rank_view_draw_wait(RankView* self, int32_t elapsed);
void rank_view_draw_smash(RankView* self, int32_t elapsed);
void rank_view_draw_result(RankView* self, int32_t elapsed);
void rank_view_mouse_move(RankView* self, int32_t x, int32_t y);
void rank_view_click(RankView* self, int32_t x, int32_t y);
uint32_t rank_view_key_down(RankView* self, uint32_t character, uint32_t key);
// 0x004f1a60
void rank_view_destruct(RankView* self);
RankView* rank_view_delete(RankView* self, uint32_t flags);
RankView* rank_view_part_delete(Surface* part, uint32_t flags);

} // namespace ui

} // namespace civ3

