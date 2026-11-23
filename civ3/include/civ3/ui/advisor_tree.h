// The tech tree (F6): the science advisor's chart of the era's technologies,
// which sets the player's research and goals, and picks the tech a spy
// steals. One static form (the global tech_tree).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::ui {

// The screen, as far as the code reads it, after the form's 0x574 bytes.
struct TechTreeFields {
	static constexpr uint32_t opened_at = 0x5ac, quiet = 0x57c;
	static constexpr uint32_t stole = 0x5b8;       // a byte: the theft was confirmed
	static constexpr uint32_t tip = 0x9c9;         // the text of the tech under the pointer
	static constexpr uint32_t target_city = 0x12e0; // the city a spy steals in
	static constexpr uint32_t era = 0x12e4;        // the era shown
	static constexpr uint32_t back = 0x12e8, next = 0x19bc, close = 0x2090; // its three buttons
	static constexpr uint32_t title_font = 0x2764, era_font = 0x2768, heading_font = 0x277c;
	static constexpr uint32_t shown_player = 0x2780; // the player to show when it opens, or -1 for the screen's
	static constexpr uint32_t hovered = 0x2788;    // the tech under the pointer, or -1
	static constexpr uint32_t queued = 0x278c;     // how many goals the rows number
	static constexpr uint32_t text_colour = 0x2790;
	static constexpr uint32_t thief = 0x27a4;      // the player whose spy steals, or -1
	static constexpr uint32_t player = 0x27a8;     // the player shown
	static constexpr uint32_t icons = 0x27ac;      // the techs' sprites (0x2c bytes each), or null
	static constexpr uint32_t nav_sprites = 0x27b0, back_arrow = 0x2834, next_arrow = 0x2860;
	static constexpr uint32_t rows = 0x33e4;       // a row per tech (below), or null
	static constexpr uint32_t ring = 0x33e8;       // the player's goals (Player::ring)
	static constexpr uint32_t box_widths = 0x28fc, box_heights = 0x2900; // by style * 16 + era, 0x2c apart
};

// A tech's row: whether it is off this era's chart, under the pointer, among
// the goals and which of them, and the player, the rows and the tech it is
// of, which a row's recursion reads.
struct TechRowFields {
	static constexpr uint32_t size = 0x18;
	static constexpr uint32_t off_chart = 0, hovered = 1, goal = 2, units = 4, order = 8, player = 0xc, rows = 0x10, tech = 0x14;
};

// Slot 0x188: the rows (a row per tech) and the techs' sprites made anew from
// the scenario's PediaIcons entries, then the art.
void tech_tree_build(rc::Cpu& c, uint32_t self);

// The four pictures of the chart, each read only where the scenario's path
// differs from the one read last (case aside).
void tech_tree_load_art(rc::Cpu& c, uint32_t self);

// #TECH_BUTTON_LABELS's four lines, where the labels' file changed.
void tech_tree_read_labels(rc::Cpu& c, uint32_t self);

// The three buttons made, the era's two with the tree's arrows, all hidden.
void tech_tree_make_buttons(rc::Cpu& c, uint32_t self);

// Slot 0x178: whether it may close. A player with nothing to research that
// could, or a spy with nothing stolen, is told so instead. Goals it knows
// are dropped, the first goal made the research, and a network game told of
// the goals that changed.
bool tech_tree_can_close(rc::Cpu& c, uint32_t self);

// Slot 0x17c: shown for its player, on the player's era.
bool tech_tree_show(rc::Cpu& c, uint32_t self);

// Slot 0x58: its own drawing.
void tech_tree_paint(rc::Cpu& c, uint32_t self);

// Slot 0x8c: a key. With the debug bit, + or = queues every tech; the left and
// right arrows change the era shown. Whether it took the key.
int32_t tech_tree_key(rc::Cpu& c, uint32_t self, int32_t character, int32_t key);

// Slot 0x74: a click. On the player's tree, a tech known says so and any other
// of the era or before is made the goal, with what it needs, shift adding to
// the goals. On a spy's, a tech it can steal asks and then steals it.
void tech_tree_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);

// Slot 0x80: a right click. Shift with the debug bit gives the tech; else the
// Civilopedia opens on it.
void tech_tree_right_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);

// A tech's tip: its place among the goals, its name, its turns to research,
// shown only where the text is wider than its box.
void tech_tree_describe(rc::Cpu& c, uint32_t self, int32_t tech);

// Slot 0x6c: the pointer moved, the tech under it told of.
void tech_tree_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);

// The goal at `index` taken out of a ring.
void ring_remove_at(rc::Cpu& c, uint32_t ring, int32_t index);

