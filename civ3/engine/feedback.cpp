// The optional force-feedback wrappers (docs/re/engine-audio.md).
#include "civ3/override.h"
#include "platform/feedback.h"

CIV3_CDECL(feedback_initialize) {
	if (rc::rd32(c.mem, civ3::globals::feedback_project)) return 0;
	const uint32_t device = platform::feedback::create_device(c, A(0), A(1));
	rc::wr32(c.mem, civ3::globals::feedback_device, device);
	// The platform has no IFC device. Project construction, file parsing
	// and effect creation are unreachable behind this capability result.
	return 0;
}
CIV3_CDECL(feedback_shutdown) { (void)c; return 0; }
CIV3_CDECL(play_named_sound) { (void)c; return 0; }
CIV3_CDECL(feedback_stop) { (void)c; return 0; }
CIV3_CDECL(feedback_available) { return rc::rd32(c.mem, civ3::globals::feedback_project) != 0; }
CIV3_CDECL(sounds_on) { return rc::rd32(c.mem, civ3::globals::feedback_project) != 0; }
