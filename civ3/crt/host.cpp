#include "civ3/crt/host.h"
#include "civ3/guest/override.h"
#include "platform/lifetime.h"

void civ3::crt::exit(uint32_t status) { platform::lifetime::exit(status); }
