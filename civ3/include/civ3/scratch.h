// Owned temporary values for rule cases and host callers of game functions.
#pragma once

#include "civ3/classes.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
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
	T* ptr() const { return &storage_; }

private:
	mutable T storage_;
};

// An object on the heap, as a few screen layouts exceed the Windows thread
// stack limit: constructed with `args` in zero-filled storage, as the game's
// heap gives its objects, and ended by its destructor.
template <class V> class ScratchObject {
public:
	template <class... A> explicit ScratchObject(A&&... args) : object_(make(std::forward<A>(args)...)) {}
	V* get() const { return object_.get(); }
	operator V*() const { return get(); }
	V* operator->() const { return get(); }
	V* ptr() const { return get(); }
	// The object ended before the holder's scope ends.
	void end() { object_.reset(); }

private:
	template <class... A> static V* make(A&&... args) {
		void* const bytes = ::operator new(sizeof(V));
		std::memset(bytes, 0, sizeof(V));
		return new (bytes) V(std::forward<A>(args)...);
	}
	struct Destroy {
		void operator()(V* v) const {
			v->~V();
			::operator delete(static_cast<void*>(v));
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
	const char* ptr() const { return buffer_.data(); }
	char* mut_ptr() const { return buffer_.data(); }
	std::string_view str() const { return buffer_.data(); }

private:
	mutable std::vector<char> buffer_;
};

} // namespace civ3
