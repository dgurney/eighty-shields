// A byte buffer, including unaligned file fields and overlapping game copies.
#pragma once

#include "civ3/guest/frame.h"
#include "civ3/guest/view.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>

namespace civ3 {

struct Bytes {
	template <class V> Bytes(const rc::Cpu&, gaddr<V> p) : Bytes(detail::Backing::pointer(p)) {}
	Bytes(const rc::Cpu&, std::nullptr_t) : Bytes(nullptr) {}
	template <class V> explicit Bytes(const Ptr<V>& p) : Bytes(detail::Backing::pointer(p.get())) {}

	explicit operator bool() const { return storage != nullptr; }
	Bytes operator+(uint32_t n) const {
		if (!n) return *this;
		if (!storage) platform::fatal("offset into a null byte buffer");
		return Bytes(storage + static_cast<int32_t>(n));
	}
	Bytes operator-(uint32_t n) const { return *this + (0u - n); }
	uint32_t operator-(Bytes other) const { return static_cast<uint32_t>(storage - other.storage); }
	friend bool operator==(Bytes a, Bytes b) { return a.storage == b.storage; }
	friend auto operator<=>(Bytes a, Bytes b) { return a.storage <=> b.storage; }
	template <class V = void> gaddr<V> ptr() const { return detail::Backing::pointer_to<gaddr<V>>(storage); }

	template <class T> auto at(uint32_t off) const {
		return detail::place_storage<T>(storage + static_cast<int32_t>(off));
	}
	std::string_view str() const { return reinterpret_cast<const char*>(storage); }
	void copy(const void* src, size_t n) const {
		if (n) std::memmove(storage, src, n);
	}
	void copy(Bytes src, size_t n) const { copy(src.storage, n); }
	void swap(Bytes other, uint32_t size) const {
		if (size && storage != other.storage) std::swap_ranges(storage, storage + size, other.storage);
	}
	void fill(int byte, size_t n) const {
		if (n) std::memset(storage, byte, n);
	}
	void strcpy(const char* s) const { copy(s, std::strlen(s) + 1); }
	void strcpy(Bytes src) const { copy(src, src.str().size() + 1); }
	void strcat(const char* s) const { (*this + static_cast<uint32_t>(str().size())).strcpy(s); }
	void strcat(Bytes src) const { (*this + static_cast<uint32_t>(str().size())).strcpy(src); }

	// The file writers copy whole dwords before trailing bytes. When the
	// destination overlaps a later source word, it sees the preceding write.
	void copy_dwords_forward(rc::Cpu&, Bytes src, uint32_t count) const {
		const size_t bytes = size_t{count} * sizeof(uint32_t);
		if (disjoint(src, bytes) || storage <= src.storage) {
			copy(src, bytes);
			return;
		}
		for (size_t i = 0; i < bytes; i += sizeof(uint32_t))
			detail::Backing::write(storage + i, detail::Backing::read<uint32_t>(src.storage + i));
	}
	void copy_forward(rc::Cpu& c, Bytes src, uint32_t n) const {
		copy_dwords_forward(c, src, n / 4);
		for (uint32_t i = n - n % 4; i < n; ++i) storage[i] = src.storage[i];
	}

	uint8_t* contiguous_data() const { return storage; }
	const void* host() const { return storage; }
	bool fits(uint64_t size) const { return size <= UINTPTR_MAX - reinterpret_cast<uintptr_t>(storage); }
	bool disjoint(Bytes other, uint64_t size) const {
		const uintptr_t a = reinterpret_cast<uintptr_t>(storage), b = reinterpret_cast<uintptr_t>(other.storage);
		return (a < b ? b - a : a - b) >= size;
	}

	template <class T>
	Bytes repeat(rc::Cpu&, uint32_t value, uint32_t count) const {
		uint8_t* next = storage;
		for (uint32_t i = 0; i < count; ++i, next += sizeof(T)) detail::Backing::write(next, static_cast<T>(value));
		return Bytes(next);
	}

private:
	friend struct detail::Backing;
	explicit Bytes(void* p) : storage(static_cast<uint8_t*>(p)) {}
	uint8_t* storage;
};

// The bytes of a structure or field in place (a view or a proxy), as a cast
// of its pointer to char*.
template <class X> Bytes bytes_of(const X& x) {
	return detail::Backing::at_storage<Bytes>(detail::Backing::pointer(x));
}

// What a guest pointer points to, as *p: a view, a scalar's Local or another
// layout type's proxy, read-only or not as the code uses it.
template <class T> auto deref(const rc::Cpu&, gaddr<T> p) {
	return detail::place_storage<std::remove_const_t<T>>(detail::Backing::pointer(p));
}

// A dynamically sized array at p. Its owning record or algorithm has the count.
template <class T> auto elements(const rc::Cpu&, gaddr<T> p) {
	using E = std::remove_const_t<T>;
	using P = std::conditional_t<detail::has_layout<E>, E, proxy_t<E>>;
	return detail::Backing::at_storage<Array<P, 0>>(detail::Backing::pointer(p));
}

} // namespace civ3
