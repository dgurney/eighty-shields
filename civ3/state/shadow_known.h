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

} // namespace civ3::shadow
