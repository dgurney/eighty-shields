// The credits' screen (the global credits, which credits_run shows).
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/view.h"

namespace civ3 {

// Its form and parts as its constructor makes them, and its stages as
// credits_run (0x004f8a00) and its draw step through them: 0 before the run
// starts them, 1 the pictures of the people one after another, each with its
// two lines of text; 2 and 3 the lines of text scrolled up over the
// background; 4 the background faded out (credits_draw has why the
// original's 5 to 7 never come).
struct CreditsEntryLayout {
	char first_line[0x40];             // 0x00
	char second_line[0x40];            // 0x40
	embed<Sprite> sprite;              // 0x80
	gaddr<struct CreditsEntry> next;   // 0xac
};
static_assert(offsetof(CreditsEntryLayout, second_line) == 0x40);
static_assert(offsetof(CreditsEntryLayout, sprite) == 0x80);
static_assert(offsetof(CreditsEntryLayout, next) == 0xac);
static_assert(sizeof(CreditsEntryLayout) == 0xb0);

struct CreditsEntry : View<CreditsEntry, CreditsEntryLayout> {
	using View::View;
	CIV3_FIELDS(first_line, second_line, sprite, next)

	static constexpr uint32_t size = 0xb0;
};

struct CreditsLayout {
	embed<Form> form;                  // 0x0000
	// Sprites the loading makes (credits_load), deleted by their slot 0; 0 when
	// made. The lines "$bink" and "$mss" draw the second and the third
	// centred; nothing makes the fourth.
	gaddr<Sprite> sprites[4];          // 0x0574
	// timeGetTime of the run's last tick: 0 at its set-up (0x004f76c3), then
	// as the run starts (0x004f8a80) and at each tick (0x004f8aa9).
	uint32_t ticked;                   // 0x0584
	uint32_t step_time;                // 0x0588, timeGetTime of the fade's last step
	int32_t stage;                     // 0x058c, 0 before they start, then 1 to 4
	float alpha;                       // 0x0590, the fade's share of the background, by sixteenths
	uint8_t done;                      // 0x0594, 1 once the fade ended or a key or the button ended them
	uint8_t pad0a[0x598 - 0x595];
	// The loading's list of entries (CreditsEntry, 0xb0 bytes each).
	gaddr<CreditsEntry> entries;       // 0x0598
	embed<Button> button_59c;          // 0x059c
	// How far the lines have scrolled up: the first is drawn at the
	// screen's height less it (0x004f7dfd), and each paint moves it on by an
	// eighth of a line (0x004f89e9); set back to 0x54 at 0x004f763c,
	// 0x004f76b9 and 0x004f8503.
	int32_t scrolled;                  // 0x0c70, 0x54 when made
	// A stack of 0x200 dwords, pushed at stack[count] (0x004f7ccb) and popped:
	// blocks of malloc's, which credits_free frees.
	int32_t count;                     // 0x0c74, 0 when made
	gaddr<char> stack[0x200];          // 0x0c78, zeros when made: the lines of text, each a C string
	uint8_t pad1[0x1488 - 0x1478];
	int32_t line_height;               // 0x1488, the lines' spacing
	int32_t max_line_width;            // 0x148c, widest line loaded from #CREDITS
	uint32_t started;                  // 0x1490, timeGetTime as the pictures or the scroll started
	int32_t entry_shown;               // 0x1494, the entry of the pictures' stage shown first
	embed<Sprite> sprite_1498;         // 0x1498, the scroll's background
	embed<Form> form_14c4;             // 0x14c4
	gaddr<DrawingFont> scroll_font;    // 0x1a38, 24 pt font set up for the scroll
	embed<Surface> surface_1a3c;       // 0x1a3c
	embed<Button> button_1cf4;         // 0x1cf4
	uint8_t timer[0x30];               // 0x23c8, timer_construct's
};
static_assert(offsetof(CreditsLayout, sprites) == 0x574);
static_assert(offsetof(CreditsLayout, ticked) == 0x584);
static_assert(offsetof(CreditsLayout, step_time) == 0x588);
static_assert(offsetof(CreditsLayout, stage) == 0x58c);
static_assert(offsetof(CreditsLayout, alpha) == 0x590);
static_assert(offsetof(CreditsLayout, done) == 0x594);
static_assert(offsetof(CreditsLayout, entries) == 0x598);
static_assert(offsetof(CreditsLayout, line_height) == 0x1488);
static_assert(offsetof(CreditsLayout, max_line_width) == 0x148c);
static_assert(offsetof(CreditsLayout, started) == 0x1490);
static_assert(offsetof(CreditsLayout, entry_shown) == 0x1494);
static_assert(offsetof(CreditsLayout, button_59c) == 0x59c);
static_assert(offsetof(CreditsLayout, scrolled) == 0xc70);
static_assert(offsetof(CreditsLayout, stack) == 0xc78);
static_assert(offsetof(CreditsLayout, sprite_1498) == 0x1498);
static_assert(offsetof(CreditsLayout, form_14c4) == 0x14c4);
static_assert(offsetof(CreditsLayout, scroll_font) == 0x1a38);
static_assert(offsetof(CreditsLayout, surface_1a3c) == 0x1a3c);
static_assert(offsetof(CreditsLayout, button_1cf4) == 0x1cf4);
static_assert(offsetof(CreditsLayout, timer) == 0x23c8);
static_assert(sizeof(CreditsLayout) == 0x23f8);

struct Credits : View<Credits, CreditsLayout> {
	using View::View;
	CIV3_FIELDS(form, sprites, ticked, step_time, stage, alpha, done, entries, button_59c, scrolled, count, stack, line_height,
	            max_line_width, started, entry_shown, sprite_1498, form_14c4, scroll_font, surface_1a3c, button_1cf4, timer)

