// The game's window: its creation, its message queue and pump, its painting,
// and the presentation of the game's drawing in it. The tester's definitions
// (tools/tester/platform/window.cpp) call the stubs of the Win32 functions
// each one stands for, as jgl.dll's originals call them, so that the
// overrides suite's tests of jgl see one window either way. The game has one window
// of its own, jgl.dll's popup over the whole screen, whose window procedure
// (guest code) receives Windows' messages, numbered as Windows numbers them.
//
// The platform owns the queue and drawing contexts. The Win32
// functions are adapters on it, so that the hand-written code and the build
// without it share one window, one queue and one display, and give the same
// results whichever path calls.
// Each call pumps and advances the deterministic mode's virtual clock exactly
// as the Win32 function it stands for does: a peek as PeekMessageA, a wait as
// WaitMessage, a presentation as a BitBlt to the window, with its modelled
// cost (docs/presentation.md, "The cost of a blit to the window").
//
// Windows, drawing contexts and the guest's strings and RECTs are guest
// values (uint32_t handles and addresses), as the game keeps them.
#pragma once

#include "platform/rect.h"
#include "platform/timer.h"

#include <cstdint>
#include <optional>
#include <type_traits>

namespace rc { struct Cpu; }

// The holder of the proofs that a round of the original's code keeps nothing
// of its own from one round to the next (Round), which the recompiler writes
// into civ3_names.h. jgl.dll's code has none, as it has no Spin
// (platform/timer.h).
namespace civ3::rounds {
struct Proven;
}

