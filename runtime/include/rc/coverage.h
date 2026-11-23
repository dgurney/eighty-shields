// Coverage (docs/ARCHITECTURE.md, "Testing aids"): a build option
// (CIV3_COVERAGE) that counts the calls of each function of the recompiled
// modules, recompiled and hand-written alike, and writes the counts at exit
// to the file CIV3R_COVERAGE names.
//
// The recompiler (`recomp --coverage`) gives each module an array of
// counters, one per entry of its function table, and each recompiled
// function adds to its own on entry. A hand-written function's wrapper
// (civ3/include/civ3/guest/override.h) finds its counter by its host function in
// the table the first time it runs. Without the option nothing is counted
// and nothing is registered.
#pragma once

#include "rc/guest.h"

#include <atomic>
#include <cstdint>
#include <vector>

namespace rc::coverage {

// Guest threads call functions at the same time.
inline void hit(uint64_t& n) { std::atomic_ref<uint64_t>(n).fetch_add(1, std::memory_order_relaxed); }

// A module's counters and its functions' names, indexed like
// desc->functions; the recompiler defines one per module.
struct Module {
	Module(const ModuleDesc* desc, uint64_t* counts, const char* const* names);
};

// The counter of the function whose host code is `fn`; it exits if no module
// has it.
uint64_t& counter(HostFn fn);

// Every function's count so far, of every module with counters (none without
// the option), in the modules' order and their function tables'.
struct Count {
	const char* module;
	uint32_t addr;
	const char* name;
	uint64_t calls;
};
void snapshot(std::vector<Count>& out);

// Called as a module is registered (rc::register_module): the first one
// with counters has them written at exit.
void attach(const ModuleDesc* desc);

} // namespace rc::coverage
