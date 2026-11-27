// The map's messages (civ3/include/civ3/ui/main_screen.h, MapMessage): a
// message's text read from the script, shown above its tile for its time,
// its place on the screen, its drawing, and the timer that ends its first
// second and then starts its time again.

#include "civ3/crt/scan.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/timer.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/image_strings.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "platform/timer.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The script's condition that gives a message its time, in seconds
// (script_line_condition's 7, "#time").
constexpr int32_t time_condition = 7;
// The timer's mode, and its first second and the rest of the time.
constexpr uint32_t timer_mode = 5, first_second = 1000, rest = 4000;

} // namespace

void map_message_show(rc::Cpu& c, MapMessage self, int32_t x, int32_t y, gaddr<const char> key, uint8_t wait) {
	// The script line's cursor and the time, where the original has them,
	// which the callees write.
	constexpr uint32_t depth = 0x10, line_depth = 0x18;

	civ3::storage_t<gaddr<char>> cursor_storage{};
	const Ptr<Field<char>> cursor = civ3::local_view<gaddr<char>>(cursor_storage);
	civ3::storage_t<uint32_t> duration_storage{};
	const Local<uint32_t> duration = civ3::local_view<uint32_t>(duration_storage);
	duration.set(3000);
	if (direct_at<net::is_multiplayer>(c, depth)) wait = 0;
	self.x() = x;
	self.y() = y;
	self.text().bytes()[0] = 0;
	const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth + 4,
		the_scenario(c), image_strings::script_file(c).get(), true);
	if (!direct_at<engine::text_open>(c, depth, path.as<const char>(), key)) {
		for (gaddr<char> line; (line = direct_at<engine::text_read_line>(c, line_depth));) {
			const Bytes text = civ3::bytes_of(temp_str(c));
			cursor.set(line);
			text.at<uint8_t>(0) = 0;
			direct_at<engine::process_text_snippet>(c, line_depth, line.as<const char>(), text.ptr<char>());
			cursor.set(text.ptr<char>());
			if (text.at<uint8_t>(0) == '#') {
				cursor.set((text + 1).ptr<char>());
				if (direct_at<engine::script_keyword>(c, line_depth, cursor.ptr().as<gaddr<char>>()) != -1) continue;
				const int32_t condition = direct_at<script_line_condition>(c, line_depth, cursor.ptr().as<gaddr<char>>());
				if (condition == -1) break;
				if (condition == time_condition) {
					// The "%d\n" at 0x00685f24 leaves the previous value
					// where the script has no number.
					crt::scan::Text input{c, cursor.get().as<const uint8_t>()};
					int32_t seconds = static_cast<int32_t>(duration.get());
					crt::scan::decimal(input, seconds);
					duration.set(u32(seconds) * 1000);
				}
			} else {
				const Bytes message = civ3::bytes_of(self.text());
				const Bytes end = message + static_cast<uint32_t>(message.str().size());
				for (uint32_t k = 0;; ++k) {
					const uint8_t byte = text.at<uint8_t>(k);
					end.at<uint8_t>(k) = byte;
					if (!byte) break;
				}
			}
		}
		const MainScreen screen = the_main_screen(c);
		if (!direct_at<net::is_multiplayer>(c, line_depth)) {
			// The map brought to the tile where it is off the screen.
			if (!civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, line_depth,
				screen, self.x(), self.y(), 4, 6)) {
				screen.blink() = 0;
				civ3::direct_at<civ3::ui::main_screen_center_on>(c, line_depth, screen,
					self.x(), self.y(), 0, 0, 0);
				direct_at<engine::game_prepare_screens>(c, line_depth);
			}
		} else {
			civ3::direct_at<civ3::ui::message_log_add>(c, line_depth, civ3::the_main_gui(c),
				self.text().ptr(), x, y);
		}
		// Lowered half a tile off another shown message it would cover, and
		// that one ended where it still covers it.
		const Animator animator = civ3::the_animator(c);
		const gaddr<const int32_t> place(self.rect().ptr());
		civ3::direct_at<civ3::ui::map_message_rect>(c, line_depth, self);
		const MapMessage other = direct_at<animator_message_over>(c, line_depth, animator, place);
		if (other) {
			self.lowered() = 1;
			civ3::direct_at<civ3::ui::map_message_rect>(c, line_depth, self);
			if (direct_at<animator_message_over>(c, line_depth, animator, place) && other != self) {
				civ3::direct_at<civ3::ui::animator_end_message>(c, line_depth, animator,
					other);
				self.lowered() = 0;
				civ3::direct_at<civ3::ui::map_message_rect>(c, line_depth, self);
			}
		}
		self.duration() = duration.get();
		self.shown_at() = civ3::platform_at<platform::timer::milliseconds>(c, line_depth);
		self.shown() = 1;
		direct_at<animator_add_message>(c, line_depth, animator, self);
		self.waiting() = 1;
		direct_at<engine::timer_set>(c, line_depth, self.timer(), civ3::timer_callback<&map_message_first_second>(),
			self, first_second, timer_mode);
		if (wait) {
			while (self.waiting()) {
				direct_at<engine::pump_discard_keys>(c, depth);
				direct_at<engine::pump_frame>(c, depth);
			}
		}
	}
}

