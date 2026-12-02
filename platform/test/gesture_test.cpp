// Standalone checks of the touch gestures (platform/window/src/gesture.rs): what each
// sequence of contacts sends as mouse input. Run with `ctest --test-dir build`.

#include "platform/gesture.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace platform::gesture;

static int g_fail = 0;
#define CHECK(cond, ...)                                     \
	do {                                                     \
		if (!(cond)) {                                       \
			++g_fail;                                        \
			std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			std::printf(__VA_ARGS__);                        \
			std::printf("\n");                               \
		}                                                    \
	} while (0)

// "m L 10 20" etc., one per action, so that a failure shows what came out.
static std::string str(const std::vector<Action>& v) {
	std::string s;
	for (const Action& a : v) {
		static const char* kinds[] = {"m", "d", "u", "f"};
		char buf[64];
		std::snprintf(buf, sizeof buf, "%s%s %s %g %g", s.empty() ? "" : "; ", kinds[a.kind],
		              a.button == Button::left ? "L" : "R", a.x, a.y);
		s += buf;
	}
	return s;
}

#define EXPECT(out, want)                                                                          \
	do {                                                                                           \
		const std::string got_ = str(out);                                                         \
		CHECK(got_ == (want), "got \"%s\", want \"%s\"", got_.c_str(), std::string(want).c_str()); \
		(out).clear();                                                                             \
	} while (0)

constexpr uint64_t ms = 1000;
constexpr bool kFinger = false, kPen = true;

int main() {
	std::vector<Action> out;

	{ // A tap: nothing until it lifts, then a click where it touched.
		Recognizer r;
		r.down(1, 100, 100, 0, kFinger, out);
		r.move(1, 104, 103, out);
		EXPECT(out, "");
		CHECK(r.deadline() == 500 * ms, "deadline %llu", static_cast<unsigned long long>(r.deadline()));
		r.up(1, 104, 103, 100 * ms, out);
		EXPECT(out, "m L 100 100; d L 100 100; u L 100 100");
		CHECK(r.deadline() == UINT64_MAX, "no deadline after a tap");
	}
	{ // A drag starts where it touched, and the button comes up where it lifts.
		Recognizer r;
		r.down(1, 100, 100, 0, kFinger, out);
		r.move(1, 115, 100, out);
		EXPECT(out, "m L 100 100; d L 100 100; m L 115 100");
		r.tick(2000 * ms, out); // no long press once it has moved
		r.move(1, 200, 150, out);
		r.up(1, 200, 150, 50 * ms, out);
		EXPECT(out, "m L 200 150; u L 200 150");
	}
	{ // A long press: a right click when it fires; the rest of the touch does nothing.
		Recognizer r;
		r.down(1, 50, 60, 0, kFinger, out);
		r.tick(499 * ms, out);
		EXPECT(out, "");
		r.tick(500 * ms, out);
		EXPECT(out, "f R 50 60; m R 50 60; d R 50 60; u R 50 60");
		CHECK(r.deadline() == UINT64_MAX, "no deadline once fired");
		r.move(1, 90, 61, out);
		r.up(1, 90, 61, 700 * ms, out);
		EXPECT(out, "");
	}
	{ // A second finger takes the first one's place; the first then does nothing.
		Recognizer r;
		r.down(1, 100, 100, 0, kFinger, out);
		r.down(2, 300, 300, 400 * ms, kFinger, out);
		r.tick(600 * ms, out); // the first one's long press is gone with it
		r.move(1, 150, 100, out);
		r.up(1, 150, 100, 650 * ms, out);
		EXPECT(out, "");
		r.up(2, 300, 300, 700 * ms, out);
		EXPECT(out, "m L 300 300; d L 300 300; u L 300 300");
	}
	{ // Even a drag gives way to a new contact, its button coming up first.
		Recognizer r;
		r.down(1, 100, 100, 0, kFinger, out);
		r.move(1, 130, 100, out);
		out.clear();
		r.down(2, 300, 300, 20 * ms, kFinger, out);
		EXPECT(out, "u L 130 100");
		r.up(2, 300, 300, 40 * ms, out);
		EXPECT(out, "m L 300 300; d L 300 300; u L 300 300");
	}
	{ // The hand resting on the screen: the pen takes over from it, and a finger
	  // that comes while the pen is down is ignored.
		Recognizer r;
		r.down(1, 600, 600, 0, kFinger, out);
		r.down(9, 100, 100, 300 * ms, kPen, out);
		r.down(2, 620, 640, 350 * ms, kFinger, out);
		r.tick(800 * ms, out); // the pen's long press
		EXPECT(out, "f R 100 100; m R 100 100; d R 100 100; u R 100 100");
		r.up(1, 600, 600, 750 * ms, out);
		r.up(2, 620, 640, 750 * ms, out);
		r.up(9, 100, 100, 850 * ms, out);
		EXPECT(out, "");
		r.down(9, 200, 200, 900 * ms, kPen, out);
		r.up(9, 200, 200, 950 * ms, out);
		EXPECT(out, "m L 200 200; d L 200 200; u L 200 200");
		r.down(1, 500, 500, 1000 * ms, kFinger, out); // the pen is up: a finger works again
		r.up(1, 500, 500, 1050 * ms, out);
		EXPECT(out, "m L 500 500; d L 500 500; u L 500 500");
	}
	{ // A second tap close to the first lands on it, so the game sees a double click.
		Recognizer r;
		r.down(1, 100, 100, 0, kFinger, out);
		r.up(1, 100, 100, 80 * ms, out);
		out.clear();
		r.down(2, 109, 106, 200 * ms, kFinger, out);
		r.up(2, 109, 106, 260 * ms, out);
		EXPECT(out, "m L 100 100; d L 100 100; u L 100 100");
		r.down(3, 109, 106, 2000 * ms, kFinger, out); // too late to be a double click
		r.up(3, 109, 106, 2050 * ms, out);
		EXPECT(out, "m L 109 106; d L 109 106; u L 109 106");
	}
	{ // Cancelling releases a held button and forgets the contact.
		Recognizer r;
		r.down(1, 10, 10, 0, kFinger, out);
		r.move(1, 40, 10, out);
		out.clear();
		r.cancel(out);
		EXPECT(out, "u L 40 10");
		r.up(1, 40, 10, 20 * ms, out);
		EXPECT(out, "");
		r.down(2, 10, 10, 0, kFinger, out);
		r.cancel(out);
		EXPECT(out, "");
		CHECK(r.deadline() == UINT64_MAX, "no deadline after cancel");
		r.down(9, 10, 10, 0, kPen, out);
		r.lost(1, out); // a palm taken back: the pen goes on
		CHECK(r.deadline() == 500 * ms, "the pen's long press stands");
		r.lost(9, out);
		CHECK(r.deadline() == UINT64_MAX, "no deadline once the pen is lost");
	}

	if (g_fail) {
		std::printf("%d failure(s)\n", g_fail);
		return 1;
	}
	std::printf("gesture: all passed\n");
	return 0;
}
