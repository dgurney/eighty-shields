// Original Civ3Conquests.exe/jgl.dll literals and global storage registration.
// Literals have no padding; non-ASCII text uses code-page byte escapes.
#pragma once

#include "civ3/classes.h"

#include <bit>
#include <cstdint>
#include <type_traits>
#include <unordered_set>

namespace civ3 {

namespace detail {

struct LiteralRecord {
	const char* name;
	uint32_t addr;
	const void* bytes;
	uint32_t size;
	const LiteralRecord* next;
};
// Constant-initialized head so static initializers can register in any order.
inline constinit const LiteralRecord* literals = nullptr;

// An object C++ never constructs or destroys: the start-up constructs the
// original's objects where the original does, and its exit destroys them.
// Its bytes are zero until then.
template <class T> union Unconstructed {
	T value;
	constexpr Unconstructed() {}
	~Unconstructed() {}
};

template <uint32_t Id, class T> inline Unconstructed<T> variable;

struct GlobalRecord {
	uint32_t identity;
	void* storage;
	size_t size;
	void (*initialize)(void*);
	// A part's owner is placement-constructed after static registration.
	void* (*part_address)();
	const GlobalRecord* next;
};
inline constinit const GlobalRecord* globals = nullptr;

struct GlobalDefinition {
	GlobalRecord record;
	GlobalDefinition(uint32_t id, void* storage, size_t size, void (*initialize)(void*) = nullptr)
		: record{id, storage, size, initialize, nullptr, globals} { globals = &record; }
	GlobalDefinition(uint32_t id, void* (*part_address)(), size_t size)
		: record{id, nullptr, size, nullptr, part_address, globals} { globals = &record; }
	GlobalDefinition(const GlobalDefinition&) = delete;
};

// Each original global has one declaration; a part at its owner's start
// shares the owner's address. Initial values are set once every
// global is registered, as a pointer initial value may name another.
inline void bind_globals() {
	std::unordered_set<uint32_t> seen;
	for (auto* r = globals; r; r = r->next)
		if (!r->part_address && !seen.insert(r->identity).second) platform::fatal("a global is declared twice: %#x", r->identity);
	for (auto* r = globals; r; r = r->next) if (r->initialize) r->initialize(r->storage);
}

template <class T> inline constexpr bool exact_bytes =
	std::is_floating_point_v<std::remove_all_extents_t<T>> || std::has_unique_object_representations_v<T>;

} // namespace detail

template <class T, bool InitialValue = false> class Literal {
	static_assert(std::endian::native == std::endian::little, "the image's bytes are little-endian");
	static_assert(std::is_trivially_copyable_v<T>, "a literal is plain data");
	static_assert(InitialValue || detail::exact_bytes<T>, "a literal has no padding, whose bytes would decide nothing");

public:
	using Element = std::conditional_t<std::is_array_v<T>, std::remove_extent_t<T>, T>;
	// Wrapper struct so braced lists and string literals initialize array members.
	struct Value {
		T v;
	};

	Literal(const char* name, uint32_t addr, const Value& value) : value_(value) {
		record_ = {name, addr, &value_.v, sizeof(T), detail::literals};
		detail::literals = &record_;
	}
	Literal(const Literal&) = delete;
	Literal& operator=(const Literal&) = delete;

	const T& get() const { return value_.v; }
	operator const T&() const { return get(); }
	const Element* ptr() const { return reinterpret_cast<const Element*>(&value_.v); }

private:
	Value value_;
	detail::LiteralRecord record_{};
};

} // namespace civ3

#define CIV3_LITERAL_IN(ns, name, T, ...) \
	inline const ::civ3::Literal<T> name { #name, ::ns::globals::name, {__VA_ARGS__} }

