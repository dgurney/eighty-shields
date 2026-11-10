// The shadow check's known differences (civ3/state/shadow_known.cpp): bytes
// in which a hand-written function may leave memory otherwise than its
// original, each with the evidence that allows it.
#pragma once

#include <cstdint>
#include <span>

namespace civ3::shadow {

// The register whose value at the call's entry an entry's bytes are from.
enum class Reg : uint8_t { eax, ecx, edx, ebx, esp, ebp, esi, edi };

struct Known {
	const char* function;
	Reg base;
	int32_t offset;
	uint32_t size;
	const char* reason;
};

std::span<const Known> known();

// A hand-written function whose original cannot run on what the hand-written
// functions leave: they keep, by design, another representation of some
// state (the platform's under them, issue #146), which nothing that is still
// recompiled reads or writes. `all` leaves it out and says so; naming it is
// refused.
struct Apart {
	const char* function;
	const char* reason;
};

std::span<const Apart> apart();

} // namespace civ3::shadow
