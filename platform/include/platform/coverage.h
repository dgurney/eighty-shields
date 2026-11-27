#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace platform::coverage {

struct Count {
	const char* module;
	uint32_t addr;
	const char* name;
	uint64_t calls;
};

struct Counter {
	Counter(const char* module, uint32_t address, const char* name);
	Count entry;
	std::atomic<uint64_t> calls{0};
	Counter* next;
};

void snapshot(std::vector<Count>& out);
void write_log();

} // namespace platform::coverage
