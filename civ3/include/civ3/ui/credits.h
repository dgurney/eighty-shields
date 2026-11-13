// The credits' screen (the global credits, which credits_run shows).
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/ui/controls.h"
#include "civ3/view.h"

namespace civ3 {

// Its form and parts as its constructor makes them; the code that uses them
// is still recompiled, so most parts are named by their offsets.
struct CreditsLayout {
	embed<Form> form;                  // 0x0000
	uint32_t sprites[4];               // 0x0574, 0 when made: sprites the loading makes (0x004f77b0), deleted by their slot 0
	uint8_t pad0[0x598 - 0x584];
	uint32_t entries;                  // 0x0598, the loading's list of entries, each's next at 0xac and its sprite at 0x80
	embed<Button> button_59c;          // 0x059c
	// A position [guess: the text's top], set back to 0x54 at 0x004f763c,
	// 0x004f76b9 and 0x004f8503.
	int32_t top;                       // 0x0c70, 0x54 when made
	// A stack of 0x200 dwords, pushed at stack[count] (0x004f7ccb) and popped:
	// blocks of malloc's, which credits_free frees.
	int32_t count;                     // 0x0c74, 0 when made
	int32_t stack[0x200];              // 0x0c78, zeros when made
	uint8_t pad1[0x1498 - 0x1478];
	embed<Sprite> sprite_1498;         // 0x1498
	embed<Form> form_14c4;             // 0x14c4
	uint8_t pad2[0x1a3c - 0x1a38];
	embed<Surface> surface_1a3c;       // 0x1a3c
	embed<Button> button_1cf4;         // 0x1cf4
	uint8_t timer[0x30];               // 0x23c8, timer_construct's
};
static_assert(offsetof(CreditsLayout, sprites) == 0x574);
static_assert(offsetof(CreditsLayout, entries) == 0x598);
static_assert(offsetof(CreditsLayout, button_59c) == 0x59c);
static_assert(offsetof(CreditsLayout, top) == 0xc70);
static_assert(offsetof(CreditsLayout, stack) == 0xc78);
static_assert(offsetof(CreditsLayout, sprite_1498) == 0x1498);
static_assert(offsetof(CreditsLayout, form_14c4) == 0x14c4);
static_assert(offsetof(CreditsLayout, surface_1a3c) == 0x1a3c);
static_assert(offsetof(CreditsLayout, button_1cf4) == 0x1cf4);
static_assert(offsetof(CreditsLayout, timer) == 0x23c8);
static_assert(sizeof(CreditsLayout) == 0x23f8);

struct Credits : View<Credits, CreditsLayout> {
	using View::View;
	CIV3_FIELDS(form, sprites, entries, button_59c, top, count, stack, sprite_1498, form_14c4, surface_1a3c, button_1cf4,
	            timer)
};

namespace ui {

// The credits' loaded parts let go of (0x004f7580): the stack's blocks
// freed, the four sprites deleted (in the order 0, 2, 1, 3), the entries
// destroyed (0x004f7650: their sprite, at 0x80, released) and deleted; no
// count, and the top back at 0x54.
void credits_free(rc::Cpu& c, Credits self);
void credits_entry_destruct(rc::Cpu& c, uint32_t entry);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::credits_free, credits_free);
CIV3_NATIVE(thiscall, civ3::ui::credits_entry_destruct, credits_entry_destruct);
