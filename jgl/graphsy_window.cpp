// jgl.dll's window procedure (0x1003c730) and its handlers (0x1003cc10..0x1003cec0):
// the window's events to the event sink's slots, and painting.

#include "civ3/guest/jgl_override.h"
#include "jgl/state.h"
#include "jgl/graphsy.h"
#include "jgl/palette.h"
#include "jgl/surface.h"
#include "platform/window.h"

namespace jgl::window {
uint32_t realize_palette();
void on_paint(const platform::Rect& area);
void on_activate(uint32_t state, uint32_t minimized);
void on_key(uint32_t key, uint32_t down);
}

namespace {

using Type = platform::window::Event::Type;
using platform::input::Button;

// The numeric keypad's keys (VK_NUMPAD0 to VK_DIVIDE), whose characters a
// key down discards.
constexpr uint32_t first_pad_key = static_cast<uint32_t>(platform::input::Key::numpad0),
                   last_pad_key = static_cast<uint32_t>(platform::input::Key::divide);

} // namespace

void jgl::window::handle(const platform::window::Event& e) {
	switch (e.type) {
	case Type::size: event_sink()->size(e.width, e.height); return;
	// The original passes WM_ACTIVATE's low word as the state and its high
	// word as minimized; the window is only ever activated (1) or not (0),
	// never by a click (2) nor minimized.
	case Type::activate: on_activate(e.active ? 1 : 0, 0); return;
	case Type::paint: on_paint(e.area); return;
	case Type::key_down: on_key(static_cast<uint32_t>(e.key), 1); return;
	case Type::key_up: on_key(static_cast<uint32_t>(e.key), 0); return;
	case Type::character: event_sink()->character(e.character); return;
	case Type::mouse_move: event_sink()->mouse_move(e.x, e.y); return;
	case Type::button_down:
	case Type::double_click: {
		const uint32_t twice = e.type == Type::double_click ? 1u : 0u;
		if (e.button == Button::left) event_sink()->left_down(twice, e.x, e.y);
		else if (e.button == Button::right) event_sink()->right_down(twice, e.x, e.y);
		return;
	}
	case Type::button_up:
		if (e.button == Button::left) event_sink()->left_up(e.x, e.y);
		else if (e.button == Button::right) event_sink()->right_up(e.x, e.y);
		return;
	case Type::wheel: event_sink()->wheel(e.wheel, e.x, e.y); return;
	case Type::timer_tick: event_sink()->timer(civ3::pointer_from_host<void>(e.tick_object)); return;
	default: return;
	}
}

// The global palette realized in the window: 1. Windows palettes change no
// pixel of the game's 16-bit display, so there is nothing to realize.
uint32_t jgl::window::realize_palette() { return 1; }

// The area to be painted, to the event sink.
void jgl::window::on_paint(const platform::Rect& area) {
	civ3::storage_t<Rect> rect_storage{};
	const jgl::Rect rect = civ3::local_view<Rect>(rect_storage);
	rect.left() = area.left;
	rect.top() = area.top;
	rect.right() = area.right;
	rect.bottom() = area.bottom;
	event_sink()->paint(rect);
}

// The window to be painted whole; the palette realized where it is activated
// and not minimized; the sink told.
void jgl::window::on_activate(uint32_t state, uint32_t minimized) {
	platform::window::invalidate(nullptr);
	if (state && !minimized) jgl::window::realize_palette();
	event_sink()->activate(state, minimized);
}

// A key's event, to the sink; then, for a key down, the characters it
// made: those of the numeric keypad's keys discarded, the others handled
// at once (graphsy slot 0x138, each one until none is left).
void jgl::window::on_key(uint32_t key, uint32_t down) {
	event_sink()->key(key, down);
	if (!down) return;
	if (key >= first_pad_key && key <= last_pad_key) {
		platform::window::Event m;
		while (platform::window::peek(m, platform::window::Filter::character, true)) {} // 0x102..0x102
		return;
	}
	const Graphsy graphsy = *graphsy_object();
	while (graphsy.pump_char()) {}
}