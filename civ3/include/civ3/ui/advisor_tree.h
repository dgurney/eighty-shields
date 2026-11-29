#pragma once

#include "civ3/ui/advisor_base.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/flc.h"
#include "civ3/game/player.h"

// Tech tree screen (F6), also used for spy tech theft.
namespace civ3 { struct MpObject; }

namespace civ3::ui {

struct TechRowLayout {
	uint8_t off_chart, hovered, goal, pad;
	int32_t units, order;
	uint32_t player;
	gaddr<struct TechRow> rows;
	uint32_t tech;
};
struct TechRow : View<TechRow, TechRowLayout> {
	using View::View;
	CIV3_FIELDS(off_chart, hovered, goal, units, order, player, rows, tech)
};

struct TechTreeLayout {
	embed<Advisor> advisor;
	uint8_t stole;
	FixedString<0x104> labels[4];
	FixedString<0x400> tip;
	FixedString<0x104> art_paths[5];
	uint8_t before_city[3];
	gaddr<City> target_city;
	uint32_t era;
	embed<Button> era_buttons[2], close;
	gaddr<DrawingFont> fonts[7];
	uint32_t shown_player, hover_colour;
	int32_t hovered;
	uint32_t queued;
	uint32_t colours[5];
	int32_t thief;
	uint32_t player;
	gaddr<Sprite> icons;
	embed<Sprite> nav_sprites[7], boxes[64];
	gaddr<TechRow> rows;
	gaddr<Ring> ring;
};
struct TechTree : View<TechTree, TechTreeLayout> {
	using View::View;
	Form form() const { return advisor().form(); }
	CIV3_FIELDS(advisor, stole, labels, tip, art_paths, target_city, era, era_buttons,
	            close, fonts, shown_player, hover_colour, hovered, queued, colours, thief, player, icons, nav_sprites,
	            boxes, rows, ring)

	Field<uint32_t> text_colour() const { return colours()[0]; }
};

void tech_tree_build(TechTree tree);
void tech_tree_load_art(TechTree tree);
void tech_tree_read_labels(TechTree tree);
void tech_tree_make_buttons(TechTree tree);
bool tech_tree_can_close(TechTree tree);
bool tech_tree_show(TechTree tree);
void tech_tree_paint(TechTree tree);
int32_t tech_tree_key(TechTree tree, int32_t character, int32_t key);
void tech_tree_click(TechTree tree, int32_t x, int32_t y);
void tech_tree_right_click(TechTree tree, int32_t x, int32_t y);
void tech_tree_describe(TechTree tree, int32_t tech);
void tech_tree_move(TechTree tree, int32_t x, int32_t y);
void ring_remove_at(Ring ring, int32_t index);
void tech_tree_button(TechTree tree, int32_t id);
void tech_tree_free(TechTree tree);
void tech_tree_reset(TechTree tree);
void tech_row_queue(TechRow row, gaddr<uint32_t> order, Ring ring);
void mp_send_goals(MpObject self, int32_t p);
int32_t tech_tree_advisor(TechTree tree);

// 0x005a71a0, 0x005a72f0
void tech_tree_sync_rows(TechTree tree);
void tech_tree_count_rows(TechTree tree);

// 0x005a91f0
int32_t tech_tree_hit(TechTree tree, int32_t x, int32_t y);

// 0x005a8350, 0x005a7f20, 0x005a8410
void tech_tree_draw_icon(TechTree tree, Sprite sprite, UiRect place, int32_t slot, int32_t tech, bool crossed);
void tech_tree_draw_icons(TechTree tree, int32_t tech, UiRect place);
void tech_tree_draw_box(TechTree tree, int32_t tech);

TechTree tech_tree_construct(TechTree tree);
void tech_tree_destruct(TechTree tree);
TechTree tech_tree_delete(TechTree tree, uint32_t flags);
TechTree tech_tree_delete_from_surface(Surface surface, uint32_t flags);
Ring player_ring_of(Player player);
uint32_t tech_tree_static_init();

} // namespace civ3::ui
