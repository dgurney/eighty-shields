// What the scenario's record readers share (docs/re/bic.md, "The readers"):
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

#include "civ3/override.h"

#include <initializer_list>
#include <utility>

CIV3_HAND_WRITTEN(fread);
CIV3_HAND_WRITTEN(fseek);

namespace civ3::biq {

class RecordReader {
public:
	// The length is kept at `left` in guest memory, or with `left` 0 in the
	// reader; calls are made `depth` bytes below the reader's entry esp.
	RecordReader(rc::Cpu& c, uint32_t depth, uint32_t f, uint32_t left = 0)
		: c_(c), depth_(depth), f_(f), left_at_(left) {}

	uint32_t file() const { return f_; }
	uint32_t depth() const { return depth_; }
	// The depth of the calls from here on, which a push in the original's
	// frame moves.
	void set_depth(uint32_t d) { depth_ = d; }
	uint32_t left() const { return left_at_ ? rc::rd32(c_.mem, left_at_) : left_; }

	// The record's length, `fread(&length, 4, 1, f)`, into `at`: where the
	// reader keeps it, or a local of the original's in guest memory.
	void read_length(uint32_t at) {
		call_at(c_, depth_, civ3_fread, {at, 4, 1, f_});
		if (!left_at_) left_ = rc::rd32(c_.mem, at);
	}
	// The same into the record's field that keeps it.
	void read_length() { read_length(left_at_); }

	// One field of `size` bytes at `at`, if what is left holds it.
	bool field(uint32_t at, uint32_t size) {
		if (left() < size) return false;
		read(at, size);
		return true;
	}

	// `size` bytes at `at` whatever is left, where the original has tested
	// it in its own way (a list's bytes, a field after a test of more).
	void read(uint32_t at, uint32_t size) {
		const uint32_t n = call_at(c_, depth_, civ3_fread, {at, 1, size, f_});
		set_left(left() - n);
	}

	// Fields one after the other, as far as the first that does not fit.
	// Returns whether all were read.
	bool group(std::initializer_list<std::pair<uint32_t, uint32_t>> fields) {
		for (const auto& [at, size] : fields)
			if (!field(at, size)) return false;
		return true;
	}

	// The seek past the rest of the record. Returns fseek's result.
	uint32_t finish() { return call_at(c_, depth_, civ3_fseek, {f_, left(), seek_cur}); }

private:
	static constexpr uint32_t seek_cur = 1;

	void set_left(uint32_t v) {
		if (left_at_) rc::wr32(c_.mem, left_at_, v);
		else left_ = v;
	}

	rc::Cpu& c_;
	uint32_t depth_, f_, left_at_, left_ = 0;
};

} // namespace civ3::biq
