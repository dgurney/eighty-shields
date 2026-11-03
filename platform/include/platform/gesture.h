// Touch contacts turned into the mouse a Windows game expects (platform/touch.h
// feeds it). No SDL here: positions are window coordinates (points), times
// microseconds of the caller's clock, so that tests can drive it and a
// scripted session's gestures come out the same in deterministic mode.
//
// One contact makes the mouse at a time, a finger or the pen's tip. Its down is
// held back until the gesture is known, so that a right click never starts as
// a left one: lifting it sends the down and the up together, moving it past
// the slop starts a left drag at the point it touched (a unit's go-to path),
// and holding it still past the long press clicks the right button there at
// once (the game opens its menus on the up, which would otherwise wait for the
// contact to lift); the rest of that touch does nothing.
//
// A contact that comes down while another is down takes its place (a drag's
// button comes up first), so that a hand resting on the screen doesn't keep the
// pen from clicking, and no contact whose lift was lost keeps the others from
// the mouse. The pen comes first: a finger that comes while the pen is down is
// the hand holding it, and is ignored.
#pragma once

#include <cstdint>
#include <vector>

namespace platform::gesture {

enum class Button : uint8_t { left, right };

struct Action {
	enum Kind : uint8_t { move, down, up, feedback } kind; // feedback: a long press fired
	Button button = Button::left;
	float x = 0, y = 0;
};

struct Params {
	float slop = 10;                 // points a still contact may wander
	uint64_t long_press_us = 500000; // a still contact this long is a right click
	uint64_t double_tap_us = 500000; // the HLE's double-click time (hle/src/user32.cpp)
	float double_tap_slop = 24;      // a second tap this near lands on the first
};

class Recognizer {
public:
	explicit Recognizer(Params p = {}) : p_(p) {}

	void down(uint64_t id, float x, float y, uint64_t now, bool pen, std::vector<Action>& out);
	void move(uint64_t id, float x, float y, std::vector<Action>& out);
	void up(uint64_t id, float x, float y, uint64_t now, std::vector<Action>& out);
	// A contact the system took back (a palm it rejected): if it is the one
	// making the mouse, as cancel.
	void lost(uint64_t id, std::vector<Action>& out) {
		if (state_ != State::idle && id == id_) cancel(out);
	}
	// Focus gone: a held button is released where it was, and the contact is
	// forgotten.
	void cancel(std::vector<Action>& out);
	// Fires the long press when its time has come; call it while no events arrive.
	void tick(uint64_t now, std::vector<Action>& out);
	// When tick next has something to do (UINT64_MAX: nothing).
	uint64_t deadline() const { return state_ == State::pending ? t0_ + p_.long_press_us : UINT64_MAX; }

private:
	// pending: the contact is down and still; drag: its button is down;
	// done: its long press fired, and it lifts for nothing.
	enum class State : uint8_t { idle, pending, drag, done };

	void tap(float x, float y, uint64_t now, std::vector<Action>& out);

	Params p_;
	State state_ = State::idle;
	uint64_t id_ = 0, t0_ = 0;
	bool pen_ = false;
	float x0_ = 0, y0_ = 0; // where it came down
	float x_ = 0, y_ = 0;   // where it was last
	bool have_tap_ = false;
	uint64_t tap_t_ = 0;
	float tap_x_ = 0, tap_y_ = 0;
};

} // namespace platform::gesture
