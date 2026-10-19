// Scripted and interactive input, screenshots and waits for automated testing
// (CIV3R_SCRIPT, CIV3R_CONTROL).
#pragma once

#include <cstdint>
#include <string>

namespace rc {
struct Cpu;
}

namespace hle::autotest {

void init(); // parses CIV3R_SCRIPT, opens CIV3R_CONTROL; exits with an error if either fails
void tick(); // runs due steps; main thread. Blocks for the controller's next step in deterministic mode.
uint64_t next_due_us(); // when the running or next step may be done, UINT64_MAX if none
// The main thread looked for input and found none (`c` at the call): it
// blocks in WaitMessage until wait_end, or polled with PeekMessage.
void wait_begin(const rc::Cpu& c);
void wait_end();
void polled(const rc::Cpu& c);
// The main thread spent `us` in a modelled cost (gdi32's window blits), which
// is not work: it does not count towards the gaps between looks for input.
void charged(uint64_t us);
bool save_screenshot(const std::string& path);

} // namespace hle::autotest
