// The game's one window: its events and their queue, and its painting;
// platform/surface.h presents the game's drawing in it.
//
// The queue keeps the order in which Windows delivers a window's messages:
// posted events first, then input, then painting, then queued timers' ticks.
// Each peek and wait takes in the host's events and advances the
// deterministic mode's virtual clock as PeekMessageA and WaitMessage did.
#pragma once

#include "platform/input.h"
#include "platform/rect.h"
#include "platform/timer.h"

#include <cstdint>
#include <optional>
#include <type_traits>

// The holder of the proofs that a round of the original's code keeps nothing
// of its own from one round to the next (Round),
// civ3/include/civ3/guest/symbols.h. jgl.dll's code has none.
namespace civ3::rounds {
struct Proven;
}

namespace platform::window {

struct Point {
	int32_t x = 0, y = 0;
};

struct Event {
	enum class Type : uint8_t {
		// A key, `key`, from the host or post_key_down; `system` where Alt
		// is held without Control, or for F10.
		key_down,
		key_up,
		// The character a key down typed (translate's), `character`, of
		// Windows-1252; a system key's apart.
		character,
		system_character,
		// The pointer at (`x`, `y`) in the window, and `button`'s; a
		// press soon after the last one at its place is a double click.
		mouse_move,
		button_down,
		button_up,
		double_click,
		// The wheel turned by `wheel` (120 a notch, up positive), the
		// pointer at (`x`, `y`) on the screen.
		wheel,
		// `area` of the window to be painted, which no longer is; erased
		// black first where the window was shown or placed since. What is
		// presented in the window is clipped to it while it is handled.
		paint,
		// post_timer_tick's `tick_object`.
		timer_tick,
		// A queued timer's tick, which dispatch gives its callback,
		// `timer`, with its id, `timer_id`.
		scheduled,
		// The display's size changed (a pending pump is woken to take it),
		// and the close button or Alt+F4.
		display_change,
		close,
		// Sent to the handler at once, never queued: the window's size,
		// `width` and `height`; and its activation, `active`.
		size,
		activate,
	};
	Event() = default;
	explicit Event(Type type) : type(type) {}

