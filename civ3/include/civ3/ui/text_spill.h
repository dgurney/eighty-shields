// The original's strcpy run on past a field: what does not fit written, byte by
// byte, into the named fields that follow it in the original's layout.
#pragma once

#include "civ3/guest/view.h"
#include "civ3/text.h"
#include "platform/log.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace civ3::ui {

class TextSpill {
public:
	// The text and its NUL, the bytes the original's copy writes.
	explicit TextSpill(std::string_view text) : text_(text.substr(0, text.find('\0'))) {}

	template <size_t N> TextSpill& into(FixedString<N>& field) { return into(field.data(), N); }
	// A number's bytes as the text reaches them, the rest of it kept.
	template <class T> TextSpill& into(Field<T> field) {
		T value = field.get();
		char bytes[sizeof(T)];
		std::memcpy(bytes, &value, sizeof(T));
		into(bytes, sizeof(T));
		std::memcpy(&value, bytes, sizeof(T));
		field = value;
		return *this;
	}
	// Padding that nothing reads: its bytes passed over, not written.
	TextSpill& skip(size_t n) {
		for (size_t k = 0; k < n && !done(); ++k) ++written_;
		return *this;
	}
	bool done() const { return written_ > text_.size(); }
	// Past the last field named, where the original's bytes land in memory
	// with nothing determinate to reproduce: the game ends there.
	void end(const char* where) const {
		if (!done()) platform::fatal("%zu bytes of text past %s", text_.size() + 1 - written_, where);
	}

private:
	TextSpill& into(char* at, size_t n) {
		for (size_t k = 0; k < n && !done(); ++k, ++written_) at[k] = written_ < text_.size() ? text_[written_] : 0;
		return *this;
	}

	std::string_view text_;
	size_t written_ = 0;
};

} // namespace civ3::ui
