// Owned temporary values for rule cases and host callers of game functions.
#pragma once

#include "civ3/guest/view.h"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace civ3 {

template <class T> class Scratch {
public:
	explicit Scratch(T initial = {}) : storage_(initial) {}
	Scratch(const Scratch&) = delete;
	Scratch& operator=(const Scratch&) = delete;
	T& value() const { return storage_; }
	T get() const { return storage_; }
	operator T() const { return get(); }
	void set(T v) const { storage_ = v; }
	Scratch& operator=(T v) { set(v); return *this; }
	T* ptr() const { return detail::Backing::pointer_to<T*>(&storage_); }

private:
	mutable T storage_;
};

// A few screen layouts exceed the Windows thread stack limit.
template <class V> class ScratchView {
public:
	ScratchView() : object_(new V()) {}
	V* view() const { return object_.get(); }
	operator V*() const { return view(); }
	V* operator->() const { return view(); }
	V* ptr() const { return view(); }

private:
	// The game's classes have no virtual destructors: the object is ended as
	// its own class, where its destructor does anything.
	struct Destroy {
		void operator()(V* v) const {
			if constexpr (!std::is_trivially_destructible_v<V>) v->~V();
			::operator delete(v);
		}
	};
	std::unique_ptr<V, Destroy> object_;
};

class ScratchString {
public:
	// std::copy rather than string_view::copy: GCC's -Wrestrict checks the
	// latter's memcpy against the length whose + 1 wraps to 0, and warns.
	explicit ScratchString(std::string_view text) : buffer_(text.size() + 1) { std::copy(text.begin(), text.end(), buffer_.begin()); }
	explicit ScratchString(uint32_t capacity) : buffer_(capacity ? capacity : 1u) {}
	const char* ptr() const { return detail::Backing::pointer_to<const char*>(buffer_.data()); }
	char* mut_ptr() const { return detail::Backing::pointer_to<char*>(buffer_.data()); }
	std::string_view str() const { return buffer_.data(); }

private:
	mutable std::vector<char> buffer_;
};

} // namespace civ3
