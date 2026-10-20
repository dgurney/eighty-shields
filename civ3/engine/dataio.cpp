// The serialisation base class, DataIO (docs/re/saves.md, "Records"): its
// constructor and destructor, the block a record holds (set_block), the
// record's write and read, the dispatch between them (serialize), its sizes
// and its error message. Every record of a saved game and a scenario goes
// through them.
//
// The code is the same in both releases. The functions run inside the save
// and the load, whose frames are below them, so they keep the original's
// frames and registers (override.h, civ3::push).

#include "civ3/engine/dataio.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(dataio_fail);

namespace {

using civ3::DataIO;

// MMIO_TOUPPER, which the constructor's FOURCC is made with.
constexpr uint32_t mmio_toupper = 0x10;
// MessageBoxA's arguments: no owner window, and MB_OK.
constexpr uint32_t no_window = 0, mb_ok = 0;

// `mov edx, ecx; shr ecx, 2; rep movsd; mov ecx, edx; and ecx, 3; rep movsb`
// of `n` bytes from src to dst, with the recompiled code's string
// instructions: forwards, so a destination above an overlapping source
// reads what the copy wrote.
void movs(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	c.esi = src;
	c.edi = dst;
	c.edx = n;
	c.ecx = n >> 2;
	rc::rep_movs<uint32_t>(c, c.mem, c.eax, c.ecx, c.esi, c.edi);
	c.ecx = n & 3;
	rc::rep_movs<uint8_t>(c, c.mem, c.eax, c.ecx, c.esi, c.edi);
}

} // namespace

// The constructor: no block, and the FOURCC "XXXX", which the derived
// classes' constructors replace. It leaves last_error alone.
CIV3_THISCALL(dataio_construct, 0) {
	constexpr uint32_t self = civ3::entries::dataio_construct;
	const DataIO io(c, c.ecx);
	civ3::push(c, c.esi);
	c.esi = io.addr;
	c.eax = 0;
	io.vtable() = civ3::globals::dataio_vtable;
	io.block_begin().set(0);
	io.block_end().set(0);
	io.size() = 0;
	io.reserved() = 0;
	io.fourcc() = civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_xxxx, mmio_toupper},
	                                self + 0x24);
	c.esi = civ3::pop(c);
	return io.addr;
}

// The destructor, which only puts the base's vtable back; eax is the
// caller's.
CIV3_THISCALL(dataio_destruct, 0) {
	DataIO(c, c.ecx).vtable() = civ3::globals::dataio_vtable;
	return c.eax;
}

// set_block(begin, last, last_size): the block from `begin` to the end of the
// field at `last`, which is `last_size` bytes. 0, or 1 without a change when
// an argument is 0 or `begin` is above `last` (compared signed).
CIV3_THISCALL(dataio_set_block, 3) {
	const DataIO io(c, c.ecx);
	const uint32_t begin = A(0), last = A(1), last_size = A(2);
	c.edx = begin;
	civ3::push(c, c.esi);
	uint32_t r = 1;
	if (begin && last && last_size && static_cast<int32_t>(begin) <= static_cast<int32_t>(last)) {
		io.block_end().set(last);
		io.block_begin().set(begin);
		io.size() = static_cast<int32_t>(last - begin + last_size);
		r = 0;
	}
	c.esi = civ3::pop(c);
	return r;
}

// serialize(write, bytes): the record written at `bytes` if the low byte of
// `write` is not 0, else read from there, through the vtable.
CIV3_THISCALL(dataio_serialize, 2) {
	constexpr uint32_t self = civ3::entries::dataio_serialize;
	const uint8_t write = static_cast<uint8_t>(A(0));
	const uint32_t bytes = A(1);
	c.edx = bytes;
	c.eax = DataIO(c, c.ecx).vtable();
	return write ? civ3::call_thiscall(c, rc::rd32(c.mem, c.eax + DataIO::write), c.ecx, {bytes}, self + 0x12)
	             : civ3::call_thiscall(c, rc::rd32(c.mem, c.eax + DataIO::read), c.ecx, {bytes}, self + 0x18);
}

