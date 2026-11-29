// Owned temporary values for rule cases and host callers of game functions.
#pragma once

#include "civ3/guest/bytes.h"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace civ3 {

template <class T> class Scratch {
public:
	explicit Scratch(T initial = {}) : storage_(initial) {}
	Scratch(const Scratch&) = delete;
	Scratch& operator=(const Scratch&) = delete;
	proxy_t<T> value() const { return detail::Backing::at_storage<proxy_t<T>>(&storage_); }
	T get() const { return storage_; }
	operator T() const { return get(); }
	void set(T v) const { storage_ = v; }
	Scratch& operator=(T v) { set(v); return *this; }
	gaddr<T> ptr() const { return detail::Backing::pointer_to<gaddr<T>>(&storage_); }

private:
	mutable T storage_;
};

// A few screen layouts exceed the Windows thread stack limit.
template <class V> class ScratchView {
public:
	ScratchView() : object_(std::make_unique<typename V::Layout>()) {}
	V view() const { return detail::Backing::at_storage<V>(object_.get()); }
	operator V() const { return view(); }
	V operator->() const { return view(); }
	gaddr<V> ptr() const { return view().ptr(); }

private:
	std::unique_ptr<typename V::Layout> object_;
};

class ScratchString {
public:
	// std::copy rather than string_view::copy: GCC's -Wrestrict checks the
	// latter's memcpy against the length whose + 1 wraps to 0, and warns.
	explicit ScratchString(std::string_view text) : buffer_(text.size() + 1) { std::copy(text.begin(), text.end(), buffer_.begin()); }
	explicit ScratchString(uint32_t capacity) : buffer_(capacity ? capacity : 1u) {}
	gaddr<const char> ptr() const { return detail::Backing::pointer_to<gaddr<const char>>(buffer_.data()); }
	gaddr<char> mut_ptr() const { return detail::Backing::pointer_to<gaddr<char>>(buffer_.data()); }
	std::string_view str() const { return buffer_.data(); }

private:
	mutable std::vector<char> buffer_;
};

} // namespace civ3