	// An entry's lines, picture and next.
	static constexpr uint32_t entry_second_line = 0x40, entry_sprite = 0x80, entry_next = 0xac;
};

namespace ui {

// The credits' loaded parts let go of (0x004f7580): the stack's blocks
// freed, the four sprites deleted (in the order 0, 2, 1, 3), the entries
// destroyed (0x004f7650: their sprite, at 0x80, released) and deleted; no
// count, and the scroll back at 0x54.
void credits_free(rc::Cpu& c, Credits self);
void credits_entry_destruct(rc::Cpu& c, CreditsEntry entry);
// (0x004f7670) The credits' window centred on the screen, its scroll font and
// line height, and its close button with its sprites and Exit tooltip.
void credits_set_up(rc::Cpu& c, Credits self);
// (0x004f77b0) Its background, logos, #XCREDIT entries and #CREDITS lines
// loaded from Text\complete_credits.txt and art\Credits\.
void credits_load(rc::Cpu& c, Credits self);
// (0x004f7d80) A frame of the credits' stage: the text's font and colour
// set; in the pictures' stage the background, then 2 s after it started each
// entry for 5 s, faded in over 2 s with its lines in their grey, then held,
// then crossfaded with the next (at the other side) over 2 s, and the scroll
// next once the entries end; in the scroll its lines from the top down,
// "$bink" and "$mss" their logos; once they have all gone up, the pointer
// hidden, the button closed and the background faded out, a sixteenth a step
// every 80 ms, the credits done at its end.
void credits_draw(rc::Cpu& c, Credits self);
// (0x004f89c0, its slot 0x58) Its paint once its stages started: the
// scroll moved on by an eighth of the text's line height, and the
// frame drawn.
void credits_paint(rc::Cpu& c, Credits self);
// (0x004f8970, its slot 0x8c) A key: Escape and Return end the credits; 1.
uint32_t credits_key(rc::Cpu& c, Credits self, int32_t character, int32_t key);
// (0x004f89a0, its slot 0xd4) A button: its button (0) ends the credits.
// It gives back the id, as the original leaves it in eax.
uint32_t credits_command(rc::Cpu& c, Credits self, int32_t id);
// (0x004f8a00) The credits shown until they are done: set up, the window
// shown with its sound, loaded, opened with its button, at the first stage
// and the input drained; then a tick whenever more than 50 ms passed since
// the last (the frame refreshed, the input drained), which is where a key,
// the button or the fade's end makes them done, the time waited out between
// them where the original spins on the clock; at the end the sound, the
// window closed and its form reset, the main screen shown, and the pointer
// shown again.
void credits_run(rc::Cpu& c, Credits self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::credits_free, credits_free);
CIV3_NATIVE(thiscall, civ3::ui::credits_entry_destruct, credits_entry_destruct);
CIV3_NATIVE(thiscall, civ3::ui::credits_set_up, credits_set_up);
CIV3_NATIVE(thiscall, civ3::ui::credits_load, credits_load);
CIV3_NATIVE(thiscall, civ3::ui::credits_draw, credits_draw);
CIV3_NATIVE(thiscall, civ3::ui::credits_paint, credits_paint);
CIV3_NATIVE(thiscall, civ3::ui::credits_key, credits_key);
CIV3_NATIVE(thiscall, civ3::ui::credits_command, credits_command);
CIV3_NATIVE(thiscall, civ3::ui::credits_run, credits_run);
