// The optional force-feedback wrappers.
#include "civ3/engine/native/feedback.h"
#include "civ3/guest/override.h"
#include "platform/feedback.h"

namespace civ3::engine {
namespace {
CIV3_GLOBAL(feedback_project, feedback_project, uint32_t);
CIV3_GLOBAL(feedback_device, feedback_device, uint32_t);
} // namespace

uint32_t feedback_initialize(rc::Cpu& c, uint32_t instance, uint32_t window) {
	if (feedback_project(c)) return 0;
	const uint32_t device = platform::feedback::create_device(c, instance, window);
	feedback_device(c) = device;
	// The platform has no IFC device. Project construction, file parsing
	// and effect creation are unreachable behind this capability result.
	return 0;
}
void feedback_shutdown(rc::Cpu&) {}
uint32_t feedback_play(rc::Cpu&, gaddr<const char>) { return 0; }
uint32_t feedback_stop(rc::Cpu&, gaddr<const char>) { return 0; }
uint32_t feedback_available(rc::Cpu& c) { return feedback_project(c) != 0; }
uint32_t feedback_on(rc::Cpu& c) { return feedback_project(c) != 0; }

} // namespace civ3::engine

CIV3_ADAPTER(feedback_initialize, civ3::engine::feedback_initialize);
CIV3_ADAPTER(feedback_shutdown, civ3::engine::feedback_shutdown);
CIV3_ADAPTER(feedback_play, civ3::engine::feedback_play);
CIV3_ADAPTER(feedback_stop, civ3::engine::feedback_stop);
CIV3_NATIVE(cdecl, civ3::engine::feedback_available, feedback_available);
CIV3_ADAPTER(feedback_available, civ3::engine::feedback_available);
CIV3_ADAPTER(feedback_on, civ3::engine::feedback_on);
