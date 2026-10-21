// PKWARE's Data Compression Library (docs/re/dcl.md), statically linked into
// the exe: implode and explode, which compress saved games and scenarios, and
// the CRC-32 that the game's callbacks run over every buffer they pass.
//
// All of the library's state is in the work buffer that the caller allocates
// (civ3/include/civ3/dcl/dcl.h), and the game frees it right after the call,
// but the heap keeps its bytes, which the state hashes see: so the code keeps
// that state where the original does, field by field. The callbacks are the
// game's, which read and write files through the C runtime on the same stack.
// crc32, implode and explode keep nothing of their own frames
// (tools/recomp/data/kept.json), but call at the original's depths with the
// registers their callees push. The library's other functions are only
// called from inside it; they are not overrides, so the stack audit does not
// say what later code reads of their frames, and they keep the original's
// frames and the registers their callees push (civ3::push in override.h).
// Their recompiled copies stay, unused. The code is the same in both
// releases, at the same offsets from crc32, the library's first function,
// which give the return addresses.

#include "civ3/dcl/dcl.h"
#include "civ3/override.h"

namespace {

using civ3::pop;
using civ3::push;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint16_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr16(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr16(c.mem, a, static_cast<uint16_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// A register with its low byte replaced, as `mov bl, ...` leaves it.
uint32_t low8(uint32_t r, uint32_t v) { return (r & ~0xFFu) | (v & 0xFF); }
// x86 shifts take their count modulo 32.
uint32_t shl(uint32_t v, uint32_t n) { return v << (n & 31); }
uint32_t shr(uint32_t v, uint32_t n) { return v >> (n & 31); }

// The library's internal functions, as offsets from crc32.
constexpr uint32_t lib = civ3::entries::crc32;
constexpr uint32_t write_cmp_data_at = lib + 0x1e0, output_bits_at = lib + 0x8a0,
                   flush_buf_at = lib + 0x9e0, expand_at = lib + 0xca0, decode_lit_at = lib + 0xda0,
                   decode_dist_at = lib + 0xf50, waste_bits_at = lib + 0xfd0;

// The work buffers' fields that the code walks by address.
#define CIV3_AT(layout, field) static_cast<uint32_t>(offsetof(civ3::layout, field))
constexpr uint32_t implode_code_bits = CIV3_AT(ImplodeWorkLayout, code_bits),
                   implode_codes = CIV3_AT(ImplodeWorkLayout, codes), implode_next = CIV3_AT(ImplodeWorkLayout, next),
                   pair_index = CIV3_AT(ImplodeWorkLayout, pair_index),
                   pair_index_end = CIV3_AT(ImplodeWorkLayout, pair_index_end),
                   implode_out_buf = CIV3_AT(ImplodeWorkLayout, out_buf), window = CIV3_AT(ImplodeWorkLayout, window),
                   pair_offsets = CIV3_AT(ImplodeWorkLayout, pair_offsets);
constexpr uint32_t explode_out_buf = CIV3_AT(ExplodeWorkLayout, out_buf),
                   explode_in_buf = CIV3_AT(ExplodeWorkLayout, in_buf);
#undef CIV3_AT
// implode's codes: the literals, then the repetition lengths from 2 (0x100
// is length 2, so a length's code is at its length + 0xfe), then the end.
constexpr uint32_t length_code_base = 0xfe, end_code = 0x305;
// The longest repetition.
constexpr uint32_t max_rep = 0x204;

void pop_ebp_edi_esi_ebx(rc::Cpu& c) {
	c.ebp = pop(c);
	c.edi = pop(c);
	c.esi = pop(c);
	c.ebx = pop(c);
}

// memcpy(dst, src, n) of the library's own: dwords, then the bytes left,
// forwards.
void copy(rc::Cpu& c) {
	const uint32_t dst = civ3::arg(c, 0), src = civ3::arg(c, 1), n = civ3::arg(c, 2);
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	uint32_t s = src, d = dst;
	for (uint32_t k = n >> 2; k; --k, s += 4, d += 4) wr32(c, d, rd32(c, s));
	for (uint32_t k = n & 3; k; --k, ++s, ++d) wr8(c, d, rd8(c, s));
	c.edi = pop(c);
	c.esi = pop(c);
	c.ebx = pop(c);
}

// memset(dst, byte, n) of the library's own: dwords, then bytes.
void fill(rc::Cpu& c) {
	const uint32_t dst = civ3::arg(c, 0), b = civ3::arg(c, 1) & 0xFF, n = civ3::arg(c, 2);
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	push(c, c.ebp);
	const uint32_t pattern = b * 0x01010101u;
	uint32_t d = dst;
	for (uint32_t k = n >> 2; k; --k, d += 4) wr32(c, d, pattern);
	for (uint32_t k = n & 3; k; --k) wr8(c, d++, b);
	pop_ebp_edi_esi_ebx(c);
}

void flush_buf(rc::Cpu& c);

// output_bits(work, nbits, bits): appends the low `nbits` of `bits` to the
// output, least significant first, and writes it out once 0x800 bytes are
// full. More than 8 bits go 8 at a time, the low byte first.
void output_bits(rc::Cpu& c) {
	constexpr uint32_t self = output_bits_at;
	const uint32_t e = c.esp;
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	push(c, c.ebp);
	c.edi = rd32(c, e + 8);
	if (c.edi > 8) {
		c.ebx = rd32(c, e + 0xc);
		c.esi = rd32(c, e + 4);
		const uint32_t bits = c.ebx;
		c.edi -= 8;
		c.ebx >>= 8;
		civ3::call(c, output_bits, {c.esi, 8, bits}, self + 0x24);
	} else {
		c.esi = rd32(c, e + 4);
		c.ebx = rd32(c, e + 0xc);
	}
	const civ3::ImplodeWork w(c, c.esi);
	const uint32_t old_bits = w.out_bits();
	c.ebp = w.out_bytes();
	const uint32_t buf = c.esi + implode_out_buf;
	wr8(c, buf + c.ebp, rd8(c, buf + c.ebp) | shl(c.ebx & 0xFF, old_bits));
	const uint32_t bits = old_bits + c.edi;
	w.out_bits() = bits;
	if (bits > 8) {
		const uint32_t next = w.out_bytes() + 1;
		c.ebx = shr(c.ebx, 8 - (old_bits & 0xFF));
		w.out_bytes() = next;
		wr8(c, buf + next, c.ebx);
		w.out_bits() &= 7;
	} else {
		w.out_bits() = bits & 7;
		if (!(bits & 7)) ++w.out_bytes();
	}
	if (w.out_bytes() >= 0x800) civ3::call(c, flush_buf, {c.esi}, self + 0x83);
	pop_ebp_edi_esi_ebx(c);
}

// flush_buf(work): writes the first 0x800 bytes of the output, and moves the
// rest, a byte and the bits of the one after it, to the start of a cleared
// buffer.
void flush_buf(rc::Cpu& c) {
	constexpr uint32_t self = flush_buf_at;
	const uint32_t e = c.esp;
	c.esp -= 8;
	wr32(c, e - 4, 0x800);
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	c.edi = rd32(c, e + 4);
	const civ3::ImplodeWork w(c, c.edi);
	c.esi = c.edi + implode_out_buf;
	civ3::call_indirect(c, w.write_buf(), {c.esi, e - 4, w.param()}, self + 0x2b);
	const uint32_t bytes = w.out_bytes() - 0x800;
	c.ebx = low8(c.ebx, rd8(c, c.esi + 0x800));
	// The byte the bits are in, kept in the frame across the clearing.
	wr8(c, e - 5, rd8(c, c.esi + 0x800 + bytes));
	w.out_bytes() = bytes;
	civ3::call(c, fill, {c.esi, 0, 0x802}, self + 0x57);
	if (w.out_bytes()) wr8(c, c.esi, c.ebx);
	if (w.out_bits()) wr8(c, c.esi + w.out_bytes(), rd8(c, e - 5));
	c.edi = pop(c);
	c.esi = pop(c);
	c.ebx = pop(c);
}

// sort_buffer(work, begin, end): indexes the pairs of bytes from begin to
// end - 1 by their hash, a counting sort: pair_index[h] ends up at the first
// of hash h's entries in pair_offsets, which hold the pairs' window offsets
// in ascending order.
void sort_buffer(rc::Cpu& c) {
	const uint32_t e = c.esp;
	const uint32_t work = rd32(c, e + 4);
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	push(c, c.ebp);
	for (uint32_t a = work + pair_index; a < work + pair_index_end; a += 4) wr32(c, a, 0);
	const uint32_t begin = rd32(c, e + 8), end = rd32(c, e + 0xc);
	auto slot = [&](uint32_t p) { return work + pair_index + 2 * (rd8(c, p) * 4 + rd8(c, p + 1) * 5); };
	uint32_t p = begin;
	do {
		wr16(c, slot(p), rd16(c, slot(p)) + 1);
		++p;
	} while (end > p);
	uint16_t sum = 0;
	for (uint32_t a = work + pair_index; a < work + pair_index_end; a += 2) {
		sum = static_cast<uint16_t>(sum + rd16(c, a));
		wr16(c, a, sum);
	}
	p = end - 1;
	do {
		const uint32_t s = slot(p);
		const uint16_t k = static_cast<uint16_t>(rd16(c, s) - 1);
		wr16(c, s, k);
		wr16(c, work + pair_offsets + 2 * k, p - work - window);
		--p;
	} while (begin <= p);
	pop_ebp_edi_esi_ebx(c);
}

// find_rep(work, input): the length of the longest earlier repetition of the
// bytes at `input`, at least 2 (0 if there is none) and at most max_rep,
// and its distance less one in work->distance. The candidates are the
// earlier pairs of the same hash in the dictionary, nearest last; a
// repetition longer than 10 is extended with a search like Knuth, Morris
// and Pratt's through the later candidates, whose failure function is
// work->next.
void find_rep(rc::Cpu& c) {
	const uint32_t e = c.esp;
	const uint32_t work = rd32(c, e + 4), input = rd32(c, e + 8);
	c.esp -= 0x14;
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	push(c, c.ebp);
	const civ3::ImplodeWork w(c, work);
	// The frame: the candidate's index in pair_offsets, input - 1 (the
	// candidates end there), the end of the candidate being extended, the
	// next entry of `next` to fill, and the byte before the end of the best
	// repetition.
	const uint32_t index = e - 0xc, before = e - 8, cand_end = e - 0x10, next_fill = e - 0x12, last_byte = e - 4;
	auto prev = [&](uint32_t k) { return rd16(c, work + pair_offsets + 2 * k) + work + window; };
	auto next = [&](uint32_t k) { return work + implode_next + 2 * k; };
	auto bump = [&](uint32_t a) { wr32(c, a, rd32(c, a) + 1); };
	auto finish = [&](uint32_t r) {
		pop_ebp_edi_esi_ebx(c);
		c.esp += 0x14;
		c.eax = r;
	};

	uint32_t best = 1;
	const uint32_t hash_slot = work + pair_index + 2 * (rd8(c, input + 1) * 5 + rd8(c, input) * 4);
	// Candidates older than the dictionary are skipped for good.
	const uint32_t oldest = input - w.dict_size() - work - (window - 1);
	wr32(c, index, rd16(c, hash_slot));
	if (rd16(c, work + pair_offsets + 2 * rd32(c, index)) < oldest) {
		do bump(index);
		while (rd16(c, work + pair_offsets + 2 * rd32(c, index)) < oldest);
		wr16(c, hash_slot, rd32(c, index));
	}
	wr32(c, before, input - 1);
	uint32_t cand = prev(rd32(c, index));
	if (!(input - 1 > cand)) return finish(0);
	for (;;) {
		if (rd8(c, cand + best - 1) == rd8(c, input + best - 1) && rd8(c, cand) == rd8(c, input)) {
			// The second byte is taken as equal: the pair's hash is.
			int32_t len = 2;
			while (rd8(c, cand + len) == rd8(c, input + len) && ++len < static_cast<int32_t>(max_rep)) {}
			if (len >= static_cast<int32_t>(best)) {
				wr32(c, work, input - cand - 1);
				best = static_cast<uint32_t>(len);
				if (len > 10) break;
			}
		}
		bump(index);
		cand = prev(rd32(c, index));
		if (!(rd32(c, before) > cand)) return finish(static_cast<int32_t>(best) < 2 ? 0 : best);
	}
	// (The original stores one more for the longest and takes it off here.)
	if (best == max_rep) return finish(best);
	if (prev(rd32(c, index) + 1) >= rd32(c, before)) return finish(best);

	// The failure function of the repetition's bytes, as far as it goes.
	uint16_t di = 0;
	wr16(c, next(0), 0xFFFF);
	wr16(c, next_fill, 1);
	wr16(c, next(1), di);
	auto extend = [&](uint32_t len) {
		do {
			const int32_t k = static_cast<int16_t>(rd16(c, next_fill));
			if (rd8(c, input + k) == rd8(c, input + static_cast<int16_t>(di)) ||
			    (di = rd16(c, next(static_cast<uint32_t>(static_cast<int16_t>(di))))) == 0xFFFF) {
				wr16(c, next_fill, rd16(c, next_fill) + 1);
				++di;
				wr16(c, next(static_cast<uint32_t>(static_cast<int16_t>(rd16(c, next_fill)))), di);
			}
		} while (static_cast<int16_t>(rd16(c, next_fill)) < static_cast<int32_t>(len));
	};
	extend(best);

	// How far the bytes of the current candidate are known to match.
	int32_t matched = static_cast<int32_t>(best);
	wr32(c, cand_end, prev(rd32(c, index)) + best);
	uint32_t at = 0;
	for (;;) {
		matched = static_cast<int16_t>(rd16(c, next(static_cast<uint32_t>(matched))));
		if (matched == -1) matched = 0;
		// The next candidate that reaches past what is known to match.
		do {
			bump(index);
			at = prev(rd32(c, index));
			if (at >= rd32(c, before)) return finish(best);
		} while (static_cast<uint32_t>(matched) + at < rd32(c, cand_end));
		wr8(c, last_byte, rd8(c, input + best - 2));
		if (rd8(c, best + at - 2) == rd8(c, last_byte)) {
			if (static_cast<uint32_t>(matched) + at != rd32(c, cand_end)) {
				matched = 0;
				wr32(c, cand_end, at);
			}
		} else {
			// One whose bytes match at the start and before the end.
			do {
				bump(index);
				at = prev(rd32(c, index));
				if (at >= rd32(c, before)) return finish(best);
			} while (rd8(c, best + at - 2) != rd8(c, last_byte) || rd8(c, input) != rd8(c, at));
			matched = 2;
			wr32(c, cand_end, at + 2);
		}
		while (rd8(c, input + matched) == rd8(c, rd32(c, cand_end)) && ++matched < static_cast<int32_t>(max_rep))
			bump(cand_end);
		if (matched < static_cast<int32_t>(best)) continue;
		wr32(c, work, input - at - 1);
		if (matched <= static_cast<int32_t>(best)) continue;
		best = static_cast<uint32_t>(matched);
		if (best == max_rep) return finish(best);
		extend(best);
	}
}

// Outputs the literal at c.edi and moves past it; the call returns to `ret`.
void output_literal(rc::Cpu& c, uint32_t ret) {
	const uint32_t b = rd8(c, c.edi);
	const uint32_t code = rd16(c, c.esi + implode_codes + 2 * b), bits = rd8(c, c.esi + implode_code_bits + b);
	++c.edi;
	civ3::call(c, output_bits, {c.esi, bits, code}, ret);
}

// Outputs the end code and the last byte, and writes what is left.
void output_end(rc::Cpu& c, uint32_t end_ret, uint32_t write_ret) {
	const civ3::ImplodeWork w(c, c.esi);
	civ3::call(c, output_bits,
	           {c.esi, rd8(c, c.esi + implode_code_bits + end_code), rd16(c, c.esi + implode_codes + 2 * end_code)},
	           end_ret);
	if (w.out_bits()) ++w.out_bytes();
	civ3::call_indirect(c, w.write_buf(), {c.esi + implode_out_buf, c.esi + 4, w.param()}, write_ret);
}

// write_cmp_data(work): compresses what the read callback gives, 0x1000
// bytes at a time behind the dictionary of those before, and writes it.
// Each step outputs the next byte as a literal, or the longest repetition
// find_rep finds for it, unless the one for the byte after it is longer.
void write_cmp_data(rc::Cpu& c) {
	constexpr uint32_t self = write_cmp_data_at;
	const uint32_t e = c.esp;
	c.esp -= 0x14;
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	c.ebx = 0;
	c.esi = rd32(c, e + 4);
	push(c, c.ebp);
	const civ3::ImplodeWork w(c, c.esi);
	// The frame: how many blocks have been sorted (2 once the window is
	// full), whether the input has ended, the bytes to read, where the
	// search stops (0x204 bytes before the end of the data read, which the
	// next block's search needs, until the input has ended), and a
	// repetition's length while the next byte's is found.
	const uint32_t phase = e - 4, ended = e - 0xc, to_read = e - 8, data_end = e - 0x10, saved_len = e - 0x14;
	wr32(c, phase, 0);
	wr32(c, ended, 0);
	wr8(c, c.esi + implode_out_buf, w.mode());
	c.edi = w.dict_size() + c.esi + window + max_rep;
	wr8(c, c.esi + implode_out_buf + 1, w.dict_bits());
	w.out_bytes() = 2;
	civ3::call(c, fill, {c.esi + implode_out_buf + 2, c.ebx, 0x800}, self + 0x4a);
	w.out_bits() = c.ebx;
	for (;;) {
		c.ebp = 0x1000;
		c.ebx = 0;
		for (;;) {
			const uint32_t param = w.param();
			wr32(c, to_read, c.ebp);
			const uint32_t got = civ3::call_indirect(
				c, w.read_buf(), {w.dict_size() + c.ebx + c.esi + window + max_rep, to_read, param}, self + 0x7a);
			if (!got) {
				if (!c.ebx && !rd32(c, phase)) {
					output_end(c, self + 0x345, self + 0x369);
					pop_ebp_edi_esi_ebx(c);
					c.esp += 0x14;
					return;
				}
				wr32(c, ended, 1);
				break;
			}
			c.ebx += got;
			c.ebp -= got;
			if (!c.ebp) break;
		}
		const uint32_t dict = w.dict_size();
		c.ebx += c.esi;
		wr32(c, data_end, c.ebx + dict + window);
		// Once the input has ended, the search goes on to its end.
		if (rd32(c, ended)) wr32(c, data_end, rd32(c, data_end) + max_rep);
		if (rd32(c, phase) == 0) {
			civ3::call(c, sort_buffer, {c.esi, c.edi, rd32(c, data_end) + 1}, self + 0xef);
			wr32(c, phase, rd32(c, phase) + 1);
			if (w.dict_size() != 0x1000) wr32(c, phase, rd32(c, phase) + 1);
		} else if (rd32(c, phase) == 1) {
			civ3::call(c, sort_buffer, {c.esi, c.edi - dict + max_rep, rd32(c, data_end) + 1}, self + 0x113);
			wr32(c, phase, rd32(c, phase) + 1);
		} else {
			civ3::call(c, sort_buffer, {c.esi, c.edi - dict, rd32(c, data_end) + 1}, self + 0xdd);
		}
		while (rd32(c, data_end) > c.edi) {
			c.ebx = civ3::call(c, find_rep, {c.esi, c.edi}, self + 0x12b);
			bool literal = !c.ebx;
			while (!literal) {
				// A repetition of 2 at a distance of 0x100 or more takes more
				// bits than its literals.
				if (c.ebx == 2 && w.distance() >= 0x100) {
					literal = true;
					break;
				}
				if (rd32(c, ended) && c.edi + c.ebx > rd32(c, data_end)) {
					c.ebx = rd32(c, data_end) - c.edi;
					literal = c.ebx < 2 || (c.ebx == 2 && w.distance() >= 0x100);
					break;
				}
				if (c.ebx >= 8 || c.edi + 1 >= rd32(c, data_end)) break;
				// The next byte's repetition, if longer, or as long and much
				// nearer, wins over this one, whose byte goes out as a literal.
				c.ebp = w.distance();
				wr32(c, saved_len, c.ebx);
				c.ebx = civ3::call(c, find_rep, {c.esi, c.edi + 1}, self + 0x180);
				if (rd32(c, saved_len) >= c.ebx || (rd32(c, saved_len) + 1 >= c.ebx && c.ebp <= 0x80)) {
					c.ebx = rd32(c, saved_len);
					w.distance() = c.ebp;
					break;
				}
				output_literal(c, self + 0x1c4);
				literal = !c.ebx;
			}
			if (literal) {
				output_literal(c, self + 0x1ef);
				continue;
			}
			const uint32_t len = c.ebx;
			civ3::call(c, output_bits,
			           {c.esi, rd8(c, c.esi + implode_code_bits + len + length_code_base),
			            rd16(c, c.esi + implode_codes + 2 * (len + length_code_base))},
			           self + 0x2ba);
			// A distance's high bits by their code, then its low bits: 2 of
			// them after a length of 2, dict_bits after the others.
			const uint32_t dist = w.distance();
			if (len == 2) {
				const uint32_t high = dist >> 2;
				civ3::call(c, output_bits, {c.esi, w.dist_bits()[high], w.dist_codes()[high]}, self + 0x2db);
				const uint32_t low = w.distance() & 3;
				c.edi += len;
				civ3::call(c, output_bits, {c.esi, 2, low}, self + 0x2ee);
			} else {
				const uint32_t high = shr(dist, w.dict_bits());
				civ3::call(c, output_bits, {c.esi, w.dist_bits()[high], w.dist_codes()[high]}, self + 0x30f);
				const uint32_t low = w.dict_mask() & w.distance(), bits = w.dict_bits();
				c.edi += len;
				civ3::call(c, output_bits, {c.esi, bits, low}, self + 0x324);
			}
		}
		if (rd32(c, ended)) break;
		// The last 0x1000 bytes and what follows them move down to become
		// the dictionary.
		const uint32_t n = w.dict_size() + max_rep;
		c.edi -= 0x1000;
		civ3::call(c, copy, {c.esi + window, c.esi + window + 0x1000, n}, self + 0x225);
	}
	output_end(c, self + 0x24c, self + 0x270);
	pop_ebp_edi_esi_ebx(c);
	c.esp += 0x14;
}

// waste_bits(work, nbits): drops the low `nbits` of the bit buffer and
// refills it from the input, which it reads when it has run out: 1 when
// there is no more, 0 otherwise.
void waste_bits(rc::Cpu& c) {
	constexpr uint32_t self = waste_bits_at;
	const uint32_t e = c.esp;
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = rd32(c, e + 4);
	push(c, c.edi);
	c.ebx = rd32(c, e + 8);
	const civ3::ExplodeWork w(c, c.esi);
	auto done = [&](uint32_t r) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebx = pop(c);
		c.eax = r;
	};
	const uint32_t extra = w.extra_bits();
	if (extra >= c.ebx) {
		w.extra_bits() = extra - c.ebx;
		w.bit_buf() = shr(w.bit_buf(), c.ebx);
		return done(0);
	}
	w.bit_buf() = shr(w.bit_buf(), extra);
	c.edi = w.in_pos().addr;
	if (w.in_pos() == w.in_bytes()) {
		const uint32_t param = w.param();
		w.in_pos() = 0x800;
		const uint32_t got = civ3::call_indirect(c, w.read_buf(), {c.esi + explode_in_buf, c.edi, param}, self + 0x46);
		w.in_bytes() = got;
		if (!got) return done(1);
		w.in_pos() = 0;
	}
	const uint32_t pos = w.in_pos();
	uint32_t bits = rd8(c, c.esi + explode_in_buf + pos) << 8;
	w.in_pos() = pos + 1;
	bits |= w.bit_buf();
	const uint32_t now = w.extra_bits();
	w.bit_buf() = bits;
	w.bit_buf() = shr(bits, c.ebx - now);
	w.extra_bits() = now - c.ebx + 8;
	done(0);
}

uint32_t waste(rc::Cpu& c, uint32_t nbits, uint32_t ret) { return civ3::call(c, waste_bits, {c.esi, nbits}, ret); }

// decode_lit(work): the next literal: a byte below 0x100, a repetition's
// length + 0xfe, end_of_data or decode_error. A 1 bit starts a length, a 0
// bit a byte: 8 bits of it in binary mode, an ASCII code in ASCII mode.
void decode_lit(rc::Cpu& c) {
	constexpr uint32_t self = decode_lit_at;
	const uint32_t e = c.esp;
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = rd32(c, e + 4);
	push(c, c.edi);
	const civ3::ExplodeWork w(c, c.esi);
	auto done = [&](uint32_t r) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebx = pop(c);
		c.eax = r;
	};
	if (w.bit_buf() & 1) {
		if (waste(c, 1, self + 0x19)) return done(civ3::dcl::decode_error);
		c.edi = w.length_codes()[w.bit_buf() & 0xFF];
		c.ebx = c.esi + c.edi;
		if (waste(c, w.len_bits()[c.edi], self + 0x4c)) return done(civ3::dcl::decode_error);
		const uint32_t extra = w.ex_len_bits()[c.edi];
		if (extra) {
			c.ebx = (shl(1, extra) - 1) & w.bit_buf();
			// The input may end right after the end code's extra bits.
			if (waste(c, extra, self + 0x7c) && c.edi + c.ebx != 0x10e) return done(civ3::dcl::decode_error);
			c.edi = w.len_base()[c.edi] + c.ebx;
		}
		return done(c.edi + 0x100);
	}
	if (waste(c, 1, self + 0xb4)) return done(civ3::dcl::decode_error);
	if (w.mode() == civ3::dcl::binary) {
		c.edi = w.bit_buf() & 0xFF;
		return done(waste(c, 8, self + 0xdb) ? civ3::dcl::decode_error : c.edi);
	}
	const uint32_t low = w.bit_buf() & 0xFF;
	if (!low) {
		if (waste(c, 8, self + 0x166)) return done(civ3::dcl::decode_error);
		c.edi = w.ascii_codes_8()[w.bit_buf() & 0xFF];
	} else {
		c.edi = w.ascii_codes()[low];
		if (c.edi == 0xFF) {
			if (low & 0x3f) {
				if (waste(c, 4, self + 0x114)) return done(civ3::dcl::decode_error);
				c.edi = w.ascii_codes_4()[w.bit_buf() & 0xFF];
			} else {
				if (waste(c, 6, self + 0x13e)) return done(civ3::dcl::decode_error);
				c.edi = w.ascii_codes_6()[w.bit_buf() & 0x7F];
			}
		}
	}
	done(waste(c, w.ascii_bits()[c.edi], self + 0x196) ? civ3::dcl::decode_error : c.edi);
}

// decode_dist(work, length): a repetition's distance: the high bits by their
// code, then 2 low bits after a length of 2, dict_bits after the others; 0
// when the input ends.
void decode_dist(rc::Cpu& c) {
	constexpr uint32_t self = decode_dist_at;
	const uint32_t e = c.esp;
	push(c, c.esi);
	c.esi = rd32(c, e + 4);
	push(c, c.edi);
	const civ3::ExplodeWork w(c, c.esi);
	auto done = [&](uint32_t r) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.eax = r;
	};
	c.edi = w.dist_pos_codes()[w.bit_buf() & 0xFF];
	if (waste(c, w.dist_bits()[c.edi], self + 0x26)) return done(0);
	if (rd32(c, e + 8) == 2) {
		c.edi = c.edi << 2 | (w.bit_buf() & 3);
		if (waste(c, 2, self + 0x4c)) return done(0);
	} else {
		const uint32_t bits = w.dict_bits();
		c.edi = shl(c.edi, bits) | (w.dict_mask() & w.bit_buf());
		if (waste(c, bits, self + 0x6c)) return done(0);
	}
	done(c.edi + 1);
}

