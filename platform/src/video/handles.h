// The objects of one kind that the game keeps by number (surfaces, fonts, line
// pens), in a 32-bit field of its own structures.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace platform::video {

// Numbers count up from `first` and are never given again, so a number kept
// after its object went finds nothing.
template <class T> class Handles {
public:
	explicit Handles(uint32_t first) : next_(first) {}

	uint32_t add(std::unique_ptr<T> object) {
		std::lock_guard lk(lock_);
		const uint32_t h = next_++;
		objects_.emplace(h, std::move(object));
		return h;
	}
	T* find(uint32_t h) const {
		std::lock_guard lk(lock_);
		const auto it = objects_.find(h);
		return it == objects_.end() ? nullptr : it->second.get();
	}
	bool remove(uint32_t h) {
		std::lock_guard lk(lock_);
		return objects_.erase(h) != 0;
	}

private:
	mutable std::mutex lock_;
	std::unordered_map<uint32_t, std::unique_ptr<T>> objects_;
	uint32_t next_;
};

} // namespace platform::video
