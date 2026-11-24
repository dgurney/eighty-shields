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
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

#include <initializer_list>
#include <utility>

namespace civ3::biq {

class RecordReader {
public:
	// The length is kept at `left` in guest memory, or with `left` 0 in the
	// reader; calls are made `depth` bytes below the reader's entry esp,
	// below the locals that it reads into.
	RecordReader(rc::Cpu& c, uint32_t f, uint32_t left = 0, uint32_t depth = 0)
		: RecordReader(c, gaddr<CrtFile>(f), gaddr<uint32_t>(left), depth) {}

	RecordReader(rc::Cpu& c, gaddr<CrtFile> file, gaddr<uint32_t> left = {}, uint32_t depth = 0)
		: c_(c), depth_(depth), f_(file), left_at_(left) {}

	uint32_t left() const { return left_at_.addr ? deref(c_, left_at_).get() : left_; }

	// The record's length, `fread(&length, 4, 1, f)`, into `at`: where the
	// reader keeps it, or a local of the original's in guest memory.
	void read_length(uint32_t at) {
		direct_at<crt::fread>(c_, depth_, at, 4, 1, f_);
		if (!left_at_.addr) left_ = deref(c_, gaddr<uint32_t>(at));
	}
	// The same into the record's field that keeps it.
	void read_length() { read_length(left_at_.addr); }

	// One field of `size` bytes at `at`, if what is left holds it.
	bool field(uint32_t at, uint32_t size) {
		if (left() < size) return false;
		read(at, size);
		return true;
	}

	// A field stored at its full width in the file.
	template <class F> bool field(const F& f) { return field(f.addr, elem_size<F>); }

	// `size` bytes at `at` whatever is left, where the original has tested
	// it in its own way (a list's bytes, a field after a test of more).
	void read(uint32_t at, uint32_t size) {
		const uint32_t n = direct_at<crt::fread>(c_, depth_, at, 1, size, f_);
		set_left(left() - n);
	}

	// Fields one after the other, as far as the first that does not fit.
	// Returns whether all were read.
	bool group(std::initializer_list<std::pair<uint32_t, uint32_t>> fields) {
		for (const auto& [at, size] : fields)
			if (!field(at, size)) return false;
		return true;
	}

	template <class... F> bool fields(const F&... f) { return (field(f) && ...); }

	// The seek past the rest of the record. Returns fseek's result.
	uint32_t finish() { return direct_at<crt::fseek>(c_, depth_, f_, left(), seek_cur); }

private:
	static constexpr uint32_t seek_cur = 1;

	void set_left(uint32_t v) {
		if (left_at_.addr) deref(c_, left_at_) = v;
		else left_ = v;
	}

	rc::Cpu& c_;
	uint32_t depth_;
	gaddr<CrtFile> f_;
	gaddr<uint32_t> left_at_;
	uint32_t left_ = 0;
};

} // namespace civ3::biq