// expand(work): decodes to the end and writes the output 0x1000 bytes at a
// time, keeping the 0x1000 before them as the dictionary: end_of_data, or
// decode_error when the input ends early or a distance does.
void expand(rc::Cpu& c) {
	constexpr uint32_t self = expand_at;
	const uint32_t e = c.esp;
	c.esp -= 8;
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = rd32(c, e + 4);
	push(c, c.edi);
	push(c, c.ebp);
	const civ3::ExplodeWork w(c, c.esi);
	// The frame: the literal (a repetition's length while it is copied, then
	// the result), and the size of the last write.
	const uint32_t lit = e - 8, last = e - 4;
	c.edi = civ3::dcl::end_of_data;
	w.out_pos() = 0x1000;
	c.ebx = 0x100;
	for (;;) {
		wr32(c, lit, civ3::call(c, decode_lit, {c.esi}, self + 0x22));
		if (rd32(c, lit) >= c.edi) break;
		if (rd32(c, lit) < c.ebx) {
			wr8(c, c.esi + explode_out_buf + w.out_pos(), rd32(c, lit));
			++w.out_pos();
		} else {
			wr32(c, lit, rd32(c, lit) - 0xfe);
			const uint32_t dist = civ3::call(c, decode_dist, {c.esi, rd32(c, lit)}, self + 0x54);
			if (!dist) {
				wr32(c, lit, civ3::dcl::decode_error);
				break;
			}
			c.ebp = w.out_pos();
			uint32_t to = c.ebp + c.esi + explode_out_buf, from = to - dist;
			w.out_pos() = rd32(c, lit) + c.ebp;
			// Byte by byte: a repetition overlaps its source when it is
			// longer than its distance.
			for (uint32_t n = rd32(c, lit); n; --n) wr8(c, to++, rd8(c, from++));
			wr32(c, lit, 0);
		}
		if (w.out_pos() >= 0x2000) {
			c.ebp = c.esi + explode_out_buf + 0x1000;
			const uint32_t param = w.param();
			wr32(c, lit, 0x1000);
			civ3::call_indirect(c, w.write_buf(), {c.ebp, lit, param}, self + 0x9f);
			civ3::call(c, copy, {c.esi + explode_out_buf, c.ebp, w.out_pos() - 0x1000}, self + 0xb5);
			w.out_pos() -= 0x1000;
		}
	}
	wr32(c, last, w.out_pos() - 0x1000);
	civ3::call_indirect(c, w.write_buf(), {c.esi + explode_out_buf + 0x1000, last, w.param()}, self + 0xeb);
	const uint32_t r = rd32(c, lit);
	pop_ebp_edi_esi_ebx(c);
	c.esp += 8;
	c.eax = r;
}

