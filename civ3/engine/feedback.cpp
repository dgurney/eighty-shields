// The optional force-feedback wrappers.
#include "civ3/engine/native/feedback.h"
#include "civ3/guest/override.h"
#include "platform/feedback.h"

namespace civ3::engine {
namespace {
CIV3_GLOBAL(feedback_project, feedback_project, uint32_t);
CIV3_GLOBAL(feedback_device, feedback_device, uint32_t);
} // namespace

uint32_t feedback_initialize(uint32_t instance, uint32_t window) {
	if (feedback_project()) return 0;
	const uint32_t device = platform::feedback::create_device(instance, window);
	feedback_device() = device;
	// The platform has no IFC device. Project construction, file parsing
	// and effect creation are unreachable behind this capability result.
	return 0;
}
void feedback_shutdown() {}
uint32_t feedback_play(gaddr<const char>) { return 0; }
uint32_t feedback_stop(gaddr<const char>) { return 0; }
uint32_t feedback_available() { return feedback_project() != 0; }
uint32_t feedback_on() { return feedback_project() != 0; }

} // namespace civ3::engine

