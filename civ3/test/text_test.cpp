// FixedString's copies against the C calls they stand for, as the code they
// replace made them: strcpy and strcat through memmove, strncpy, and
// lstrcpynA a byte at a time, and the cut copies. "overflow" runs a copy
// that does not fit, which must end the process.
#include "civ3/text.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
	if (ok) return;
	std::fprintf(stderr, "FAIL: %s\n", what);
	++failures;
}

template <size_t N> bool same(const civ3::FixedString<N>& s, const std::array<char, N>& reference) {
	return std::memcmp(s.chars, reference.data(), N) == 0;
}

template <size_t N> void fill(civ3::FixedString<N>& s, std::array<char, N>& reference) {
	for (size_t i = 0; i < N; ++i) s.chars[i] = reference[i] = static_cast<char>('a' + i % 26);
}

// The removed byte buffer's strcpy: the source's length and its NUL, moved.
void reference_strcpy(char* dst, const char* src) { std::memmove(dst, src, std::strlen(src) + 1); }

// strncpy, written out: GCC refuses a truncating call it can see.
void reference_strncpy(char* dst, const char* src, size_t n) {
	size_t k = 0;
	for (; k < n && src[k]; ++k) dst[k] = src[k];
	for (; k < n; ++k) dst[k] = 0;
}

void reference_lstrcpyn(char* dst, const char* src, size_t n) {
	if (!n) return;
	size_t k = 0;
	for (; k + 1 < n && src[k]; ++k) dst[k] = src[k];
	dst[k] = 0;
}

void copies() {
	civ3::FixedString<8> s;
	std::array<char, 8> r;

	fill(s, r);
	s.assign("abc");
	reference_strcpy(r.data(), "abc");
	expect(same(s, r), "assign leaves the bytes after the NUL");
	expect(s.view() == "abc" && s.size() == 3, "view stops at the NUL");

	s.append("defg");
	std::strcat(r.data(), "defg");
	expect(same(s, r), "append fills the field to its last byte");

	fill(s, r);
	s.assign(std::string_view("ab\0cd", 5));
	reference_strcpy(r.data(), "ab");
	expect(same(s, r), "assign stops at the source's NUL");

	fill(s, r);
	s.assign_n("abc", 6);
	reference_strncpy(r.data(), "abc", 6);
	expect(same(s, r), "assign_n pads with NULs to its count");

	fill(s, r);
	s.assign_n("abcdefghij", 8);
	reference_strncpy(r.data(), "abcdefghij", 8);
	expect(same(s, r), "assign_n truncates without a NUL");
	expect(s.view() == "abcdefgh", "view of a full field is the field");

	fill(s, r);
	s.assign_capped("abcdefghij", 5);
	reference_lstrcpyn(r.data(), "abcdefghij", 5);
	expect(same(s, r), "assign_capped keeps n - 1 bytes and a NUL");

	fill(s, r);
	s.assign_capped("ab", 8);
	reference_lstrcpyn(r.data(), "ab", 8);
	expect(same(s, r), "assign_capped leaves the rest");

	fill(s, r);
	s.assign_capped("abc", 0);
	expect(same(s, r), "assign_capped of no bytes writes nothing");

	fill(s, r);
	s.assign_truncated("abc");
	reference_strcpy(r.data(), "abc");
	expect(same(s, r), "assign_truncated of a text that fits is strcpy");

	fill(s, r);
	s.assign_truncated("abcdefghij");
	reference_lstrcpyn(r.data(), "abcdefghij", 8);
	expect(same(s, r), "assign_truncated keeps 7 bytes and a NUL");

	fill(s, r);
	s.assign("abcde");
	reference_strcpy(r.data(), "abcde");
	s.append_truncated("fghij");
	reference_lstrcpyn(r.data() + 5, "fghij", 3);
	expect(same(s, r), "append_truncated fills to the last byte");

	fill(s, r);
	s.append_truncated("xyz");
	r[7] = 0;
	expect(same(s, r) && s.view() == "abcdefg", "append_truncated onto a field without a NUL ends it");
}

void overlaps() {
	civ3::FixedString<8> s;
	std::array<char, 8> r;

	// A source inside the destination, after it and before it.
	fill(s, r);
	s.chars[6] = r[6] = 0;
	s.assign(s.data() + 2);
	reference_strcpy(r.data(), r.data() + 2);
	expect(same(s, r), "assign from later in the field");

	fill(s, r);
	s.chars[3] = r[3] = 0;
	s.append(s.view().substr(1));
	reference_strcpy(r.data() + 3, r.data() + 1);
	expect(same(s, r), "append of its own tail");

	fill(s, r);
	s.chars[4] = r[4] = 0;
	s.assign_capped(s.data() + 1, 4);
	reference_lstrcpyn(r.data(), r.data() + 1, 4);
	expect(same(s, r), "assign_capped forwards over itself");

	civ3::FixedString<16> wide;
	std::array<char, 16> w;
	fill(wide, w);
	wide.chars[5] = w[5] = 0;
	civ3::cstr::copy(wide.data() + 3, wide.view());
	reference_strcpy(w.data() + 3, w.data());
	expect(same(wide, w), "cstr::copy onto a later part of its source");
}

void reads() {
	civ3::FixedString<4> head{};
	civ3::FixedString<4> tail{};
	int32_t number = 0x00434241; // "ABC\0" in little-endian

	head.assign("hi");
	tail.assign("end");
	civ3::TextRead terminated;
	terminated.from(head).from(number).from(tail);
	expect(terminated.done() && terminated.str() == "hi", "TextRead stops at NUL inside the first field");

	head.assign_n("wxyz", 4);
	civ3::TextRead into_number;
	into_number.from(head).from(number).from(tail);
	expect(into_number.done() && into_number.str() == "wxyzABC", "TextRead continues into a following number until its zero byte");

	int32_t full_number = 0x34333231; // "1234"
	tail.assign("pq");
	civ3::TextRead into_tail;
	into_tail.from(head).from(full_number).from(tail);
	expect(into_tail.done() && into_tail.str() == "wxyz1234pq", "TextRead continues past a nonzero number into the next text");

	tail.assign_n("PQRS", 4);
	civ3::TextRead unbounded;
	unbounded.from(head).from(full_number).from(tail);
	expect(!unbounded.done() && unbounded.take() == "wxyz1234PQRS", "TextRead stops at the last named field without a NUL");
}

} // namespace

int main(int argc, char** argv) {
	if (argc > 1 && std::string_view(argv[1]) == "overflow") {
		civ3::FixedString<4> s;
		s.assign("abcd");
		return 0;
	}
	copies();
	overlaps();
	reads();
	if (!failures) std::printf("text: all passed\n");
	return failures ? 1 : 0;
}
