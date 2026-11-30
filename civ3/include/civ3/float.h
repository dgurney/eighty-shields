// A float or a double as the game keeps it in memory.
#pragma once

#include <type_traits>

namespace civ3 {

// ARM's default NaN has the opposite sign to the x87 indefinite, so a NaN's
// sign is turned over between memory and arithmetic: a record then holds the
// bits that the original's x87 code would store.
template <class T> constexpr T float_value(T value) {
#if defined(__aarch64__) || defined(_M_ARM64)
	if (value != value) return -value;
#endif
	return value;
}

// A field of type float or double (MSVC's long double is a double). It is
// unwritten until set, as the original's constructors leave their fields.
template <class T> struct Float {
	static_assert(std::is_same_v<T, float> || std::is_same_v<T, double>);

	Float() = default;
	constexpr Float(T value) : stored(float_value(value)) {}
	constexpr operator T() const { return float_value(stored); }
	constexpr Float& operator=(T value) {
		stored = float_value(value);
		return *this;
	}

	T stored;
};

} // namespace civ3
