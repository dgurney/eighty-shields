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
ForeignAdvisor* foreign_advisor_delete(ForeignAdvisor* self, uint32_t flags);
ForeignAdvisor* foreign_advisor_base_delete(Surface* surface, uint32_t flags);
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
};

bool foreign_advisor_knows_pair(ForeignAdvisor* self, int32_t a, int32_t b);
bool foreign_advisor_knows_triple(ForeignAdvisor* self, int32_t a, int32_t b, int32_t d);
void foreign_advisor_count_crossing(ForeignAdvisor* self, int32_t a, int32_t b, int32_t d);
void foreign_advisor_draw_line(ForeignAdvisor* self, int32_t a, int32_t b, uint32_t color);
void foreign_advisor_draw_triangle(ForeignAdvisor* self, int32_t a, int32_t b, int32_t d, uint32_t color);
void foreign_advisor_draw_relations(ForeignAdvisor* self);
void foreign_advisor_draw_trade(ForeignAdvisor* self);
void foreign_advisor_draw_leaders(ForeignAdvisor* self);
void foreign_advisor_draw_relations_panel(ForeignAdvisor* self);
void foreign_advisor_draw_trade_panel(ForeignAdvisor* self);
void foreign_advisor_draw_deals_panel(ForeignAdvisor* self);
void foreign_advisor_draw_title(ForeignAdvisor* self);
void foreign_advisor_draw_names(ForeignAdvisor* self);
void foreign_advisor_draw_buttons(ForeignAdvisor* self);
void foreign_advisor_draw(ForeignAdvisor* self);
int32_t foreign_advisor_poll(ForeignAdvisor* self);
bool foreign_advisor_can_close(ForeignAdvisor* self);
int32_t foreign_advisor_kind(uint32_t self);
bool foreign_advisor_in_diplomacy(ForeignAdvisor* self);
void foreign_advisor_scrolled(ForeignAdvisor* self, int32_t unused, int32_t position);
void foreign_advisor_reset(Advisor* self);
// 0x0052fb40
void foreign_advisor_arrange(ForeignAdvisor* self);
void foreign_advisor_on_move(ForeignAdvisor* self, int32_t x, int32_t y);
void foreign_advisor_on_left(ForeignAdvisor* self, int32_t x, int32_t y);
void foreign_advisor_on_button(ForeignAdvisor* self, int32_t id);
void foreign_advisor_on_double(Window* self, int32_t x, int32_t y);
void foreign_advisor_on_right(ForeignAdvisor* self, int32_t x, int32_t y);

// 0x00535680
int32_t foreign_advisor_next_word_kind(ForeignAdvisor* self);
// 0x005356b0
int32_t foreign_advisor_first_spoken(ForeignAdvisor* self);
// 0x00534cf0: sets the foreign advisor's line for compared leader `which` (-1 picks randomly) and topic `kind`.
bool foreign_advice_text(Advisor* self, int32_t which, int32_t kind);

ForeignAdvisor* foreign_advisor_construct(ForeignAdvisor* a);
void foreign_advisor_destruct(ForeignAdvisor* a);

} // namespace civ3::ui
