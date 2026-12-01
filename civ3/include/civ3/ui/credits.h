#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/controls.h"
#include "civ3/classes.h"
#include "civ3/by_value.h"

// Credits screen (0x004f8a00): stages 0 (idle), 1 (portraits), 2-3 (scroll), 4 (fade out).
namespace civ3 {

struct CreditsEntry {
	FixedString<0x40> first_line;      // 0x00
	FixedString<0x40> second_line;     // 0x40
	Sprite sprite;              // 0x80
	struct CreditsEntry* next;   // 0xac
	CIV3_FIELDS(first_line, second_line, sprite, next)

	static const uint32_t size;
	// Its destructor (0x004f7650) is its sprite's.
};
inline constexpr uint32_t CreditsEntry::size = sizeof(CreditsEntry);

struct Credits : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	// 0x004f89a0 (slot 0xd4)
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	// 0x004f8970 (slot 0x8c)
	uint32_t key_down(uint32_t, int32_t) override;
	// 0x004f89c0 (slot 0x58)
	void paint() override;
	void right_down(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	Sprite* sprites[4];          // 0x0574, background and "$bink"/"$mss" logos
	uint32_t ticked;                   // 0x0584, timeGetTime of last tick
	uint32_t step_time;                // 0x0588, timeGetTime of last fade step
	int32_t stage;                     // 0x058c, 0..4
	Float<float> alpha;                // 0x0590, fade alpha
	uint8_t done;                      // 0x0594
	uint8_t pad0a[0x598 - 0x595];
	CreditsEntry* entries;       // 0x0598
	Button button_59c;          // 0x059c
	int32_t scrolled;                  // 0x0c70, scroll offset in pixels (initial 0x54)
	int32_t count;                     // 0x0c74, number of lines in stack
	char* stack[0x200];          // 0x0c78, heap-allocated credit lines
	uint8_t pad1[0x1488 - 0x1478];
	int32_t line_height;               // 0x1488
	int32_t max_line_width;            // 0x148c
	uint32_t started;                  // 0x1490, timeGetTime when current stage began
	int32_t entry_shown;               // 0x1494
	Sprite sprite_1498;         // 0x1498, scroll background
	Form form_14c4;             // 0x14c4
	DrawingFont* scroll_font;    // 0x1a38
	Surface surface_1a3c;       // 0x1a3c
	Button button_1cf4;         // 0x1cf4
	EngineTimer timer;          // 0x23c8
	CIV3_FIELDS(sprites, ticked, step_time, stage, alpha, done, entries, button_59c, scrolled, count, stack, line_height,
	            max_line_width, started, entry_shown, sprite_1498, form_14c4, scroll_font, surface_1a3c, button_1cf4, timer)

	static constexpr uint32_t entry_second_line = 0x40, entry_sprite = 0x80, entry_next = 0xac;

	// 0x004f7580
	void free();
	// 0x004f7670
	void set_up();
	// 0x004f77b0: loads art\Credits\ and Text\complete_credits.txt.
	void load();
	// 0x004f7d80
	void draw();
	// 0x004f8a00
	void run_credits();
	Credits();
	~Credits();
};

} // namespace civ3

