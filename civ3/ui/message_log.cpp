#include "civ3/engine/window_graphics.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/progress_window.h"
// The interface's message log (civ3/include/civ3/ui/main_screen.h's
// MainGui): its messages and their places, the jump to them and its
// progress window.

#include "platform/timer.h"
#include "platform/cp1252.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr int32_t messages_kept = 12;

} // namespace

// (0x005540d0) A message at (x, y), unless the last one says the same: its
// text in the next slot, its place first among the places (the others
// moved down one), its colour and time; the jump starting again at the
// newest, and the interface refreshed. The last one's slot before slot 0 is
// the thirteenth, which no message is put in. The colour is RGB555's white:
// the original asks jgl's IsRGB565 (slot 0xb4), which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void message_log_add(rc::Cpu& c, MainGui self, gaddr<const char> text, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	const int32_t last = self.next_message() - 1 < 0 ? 12 : self.next_message() - 1;
	const gaddr<char> previous = self.messages()[u32(last)].ptr();
	for (uint32_t k = 0;; ++k) {
		const uint8_t a = deref(c, (previous + k).as<uint8_t>()).get();
		if (a != deref(c, (text + k).as<uint8_t>()).get()) break;
		if (!a) return;
	}
	for (uint32_t k = messages_kept - 1; k > 0; --k) {
		self.message_x()[k] = int32_t{self.message_x()[k - 1]};
		self.message_y()[k] = int32_t{self.message_y()[k - 1]};
	}
	self.message_x()[0] = x;
	const uint32_t slot = u32(self.next_message());
	self.message_y()[0] = y;
	platform::cp1252::copy_bounded(civ3::host_buffer(c, self.messages()[slot].ptr()), civ3::host_text(c, text), 0x100);
	self.message_from()[u32(self.next_message())] = static_cast<int32_t>(0x80007fffu);
	self.message_time()[u32(self.next_message())] = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	self.next_message() += 1;
	if (self.next_message() >= messages_kept) self.next_message() = 0;
	self.jump_at() = 0;
	self.as<::civ3::Window>().refresh_at(c, depth);
}

void message_log_add_chat(rc::Cpu& c, MainGui self, gaddr<const char> text, int32_t player) {
	const gaddr<char> to = self.messages()[u32(self.next_message())].ptr();
	for (uint32_t k = 0;; ++k) {
		const uint8_t b = deref(c, (text + k).as<uint8_t>()).get();
		deref(c, (to + k).as<uint8_t>()) = b;
		if (!b) break;
	}
	self.message_from()[u32(self.next_message())] = player;
	self.message_time()[u32(self.next_message())] = platform::timer::milliseconds(c);
	self.next_message() += 1;
	if (self.next_message() >= messages_kept) self.next_message() = 0;
	self.as<::civ3::Window>().refresh_at(c, 0);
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
void message_log_progress(rc::Cpu& c, MainGui self, uint32_t step, gaddr<const char> text) {
	if (self.progress_open()) civ3::direct_at<civ3::engine::progress_window_step>(c, 0, self.progress(), step, text);
}

// (0x00558650) Its progress window opened (main_gui_open_progress) for
// `steps`: over the second of its `boxes` where `where` is 0, else (as all
// its callers pass 1) in the screen's middle, 200 by 24 pixels, its text
// in `font` (every caller passes none).
void message_log_begin_progress(rc::Cpu& c, MainGui self, uint32_t steps, int32_t where, DrawingFont font) {
	constexpr uint32_t depth = 0x18;
	civ3::storage_t<UiRect> box_storage{};
	const UiRect box = civ3::local_view<UiRect>(box_storage);
	const auto at = [&](uint32_t k) { return int32_t{self.boxes()[1][k]}; };
	const auto put = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		box.left() = left;
		box.top() = top;
		box.right() = right;
		box.bottom() = bottom;
	};
	if (where == 0) {
		put(at(0), at(1), at(2) - at(0) + at(0), at(1) + 0x18);
	} else if (where == 1) {
		const engine::WindowGraphics jgl = *engine::window_graphics(c);
		const auto height = static_cast<int32_t>(jgl.height_at(c, depth));
		const int32_t top = height / 2 - 0x18;
		const auto width = static_cast<int32_t>(jgl.width_at(c, depth));
		const int32_t left = width / 2 - 0x64;
		put(left, top, left + 0xc8, top + 0x18);
	}
	civ3::direct_at<civ3::ui::main_gui_open_progress>(c, depth, self,
		static_cast<int32_t>(steps), box, font);
}

} // namespace civ3::ui

CIV3_ADAPTER(message_log_add, civ3::ui::message_log_add);
CIV3_ADAPTER(message_log_add_chat, civ3::ui::message_log_add_chat);
CIV3_ADAPTER(message_log_jump, civ3::ui::message_log_jump);
CIV3_ADAPTER(message_log_progress, civ3::ui::message_log_progress);
CIV3_ADAPTER(message_log_begin_progress, civ3::ui::message_log_begin_progress);