void map_message_draw(rc::Cpu& c, MapMessage self, Surface surface, Surface screen) {
	constexpr uint32_t depth = 0xc;
	const JglSurface drawing = drawing_surface(c, surface);
	const uint32_t fill = drawing ? drawing.colour_key_at(c, depth) : 0xff;
	const Clip rect = civ3::cast<Clip>(c, self.rect());
	direct_at<engine::surface_fill_rect>(c, depth, surface, rect, fill);
	direct_at<engine::surface_fill_pattern>(c, depth, surface, rect, screen, 0x28, the_scenario(c).explosion_palette().get());
	direct_at<engine::surface_set_style0>(c, depth, surface, self.color(), u32(self.back_color()), 2, 2);
	const Bytes text = civ3::bytes_of(self.text());
	const int32_t length = static_cast<int32_t>(text.str().size());
	direct_at<engine::surface_draw_text_rect_with_font>(c, depth + 4, surface, DrawingFont(c, self.font()),
		text.ptr<const char>(), rect, length);
}

gaddr<int32_t> map_message_rect(rc::Cpu& c, MapMessage self) {
	constexpr uint32_t depth = 0x14;

	civ3::storage_t<int32_t> px_storage{};
	civ3::storage_t<int32_t> py_storage{};
	const Local<int32_t> py = civ3::local_view<int32_t>(py_storage), px = civ3::local_view<int32_t>(px_storage);
	const int32_t width = static_cast<int32_t>(direct_at<engine::font_text_width>(c, depth,
		DrawingFont(c, self.font()), self.text().ptr())) + 4;
	const DrawingFont font(c, self.font());
	const int32_t extra_height = font.extra_height();
	const int32_t height = extra_height < 0 ? font.line_height().get()
		: static_cast<int32_t>(u32(font.baseline_height()) + u32(extra_height));
	const MainScreen screen = the_main_screen(c);
	if (!civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, depth,
		screen, self.x(), self.y(), 0, 0)) {
		for (uint32_t k = 0; k < 4; ++k) self.rect()[k] = 0;
		self.on_screen() = 0;
		return self.rect().ptr();
	}
	civ3::direct_at<civ3::ui::main_screen_tile_to_point>(c, depth, screen, self.x(),
		self.y(), px.ptr(), py.ptr());
	// A tile is 0x80 by 0x40, half that zoomed out; a lowered message is half
	// a tile lower.
	if (self.lowered()) {
		const uint32_t offset = the_map(c).zoomed_at(c, depth) ? 0x10 : 0x20;
		py.set(static_cast<int32_t>(u32(py.get()) + offset));
	}
	const int32_t tile_width = the_map(c).zoomed_at(c, depth) ? 0x40 : 0x80;
	self.on_screen() = 1;
	const int32_t left = (tile_width >> 1) - width / 2 + px.get() - 2;
	const int32_t top = py.get() - height - 2;
	self.rect()[0] = left;
	self.rect()[1] = top;
	self.rect()[3] = top + height;
	self.rect()[2] = left + width;
	return self.rect().ptr();
}

MapMessage map_message_construct(rc::Cpu& c, MapMessage self) {
	direct_at<engine::timer_construct>(c, 4, self.timer());
	self.vtable() = CIV3_VTABLE(map_message_vtable);
	self.waiting() = 0;
	self.lowered() = 0;
	self.on_screen() = 0;
	self.text().bytes()[0].set(0);
	self.font() = 0;
	self.flags() = 0xffffffff;
	self.back_color() = -1;
	self.color() = 0xffffffff;
	self.x() = -1;
	self.y() = -1;
	return self;
}

uint32_t map_message_first_second(rc::Cpu& c, MapMessage message) {
	// The first second over, the timer starts its time again in four.
	if (!message) return 0;
	const MapMessage self = message;
	self.waiting() = 0;
	return direct<engine::timer_set>(c, self.timer(), civ3::timer_callback<&map_message_time_restart>(),
		message, rest, timer_mode);
}

uint32_t map_message_time_restart(rc::Cpu& c, MapMessage message) {
	if (!message) return 0;
	const MapMessage self = message;
	direct_at<engine::timer_reset>(c, 4, self.timer());
	self.shown_at() = civ3::platform_at<platform::timer::milliseconds>(c, 4);
	return self.shown_at();
}

} // namespace civ3::ui

CIV3_ADAPTER(map_message_construct, civ3::ui::map_message_construct);
CIV3_ADAPTER(map_message_show, civ3::ui::map_message_show);
CIV3_ADAPTER(map_message_draw, civ3::ui::map_message_draw);
CIV3_ADAPTER(map_message_rect, civ3::ui::map_message_rect);
CIV3_ADAPTER(map_message_first_second, civ3::ui::map_message_first_second);
CIV3_ADAPTER(map_message_time_restart, civ3::ui::map_message_time_restart);