// Slot 0xd4: a button: the era back (0) or on (1), or close (0x17).
void tech_tree_button(rc::Cpu& c, uint32_t self, int32_t id);

// Slot 0x180: the rows and sprites freed.
void tech_tree_free(rc::Cpu& c, uint32_t self);

// Slot 0x184: its colours and fonts.
void tech_tree_reset(rc::Cpu& c, uint32_t self);

// A row (ecx) made a goal, after the techs it needs that are not known or
// queued: pushed on `ring`, numbered from `order`.
void tech_row_queue(rc::Cpu& c, uint32_t self, uint32_t order, uint32_t ring);

// A player's goals sent to the session (on the network object, ecx).
void mp_send_goals(rc::Cpu& c, uint32_t self, int32_t p);

// Slot 0x170: the science advisor's.
int32_t tech_tree_advisor(rc::Cpu& c, uint32_t self);

// Its rows made anew for the player and era shown (0x005a71a0): each
// tech's, off the chart unless of the era and reachable by the player, and
// the player's goals numbered by their order in its ring, their count kept.
void tech_tree_sync_rows(rc::Cpu& c, uint32_t self);
// Each row's count of what its tech brings (0x005a72f0): the unit types of
// their own that the player may build, the buildings it allows and makes
// obsolete, and the worker jobs it allows.
void tech_tree_count_rows(rc::Cpu& c, uint32_t self);

// The tech of the era's chart under (x, y) (0x005a91f0): the first whose
// box's picture is not transparent there, or -1.
int32_t tech_tree_hit(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);

// A tech's icon of what it brings in its box at `place` (0x005a8350): the
// `slot`th, three or four to a line, crossed out in red where `crossed`.
void tech_tree_draw_icon(rc::Cpu& c, uint32_t self, uint32_t sprite, gaddr<int32_t> place, int32_t slot, int32_t tech,
                         bool crossed);
// The icons in a tech's box at `place` (0x005a7f20): the tech's, then up to
// six of what it brings, as many as its row counts (tech_tree_count_rows),
// in its order.
void tech_tree_draw_icons(rc::Cpu& c, uint32_t self, int32_t tech, gaddr<int32_t> place);

// A tech's box on the chart (0x005a8410), unless it is off it: its
// picture by what the player knows of it, its icons, its marker where the
// tech is flagged 0x20000, and its text in the box's font: the goal's
// number, its name, in debug mode the players that know it, and the turns
// to it where the player may research it, cut with an ellipsis to the room
// its style gives but in debug mode.
void tech_tree_draw_box(rc::Cpu& c, uint32_t self, int32_t tech);

// Its constructor and destructor (the global tech_tree's).
uint32_t tech_tree_construct(rc::Cpu& c, uint32_t self);
void tech_tree_destruct(rc::Cpu& c, uint32_t self);
// The scalar deleting destructor (slot 0), and its second vtable's entry
// (0x0066f408's slot 0xc), which holds the form's surface.
uint32_t tech_tree_delete(rc::Cpu& c, uint32_t self, uint32_t flags);
uint32_t tech_tree_delete_from_surface(rc::Cpu& c, uint32_t surface, uint32_t flags);

// A player's goals (Player::ring).
uint32_t player_ring_of(rc::Cpu& c, uint32_t self);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::tech_tree_build, tech_tree_build);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_load_art, tech_tree_load_art);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_read_labels, tech_tree_read_labels);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_make_buttons, tech_tree_make_buttons);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_can_close, tech_tree_can_close);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_show, tech_tree_show);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_paint, tech_tree_paint);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_key, tech_tree_key);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_click, tech_tree_click);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_right_click, tech_tree_right_click);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_describe, tech_tree_describe);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_move, tech_tree_move);
CIV3_NATIVE(thiscall, civ3::ui::ring_remove_at, ring_remove_at);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_button, tech_tree_button);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_free, tech_tree_free);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_reset, tech_tree_reset);
CIV3_NATIVE(thiscall, civ3::ui::tech_row_queue, tech_row_queue);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_advisor, tech_tree_advisor);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_construct, tech_tree_construct);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_destruct, tech_tree_destruct);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_delete, tech_tree_delete);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_delete_from_surface, tech_tree_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::player_ring_of, player_ring_of);
CIV3_NATIVE(thiscall, civ3::ui::mp_send_goals, mp_send_goals);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_sync_rows, tech_tree_sync_rows);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_count_rows, tech_tree_count_rows);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_hit, tech_tree_hit);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_draw_icon, tech_tree_draw_icon);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_draw_icons, tech_tree_draw_icons);
CIV3_NATIVE(thiscall, civ3::ui::tech_tree_draw_box, tech_tree_draw_box);