namespace platform::window {

struct Point {
	int32_t x = 0, y = 0;
};

// The synchronous WM_NCCREATE and WM_CREATE payload.
struct Creation {
	void* parameter;
	uint32_t instance, menu, parent;
	int32_t height, width, y, x;
	uint32_t style;
	const char* title;
	const char* class_name;
	uint32_t ex_style;
};

// A message from the queue, as a Windows MSG holds it: the pointer's place
// in screen coordinates when it was queued.
struct CopyData {
	uint32_t tag;
	uint32_t byte_count;
	const void* data;
};

struct Message {
	uint32_t window = 0, message = 0, wparam = 0, lparam = 0, time = 0;
	int32_t x = 0, y = 0;
	timer::Callback timer{};
	void* timer_object = nullptr;
	const Creation* creation = nullptr;
	const CopyData* copy_data = nullptr;
};

using Procedure = uint32_t (*)(rc::Cpu&, const Message&);

// The game's window, as jgl.dll makes it: a class of the name, the class
// style (Windows' CS_ bits, among them CS_DBLCLKS, which makes a second
// press soon after the first a double click) and the window procedure, a
// callback (window, message, wparam, lparam); the module that owns
// them, whose icon resource `icon` the window shows (or the application's
// where the module has none); the title, and Windows' window styles. Names
// and titles are guest C strings.
struct Spec {
	const char* class_name = nullptr;
	uint32_t class_style = 0;
	Procedure procedure = nullptr;
	uint32_t instance = 0;
	uint32_t icon = 0;
	const char* title = nullptr;
	uint32_t style = 0, ex_style = 0;
};

// What open made: whether the class was registered, the window (0 where it
// could not be made) the size of the screen, and its drawing context, which
// draws text over a transparent background.
struct Opened {
	bool registered = false;
	uint32_t window = 0, dc = 0;
	int32_t width = 0, height = 0;
};

// The class registered (black where the window is erased), then the window
// made at the screen's top left over all of it; its procedure gets the
// messages of its creation (WM_NCCREATE, WM_CREATE, WM_SIZE, WM_MOVE) before
// this returns. No window is made where the class is not registered.
Opened open(rc::Cpu& c, const Spec& spec);
// Creates a window (CreateWindowExA's): a registered class, or a built-in
// control class such as the file browser's invisible LISTBOX.
uint32_t create(rc::Cpu& c, uint32_t ex_style, const char* class_name, const char* title, uint32_t style, int32_t x,
                int32_t y, int32_t width, int32_t height, uint32_t parent, uint32_t menu, uint32_t instance,
                void* param);
// The window destroyed, its procedure getting WM_DESTROY and WM_NCDESTROY,
// its timers gone: false for no window.
bool destroy(rc::Cpu& c, uint32_t window);
// The class forgotten, once its windows are gone.
bool unregister(rc::Cpu& c, const char* class_name, uint32_t instance);

// ShowWindow's commands that jgl.dll gives.
enum class Show : uint32_t { hide = 0, normal = 1, maximized = 3, minimized = 6 };
// The window shown or hidden; whether it was visible before.
bool show(rc::Cpu& c, uint32_t window, Show command);
// The window moved and sized, at the top of the others (SetWindowPos's
// HWND_TOP, its flags the SWP_ bits): false for no window.
bool place(rc::Cpu& c, uint32_t window, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t flags);
// The window's rectangle in screen coordinates written to the RECT at `rect`:
// false for no window, which leaves it.
bool frame(rc::Cpu& c, uint32_t window, Rect& rect);
// The area of the window that the RECT at `area` gives (all of it for null)
// to be painted, and erased first where `erase`; window 0 is every window.
bool invalidate(rc::Cpu& c, uint32_t window, const Rect* area, bool erase);
// The pointer's place in the window's client coordinates (in the screen's
// where there is no window), after the host's events are taken in, as
// GetCursorPos takes them.
bool to_client(rc::Cpu& c, uint32_t window, Point& p);
Point pointer(rc::Cpu& c, uint32_t window);

// The next message of the calling thread's queue for the window (0: any)
// whose number is from `first` to `last` (both 0: any), taken off the queue
// where `remove`. Each peek takes in the host's events and presents what
// changed; one that finds nothing advances the virtual clock.
bool peek(rc::Cpu& c, Message& out, uint32_t window, uint32_t first, uint32_t last, bool remove);
// Waits until the queue has a message.
bool wait(rc::Cpu& c);
// A key's character posted (WM_CHAR, WM_SYSCHAR) for a key down message.
bool translate(rc::Cpu& c, const Message& m);
// The message given to its window's procedure (a WM_TIMER with a callback
// to the callback), with what it returned.
uint32_t dispatch(rc::Cpu& c, const Message& m);
// What Windows does with a message the window procedure leaves.
uint32_t default_procedure(rc::Cpu& c, uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam);

// WM_PAINT's painting: the window's drawing context (0 for no window),
// clipped to the area to be painted, which is no longer to be painted; the
// window procedure erases it first (WM_ERASEBKGND) where that was asked for,
// and `erase` is whether it is still to be erased. Then its end.
struct Paint {
	uint32_t dc = 0;
	Rect area;
	bool erase = false;
};
Paint begin_paint(rc::Cpu& c, uint32_t window);
void end_paint(rc::Cpu& c, uint32_t window, uint32_t dc);
// The palette selected into the window's drawing and realized.
void realize_palette(rc::Cpu& c, uint32_t window, uint32_t palette);

// `area` of the drawing context `dc` copied from the drawing context
// `source` at (source_x, source_y): where `dc` is the window's, the frame is
// presented and the copy charged its modelled cost. False where either is
// not a drawing context.
bool present(rc::Cpu& c, uint32_t dc, const Rect& area, uint32_t source, int32_t source_x, int32_t source_y);

uint32_t focus(rc::Cpu& c);
uint32_t instance(rc::Cpu& c, uint32_t window);
uint32_t drawing_context(rc::Cpu& c, uint32_t window);
uint32_t icon(rc::Cpu& c, uint32_t module, uint32_t name);

// The proof that a cycle of the original's code, a round of a loop that
// redraws, writes no memory but its calls' arguments and return addresses,
// leaves esp where it found it and carries nothing from one round to the next
// in the registers or the flags (docs/ARCHITECTURE.md, "Repeated rounds
// waited out"): the recompiler proves each round that overrides.toml declares
// and writes its token, `civ3::rounds::Proven::<function>_<wait>`, which
// nothing else can make. It carries the address of the cycle's first block. A
// type of its own, so that neither wait takes the other's token.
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
// while it animates. It must be pure: it reads guest memory and nothing else.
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
// the rounds real time would drop. It returns nothing, so that hand-written
// code cannot learn why it woke; it does nothing the guest sees (no guest
// memory, no clock query, no message dispatched). CIV3R_WAITS=spin makes it
// return at once in real time, the original's rounds.
uint64_t begin_round_loop();
void frame_wait(rc::Cpu& c, Round round, uint64_t invocation, Still still);
} // namespace platform::window
