// What the readers of a scenario's records share (docs/re/bic.md, "BLDG,
// TECH, GOVT, RACE and CTZN"): a record is its length, then its fields, each
// read with fread only while what is left of the length holds it, and what
// is left after them skipped. The readers keep what is left in the record,
// where the length is read to. Their calls are at the original's depth.
#pragma once

#include "civ3/override.h"

CIV3_HAND_WRITTEN(fread);
CIV3_HAND_WRITTEN(fseek);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);

namespace civ3::biq {

class FieldReader {
public:
	// The record's reader of `file`, which keeps what is left at `unread`, and
	// calls at `depth` below its entry esp.
	FieldReader(rc::Cpu& c, uint32_t depth, uint32_t file, uint32_t unread)
		: c_(c), depth_(depth), file_(file), unread_(unread) {}

	// The length, `fread(unread, 4, 1, file)`.
	void length() const { civ3::call_at(c_, depth_, civ3_fread, {unread_, 4, 1, file_}); }
	uint32_t left() const { return rc::rd32(c_.mem, unread_); }
	// The `n` bytes at `at`, if that many are left. Returns whether it read:
	// the next field of a group is read only if this one was, as the
	// original's groups stop at the first that does not fit.
	bool field(uint32_t at, uint32_t n) const {
		if (left() < n) return false;
		read(at, n);
		return true;
	}
	// `n` bytes at `at`, whatever is left: what fread reads comes off it.
	void read(uint32_t at, uint32_t n) const {
		const uint32_t got = civ3::call_at(c_, depth_, civ3_fread, {at, 1, n, file_});
		rc::wr32(c_.mem, unread_, left() - got);
	}
	// What is left skipped: fseek's result.
	uint32_t skip() const { return civ3::call_at(c_, depth_, civ3_fseek, {file_, left(), seek_cur}); }
	// The depth of the calls from here on, which a push in the original's
	// frame moves.
	void at_depth(uint32_t depth) { depth_ = depth; }

private:
	static constexpr uint32_t seek_cur = 1;
	rc::Cpu& c_;
	uint32_t depth_, file_, unread_;
};

// The original's strncpy(field, src, n) at `depth`, of `n` bytes, which is a
// field's size less one: the caller stores its NUL.
inline uint32_t copy_text(rc::Cpu& c, uint32_t depth, uint32_t field, uint32_t src, uint32_t n) {
	return civ3::call_at(c, depth, civ3_strncpy, {field, src, n});
}

} // namespace civ3::biq
