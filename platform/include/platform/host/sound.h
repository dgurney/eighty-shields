#pragma once

namespace platform::host::snd {

// In deterministic mode the message pump drives the audio clock.
void advance_virtual_time();

} // namespace platform::host::snd
