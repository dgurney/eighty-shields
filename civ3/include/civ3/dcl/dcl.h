// PKWARE's Data Compression Library (docs/re/dcl.md): the work buffers of
// implode and explode, which the caller allocates and which hold all of
// their state, the callbacks among it.
#pragma once

#include "civ3/view.h"

namespace civ3 {

// The library's results: implode's and explode's return values.
namespace dcl {
inline constexpr uint32_t ok = 0;
inline constexpr uint32_t invalid_dictsize = 1;  // not 1, 2 or 4 KiB (explode: the header's 4 to 6 bits)
inline constexpr uint32_t invalid_mode = 2;      // neither binary nor ASCII
inline constexpr uint32_t bad_data = 3;          // explode: the first read gave 4 bytes or fewer
inline constexpr uint32_t aborted = 4;           // explode: the data ended early or is corrupt
// The compression types.
inline constexpr uint32_t binary = 0, ascii = 1;
// Explode's literals: below 0x100 a byte, then the repetition lengths
// (literal - 0xfe), the end of the data and an error.
inline constexpr uint32_t end_of_data = 0x305, decode_error = 0x306;
} // namespace dcl

// implode's work buffer, 0x8dd8 bytes. The data to compress is read into
// `window` 0x1000 bytes at a time, behind the dictionary of the bytes before
// it, and the matches are found through a hash of each pair of bytes:
// pair_offsets holds the window offsets of the pairs, grouped by hash, and
// pair_index the start of each hash's group.
struct ImplodeWorkLayout {
	uint32_t distance;                 // 0x0000, of find_rep's match, less one
	uint32_t out_bytes;                // 0x0004, the whole bytes in out_buf
	uint32_t out_bits;                 // 0x0008, the bits in the byte after them
	uint32_t dict_bits;                // 0x000c, 4, 5 or 6: a distance's low bits
	uint32_t dict_mask;                // 0x0010, 0xf, 0x1f or 0x3f
	uint32_t mode;                     // 0x0014, dcl::binary or dcl::ascii
	uint32_t dict_size;                // 0x0018, 0x400, 0x800 or 0x1000 bytes
	uint8_t dist_bits[0x40];           // 0x001c, the distance codes' lengths
	uint8_t dist_codes[0x40];          // 0x005c
	uint8_t code_bits[0x306];          // 0x009c, of the literals, the lengths and the end
	uint16_t codes[0x306];             // 0x03a2, with the length codes' extra bits
	uint8_t pad0[2];                   // 0x09ae
	uint32_t param;                    // 0x09b0, the callbacks' last argument
	uint32_t read_buf;                 // 0x09b4, cdecl (buffer, &size, param): the bytes read
	uint32_t write_buf;                // 0x09b8, cdecl (buffer, &size, param)
	int16_t next[0x204];               // 0x09bc, find_rep's: where a mismatch goes on in the match
	uint8_t pad1[4];                   // 0x0dc4
	uint16_t pair_index[0x900];        // 0x0dc8, by hash
	uint16_t pair_index_end;           // 0x1fc8
	uint8_t out_buf[0x802];            // 0x1fca
	uint8_t window[0x2204];            // 0x27cc, the dictionary, then the data read
	uint16_t pair_offsets[0x2204];     // 0x49d0, window offsets
};
static_assert(offsetof(ImplodeWorkLayout, out_bytes) == 0x0004);
static_assert(offsetof(ImplodeWorkLayout, dict_size) == 0x0018);
static_assert(offsetof(ImplodeWorkLayout, dist_bits) == 0x001c);
static_assert(offsetof(ImplodeWorkLayout, dist_codes) == 0x005c);
static_assert(offsetof(ImplodeWorkLayout, code_bits) == 0x009c);
static_assert(offsetof(ImplodeWorkLayout, codes) == 0x03a2);
static_assert(offsetof(ImplodeWorkLayout, param) == 0x09b0);
static_assert(offsetof(ImplodeWorkLayout, read_buf) == 0x09b4);
static_assert(offsetof(ImplodeWorkLayout, write_buf) == 0x09b8);
static_assert(offsetof(ImplodeWorkLayout, next) == 0x09bc);
static_assert(offsetof(ImplodeWorkLayout, pair_index) == 0x0dc8);
static_assert(offsetof(ImplodeWorkLayout, pair_index_end) == 0x1fc8);
static_assert(offsetof(ImplodeWorkLayout, out_buf) == 0x1fca);
static_assert(offsetof(ImplodeWorkLayout, window) == 0x27cc);
static_assert(offsetof(ImplodeWorkLayout, pair_offsets) == 0x49d0);
static_assert(sizeof(ImplodeWorkLayout) == 0x8dd8);

struct ImplodeWork : View<ImplodeWork, ImplodeWorkLayout> {
	using View::View;
	CIV3_FIELD(distance) CIV3_FIELD(out_bytes) CIV3_FIELD(out_bits) CIV3_FIELD(dict_bits) CIV3_FIELD(dict_mask)
	CIV3_FIELD(mode) CIV3_FIELD(dict_size) CIV3_FIELD(dist_bits) CIV3_FIELD(dist_codes) CIV3_FIELD(code_bits)
	CIV3_FIELD(codes) CIV3_FIELD(param) CIV3_FIELD(read_buf) CIV3_FIELD(write_buf) CIV3_FIELD(next)
	CIV3_FIELD(pair_index) CIV3_FIELD(out_buf) CIV3_FIELD(window) CIV3_FIELD(pair_offsets)
};

// explode's work buffer, 0x3134 bytes. The decoding tables take the low
// bits of the bit buffer (the next bits of the input, least significant
// first) to the code they start.
struct ExplodeWorkLayout {
	uint32_t pad0;                     // 0x0000
	uint32_t mode;                     // 0x0004, dcl::binary or dcl::ascii
	uint32_t out_pos;                  // 0x0008, in out_buf
	uint32_t dict_bits;                // 0x000c, 4, 5 or 6
	uint32_t dict_mask;                // 0x0010
	uint32_t bit_buf;                  // 0x0014, the next bits of the input
	uint32_t extra_bits;               // 0x0018, in bit_buf beyond its low 8
	uint32_t in_pos;                   // 0x001c, in in_buf
	uint32_t in_bytes;                 // 0x0020, in in_buf
	uint32_t param;                    // 0x0024, the callbacks' last argument
	uint32_t read_buf;                 // 0x0028, cdecl (buffer, &size, param): the bytes read
	uint32_t write_buf;                // 0x002c, cdecl (buffer, &size, param)
	uint8_t out_buf[0x2204];           // 0x0030, 0x1000 bytes of dictionary, then the output
	uint8_t in_buf[0x800];             // 0x2234
	uint8_t dist_pos_codes[0x100];     // 0x2a34, a distance code by its low 8 bits
	uint8_t length_codes[0x100];       // 0x2b34
	uint8_t ascii_codes[0x100];        // 0x2c34, ASCII literals by their low 8 bits, 0xff: longer
	uint8_t ascii_codes_4[0x100];      // 0x2d34, the rest: the 8 bits after 4
	uint8_t ascii_codes_6[0x80];       // 0x2e34, the 7 bits after 6
	uint8_t ascii_codes_8[0x100];      // 0x2eb4, the 8 bits after 8 zero bits
	uint8_t ascii_bits[0x100];         // 0x2fb4, each literal's code length (less the bits above)
	uint8_t dist_bits[0x40];           // 0x30b4
	uint8_t len_bits[0x10];            // 0x30f4
	uint8_t ex_len_bits[0x10];         // 0x3104, the extra bits of each length code
	uint16_t len_base[0x10];           // 0x3114
};
static_assert(offsetof(ExplodeWorkLayout, mode) == 0x0004);
static_assert(offsetof(ExplodeWorkLayout, bit_buf) == 0x0014);
static_assert(offsetof(ExplodeWorkLayout, in_pos) == 0x001c);
static_assert(offsetof(ExplodeWorkLayout, param) == 0x0024);
static_assert(offsetof(ExplodeWorkLayout, write_buf) == 0x002c);
static_assert(offsetof(ExplodeWorkLayout, out_buf) == 0x0030);
static_assert(offsetof(ExplodeWorkLayout, in_buf) == 0x2234);
static_assert(offsetof(ExplodeWorkLayout, dist_pos_codes) == 0x2a34);
static_assert(offsetof(ExplodeWorkLayout, length_codes) == 0x2b34);
static_assert(offsetof(ExplodeWorkLayout, ascii_codes) == 0x2c34);
static_assert(offsetof(ExplodeWorkLayout, ascii_codes_4) == 0x2d34);
static_assert(offsetof(ExplodeWorkLayout, ascii_codes_6) == 0x2e34);
static_assert(offsetof(ExplodeWorkLayout, ascii_codes_8) == 0x2eb4);
static_assert(offsetof(ExplodeWorkLayout, ascii_bits) == 0x2fb4);
static_assert(offsetof(ExplodeWorkLayout, dist_bits) == 0x30b4);
static_assert(offsetof(ExplodeWorkLayout, len_bits) == 0x30f4);
static_assert(offsetof(ExplodeWorkLayout, ex_len_bits) == 0x3104);
static_assert(offsetof(ExplodeWorkLayout, len_base) == 0x3114);
static_assert(sizeof(ExplodeWorkLayout) == 0x3134);

struct ExplodeWork : View<ExplodeWork, ExplodeWorkLayout> {
	using View::View;
	CIV3_FIELD(mode) CIV3_FIELD(out_pos) CIV3_FIELD(dict_bits) CIV3_FIELD(dict_mask) CIV3_FIELD(bit_buf)
	CIV3_FIELD(extra_bits) CIV3_FIELD(in_pos) CIV3_FIELD(in_bytes) CIV3_FIELD(param) CIV3_FIELD(read_buf)
	CIV3_FIELD(write_buf) CIV3_FIELD(out_buf) CIV3_FIELD(in_buf) CIV3_FIELD(dist_pos_codes)
	CIV3_FIELD(length_codes) CIV3_FIELD(ascii_codes) CIV3_FIELD(ascii_codes_4) CIV3_FIELD(ascii_codes_6)
	CIV3_FIELD(ascii_codes_8) CIV3_FIELD(ascii_bits) CIV3_FIELD(dist_bits) CIV3_FIELD(len_bits)
	CIV3_FIELD(ex_len_bits) CIV3_FIELD(len_base)
};

} // namespace civ3