// write(bytes): the record at `bytes`, its FOURCC, its size and the block,
// and its size with the header; 0 without a block or with a size below 1.
CIV3_THISCALL(dataio_write, 1) {
	const DataIO io(c, c.ecx);
	c.eax = io.addr;
	c.ecx = static_cast<uint32_t>(io.size().get());
	if (static_cast<int32_t>(c.ecx) <= 0) return 0;
	c.ecx = io.block_begin().get();
	if (!c.ecx) return 0;
	const uint32_t bytes = A(0);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	// Each field is read again after the writes before it, as the original
	// reads it.
	rc::wr32(c.mem, bytes, io.fourcc());
	rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()));
	const uint32_t n = static_cast<uint32_t>(io.size().get());
	movs(c, bytes + DataIO::header, io.block_begin().get(), n);
	const uint32_t r = static_cast<uint32_t>(io.size().get()) + DataIO::header;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// read(bytes): the record at `bytes` into the block, as much of it as both
// have, and the record's size with the header, which can be larger than
// what it copied. A record of another FOURCC fails with a system error
// (dataio_fail(0, 3) takes 0 for "no code"). 0 without a block, with a size
// below 1 or with another FOURCC. A negative size in the record faults, as
// in the original.
CIV3_THISCALL(dataio_read, 1) {
	constexpr uint32_t self = civ3::entries::dataio_read;
	const DataIO io(c, c.ecx);
	const uint32_t bytes = A(0);
	civ3::push(c, c.esi);
	c.esi = io.addr;
	civ3::push(c, c.edi);
	c.ecx = static_cast<uint32_t>(io.size().get());
	if (io.size() > 0) {
		c.edi = io.block_begin().get();
		if (c.edi) {
			c.edx = bytes;
			civ3::push(c, c.ebx);
			c.eax = rc::rd32(c.mem, bytes);
			const bool same = io.fourcc() == c.eax;
			civ3::pop(c);
			if (same) {
				c.eax = rc::rd32(c.mem, bytes + 4);
				if (static_cast<int32_t>(c.eax) <= static_cast<int32_t>(c.ecx)) c.ecx = c.eax;
				const uint32_t r = c.eax + DataIO::header;
				movs(c, c.edi, bytes + DataIO::header, c.ecx);
				c.edi = civ3::pop(c);
				c.esi = civ3::pop(c);
				return r;
			}
			civ3::call_import(c, civ3::imports::OutputDebugStringA, {civ3::globals::str_fourcc_mismatch},
			                  self + 0x2c);
			c.ecx = io.addr;
			civ3::call(c, civ3_dataio_fail, {0, DataIO::out_of_sync}, self + 0x37);
		}
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return 0;
}

// fail(has_code, code): sets last_error and shows "DataIO operation <what>:
// <FOURCC>" in a message box. The error is `code`, or past_end when it is 0;
// without has_code it is system. Any error but past_end and out_of_sync is
// shown as a system error. Returns MessageBoxA's result.
CIV3_THISCALL(dataio_fail, 2) {
	constexpr uint32_t self = civ3::entries::dataio_fail;
	const DataIO io(c, c.ecx);
	const uint32_t has_code = A(0), code = A(1);
	c.esp -= 0x108;
	// The FOURCC as a string, and the message, in the frame.
	const uint32_t name = c.esp, text = c.esp + 8;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = io.addr;
	c.esi = !has_code ? DataIO::system : code ? code : DataIO::past_end;
	c.eax = io.fourcc();
	rc::wr8(c.mem, name + 4, 0);
	rc::wr32(c.mem, name, c.eax);
	uint32_t format;
	if (c.esi == DataIO::past_end) {
		c.eax = text;
		c.edx = name;
		format = civ3::globals::str_past_end;
	} else if (c.esi == DataIO::out_of_sync) {
		c.eax = name;
		c.ecx = text;
		format = civ3::globals::str_out_of_sync;
	} else {
		c.eax = c.esi - DataIO::out_of_sync;
		c.ecx = name;
		c.edx = text;
		format = civ3::globals::str_system_error;
	}
	civ3::call(c, civ3_sprintf, {text, format, name}, self + 0x75);
	c.ecx = text;
	io.last_error() = static_cast<int32_t>(c.esi);
	const uint32_t r = civ3::call_import(c, civ3::imports::MessageBoxA,
	                                     {no_window, text, civ3::globals::str_dataio_error, mb_ok}, self + 0x8f);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.esp += 0x108;
	return r;
}

// The record's size with its header (the vtable's record_size in the classes
// with one block).
CIV3_THISCALL(dataio_record_size, 0) { return static_cast<uint32_t>(DataIO(c, c.ecx).size().get()) + DataIO::header; }

// The block's size. The linker shares its code with another class's method,
// whose vtables hold it.
CIV3_THISCALL(dataio_size, 0) { return static_cast<uint32_t>(DataIO(c, c.ecx).size().get()); }
