#include "platform/feedback.h"
namespace platform::feedback {

// The platform exposes no IFC force-feedback device, as a system without
// an Immersion driver does. Both entry points share this capability query.
uint32_t create_device(rc::Cpu&, uint32_t, uint32_t) { return 0; }

} // namespace platform::feedback
