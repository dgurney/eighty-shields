// Scripted input and screenshots for automated testing (CIV3R_SCRIPT).
#pragma once

#include <cstdint>
#include <string>

namespace hle::autotest {

void init(); // parses CIV3R_SCRIPT; exits with an error if it is malformed
void tick(); // runs due script steps; main thread
uint64_t next_due_ms(); // time of the next script step, UINT64_MAX if none
bool save_screenshot(const std::string& path);

} // namespace hle::autotest
