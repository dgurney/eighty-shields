// Transfers named fields at their offsets in the save format. DataIO reads
// the shared prefix of two blocks, which can end inside a scalar.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/word.h"

#include <algorithm>
#include <cstring>

#if defined(__clang__)
#if __has_feature(memory_sanitizer)
#include <sanitizer/msan_interface.h>
#endif
#endif

namespace civ3 {

class SavedFields {
public:
	SavedFields(uint8_t* payload, uint32_t size, bool writing) : payload_(payload), size_(size), writing_(writing) {
		if (writing_) std::memset(payload_, 0, size_);
	}

	template <class T> void scalar(uint32_t offset, Field<T> field) const {
		if (offset >= size_) return;
		const uint32_t count = std::min<uint32_t>(sizeof(T), size_ - offset);
		if (writing_) {
			const T value = field.get();
			std::memcpy(payload_ + offset, &value, count);
		} else {
			T value{};
			if (count < sizeof(T)) value = field.get();
			std::memcpy(&value, payload_ + offset, count);
			field.set(value);
		}
	}

	// An original address or handle kept for compatibility in the file.
	void saved_word(uint32_t offset, uint32_t value) const {
		if (writing_ && offset < size_) std::memcpy(payload_ + offset, &value, std::min<uint32_t>(4, size_ - offset));
	}

	// A word which belongs only to the file, such as a timer vtable from
	// the release which wrote a saved game.
	void file_word(uint32_t offset, uint32_t& value) const {
		if (offset >= size_) return;
		if (writing_) saved_word(offset, value);
		else std::memcpy(&value, payload_ + offset, std::min<uint32_t>(4, size_ - offset));
	}

	// A mixed-kind slot whose value in this record is a packed tile.
	void word(uint32_t offset, WordField field) const {
		if (offset >= size_) return;
		uint32_t value = field.get().integer();
		if (writing_) saved_word(offset, value);
		else {
			std::memcpy(&value, payload_ + offset, std::min<uint32_t>(4, size_ - offset));
			field.set(value);
		}
	}

private:
	uint8_t* payload_;
	uint32_t size_;
	bool writing_;
};

template <class V>
uint32_t write_saved_record(DataIO io, const V& object, const SavedRange<V>& range, uint8_t* record) {
	io.set_block(object, range);
	store(record, RecordHeader{io.fourcc().get(), static_cast<int32_t>(range.size())});
	uint8_t* const payload = record + DataIO::header;
	std::memset(payload, 0, range.size());
	detail::visit_saved_fields(object, range.first, range.first + range.size(), payload,
		[](const uint8_t* field, uint8_t* output, uint32_t n) { std::memmove(output, field, n); });
#if defined(__clang__)
#if __has_feature(memory_sanitizer)
	// Saved records include fixed arrays and fields left unset by the game;
	// platform::heap zero-fills them deterministically while keeping the live object poisoned for MSan.
	__msan_unpoison(payload, range.size());
#endif
#endif
	return DataIO::header + range.size();
}

template <class V>
uint32_t read_saved_record(DataIO io, const V& object, const SavedRange<V>& range, const uint8_t* record) {
	io.set_block(object, range);
	const auto recorded = engine::dataio_payload_size(io, record);
	if (!recorded) return 0;
	copy_saved(object, range, record + DataIO::header, std::min(*recorded, range.size()));
	return DataIO::header + *recorded;
}
} // namespace civ3
