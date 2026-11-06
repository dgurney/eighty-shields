// The optional platform capability is absent, like IFC's device factory.
#include "platform/feedback.h"

namespace platform::feedback {
uint32_t create_device(rc::Cpu&, uint32_t, uint32_t) { return 0; }
} // namespace platform::feedback
