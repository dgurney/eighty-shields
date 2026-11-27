// Original Civ3Conquests.exe/jgl.dll literals and global storage registration.
// Literals have no padding; non-ASCII text uses code-page byte escapes.
#pragma once

#include "civ3/guest/view.h"

#include <bit>
#include <cstdint>
#include <type_traits>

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
	gaddr<const Element> ptr() const { return detail::Backing::pointer_to<gaddr<const Element>>(&value_.v); }

private:
	Value value_;
	detail::LiteralRecord record_{};
};

// Mutable string pointer slot initialized with its original target literal.
template <uint32_t Id, class T> class ImageStringSlots {
public:
	ImageStringSlots(const char* name, const typename Literal<T>::Value& initial)
		: initial_(name, Id, initial), definition_(Id, &detail::global_location<Id>,
			&detail::variable<Id, T>, sizeof(T)) {
		std::memcpy(&detail::variable<Id, T>, &initial.v, sizeof(T));
	}
	proxy_t<T> operator()() const {
		return detail::Backing::at_storage<proxy_t<T>>(detail::global_data<Id, T>());
	}

private:
	Literal<T> initial_;
	detail::GlobalDefinition definition_;
};

template <class F> void for_each_literal(F&& f) {
	for (const detail::LiteralRecord* r = detail::literals; r; r = r->next) f(r->name, r->addr, r->bytes, r->size);
}

} // namespace civ3

#define CIV3_LITERAL_IN(ns, name, T, ...) \
	inline const ::civ3::Literal<T> name { #name, ::ns::globals::name, {__VA_ARGS__} }

#define CIV3_IMAGE_SLOTS(name, T, ...) \
	inline const ::civ3::ImageStringSlots<::civ3::globals::name, T> name { #name, {__VA_ARGS__} }
