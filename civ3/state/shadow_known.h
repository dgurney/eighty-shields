// The shadow check's known differences (civ3/state/shadow_known.cpp): bytes
// in which a hand-written function may leave memory otherwise than its
// original, each with the evidence that allows it.
#pragma once

#include <cstdint>
#include <span>

namespace civ3::shadow {

// The register whose value at the call's entry an entry's bytes are from,
// or none for an address.
enum class Reg : uint8_t { eax, ecx, edx, ebx, esp, ebp, esi, edi, none };

// An entry's bytes are `size` from `offset` past the register's value at the
// call's entry, or, with a `vtable`, from `offset` into any object whose
// first dword holds that vtable when the call returns (the field of a
// class, in objects the call may make).
struct Known {
	const char* function;
	Reg base;
	int32_t offset;
	uint32_t size;
	const char* reason;
	uint32_t vtable = 0;
};

std::span<const Known> known();

// Whether the byte at `a` of `mem` is of a field that a by-class entry of
// `function` allows.
bool known_field(const char* function, uint32_t a, const uint8_t* mem);

// A hand-written function whose original cannot run on what the hand-written
// functions leave: they keep, by design, another representation of some
// state (the platform's under them, issue #146), which no other code reads
// or writes in the original's form. `all` leaves it out and says so; naming
// it is refused.
struct Apart {
	const char* function;
	const char* reason;
};

std::span<const Apart> apart();

// A dword below a call's entry esp that its original reads though nothing
// set it, where the rewrite takes what one path of the game leaves there (a
// departure, docs/re/departures.md): the original's run starts with that
// value there, the register's at the entry or else `value`, as the tester's
// worlds give it, so that both runs take the same reading.
struct FrameSet {
	const char* function;
	int32_t offset; // from the entry esp
	Reg from;       // none for `value`
	uint32_t value;
	const char* reason;
};

std::span<const FrameSet> frame_sets();

// A place where a dword may hold, in both runs, a pointer into the frames
// of the call and its callees, which are gone once it returns, and
// differ where the two run at other depths: a global's bytes (`at` to
// `at + size`), a field `at` bytes into an object whose vtable is `vtable`,
// or the storage of the MSVC std::vector whose header is at `at`.
struct FramePlace {
	enum class Kind : uint8_t { global, field, vector };
	Kind kind;
	uint32_t vtable;
	uint32_t at, size;
	const char* reason;
};

// The place a dword at `a` is in, or null.
const FramePlace* frame_place_of(uint32_t a, const uint8_t* mem);

} // namespace civ3::shadow