	Type type = Type::key_down;
	input::Key key{};
	bool system = false;
	uint32_t character = 0;
	input::Button button{};
	int32_t x = 0, y = 0, wheel = 0, width = 0, height = 0;
	bool active = false;
	Rect area;
	void* tick_object = nullptr;
	timer::Callback timer{};
	uint32_t timer_id = 0;
	// A host key down's physical key and modifiers, from which translate
	// finds its character; 0 for a posted one, which falls back on the key.
	uint32_t scancode = 0, modifiers = 0;
};

// Which events a peek takes: a set of types.
class Filter {
public:
	static constexpr Filter only(Event::Type type) { return Filter(1u << static_cast<uint32_t>(type)); }
	constexpr Filter operator|(Filter other) const { return Filter(bits_ | other.bits_); }
	constexpr bool has(Event::Type type) const { return (bits_ & only(type).bits_) != 0; }
	constexpr bool operator==(const Filter&) const = default;
	static const Filter key, character, mouse, paint, timer_tick, any;

private:
	constexpr explicit Filter(uint32_t bits) : bits_(bits) {}
	uint32_t bits_;
};

// The sets the pumps take, each the events of one of the original's message
// ranges: the keys' (0x100 to 0x108: the key downs and ups, system keys'
// among them, and the characters, a system key's among them), the
// characters' (0x102), the mouse's (0x200 to 0x20a), painting (0x0f), the
// engine timers' ticks (0x401), and every event (0, 0).
inline constexpr Filter Filter::key = only(Event::Type::key_down) | only(Event::Type::key_up) |
                                      only(Event::Type::character) | only(Event::Type::system_character);
inline constexpr Filter Filter::character = only(Event::Type::character);
inline constexpr Filter Filter::mouse = only(Event::Type::mouse_move) | only(Event::Type::button_down) |
                                        only(Event::Type::button_up) | only(Event::Type::double_click) |
                                        only(Event::Type::wheel);
inline constexpr Filter Filter::paint = only(Event::Type::paint);
inline constexpr Filter Filter::timer_tick = only(Event::Type::timer_tick);
inline constexpr Filter Filter::any = key | mouse | paint | timer_tick | only(Event::Type::scheduled) |
                                      only(Event::Type::display_change) | only(Event::Type::close);

// The game's handler of the window's events.
using Handler = void (*)(const Event&);

// What open made: the window's size, the screen's.
struct Opened {
	int32_t width = 0, height = 0;
};

// The window made at the screen's top left over all of it, hidden, its
// events to `handler`, which gets its size before this returns.
Opened open(const char* title, Handler handler);
// The window gone, and its queued timers with it.
void close();
// The window shown and activated; whether it was visible before.
bool show();
// The window moved and sized, in screen coordinates; the handler gets the
// size where it changed. False where there is no window.
bool set_bounds(const Rect& bounds);
// Its place on the screen; none where there is no window.
std::optional<Rect> bounds();
// `area` of the window (all of it for none) to be painted, not erased.
void invalidate(const Rect* area);
// The pointer in the window's coordinates, after the host's events are
// taken in.
Point pointer();
// Whether the window has the focus.
bool has_focus();

// The next event that `filter` takes, off the queue where `remove`. Each
// peek takes in the host's events and presents what changed; one that finds
// nothing advances the virtual clock.
bool peek(Event& out, Filter filter, bool remove);
// Waits until the queue has an event.
bool wait();
// A key down's character posted (TranslateMessage's).
void translate(const Event& key_down);
// The event handled: a queued timer's tick by its callback, a close by the
// game's close handler, a display change by nothing, the others by the
// window's handler.
void dispatch(const Event& event);

// Events the game posts to its own window: a key's press, and an engine
// timer's tick. False where there is no window.
bool post_key_down(input::Key key);
bool post_timer_tick(void* timer_object);

// Proof token that a redrawing loop's round writes no memory besides call
// arguments and return addresses, preserves esp, and carries no register or
// flag state across rounds: only `civ3::rounds::Proven` can construct one. It
// carries the address of the cycle's first block, and is distinct from Spin so
// neither wait accepts the other's token.
class Round {
public:
	constexpr uint32_t address() const { return address_; }

private:
	constexpr explicit Round(uint32_t address) : address_(address) {}
	uint32_t address_;
	friend struct civ3::rounds::Proven;
};

// A round's still: given a milliseconds() reading that the round made, the
// reading until which the round's draw stays the same (exclusive), or nullopt
// while it animates. It must be pure: it reads game memory and nothing else.
// A reference to a callable, which lives while the call it is passed to runs.
class Still {
public:
	template <class F, class = std::enable_if_t<!std::is_same_v<std::decay_t<F>, Still>>>
	Still(F&& f) // NOLINT: a callable passes as its reference
	    : object_(const_cast<void*>(static_cast<const void*>(&f))),
	      call_([](void* o, uint32_t t) -> std::optional<uint32_t> { return (*static_cast<std::remove_reference_t<F>*>(o))(t); }) {}
	std::optional<uint32_t> operator()(uint32_t t) const { return call_(object_, t); }

private:
	void* object_;
	std::optional<uint32_t> (*call_)(void*, uint32_t);
};

// Where the original goes round again at once at the end of the round
// `round`: in real time a sleep where the rounds that would come before its
// still's end repeat this one, else the round held to a slot of its own of
// 1/UpdateRate seconds; in deterministic mode nothing, but the repeat check of
// the rounds real time would drop. It returns nothing, so that the game's
// code cannot learn why it woke; it does nothing the game sees (none of its
// memory, no clock query, no event dispatched). CIV3R_WAITS=spin makes it
// return at once in real time, the original's rounds.
uint64_t begin_round_loop();
void frame_wait(Round round, uint64_t invocation, Still still);
} // namespace platform::window