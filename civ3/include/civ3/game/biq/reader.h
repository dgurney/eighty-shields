// What the scenario's record readers share:
// a record is its length and that many bytes, of which the reader reads a
// field only while what is left of the length holds it, and seeks past the
// rest at the end. The originals read each field with
// `fread(field, 1, size, f)` and subtract what fread returns, so a file that
// ends early leaves the rest of the length to the seek.
//
// The readers keep what is left in the record or in a local; a group of
// fields stops at the first that does not fit, as the original's checks
// jump past the rest of the group.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/global.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"

#include <initializer_list>
#include <utility>

namespace civ3::biq {

class RecordReader {
public:
	RecordReader(CrtFile* file, uint32_t* left = {})
		: f_(file), left_at_(left) {}

	uint32_t left() const { return left_at_ ? (*left_at_) : left_; }

	void read_length(uint32_t* at) {
		crt::fread(at, 4, 1, f_);
		if (!left_at_) left_ = (*at);
	}
	void read_length() { read_length(left_at_ ? left_at_ : &left_); }

	bool field(void* at, uint32_t size) {
		if (left() < size) return false;
		read(at, size);
		return true;
	}

	template <class F> bool field(F&& f) {
		if constexpr (requires { f.ptr(); }) return field(f.ptr(), sizeof(std::remove_cvref_t<F>));
		else return field(&f, sizeof(f));
	}
	template <size_t N> bool field(FixedString<N>& f) { return field(f.ptr(), N); }

	void read(void* at, uint32_t size) {
		const uint32_t n = crt::fread(at, 1, size, f_);
		set_left(left() - n);
	}

	bool group(std::initializer_list<std::pair<void*, uint32_t>> fields) {
		for (const auto& [at, size] : fields)
			if (!field(at, size)) return false;
		return true;
	}

	template <class... F> bool fields(F&&... f) { return (field(f) && ...); }

	uint32_t finish() { return crt::fseek(f_, left(), seek_cur); }

private:
	static constexpr uint32_t seek_cur = 1;

	void set_left(uint32_t v) {
		if (left_at_) (*left_at_) = v;
		else left_ = v;
	}

	CrtFile* f_;
	uint32_t* left_at_;
	uint32_t left_ = 0;
};

} // namespace civ3::biq
