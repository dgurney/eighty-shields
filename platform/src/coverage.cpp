#include "platform/coverage.h"
#include "platform/log.h"
#include "image_identity.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace platform::coverage {
namespace {
Counter* counters;
}

Counter::Counter(const char* module, uint32_t address, const char* name)
	: entry{module, address, name, 0}, next(counters) {
	counters = this;
}

void snapshot(std::vector<Count>& out) {
	out.clear();
	for (auto* counter = counters; counter; counter = counter->next) {
		Count row = counter->entry;
		row.calls = counter->calls.load(std::memory_order_relaxed);
		out.push_back(row);
	}
	std::sort(out.begin(), out.end(), [](const Count& a, const Count& b) { return a.addr < b.addr; });
}

void write_log() {
	const char* path = std::getenv("CIV3R_COVERAGE");
	if (!path) return;
	FILE* file = std::fopen(path, "w");
	if (!file) {
		PLATFORM_ERROR("coverage: cannot write %s", path);
		return;
	}
	std::vector<Count> rows;
	snapshot(rows);
	// recomp report joins source identities to the original module's metadata.
	for (const char* module : {"Civ3Conquests.exe", "jgl.dll"}) {
		const auto matches = [module](const Count& r) { return std::string_view(r.module) == module; };
		const auto size = std::count_if(rows.begin(), rows.end(), matches);
		std::fprintf(file, "module\t%s\t%s\t%zu\n", module,
		             module[0] == 'j' ? image_identity::jgl : image_identity::conquests, static_cast<size_t>(size));
	}
	for (const Count& row : rows)
		if (row.calls)
			std::fprintf(file, "function\t%s\t%08x\t%llu\t%s\n", row.module, row.addr,
			             static_cast<unsigned long long>(row.calls), row.name);
	std::fclose(file);
}
} // namespace platform::coverage
