// Opt-in CPU attribution for deterministic headless replay. Script intervals are
// inclusive; nested hash/presentation/audio spans account their exclusive CPU.
#pragma once

#include <cstdint>

namespace platform::host::profile {
enum class Phase { Startup, Wait, Input, MemoryHash, ValueHash, ScreenHash, Present, Audio, Count };
uint64_t stamp();
void interval(Phase phase, uint64_t start);
void write();

class Span {
	Phase phase_;
	uint64_t start_;
	uint64_t children_;
	Span* parent_;
	static thread_local Span* current_;
public:
	explicit Span(Phase phase);
	~Span();
	Span(const Span&) = delete;
	Span& operator=(const Span&) = delete;
};
}
