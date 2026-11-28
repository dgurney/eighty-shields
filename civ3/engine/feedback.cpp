// The optional force-feedback wrappers.
#include "civ3/engine/startup.h"
#include "civ3/guest/override.h"

namespace civ3::engine {
namespace {
CIV3_GLOBAL(feedback_project, feedback_project, uint32_t);
CIV3_GLOBAL(feedback_device, feedback_device, uint32_t);
} // namespace

// The original asks Immersion's IFC library for a device of the window's;
// the remaster has none, so the device stays null, and the project's
// construction, its file's parsing and its effects' creation are never
// reached.
uint32_t feedback_initialize(uint32_t, uint32_t) {
	if (feedback_project()) return 0;
	feedback_device() = 0;
	return 0;
}
void feedback_shutdown() {}
uint32_t feedback_play(gaddr<const char>) { return 0; }
uint32_t feedback_stop(gaddr<const char>) { return 0; }
uint32_t feedback_available() { return feedback_project() != 0; }
uint32_t feedback_on() { return feedback_project() != 0; }

} // namespace civ3::engine

