// Trade advisor screen (F2).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3 {

struct TradeAdvisor : Advisor {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	void advisor_screen_made() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_double_click(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	void paint() override;
	void reset() override;
	uint32_t frame_extent() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t kind() override;
	uint8_t may_close() override;
	uint8_t show_self() override;

	FixedString<0x104> labels[23];      // 0x05b8
	FixedString<0x104> button_text[4]; // 0x1d14, TRADE_ADVISOR_BUTTONS
	FixedString<0x104> tip_text;       // 0x2124
	DrawingFont* label_font;     // 0x2228
	int32_t offset_unconnected;        // 0x222c
	int32_t offset_connected;          // 0x2230
	int32_t offset_civs;               // 0x2234
	int32_t civ_ids[35];               // 0x2238
	int32_t hover[7];                  // 0x22c4, rows and boxes last explained
	int32_t unknown_22e0;              // 0x22e0, cleared by TradeAdvisor::advisor_screen_made
	uint8_t cursor_set;                // 0x22e4
	uint8_t busy;                      // 0x22e5, opening diplomacy
	uint8_t pad1[2];
	Button close;               // 0x22e8
	uint8_t pad2[0x29ec - 0x29bc];
	UiRect received_box;        // 0x29ec
	UiRect spare_box;           // 0x29fc
	UiRect unused_box;          // 0x2a0c
	UiRect city_boxes[8];       // 0x2a1c
	UiRect civ_boxes[8];        // 0x2a9c
	UiRect tip_rect;            // 0x2b1c
	RegionMap regions;          // 0x2b2c
	ScrollBar scroll_connected; // 0x2b8c
	ScrollBar scroll_civs;     // 0x3f4c
	ScrollBar scroll_cities;    // 0x530c
	CIV3_FIELDS(labels, button_text, tip_text, label_font, offset_unconnected, offset_connected, offset_civs, civ_ids, hover, unknown_22e0,
	            cursor_set, busy, close, received_box, spare_box, unused_box, city_boxes, civ_boxes, tip_rect, regions,
	            scroll_connected, scroll_civs, scroll_cities)

	void button(int32_t id);
	// Hover tooltips and Civilopedia clicks for each panel (0x005adb20, 0x005ae060, 0x005ae460, 0x005ae8a0, 0x005aeb80).
	bool explain_received(int32_t x, int32_t y, bool pressed);
	bool explain_spare(int32_t x, int32_t y, bool pressed);
	bool explain_unused(int32_t x, int32_t y, bool pressed);
	bool explain_city(int32_t x, int32_t y, bool pressed);
	bool explain_civ(int32_t x, int32_t y, bool pressed);
	// 0x005ad4c0, 0x005ad5b0
	int32_t count_routed();
	int32_t count_no_route();
	// 0x005ab680
	void arrange();
	void draw_heading();
	void draw_resources();
	void draw_connected();
	void draw_unconnected();
	void draw_civs();
	void click(int32_t x, int32_t y);
	void right_click(int32_t x, int32_t y);
	void draw_received();
	void draw_spare();
	void draw_unused();
	void draw_city_goods(UiRect* box, City* city);
	void draw_civ(UiRect* box, int32_t other);
	void move(int32_t x, int32_t y);
	void scrolled(int32_t which, int32_t position);
	void double_click(int32_t x, int32_t y);
	void wheel(int32_t delta, int32_t x, int32_t y);
	bool more_advice();
	bool route_advice();
	bool embargo_advice();
	bool has_nothing();
	uint32_t net_resource_amount(int32_t good, int32_t from, int32_t to);
	void destruct();
	// The screen made ready for a new game.
	void reset_for_game();
};

namespace ui {

TradeAdvisor* trade_construct(TradeAdvisor* self);

} // namespace ui
} // namespace civ3