// gen_decode_tabs(count, bits, codes, table): for each of `count` codes,
// whose bits come least significant first, the entries of the 256 that its
// bits start, from the last code to the first.
void gen_decode_tabs(rc::Cpu& c) {
	const uint32_t count = civ3::arg(c, 0), bits = civ3::arg(c, 1), codes = civ3::arg(c, 2), table = civ3::arg(c, 3);
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	push(c, c.ebp);
	for (int32_t i = static_cast<int32_t>(count) - 1; i >= 0; --i) {
		const uint32_t step = shl(1, rd8(c, bits + i));
		uint32_t k = rd8(c, codes + i);
		do {
			wr8(c, table + k, static_cast<uint32_t>(i));
			k += step;
		} while (k < 0x100);
	}
	pop_ebp_edi_esi_ebx(c);
}

// gen_asc_tabs(work): the ASCII literals' decoding tables. A code of up to
// 8 bits fills ascii_codes; a longer one marks its low 8 bits there with
// 0xff and fills the table of its remaining bits, after 4 or 6 low bits
// (when its low byte is not 0) or 8 zero bits, whose count it takes off its
// length in ascii_bits.
void gen_asc_tabs(rc::Cpu& c) {
	const uint32_t work = civ3::arg(c, 0);
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	push(c, c.ebp);
	const civ3::ExplodeWork w(c, work);
	const uint32_t codes = civ3::globals::explode_ascii_codes;
	uint32_t ch = 0xFF;
	for (uint32_t a = codes + 2 * 0xFF; a >= codes; a -= 2, --ch) {
		const uint32_t bits_at = w.ascii_bits()[ch].addr;
		uint32_t bits = rd8(c, bits_at);
		const uint32_t code = rd16(c, a);
		uint32_t table, k, end;
		if (bits <= 8) {
			table = w.ascii_codes().addr, k = code, end = 0x100;
		} else if (code & 0xFF) {
			wr8(c, w.ascii_codes()[code & 0xFF].addr, 0xFF);
			if (code & 0x3f) {
				bits -= 4, table = w.ascii_codes_4().addr, k = code >> 4, end = 0x100;
			} else {
				bits -= 6, table = w.ascii_codes_6().addr, k = code >> 6, end = 0x80;
			}
			wr8(c, bits_at, bits);
		} else {
			bits -= 8, table = w.ascii_codes_8().addr, k = code >> 8, end = 0x100;
			wr8(c, bits_at, bits);
		}
		const uint32_t step = shl(1, bits & 0xFF);
		do {
			wr8(c, table + k, ch);
			k += step;
		} while (k < end);
	}
	pop_ebp_edi_esi_ebx(c);
}

