// A callee-saved register that a readable function of the C runtime sets to
// what the original holds in it, for the callees that save it in their
// frames (docs/ARCHITECTURE.md, "What a hand-written function keeps"): their
// frames hold the original's ebx, esi, edi and ebp where later code reads
// them, and the tester compares those of the callees that keep their whole
// frames. The register gets the caller's value back at the end of the scope,
// as the original's pop gives it back.
#pragma once

#include <cstdint>

namespace civ3 {

class Held {
public:
	Held(uint32_t& reg, uint32_t v) : reg_(reg), saved_(reg) { reg = v; }
	~Held() { reg_ = saved_; }
	Held(const Held&) = delete;
	Held& operator=(const Held&) = delete;

private:
	uint32_t& reg_;
	const uint32_t saved_;
};

} // namespace civ3
