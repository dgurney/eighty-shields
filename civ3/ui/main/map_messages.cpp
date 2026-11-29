// The map's messages (civ3/include/civ3/ui/main_screen.h, MapMessage): a
// message's text read from the script, shown above its tile for its time,
// its place on the screen, its drawing, and the timer that ends its first
// second and then starts its time again.

#include "civ3/crt/scan.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/timer.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/image_strings.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/game_popup.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The script's condition that gives a message its time, in seconds
// (script_line_condition's 7, "#time").
constexpr int32_t time_condition = 7;
// The timer's mode, and its first second and the rest of the time.
constexpr uint32_t timer_mode = 5, first_second = 1000, rest = 4000;

} // namespace

void map_message_show(MapMessage self, int32_t x, int32_t y, gaddr<const char> key, uint8_t wait) {
	// The script line's cursor and the time, where the original has them,
	// which the callees write.

	civ3::storage_t<gaddr<char>> cursor_storage{};
	const Ptr<Field<char>> cursor = civ3::local_view<gaddr<char>>(cursor_storage);
	civ3::storage_t<uint32_t> duration_storage{};
	const Local<uint32_t> duration = civ3::local_view<uint32_t>(duration_storage);
	duration.set(3000);
	if (net::is_multiplayer()) wait = 0;
	self.x() = x;
	self.y() = y;
	self.text().bytes()[0] = 0;
	const gaddr<char> path = paths::scenario_resolve(the_scenario(), image_strings::script_file().get(), true);
	if (!engine::text_open(path.as<const char>(), key)) {
		for (gaddr<char> line; (line = engine::text_read_line());) {
			const Bytes text = civ3::bytes_of(temp_str());
			cursor.set(line);
			text.at<uint8_t>(0) = 0;
			engine::process_text_snippet(line.as<const char>(), text.ptr<char>());
			cursor.set(text.ptr<char>());
			if (text.at<uint8_t>(0) == '#') {
				cursor.set((text + 1).ptr<char>());
				if (engine::script_keyword(cursor.ptr().as<gaddr<char>>()) != -1) continue;
				const int32_t condition = script_line_condition(cursor.ptr().as<gaddr<char>>());
				if (condition == -1) break;
				if (condition == time_condition) {
					// The "%d\n" at 0x00685f24 leaves the previous value
					// where the script has no number.
					crt::scan::Text input{cursor.get().as<const uint8_t>()};
					int32_t seconds = static_cast<int32_t>(duration.get());
					crt::scan::decimal(input, seconds);
					duration.set(static_cast<uint32_t>(seconds) * 1000);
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
		const MainScreen screen = the_main_screen();
		if (!net::is_multiplayer()) {
			// The map brought to the tile where it is off the screen.
			if (!civ3::ui::main_screen_tile_on_screen(screen, self.x(), self.y(), 4, 6)) {
				screen.blink() = 0;
				civ3::ui::main_screen_center_on(screen, self.x(), self.y(), 0, 0, 0);
				engine::game_prepare_screens();
			}
		} else {
			civ3::ui::message_log_add(civ3::the_main_gui(), self.text().ptr(), x, y);
		}
		// Lowered half a tile off another shown message it would cover, and
		// that one ended where it still covers it.
		const Animator animator = civ3::the_animator();
		const gaddr<const int32_t> place(self.rect().ptr());
		civ3::ui::map_message_rect(self);
		const MapMessage other = animator_message_over(animator, place);
		if (other) {
			self.lowered() = 1;
			civ3::ui::map_message_rect(self);
			if (animator_message_over(animator, place) && other != self) {
				civ3::ui::animator_end_message(animator, other);
				self.lowered() = 0;
				civ3::ui::map_message_rect(self);
			}
		}
		self.duration() = duration.get();
		self.shown_at() = platform::timer::milliseconds();
		self.shown() = 1;
		animator_add_message(animator, self);
		self.waiting() = 1;
		engine::timer_set(self.timer(), civ3::timer_callback<&map_message_first_second>(), self, first_second, timer_mode);
		if (wait) {
			while (self.waiting()) {
				engine::pump_discard_keys();
				engine::pump_frame();
				// Inside a masked drain of the queue (the diplomacy screen's
				// pump_messages_idle, 0x0051b270) the timer's ticks are
				// dropped (engine_sink_timer), and nothing the loop handles
				// clears the mask, so the original waits forever. End the first
				// second here once its duration elapses, as the timer tick would.
				if (engine::engine_pump_mask().get() &&
				    platform::timer::milliseconds() - self.shown_at().get() >= first_second)
					map_message_first_second(self);
			}
		}
	}
}

void map_message_draw(MapMessage self, Surface surface, Surface screen) {
	const JglSurface drawing = drawing_surface(surface);
	const uint32_t fill = drawing ? drawing.colour_key() : 0xff;
	const Clip rect = civ3::cast<Clip>(self.rect());
	engine::surface_fill_rect(surface, rect, fill);
	engine::surface_fill_pattern(surface, rect, screen, 0x28, the_scenario().explosion_palette().get());
	engine::surface_set_style0(surface, self.color(), static_cast<uint32_t>(self.back_color()), 2, 2);
	const Bytes text = civ3::bytes_of(self.text());
	const int32_t length = static_cast<int32_t>(text.str().size());
	engine::surface_draw_text_rect_with_font(surface, DrawingFont(self.font()), text.ptr<const char>(), rect, length);
}

gaddr<int32_t> map_message_rect(MapMessage self) {

	civ3::storage_t<int32_t> px_storage{};
	civ3::storage_t<int32_t> py_storage{};
	const Local<int32_t> py = civ3::local_view<int32_t>(py_storage), px = civ3::local_view<int32_t>(px_storage);
	const int32_t width = static_cast<int32_t>(engine::font_text_width(DrawingFont(self.font()), self.text().ptr())) + 4;
	const DrawingFont font(self.font());
	const int32_t extra_height = font.extra_height();
	const int32_t height = extra_height < 0 ? font.line_height().get()
		: static_cast<int32_t>(static_cast<uint32_t>(font.baseline_height()) + static_cast<uint32_t>(extra_height));
	const MainScreen screen = the_main_screen();
	if (!civ3::ui::main_screen_tile_on_screen(screen, self.x(), self.y(), 0, 0)) {
		for (uint32_t k = 0; k < 4; ++k) self.rect()[k] = 0;
		self.on_screen() = 0;
		return self.rect().ptr();
	}
	civ3::ui::main_screen_tile_to_point(screen, self.x(), self.y(), px.ptr(), py.ptr());
	// A tile is 0x80 by 0x40, half that zoomed out; a lowered message is half
	// a tile lower.
	if (self.lowered()) {
		const uint32_t offset = the_map().zoomed() ? 0x10 : 0x20;
		py.set(static_cast<int32_t>(static_cast<uint32_t>(py.get()) + offset));
	}
	const int32_t tile_width = the_map().zoomed() ? 0x40 : 0x80;
	self.on_screen() = 1;
	const int32_t left = (tile_width >> 1) - width / 2 + px.get() - 2;
	const int32_t top = py.get() - height - 2;
	self.rect()[0] = left;
	self.rect()[1] = top;
	self.rect()[3] = top + height;
	self.rect()[2] = left + width;
	return self.rect().ptr();
}

MapMessage map_message_construct(MapMessage self) {
	engine::timer_construct(self.timer());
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

uint32_t map_message_first_second(MapMessage message) {
	// The first second over, the timer starts its time again in four.
	if (!message) return 0;
	const MapMessage self = message;
	self.waiting() = 0;
	return engine::timer_set(self.timer(), civ3::timer_callback<&map_message_time_restart>(), message, rest, timer_mode);
}

uint32_t map_message_time_restart(MapMessage message) {
	if (!message) return 0;
	const MapMessage self = message;
	engine::timer_reset(self.timer());
	self.shown_at() = platform::timer::milliseconds();
	return self.shown_at();
}

} // namespace civ3::ui

