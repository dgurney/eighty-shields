// Scripted and interactive input, screenshots and waits for automated testing
// (CIV3R_SCRIPT, CIV3R_CONTROL).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace platform::host::autotest {

// The modal and pump functions on the current thread, for the controller's
// idle report. Source identities are stable across host builds.
struct WaitSite {
	explicit WaitSite(uint32_t id) : function(id), caller(current) { current = this; }
	~WaitSite() { current = caller; }
	WaitSite(const WaitSite&) = delete;
	WaitSite& operator=(const WaitSite&) = delete;
	uint32_t function;
	const WaitSite* caller;
	inline static thread_local const WaitSite* current = nullptr;
};

void init(); // parses CIV3R_SCRIPT, opens CIV3R_CONTROL; exits with an error if either fails
// Queues ';'-separated steps after those already queued, as CIV3R_SCRIPT's are;
// exits with an error naming `where` if one is malformed. The rule runner's
// cases queue the input a modal loop they start waits for.
void load_script(const std::string& text, const std::string& where);
// Drops the steps not yet done, and the one running; whether there were any.
// The rule runner calls it after each case, which fails where its input was
// not all taken.
bool discard_steps();
// The main thread spent `us` in a modelled cost (gdi32's window blits), which
// is not work: it does not count towards the gaps between looks for input.
void charged(uint64_t us);
// The state hash by value (civ3/state/value_hash.cpp), which `hash` logs
// beside the memory's: with `dump`, it writes each value's path and value
// there; it counts the pointers it could only hash as not null.
using ValueHash = uint64_t (*)(std::FILE* dump, uint64_t& elsewhere);
void set_value_hash(ValueHash fn);
ValueHash value_hash(); // null until registered
// The C runtime's rand state of the calling thread (civ3/crt/rand.cpp),
// which the state hash and the debug overlay read; null until registered.
using RandState = uint32_t (*)();
void set_rand_state(RandState fn);
RandState rand_state();

} // namespace platform::host::autotest
