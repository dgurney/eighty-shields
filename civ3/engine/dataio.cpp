// The serialisation base class, DataIO (docs/re/saves.md, "Records"): its
// constructor and destructor, the block a record holds (set_block), the
// record's write and read, the dispatch between them (serialize), its sizes
// and its error message. Every record of a saved game and a scenario goes
// through them.
//
// The code is the same in both releases. The functions run inside the save
// and the load, whose frames are below them, so they leave there what later
// code reads of the original's frames (tools/recomp/data/kept.json), and the
// error message's callees see the registers the original holds, which they
// save.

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

// `rep movsd` then `rep movsb` of `n` bytes from src to dst: forwards, so a
// destination above an overlapping source reads what the copy wrote.
void copy(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	uint32_t eax = 0, count = n >> 2;
	rc::rep_movs<uint32_t>(c, c.mem, eax, count, src, dst);
	count = n & 3;
	rc::rep_movs<uint8_t>(c, c.mem, eax, count, src, dst);
}

// An import called `depth` bytes below the entry esp, where the original's
// call writes its arguments.
uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args) {
	return civ3::call_indirect_at(c, depth, rc::rd32(c.mem, slot), args);
}

} // namespace

// The constructor: no block, and the FOURCC "XXXX", which the derived
// classes' constructors replace. It leaves last_error alone.
CIV3_THISCALL(dataio_construct, 0) {
	const DataIO io(c, c.ecx);
	io.vtable() = civ3::globals::dataio_vtable;
	io.block_begin().set(0);
	io.block_end().set(0);
	io.size() = 0;
	io.reserved() = 0;
	io.fourcc() = import_at(c, 4, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_xxxx, mmio_toupper});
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
	if (!begin || !last || !last_size || static_cast<int32_t>(begin) > static_cast<int32_t>(last)) return 1;
	io.block_end().set(last);
	io.block_begin().set(begin);
	io.size() = static_cast<int32_t>(last - begin + last_size);
	return 0;
}

// serialize(write, bytes): the record written at `bytes` if the low byte of
// `write` is not 0, else read from there, through the vtable.
CIV3_THISCALL(dataio_serialize, 2) {
	const bool write = static_cast<uint8_t>(A(0)) != 0;
	return civ3::call_virtual(c, c.ecx, write ? DataIO::write : DataIO::read, {A(1)});
}

// write(bytes): the record at `bytes`, its FOURCC, its size and the block,
// and its size with the header; 0 without a block or with a size below 1.
// Each field is read again after the writes before it, as the original reads
// it, for a record that overlaps the object.
CIV3_THISCALL(dataio_write, 1) {
	const DataIO io(c, c.ecx);
	const uint32_t bytes = A(0);
	if (io.size() <= 0 || !io.block_begin().get()) return 0;
	rc::wr32(c.mem, bytes, io.fourcc());
	rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()));
	const uint32_t n = static_cast<uint32_t>(io.size().get());
	copy(c, bytes + DataIO::header, io.block_begin().get(), n);
	return static_cast<uint32_t>(io.size().get()) + DataIO::header;
}

// read(bytes): the record at `bytes` into the block, as much of it as both
// have, and the record's size with the header, which can be larger than
// what it copied. A record of another FOURCC fails with a system error
// (dataio_fail(0, 3) takes 0 for "no code"). 0 without a block, with a size
// below 1 or with another FOURCC. A negative size in the record faults, as
// in the original. Later code reads the ebx that the original saves to
// compare the FOURCCs (GOG's).
CIV3_THISCALL(dataio_read, 1) {
	const DataIO io(c, c.ecx);
	const uint32_t bytes = A(0);
	const int32_t size = io.size();
	if (size <= 0) return 0;
	const uint32_t block = io.block_begin().get();
	if (!block) return 0;
	civ3::leave(c, -0xc, c.ebx);
	if (io.fourcc() != rc::rd32(c.mem, bytes)) {
		import_at(c, 8, civ3::imports::OutputDebugStringA, {civ3::globals::str_fourcc_mismatch});
		c.ecx = io.addr;
		civ3::call_at(c, 8, civ3_dataio_fail, {0, DataIO::out_of_sync});
		return 0;
	}
	const auto recorded = static_cast<int32_t>(rc::rd32(c.mem, bytes + 4));
	copy(c, block, bytes + DataIO::header, static_cast<uint32_t>(recorded <= size ? recorded : size));
	return static_cast<uint32_t>(recorded) + DataIO::header;
}

// fail(has_code, code): sets last_error and shows "DataIO operation <what>:
// <FOURCC>" in a message box. The error is `code`, or past_end when it is 0;
// without has_code it is system. Any error but past_end and out_of_sync is
// shown as a system error. Returns MessageBoxA's result.
CIV3_THISCALL(dataio_fail, 2) {
	constexpr uint32_t depth = 0x110;
	const DataIO io(c, c.ecx);
	const uint32_t has_code = A(0), code = A(1);
	const uint32_t error = !has_code ? DataIO::system : code ? code : DataIO::past_end;
	// The FOURCC as a string, and the message, in the frame, as sprintf
	// writes them there.
	const uint32_t name = c.esp - 0x108, text = c.esp - 0x100;
	rc::wr32(c.mem, name, io.fourcc());
	rc::wr8(c.mem, name + 4, 0);
	const uint32_t format = error == DataIO::past_end      ? civ3::globals::str_past_end
	                        : error == DataIO::out_of_sync ? civ3::globals::str_out_of_sync
	                                                       : civ3::globals::str_system_error;
	{
		// sprintf's callees save esi and edi, which hold the error and the
		// object.
		const civ3::Holding esi(c, &rc::Cpu::esi, error), edi(c, &rc::Cpu::edi, io.addr);
		civ3::call_at(c, depth, civ3_sprintf, {text, format, name});
	}
	io.last_error() = static_cast<int32_t>(error);
	return import_at(c, depth, civ3::imports::MessageBoxA, {no_window, text, civ3::globals::str_dataio_error, mb_ok});
}

// The record's size with its header (the vtable's record_size in the classes
// with one block).
CIV3_THISCALL(dataio_record_size, 0) { return static_cast<uint32_t>(DataIO(c, c.ecx).size().get()) + DataIO::header; }

// The block's size. The linker shares its code with another class's method,
// whose vtables hold it.
CIV3_THISCALL(dataio_size, 0) { return static_cast<uint32_t>(DataIO(c, c.ecx).size().get()); }
