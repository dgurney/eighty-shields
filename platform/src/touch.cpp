#include "platform/touch.h"

#include "platform/gesture.h"

#ifdef SDL_PLATFORM_IOS
#include "haptic_ios.h"
#endif

namespace platform::touch {

namespace {

using gesture::Action;
using gesture::Button;

SDL_Window* g_window = nullptr; // the last touch's
SDL_MouseID g_which = SDL_TOUCH_MOUSEID; // the mouse the last touch makes (mouse_id)
gesture::Recognizer g_gesture;
std::vector<Action> g_actions;

// A touch screen, the pen's tip, or a device SDL doesn't know: scripted input
// (hle's autotest), which comes as a touch screen's would. A touch pad's
// fingers and SDL's touches made of the mouse are left alone.
bool direct(SDL_TouchID id) {
	if (id == SDL_MOUSE_TOUCHID) return false;
	const SDL_TouchDeviceType t = SDL_GetTouchDeviceType(id);
	return t == SDL_TOUCH_DEVICE_DIRECT || t == SDL_TOUCH_DEVICE_INVALID;
}

// The mouse a touch device makes: SDL's touch mouse for a real one, so that
// what reads it (the overlay's Dear ImGui) knows a finger from a mouse, and the
// device's own id for scripted input, so that it stays recognisably the
// script's (hle's autotest::kScriptDevice).
SDL_MouseID mouse_id(SDL_TouchID id) {
	return SDL_GetTouchDeviceType(id) == SDL_TOUCH_DEVICE_INVALID ? static_cast<SDL_MouseID>(id) : SDL_TOUCH_MOUSEID;
}

SDL_Event mouse(const Action& a) {
	SDL_Event e{};
	const SDL_WindowID win = g_window ? SDL_GetWindowID(g_window) : 0;
	if (a.kind == Action::move) {
		e.type = SDL_EVENT_MOUSE_MOTION;
		e.motion.windowID = win;
		e.motion.which = g_which;
		e.motion.x = a.x;
		e.motion.y = a.y;
	} else {
		e.type = a.kind == Action::down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		e.button.windowID = win;
		e.button.which = g_which;
		e.button.button = a.button == Button::right ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
		e.button.down = a.kind == Action::down;
		e.button.clicks = 1;
		e.button.x = a.x;
		e.button.y = a.y;
	}
	return e;
}

void flush(std::vector<SDL_Event>& out) {
	for (const Action& a : g_actions) {
		if (a.kind != Action::feedback) out.push_back(mouse(a));
#ifdef SDL_PLATFORM_IOS
		else haptic::long_press();
#endif
	}
	g_actions.clear();
}

} // namespace

bool is_input(const SDL_Event& ev) {
	switch (ev.type) {
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED: return true;
	default: return false;
	}
}

void handle(const SDL_Event& ev, uint64_t now_us, std::vector<SDL_Event>& out) {
	const SDL_TouchFingerEvent& f = ev.tfinger;
	if (!is_input(ev) || !direct(f.touchID)) return;
	if (SDL_Window* win = SDL_GetWindowFromID(f.windowID)) g_window = win;
	g_which = mouse_id(f.touchID);
	int w = 0, h = 0;
	if (!g_window || !SDL_GetWindowSize(g_window, &w, &h)) return;
	const float x = f.x * static_cast<float>(w), y = f.y * static_cast<float>(h);
	// The pen's one contact has an id of its own beside the fingers'.
	const bool pen = f.touchID == SDL_PEN_TOUCHID;
	const uint64_t id = pen ? ~0ull : f.fingerID;
	// A long press that came due before this event fires first.
	g_gesture.tick(now_us, g_actions);
	switch (f.type) {
	case SDL_EVENT_FINGER_DOWN: g_gesture.down(id, x, y, now_us, pen, g_actions); break;
	case SDL_EVENT_FINGER_MOTION: g_gesture.move(id, x, y, g_actions); break;
	case SDL_EVENT_FINGER_UP: g_gesture.up(id, x, y, now_us, g_actions); break;
	case SDL_EVENT_FINGER_CANCELED: g_gesture.lost(id, g_actions); break;
	default: break;
	}
	flush(out);
}

void tick(uint64_t now_us, std::vector<SDL_Event>& out) {
	g_gesture.tick(now_us, g_actions);
	flush(out);
}

uint64_t deadline_us() { return g_gesture.deadline(); }

void cancel(std::vector<SDL_Event>& out) {
	g_gesture.cancel(g_actions);
	flush(out);
}

} // namespace platform::touch
