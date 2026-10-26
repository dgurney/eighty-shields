// The coverage build's counters and their log (rc/coverage.h).

#include "rc/coverage.h"

#include "rc/runtime.h"

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace rc::coverage {

namespace {

struct Counted {
	const ModuleDesc* desc;
	uint64_t* counts;
	const char* const* names;
};

// Filled while static objects are constructed, before main runs, so it
// is a function's static rather than one that may be constructed after it.
std::vector<Counted>& modules() {
	static std::vector<Counted> list;
	return list;
}

void write_log() {
	const char* path = std::getenv("CIV3R_COVERAGE");
	if (!path) {
		RC_WARN("coverage: CIV3R_COVERAGE names no file for the counts");
		return;
	}
	FILE* f = std::fopen(path, "w");
	if (!f) {
		RC_ERROR("coverage: cannot write %s", path);
		return;
	}
	std::fprintf(f, "# module: file md5 functions\n");
	for (const Counted& m : modules())
		std::fprintf(f, "module\t%s\t%s\t%u\n", m.desc->name, m.desc->md5, m.desc->function_count);
	std::fprintf(f, "# function: file address calls name (only those called)\n");
	for (const Counted& m : modules())
		for (uint32_t i = 0; i < m.desc->function_count; ++i)
			if (const uint64_t n = std::atomic_ref<uint64_t>(m.counts[i]).load(std::memory_order_relaxed))
				std::fprintf(f, "function\t%s\t%08x\t%llu\t%s\n", m.desc->name, m.desc->functions[i].addr,
				             static_cast<unsigned long long>(n), m.names[i]);
	std::fclose(f);
}

} // namespace

Module::Module(const ModuleDesc* desc, uint64_t* counts, const char* const* names) {
	modules().push_back({desc, counts, names});
}

void attach(const ModuleDesc* desc) {
	static std::once_flag once;
	for (const Counted& m : modules())
		if (m.desc == desc) std::call_once(once, [] { at_process_exit(write_log); });
}

void snapshot(std::vector<Count>& out) {
	out.clear();
	for (const Counted& m : modules())
		for (uint32_t i = 0; i < m.desc->function_count; ++i)
			out.push_back({m.desc->name, m.desc->functions[i].addr, m.names[i],
			               std::atomic_ref<uint64_t>(m.counts[i]).load(std::memory_order_relaxed)});
}

uint64_t& counter(HostFn fn) {
	for (const Counted& m : modules())
		for (uint32_t i = 0; i < m.desc->function_count; ++i)
			if (m.desc->functions[i].fn == fn) return m.counts[i];
	fatal("coverage: a hand-written function is in no module's function table");
}

} // namespace rc::coverage
