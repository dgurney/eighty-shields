// The interface's message log (civ3/include/civ3/ui/main_screen.h's
// MainGui): its messages and their places, the jump to them and its
// progress window.

#include "civ3/game/map.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(message_log_add);
CIV3_HAND_WRITTEN(message_log_jump);
CIV3_HAND_WRITTEN(message_log_progress);
CIV3_HAND_WRITTEN(message_log_begin_progress);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(progress_window_step);
CIV3_HAND_WRITTEN(main_gui_open_progress);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr int32_t messages_kept = 12;

// jgl's pixel format (its slot 0xb4), 1 for RGB565.
bool rgb565(rc::Cpu& c, uint32_t depth) { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; }

// A box of its own [guess: where its progress shows over the map]: its left,
// top and right at 0x14008.
constexpr uint32_t progress_box_at = 0x14008;

} // namespace

// (0x005540d0) A message at (x, y), unless the last one says the same: its
// text in the next slot, its place first among the places (the others
// moved down one), its colour (yellow) and time; the jump starting again
// at the newest, and the interface refreshed. The last one's slot before
// slot 0 is the thirteenth, which no message is put in.
void message_log_add(rc::Cpu& c, MainGui self, gaddr<const char> text, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	const int32_t last = self.next_message() - 1 < 0 ? 12 : self.next_message() - 1;
	const uint32_t previous = self.messages()[u32(last)].addr;
	for (uint32_t k = 0;; ++k) {
		const uint8_t a = rc::rd8(c.mem, previous + k);
		if (a != rc::rd8(c.mem, text.addr + k)) break;
		if (!a) return;
	}
	for (uint32_t k = messages_kept - 1; k > 0; --k) {
		self.message_x()[k] = int32_t{self.message_x()[k - 1]};
		self.message_y()[k] = int32_t{self.message_y()[k - 1]};
	}
	self.message_x()[0] = x;
	const uint32_t slot = u32(self.next_message());
	self.message_y()[0] = y;
	import_at(c, depth, imports::lstrcpynA, {self.messages()[slot].addr, text.addr, 0x100});
	self.message_from()[u32(self.next_message())] = static_cast<int32_t>(rgb565(c, depth) ? 0x8000ffffu : 0x80007fffu);
	self.message_time()[u32(self.next_message())] = import_at(c, depth, imports::timeGetTime);
	self.next_message() += 1;
	if (self.next_message() >= messages_kept) self.next_message() = 0;
	self.jump_at() = 0;
	virtual_at(c, depth, self.addr, Window::refresh);
}

// (0x005541f0) The main screen centred on the place of the message the jump
// is at, the newest again past the twelfth or a place off the map, and the
// jump on to the next.
void message_log_jump(rc::Cpu& c, MainGui self) {
	constexpr uint32_t depth = 4;
	const Map map = the_map(c);
	const auto on_map = [&] {
		const int32_t x = self.message_x()[u32(self.jump_at())], y = self.message_y()[u32(self.jump_at())];
		return x >= 0 && x < map.width() && y >= 0 && y < map.height();
	};
	if (self.jump_at() >= messages_kept) self.jump_at() = 0;
	if (!on_map()) self.jump_at() = 0;
	if (on_map())
		direct_at<main_screen_center_on>(c, depth, the_main_screen(c), int32_t{self.message_x()[u32(self.jump_at())]},
		                                 int32_t{self.message_y()[u32(self.jump_at())]}, 0, 0, uint8_t{0});
	self.jump_at() += 1;
}

// (0x00558700) Its progress window stepped (progress_window_step) where it
// shows.
void message_log_progress(rc::Cpu& c, MainGui self, uint32_t step, uint32_t text) {
	if (self.progress_open()) method_at(c, 0, civ3_progress_window_step, self.progress().addr, {step, text});
}

// (0x00558650) Its progress window opened (main_gui_open_progress) for
// `steps`: over its own box where `where` is 0, else (as all its callers
// pass 1) in the screen's middle, 200 by 24 pixels.
void message_log_begin_progress(rc::Cpu& c, MainGui self, uint32_t steps, int32_t where, uint32_t flags) {
	constexpr uint32_t depth = 0x18;
	const uint32_t box = c.esp - 0x10;
	const auto at = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, self.addr + progress_box_at + 4 * k)); };
	const auto put = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		rc::wr32(c.mem, box, u32(left));
		rc::wr32(c.mem, box + 4, u32(top));
		rc::wr32(c.mem, box + 8, u32(right));
		rc::wr32(c.mem, box + 0xc, u32(bottom));
	};
	if (where == 0) {
		put(at(0), at(1), at(2) - at(0) + at(0), at(1) + 0x18);
	} else if (where == 1) {
		const uint32_t jgl = rc::rd32(c.mem, globals::jgl);
		const auto height = static_cast<int32_t>(virtual_at(c, depth, jgl, 0xac));
		const int32_t top = height / 2 - 0x18;
		const auto width = static_cast<int32_t>(virtual_at(c, depth, jgl, 0xa8));
		const int32_t left = width / 2 - 0x64;
		put(left, top, left + 0xc8, top + 0x18);
	}
	method_at(c, depth, civ3_main_gui_open_progress, self.addr, {steps, box, flags});
}

} // namespace civ3::ui

CIV3_ADAPTER(message_log_add, civ3::ui::message_log_add);
CIV3_ADAPTER(message_log_jump, civ3::ui::message_log_jump);
CIV3_ADAPTER(message_log_progress, civ3::ui::message_log_progress);
CIV3_ADAPTER(message_log_begin_progress, civ3::ui::message_log_begin_progress);
