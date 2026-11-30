#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/view.h"

// Foreign advisor screen (F4).
namespace civ3 {

// Serialized FAXX record at ForeignAdvisor+0x5b8.
struct ForeignRecord : DataIO {
	// The DataIO base: 0x00, "FAXX"
	const DataIO& io() const { return *this; }
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size() override;
	int32_t mode;                      // 0x1c, active checkbox group (0 or 1)
	int32_t compared[8];               // 0x20, compared player ids, -1 for none
	uint8_t compared_flags[8];         // 0x40
	uint8_t mode_0_boxes[6];           // 0x48
	uint8_t mode_1_boxes[3];           // 0x4e
	uint8_t pad0[0x54 - 0x51];
	int32_t people[8];                 // 0x54, human player slots
	CIV3_FIELDS(io, mode, compared, compared_flags, mode_0_boxes, mode_1_boxes, people)
	CIV3_SAVE_FIELDS((mode, 0x1c, 0x4), (compared, 0x20, 0x20), (compared_flags, 0x40, 0x8), (mode_0_boxes, 0x48, 0x6),
	                 (mode_1_boxes, 0x4e, 0x3), (people, 0x54, 0x20))
};

inline constexpr SavedRange<ForeignRecord> foreign_block = CIV3_SAVED(ForeignRecord, mode, people);

} // namespace civ3

namespace civ3::ui {

struct ForeignAdvisor;
ForeignAdvisor* foreign_advisor_dataio_delete(DataIO* record, uint32_t flags);
uint32_t window_scroll_tracked(Window* self, uint32_t bar, uint32_t position);

// Its FAXX record is its second base, after its advisor.
struct ForeignAdvisor : Advisor, ForeignRecord {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	void advisor_screen_made() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_double_click(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void reset() override;
	uint32_t frame_extent() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t kind() override;
	uint8_t may_close() override;
	uint8_t show_self() override;
	const ForeignRecord& record() const { return *this; }
	FixedString<0x104> labels[46];
	uint8_t first_input;
	uint8_t before_fonts[0x35e8 - 0x34e5];
	DrawingFont* fonts[3];
	Sprite* highlight;
	Sprite* highlight_hover;
	uint32_t relation_colors[6];
	int32_t leader_xs[8];
	int32_t leader_ys[8];
	int32_t line_counts[64];
	int32_t said;
	int32_t best_unit[32];
	int32_t hover_leader;
	int32_t shown_leader;
	int32_t hover_tab;
	int32_t shown_tab;
	uint8_t cursor_set;
	uint8_t before_deals_scroll[0x3];
	int32_t deals_scroll;
	uint8_t in_diplomacy;
	uint8_t spoken[8];
	uint8_t hover_all;
	uint8_t hover_none;
	uint8_t was_all;
	uint8_t was_none;
	uint8_t sounded;
	uint8_t before_tab_boxes[0x2];
	UiRect tab_boxes[3];
	UiRect leader_boxes[8];
	uint8_t before_box_all[0x10];
	UiRect box_all;
	UiRect box_none;
	UiRect more_civs_box;
	Button more_civs_button;
	Button close_button;
	CheckBox check_boxes[9];
	ScrollBar deals_bar;
	int16_t deals_of;
	Form* form() { return this; }
	CIV3_FIELDS(record, labels, first_input, fonts, highlight, highlight_hover, relation_colors, leader_xs, leader_ys, line_counts, said, best_unit,
	            hover_leader, shown_leader, hover_tab, shown_tab, cursor_set, deals_scroll, in_diplomacy, spoken,
	            hover_all, hover_none, was_all, was_none, sounded, tab_boxes, leader_boxes, box_all, box_none,
	            more_civs_box, more_civs_button, close_button, check_boxes, deals_bar, deals_of)

	static ForeignAdvisor* from_record_io(DataIO* io) { return static_cast<ForeignAdvisor*>(static_cast<ForeignRecord*>(io)); }

	bool knows_pair(int32_t a, int32_t b);
	bool knows_triple(int32_t a, int32_t b, int32_t d);
	void count_crossing(int32_t a, int32_t b, int32_t d);
	void draw_line(int32_t a, int32_t b, uint32_t color);
	void draw_triangle(int32_t a, int32_t b, int32_t d, uint32_t color);
	void draw_relations();
	void draw_trade();
	void draw_leaders();
	void draw_relations_panel();
	void draw_trade_panel();
	void draw_deals_panel();
	void draw_title();
	void draw_names();
	void draw_buttons();
	void draw();
	int32_t poll();
	bool can_close();
	void scrolled(int32_t unused, int32_t position);
	// 0x0052fb40
	void arrange();
	void on_move(int32_t x, int32_t y);
	void on_left(int32_t x, int32_t y);
	void on_button(int32_t id);
	void on_double(int32_t x, int32_t y);
	void on_right(int32_t x, int32_t y);
	// 0x00535680
	int32_t next_word_kind();
	// 0x005356b0
	int32_t first_spoken();
	void destruct();
	// The screen made ready for a new game.
	void reset_for_game();
	// 0x00534cf0: sets the foreign advisor's line for compared leader `which` (-1 picks randomly) and topic `kind`.
	bool advice_text(int32_t which, int32_t kind);
};

int32_t foreign_advisor_kind(uint32_t self);

ForeignAdvisor* foreign_advisor_construct(ForeignAdvisor* a);

} // namespace civ3::ui
