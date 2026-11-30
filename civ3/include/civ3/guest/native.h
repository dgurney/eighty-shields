// An aggregate the original passes by value.
#pragma once

#include <cstring>

namespace civ3 {

// Keep the callee's private copy when the original passes an aggregate by value.
template <class V> struct by_value {
	explicit by_value(const V* source) { std::memcpy(static_cast<void*>(&in), source, sizeof(V)); }
	by_value(const by_value& other) : by_value(&other.in) {}
	V in;
};

} // namespace civ3
