// Raw data (file contents, pixels, packets): bytes with no structure the
// code names, read and written a value at a time.
#pragma once

#include "civ3/guest/view.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>

namespace civ3 {

template <class V> uint8_t* raw_bytes(gaddr<V> p) requires(!std::is_const_v<V>) { return detail::Backing::pointer(p); }
template <class V> const uint8_t* raw_bytes(gaddr<V> p) requires std::is_const_v<V> { return detail::Backing::pointer(p); }
template <class V> uint8_t* raw_bytes(V* p) requires(!std::is_const_v<V>) { return reinterpret_cast<uint8_t*>(p); }
template <class V> const uint8_t* raw_bytes(V* p) requires std::is_const_v<V> { return reinterpret_cast<const uint8_t*>(p); }
template <class V> auto raw_span(gaddr<V> p, size_t n) { return std::span(raw_bytes(p), n); }

// A value at any byte, as the original's unaligned reads and writes.
template <class T> T load(const uint8_t* p) {
	static_assert(std::is_trivially_copyable_v<T>);
	T value;
	std::memcpy(&value, p, sizeof(T));
	return value;
}
template <class T> void store(uint8_t* p, const T& value) {
	static_assert(std::is_trivially_copyable_v<T>);
	std::memcpy(p, &value, sizeof(T));
}

// The file writers copy whole dwords before trailing bytes. When the
// destination overlaps a later source word, it sees the preceding write.
inline void copy_dwords_forward(uint8_t* dst, const uint8_t* src, uint32_t count) {
	const size_t bytes = size_t{count} * sizeof(uint32_t);
	if (!bytes) return;
	const uintptr_t a = reinterpret_cast<uintptr_t>(dst), b = reinterpret_cast<uintptr_t>(src);
	if ((a < b ? b - a : a - b) >= bytes || dst <= src) {
		std::memmove(dst, src, bytes);
		return;
	}
	for (size_t i = 0; i < bytes; i += sizeof(uint32_t)) store(dst + i, load<uint32_t>(src + i));
}
inline void copy_forward(uint8_t* dst, const uint8_t* src, uint32_t n) {
	copy_dwords_forward(dst, src, n / 4);
	for (uint32_t i = n - n % 4; i < n; ++i) dst[i] = src[i];
}

} // namespace civ3
