// Temporary storage for callers outside a guest stack frame (#460): out
// parameters (gaddr<int32_t>), transient structures (TripleList, FindData),
// and C strings (gaddr<const char>) passed to native game functions.
//
// In the guest build, each object allocates zeroed bytes from the game's
// heap (operator_new / operator_delete) and frees them on destruction, so
// callers need neither raw guest offsets nor Frame depths. On the native
// branch (#443), the same types hold ordinary C++ objects directly.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

#include <cstdint>
#include <string_view>
#include <type_traits>

namespace civ3 {

// Execution context passed to typed views, global accessors, and civ3::direct.
// Kept inside civ3/include/civ3/guest/ so callers outside the guest backing
// (including civ3/test/rules/harness.h) never name rc::Cpu directly.
using Context = rc::Cpu;

// A temporary scalar (or fixed-size array of scalars) in game memory,
// exposing a typed Field/Array proxy and a gaddr<T> pointer.
template <class T> class Scratch {
	static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>,
	              "Scratch<T> holds a scalar; use ScratchView<V> for a view");

public:
	explicit Scratch(rc::Cpu& c, T initial = T{})
	    : cpu_(&c), addr_(direct<crt::operator_new>(c, static_cast<uint32_t>(sizeof(T))).addr) {
		Bytes(c, addr_).fill(0, sizeof(T));
		value() = initial;
	}
	~Scratch() {
		if (addr_) direct<crt::operator_delete>(*cpu_, gaddr<void>(addr_));
	}
	Scratch(const Scratch&) = delete;
	Scratch& operator=(const Scratch&) = delete;

	Field<T> value() const { return Field<T>(cpu_->mem, addr_); }
	T get() const { return value().get(); }
	operator T() const { return get(); }
	void set(T v) const { value().set(v); }
	Scratch& operator=(T v) {
		set(v);
		return *this;
	}
	gaddr<T> ptr() const { return gaddr<T>(addr_); }

private:
	rc::Cpu* cpu_;
	uint32_t addr_;
};

// A temporary structure of view V (whose Layout must be complete) in game
// memory, zero-initialised on construction and freed on destruction.
template <class V> class ScratchView {
	static_assert(requires { typename V::Layout; }, "ScratchView<V> requires a view type");

public:
	explicit ScratchView(rc::Cpu& c)
	    : cpu_(&c), addr_(direct<crt::operator_new>(c, static_cast<uint32_t>(sizeof(typename V::Layout))).addr) {
		Bytes(c, addr_).fill(0, sizeof(typename V::Layout));
	}
	~ScratchView() {
		if (addr_) direct<crt::operator_delete>(*cpu_, gaddr<void>(addr_));
	}
	ScratchView(const ScratchView&) = delete;
	ScratchView& operator=(const ScratchView&) = delete;

	V view() const { return V(*cpu_, addr_); }
	operator V() const { return view(); }
	V operator->() const { return view(); }
	gaddr<V> ptr() const { return gaddr<V>(addr_); }

private:
	rc::Cpu* cpu_;
	uint32_t addr_;
};

// A temporary NUL-terminated string in game memory.
class ScratchString {
public:
	ScratchString(rc::Cpu& c, std::string_view text)
	    : cpu_(&c),
	      addr_(direct<crt::operator_new>(c, static_cast<uint32_t>(text.size() + 1)).addr) {
		const Bytes buf(c, addr_);
		if (!text.empty()) buf.copy(text.data(), text.size());
		buf.at<uint8_t>(static_cast<uint32_t>(text.size())) = 0;
	}
	ScratchString(rc::Cpu& c, uint32_t capacity)
	    : cpu_(&c), addr_(direct<crt::operator_new>(c, capacity ? capacity : 1u).addr) {
		Bytes(c, addr_).fill(0, capacity ? capacity : 1u);
	}
	~ScratchString() {
		if (addr_) direct<crt::operator_delete>(*cpu_, gaddr<void>(addr_));
	}
	ScratchString(const ScratchString&) = delete;
	ScratchString& operator=(const ScratchString&) = delete;

	gaddr<const char> ptr() const { return gaddr<const char>(addr_); }
	gaddr<char> mut_ptr() const { return gaddr<char>(addr_); }
	std::string_view str() const { return Bytes(*cpu_, addr_).str(); }

private:
	rc::Cpu* cpu_;
	uint32_t addr_;
};

} // namespace civ3
