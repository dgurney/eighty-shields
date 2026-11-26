// What the scenario's record writes share, the inverse of a reader
// (reader.h): a record is its length, then its fields, `fwrite(field, 1,
// size, f)` each. The originals note `ftell`, write the length as 0, then
// the fields, note `ftell` again, seek back to write the length at its place
// and seek on to where they were. The length is the sum of what those
// fwrites gave, so a stream that takes fewer bytes than it is given gets a
// length that counts only what it took, whatever the two ftells say.
//
// The length goes to the file from the dword at `length_at`, where the
// original keeps it, as fwrite reads it from there: their file's argument
// slot, which they no longer read once they have the file.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"

namespace civ3::biq {

class RecordWriter {
public:
	// The start noted and the length written as 0, from the file's slot of a
	// thiscall `(file)`, or from `length_at`; calls are made `depth` bytes
	// below the writer's entry esp.
	RecordWriter(rc::Cpu& c, gaddr<CrtFile> f) : RecordWriter(c, f, Frame(c).arg<uint32_t>(0).ptr()) {}
	RecordWriter(rc::Cpu& c, gaddr<CrtFile> f, gaddr<uint32_t> length_at, uint32_t depth = 0)
		: c_(c), f_(f), length_at_(length_at), depth_(depth), start_(direct_at<crt::ftell>(c, depth, f)) {
		deref(c, length_at) = 0;
		direct_at<crt::fwrite>(c, depth, length_at.as<const void>(), 4u, 1u, f);
	}

	// `size` bytes at `at`: fields that the original writes as one.
	void field(gaddr<const void> at, uint32_t size) { written_ += direct_at<crt::fwrite>(c_, depth_, at, 1u, size, f_); }

	// Fields of a view, one after the other, each as many bytes as its type.
	template <class... F> void fields(const F&... f) { (field(f.ptr(), elem_size<F>), ...); }

	// What the fields' fwrites gave so far, which PRTO's write tests before
	// each int of its lists.
	uint32_t written() const { return written_; }

	// The length written at its place, and the file left where the record
	// ends. Returns the last fseek's result.
	int32_t finish() {
		const int32_t end = direct_at<crt::ftell>(c_, depth_, f_);
		direct_at<crt::fseek>(c_, depth_, f_, start_, seek_set);
		deref(c_, length_at_) = written_;
		direct_at<crt::fwrite>(c_, depth_, length_at_.as<const void>(), 4u, 1u, f_);
		return direct_at<crt::fseek>(c_, depth_, f_, end, seek_set);
	}

private:
	static constexpr int32_t seek_set = 0;

	rc::Cpu& c_;
	gaddr<CrtFile> f_;
	gaddr<uint32_t> length_at_;
	uint32_t depth_;
	int32_t start_;
	uint32_t written_ = 0;
};

} // namespace civ3::biq
