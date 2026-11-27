// The images' strings and constants in source (#449, decision 2 of #440):
// a string, a float or double constant or a constant table of
// Civ3Conquests.exe or jgl.dll, written as a C++ literal, which hand-written
// code reads instead of the image's bytes. In override.h's form,
//
//   CIV3_STRING(str_fatal_error, "FATAL ERROR");
//   CIV3_LITERAL(days_per_year, float, 365.25f);
//   JGL_LITERAL(system_colours_first, Rgbquad[10], {{0, 0, 0, 0}, ...});
//
// defines `name`, a Literal of [globals]'s `name` (civ3/overrides.toml,
// jgl/overrides.toml): get() is its value, and ptr() the place where guest
// code finds it, to pass on as the original passes the address. A literal
// that one file uses is defined there, in an anonymous namespace; one that
// several use, in a header, once.
//
// While the guest backing exists, ptr() is the image's own copy, the
// address the original passes: the tester's call log and stored pointers,
// which compare guest addresses, see what they saw before, and the
// tester's states hold the image's bytes there (tools/tester/README.md,
// "Reachable states"). `Civ3Remaster --check-literals` (ctest's
// source_literals) compares every literal with the mapped images byte for
// byte, so a transcription error fails before it reaches a game. On the
// native build (#443) ptr() points at the literal itself, and the check and
// the address go.
//
// A literal's value is its bytes in the image, so its type has no padding,
// whose bytes would decide nothing: an integer, a float, a double, a struct
// of them without gaps, or an array of those (char[N] for a string, which
// takes its NUL, so a short transcription fails too). Text that is not
// ASCII is written as escapes ("\xe9"), as the image's bytes are the code
// page's.
#pragma once

#include "civ3/guest/view.h"

#include <bit>
#include <cstdint>
#include <type_traits>

namespace civ3 {

namespace detail {

// One literal of the registry that the check walks: the guest address of its
// copy in the image, and the bytes it holds in source.
struct LiteralRecord {
	const char* name;
	uint32_t addr;
	const void* bytes;
	uint32_t size;
	const LiteralRecord* next;
};
// The registry's head: constant-initialized, so that literals registered in
// any order of the static initializers find it.
inline constinit const LiteralRecord* literals = nullptr;

// Every declaration of the same symbol observes a single object. Some
// names identify a member of another global (for example, the scenario map).
template <uint32_t Id> inline constinit void* global_location = nullptr;
template <uint32_t Id, class T> inline T variable{};

struct GlobalRecord {
	uint32_t identity;
	void** location;
	void* storage;
	size_t size;
	void (*initialize)(void*);
	void* (*member)();
	uint32_t owner;
	const GlobalRecord* next;
};
inline constinit const GlobalRecord* globals = nullptr;

struct GlobalDefinition {
	GlobalRecord record;
	GlobalDefinition(uint32_t id, void** location, void* storage, size_t size,
	                 void (*initialize)(void*) = nullptr, void* (*member)() = nullptr, uint32_t owner = 0)
		: record{id, location, storage, size, initialize, member, owner, globals} { globals = &record; }
	GlobalDefinition(const GlobalDefinition&) = delete;
};

template <uint32_t Id, class T> void* global_data() {
	return global_location<Id> ? global_location<Id> : &variable<Id, T>;
}

inline void bind_globals() {
	// Declarations include partial views of some screens. Allocate the
	// complete object and bind every name before evaluating pointer initializers.
	std::unordered_map<uint32_t, size_t> extents;
	for (auto* r = globals; r; r = r->next) {
		auto& extent = extents[r->identity];
		if (r->size > extent) {
			*r->location = r->storage;
			extent = r->size;
		}
	}
	std::unordered_map<uint32_t, const GlobalRecord*> members;
	for (auto* r = globals; r; r = r->next) if (r->member) members.emplace(r->identity, r);
	const auto bind_member = [&](auto& bind, uint32_t id) -> void {
		const auto it = members.find(id);
		if (it == members.end()) return;
		const GlobalRecord* record = it->second;
		members.erase(it);
		bind(bind, record->owner);
		*record->location = record->member();
	};
	while (!members.empty()) bind_member(bind_member, members.begin()->first);
	for (auto* r = globals; r; r = r->next) if (r->initialize) r->initialize(*r->location);
}

template <class T> inline constexpr bool exact_bytes =
	std::is_floating_point_v<std::remove_all_extents_t<T>> || std::has_unique_object_representations_v<T>;

} // namespace detail

template <class T, bool InitialValue = false> class Literal {
	static_assert(std::endian::native == std::endian::little, "the image's bytes are little-endian");
	static_assert(std::is_trivially_copyable_v<T>, "a literal is plain data");
	static_assert(InitialValue || detail::exact_bytes<T>, "a literal has no padding, whose bytes would decide nothing");

public:
	// What a literal pointer of the guest points at: an array's elements, as
	// a C array decays.
	using Element = std::conditional_t<std::is_array_v<T>, std::remove_extent_t<T>, T>;
	// The value, a struct so that a braced list or a string literal
	// initializes an array as an aggregate's member.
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
	// Where the guest finds it: the image's copy, which holds the same bytes.
	gaddr<const Element> ptr() const { return detail::Backing::pointer_to<gaddr<const Element>>(&value_.v); }

private:
	Value value_;
	detail::LiteralRecord record_{};
};

// Registers the image's initial words while exposing the slots the game loads.
// For example, 0x0049cb8d loads the labels_file pointer, which the
// art-labels:advisors tester fixture can populate with a different path.
template <uint32_t Id, class T> class ImageStringSlots {
public:
	ImageStringSlots(const char* name, const typename Literal<T>::Value& initial)
		: initial_(name, Id, initial), definition_(Id, &detail::global_location<Id>,
			&detail::variable<Id, T>, sizeof(T)) {
		std::memcpy(&detail::variable<Id, T>, &initial.v, sizeof(T));
	}
	proxy_t<T> operator()(const rc::Cpu&) const {
		return detail::Backing::at_storage<proxy_t<T>>(detail::global_data<Id, T>());
	}

private:
	Literal<T> initial_;
	detail::GlobalDefinition definition_;
};

// Calls f(name, addr, bytes, size) for each literal of the program: what the
// check compares with the images.
template <class F> void for_each_literal(F&& f) {
	for (const detail::LiteralRecord* r = detail::literals; r; r = r->next) f(r->name, r->addr, r->bytes, r->size);
}

} // namespace civ3

// A literal of [globals]'s `name` in `ns`'s names, of type T (override.h's
// CIV3_LITERAL and jgl_override.h's JGL_LITERAL).
#define CIV3_LITERAL_IN(ns, name, T, ...) \
	inline const ::civ3::Literal<T> name { #name, ::ns::globals::name, {__VA_ARGS__} }

// String pointer slots of Civ3Conquests.exe, using the same registry as the
// target strings. Read each slot from the active image through operator().
#define CIV3_IMAGE_SLOTS(name, T, ...) \
	inline const ::civ3::ImageStringSlots<::civ3::globals::name, T> name { #name, {__VA_ARGS__} }