// The registers that the library's functions and the callbacks push (the
// game's push esi and edi), whose slots later code may read: implode and
// explode set them for their calls as the original leaves them, and give the
// caller's back when they return. They call `depth` bytes below the entry
// esp, below the slots where the original saves them.
struct CallerRegisters {
	rc::Cpu& c;
	const uint32_t ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	~CallerRegisters() {
		c.ebx = ebx;
		c.esi = esi;
		c.edi = edi;
		c.ebp = ebp;
	}
};
constexpr uint32_t implode_depth = 16, explode_depth = 12;

} // namespace

// crc32(buffer, &size, &crc): the CRC-32 of the buffer's bytes, continued
// from *crc, by the reflected polynomial's table but without the usual
// inversions before and after. *crc is left alone: the result is returned.
CIV3_CDECL(crc32) {
	const uint32_t buffer = A(0), size = rd32(c, A(1));
	uint32_t crc = rd32(c, A(2));
	for (uint32_t k = 0; k < size; ++k)
		crc = rd32(c, civ3::globals::dcl_crc_table + 4 * ((rd8(c, buffer + k) ^ crc) & 0xFF)) ^ crc >> 8;
	return crc;
}

// implode(read_buf, write_buf, work, param, &mode, &dict_size): compresses
// what read_buf gives into what it passes write_buf, both called with
// `param`. Sets up the codes of the mode, binary (8-bit literals) or ASCII
// (the literals' own codes), and of the lengths; 0, or invalid_dictsize or
// invalid_mode.
CIV3_CDECL(implode) {
	const uint32_t work = A(2), mode = A(4), dict_size = A(5);
	const civ3::ImplodeWork w(c, work);
	w.read_buf() = A(0);
	w.write_buf() = A(1);
	w.dict_size() = rd32(c, dict_size);
	w.mode() = rd32(c, mode);
	w.param() = A(3);
	w.dict_bits() = 4;
	w.dict_mask() = 0xf;
	// The size and the mode are read again after those writes, as the
	// original reads them.
	switch (rd32(c, dict_size)) {
	case 0x1000:
		++w.dict_bits();
		w.dict_mask() |= 0x20;
		[[fallthrough]];
	case 0x800:
		++w.dict_bits();
		w.dict_mask() |= 0x10;
		[[fallthrough]];
	case 0x400:
		break;
	default:
		return civ3::dcl::invalid_dictsize;
	}
	// The literals' codes are shifted left by one: a 0 bit before them, as
	// the lengths' have a 1 bit.
	uint32_t i = 0;
	switch (rd32(c, mode)) {
	case civ3::dcl::binary:
		for (; i < 0x100; ++i) {
			w.code_bits()[i] = 9;
			w.codes()[i] = static_cast<uint16_t>(2 * i);
		}
		break;
	case civ3::dcl::ascii:
		for (; i < 0x100; ++i) {
			w.code_bits()[i] = static_cast<uint8_t>(rd8(c, civ3::globals::implode_ascii_bits + i) + 1);
			w.codes()[i] = static_cast<uint16_t>(2 * rd16(c, civ3::globals::implode_ascii_codes + 2 * i));
		}
		break;
	default:
		return civ3::dcl::invalid_mode;
	}
	// The lengths' codes: a 1 bit, the code of the lengths' group, then the
	// length's offset in the group in the group's extra bits.
	uint32_t group = 0;
	for (uint32_t k = 0; k < 16; ++k) {
		const uint32_t extra = rd8(c, civ3::globals::implode_ex_len_bits + k),
		               bits = rd8(c, civ3::globals::implode_len_bits + k) + 1,
		               code = rd8(c, civ3::globals::implode_len_codes + k);
		group = shl(1, extra);
		for (uint32_t offset = 0; offset < group; ++offset, ++i) {
			w.code_bits()[i] = static_cast<uint8_t>(extra + bits);
			w.codes()[i] = static_cast<uint16_t>(shl(offset, bits & 0xFF) | code << 1 | 1);
		}
	}
	// copy and write_cmp_data push the registers as the original's loops
	// leave them: the last group's size, the work buffer and the end of the
	// codes.
	const CallerRegisters caller{c};
	c.ebx = c.ebp = group;
	c.esi = work;
	c.edi = w.codes()[i].addr;
	civ3::call_at(c, implode_depth, copy, {w.dist_codes().addr, civ3::globals::implode_dist_codes, 0x40});
	civ3::call_at(c, implode_depth, copy, {w.dist_bits().addr, civ3::globals::implode_dist_bits, 0x40});
	civ3::call_at(c, implode_depth, write_cmp_data, {work});
	return civ3::dcl::ok;
}

