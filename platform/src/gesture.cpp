#include "platform/gesture.h"

#include <cmath>

namespace platform::gesture {

namespace {

bool within(float x0, float y0, float x, float y, float r) { return std::hypot(x - x0, y - y0) <= r; }

} // namespace

void Recognizer::tap(float x, float y, uint64_t now, std::vector<Action>& out) {
	// The HLE takes a double click only within 2 pixels of the first
	// (user32.cpp), which two taps of a finger rarely are.
	if (have_tap_ && now - tap_t_ <= p_.double_tap_us && within(tap_x_, tap_y_, x, y, p_.double_tap_slop)) {
		x = tap_x_;
		y = tap_y_;
	}
	out.push_back({Action::move, Button::left, x, y});
	out.push_back({Action::down, Button::left, x, y});
	out.push_back({Action::up, Button::left, x, y});
	have_tap_ = true;
	tap_t_ = now;
	tap_x_ = x;
	tap_y_ = y;
}

void Recognizer::down(uint64_t id, float x, float y, uint64_t now, bool pen, std::vector<Action>& out) {
	if (state_ != State::idle && id == id_) return;
	if (state_ != State::idle && pen_ && !pen) return; // the hand holding the pen
	// Even a drag gives way, so that no contact whose lift was lost keeps the
	// others from the mouse.
	if (state_ == State::drag) out.push_back({Action::up, Button::left, x_, y_});
	state_ = State::pending;
	id_ = id;
	pen_ = pen;
	t0_ = now;
	x0_ = x_ = x;
	y0_ = y_ = y;
}

void Recognizer::move(uint64_t id, float x, float y, std::vector<Action>& out) {
	if (state_ == State::idle || id != id_) return;
	if (state_ == State::pending) {
		if (within(x0_, y0_, x, y, p_.slop)) return;
		// The drag starts where the contact came down, as a mouse's would.
		out.push_back({Action::move, Button::left, x0_, y0_});
		out.push_back({Action::down, Button::left, x0_, y0_});
		state_ = State::drag;
	}
	if (state_ == State::drag) out.push_back({Action::move, Button::left, x, y});
	x_ = x;
	y_ = y;
}

void Recognizer::up(uint64_t id, float x, float y, uint64_t now, std::vector<Action>& out) {
	if (state_ == State::idle || id != id_) return;
	if (state_ == State::pending) {
		tap(x0_, y0_, now, out);
	} else if (state_ == State::drag) {
		if (x != x_ || y != y_) out.push_back({Action::move, Button::left, x, y});
		out.push_back({Action::up, Button::left, x, y});
	}
	state_ = State::idle;
}

void Recognizer::cancel(std::vector<Action>& out) {
	if (state_ == State::drag) out.push_back({Action::up, Button::left, x_, y_});
	state_ = State::idle;
}

void Recognizer::tick(uint64_t now, std::vector<Action>& out) {
	if (now < deadline()) return;
	out.push_back({Action::feedback, Button::right, x0_, y0_});
	out.push_back({Action::move, Button::right, x0_, y0_});
	out.push_back({Action::down, Button::right, x0_, y0_});
	out.push_back({Action::up, Button::right, x0_, y0_});
	state_ = State::done;
}

} // namespace platform::gesture
