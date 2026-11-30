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

struct TechRow {
	uint8_t off_chart, hovered, goal, pad;
	int32_t units, order;
	uint32_t player;
	struct TechRow* rows;
	uint32_t tech;
	CIV3_FIELDS(off_chart, hovered, goal, units, order, player, rows, tech)
};

struct TechTree : Advisor {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	void menu_to_screen(int32_t*, int32_t*) override;
	void advisor_screen_made() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void reset() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	void free_art() override;
	int32_t kind() override;
	uint8_t may_close() override;
	uint8_t show_self() override;
	void load_art() override;
	uint8_t stole;
	FixedString<0x104> labels[4];
	FixedString<0x400> tip;
	FixedString<0x104> art_paths[5];
	uint8_t before_city[3];
	City* target_city;
	uint32_t era;
	Button era_buttons[2], close;
	DrawingFont* fonts[7];
	uint32_t shown_player, hover_colour;
	int32_t hovered;
	uint32_t queued;
	uint32_t colours[5];
	int32_t thief;
	uint32_t player;
	Sprite* icons;
	Sprite nav_sprites[7], boxes[64];
	TechRow* rows;
	Ring* ring;
	Form* form() { return this; }
	CIV3_FIELDS(stole, labels, tip, art_paths, target_city, era, era_buttons,
	            close, fonts, shown_player, hover_colour, hovered, queued, colours, thief, player, icons, nav_sprites,
	            boxes, rows, ring)

	uint32_t& text_colour() { return colours[0]; }

	void build();
	void load_tree_art();
	void read_labels();
	void make_buttons();
	bool can_close();
	bool show();
	int32_t on_key(int32_t character, int32_t key);
	void click(int32_t x, int32_t y);
	void right_click(int32_t x, int32_t y);
	void describe(int32_t tech);
	void move(int32_t x, int32_t y);
	void button(int32_t id);
	void free_tree_art();
	void reset_tree();
	int32_t advisor_index();
	// 0x005a71a0, 0x005a72f0
	void sync_rows();
	void count_rows();
	// 0x005a91f0
	int32_t hit(int32_t x, int32_t y);
	// 0x005a8350, 0x005a7f20, 0x005a8410
	void draw_icon(Sprite* sprite, UiRect* place, int32_t slot, int32_t tech, bool crossed);
	void draw_icons(int32_t tech, UiRect* place);
	void draw_box(int32_t tech);
	void destruct();
};

void ring_remove_at(Ring* ring, int32_t index);
void tech_row_queue(TechRow* row, uint32_t* order, Ring* ring);
void mp_send_goals(MpObject* self, int32_t p);

TechTree* tech_tree_construct(TechTree* tree);
Ring* player_ring_of(Player* player);
uint32_t tech_tree_static_init();

} // namespace civ3::ui
