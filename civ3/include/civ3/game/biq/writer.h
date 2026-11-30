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
#include "civ3/guest/frame.h"

namespace civ3::biq {

class RecordWriter {
public:
	explicit RecordWriter(gaddr<CrtFile> f)
		: f_(f), start_(crt::ftell(f)) {
		crt::fwrite(local_view<uint32_t>(written_).ptr(), 4u, 1u, f);
	}

	void field(gaddr<const void> at, uint32_t size) { written_ += crt::fwrite(at, 1u, size, f_); }

	template <class F> void one_field(const F& f) {
		if constexpr (requires { f.ptr(); }) field(f.ptr(), elem_size<F>);
		else field(&f, sizeof(F));
	}
	template <class... F> void fields(const F&... f) { (one_field(f), ...); }

	uint32_t written() const { return written_; }

	int32_t finish() {
		const int32_t end = crt::ftell(f_);
		crt::fseek(f_, start_, seek_set);
		crt::fwrite(local_view<uint32_t>(written_).ptr(), 4u, 1u, f_);
		return crt::fseek(f_, end, seek_set);
	}

private:
	static constexpr int32_t seek_set = 0;

	gaddr<CrtFile> f_;
	int32_t start_;
	uint32_t written_ = 0;
};

} // namespace civ3::biq