// explode(read_buf, write_buf, work, param): decompresses what read_buf
// gives, a header of the mode and the dictionary's bits and the codes after
// it, into what it passes write_buf; 0, or bad_data, invalid_dictsize,
// invalid_mode or aborted (the data ended early or is corrupt).
CIV3_CDECL(explode) {
	const uint32_t work = A(2);
	const civ3::ExplodeWork w(c, work);
	// The read callback and the library's functions push the registers: the
	// work buffer, its input and the field or table the original fills next.
	const CallerRegisters caller{c};
	c.esi = work;
	c.ebx = w.in_buf().addr;
	c.edi = w.in_pos().addr;
	w.read_buf() = A(0);
	w.write_buf() = A(1);
	w.param() = A(3);
	w.in_pos() = 0x800;
	const uint32_t got =
		civ3::call_indirect_at(c, explode_depth, w.read_buf(), {w.in_buf().addr, w.in_pos().addr, w.param()});
	w.in_bytes() = got;
	if (got <= 4) return civ3::dcl::bad_data;
	w.mode() = w.in_buf()[0];
	w.dict_bits() = w.in_buf()[1];
	w.bit_buf() = w.in_buf()[2];
	w.extra_bits() = 0;
	w.in_pos() = 3;
	const uint32_t dict_bits = w.dict_bits();
	if (dict_bits < 4 || dict_bits > 6) return civ3::dcl::invalid_dictsize;
	w.dict_mask() = 0xFFFFu >> (16 - dict_bits);
	switch (w.mode()) {
	case civ3::dcl::binary:
		break;
	case civ3::dcl::ascii:
		civ3::call_at(c, explode_depth, copy, {w.ascii_bits().addr, civ3::globals::explode_ascii_bits, 0x100});
		civ3::call_at(c, explode_depth, gen_asc_tabs, {work});
		break;
	default:
		return civ3::dcl::invalid_mode;
	}
	c.edi = w.len_bits().addr;
	civ3::call_at(c, explode_depth, copy, {w.len_bits().addr, civ3::globals::explode_len_bits, 0x10});
	civ3::call_at(c, explode_depth, gen_decode_tabs,
	              {0x10, w.len_bits().addr, civ3::globals::explode_len_codes, w.length_codes().addr});
	civ3::call_at(c, explode_depth, copy, {w.ex_len_bits().addr, civ3::globals::explode_ex_len_bits, 0x10});
	c.edi = w.dist_bits().addr;
	civ3::call_at(c, explode_depth, copy, {w.len_base().addr, civ3::globals::explode_len_base, 0x20});
	civ3::call_at(c, explode_depth, copy, {w.dist_bits().addr, civ3::globals::explode_dist_bits, 0x40});
	civ3::call_at(c, explode_depth, gen_decode_tabs,
	              {0x40, w.dist_bits().addr, civ3::globals::explode_dist_codes, w.dist_pos_codes().addr});
	const uint32_t r = civ3::call_at(c, explode_depth, expand, {work});
	return r == civ3::dcl::decode_error ? civ3::dcl::aborted : civ3::dcl::ok;
}
