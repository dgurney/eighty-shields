// The serialisation base class, DataIO: its
// constructor and destructor, the block a record holds (set_block), the
// record's write and read, the dispatch between them (serialize), its sizes
// and its error message. Every record of a saved game and a scenario goes
// through them.

#include "civ3/engine/native/dataio.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_dataio_error, "DataIO Error");
CIV3_STRING(str_out_of_sync, "DataIO operation Out of sync: %s");
CIV3_STRING(str_past_end, "DataIO operation past End of File: %s");
CIV3_STRING(str_system_error, "DataIO operation System Error: %s");

} // namespace source_literals
} // namespace

#include "platform/dialog.h"
#include "platform/process.h"
#include "civ3/crt/format.h"

namespace {

using civ3::DataIO;

// MessageBoxA's arguments: no owner window, and MB_OK.
constexpr uint32_t no_window = 0, mb_ok = 0;

} // namespace

// The constructor: no block, and the FOURCC "XXXX", which the derived
// classes' constructors replace. It leaves last_error alone.
civ3::DataIO civ3::engine::dataio_construct(rc::Cpu&, const DataIO io) {
	io.vtable() = CIV3_VTABLE(dataio_vtable);
	io.block_begin().set(0);
	io.block_end().set(0);
	io.size() = 0;
	io.reserved() = 0;
	io.fourcc() = civ3::fourcc("XXXX");
	return io;
}
CIV3_ADAPTER(dataio_construct, civ3::engine::dataio_construct);

// operator=: the other's fields after the vtable. `this`.
DataIO civ3::engine::dataio_assign(rc::Cpu&, DataIO io, DataIO other) {
	io.last_error() = other.last_error().get();
	io.fourcc() = other.fourcc().get();
	io.size() = other.size().get();
	io.reserved() = other.reserved().get();
	io.block_begin().set(other.block_begin().get());
	io.block_end().set(other.block_end().get());
	return io;
}
CIV3_ADAPTER(dataio_assign, civ3::engine::dataio_assign);

// The destructor, which only puts the base's vtable back; eax is the
// caller's.
void civ3::engine::dataio_destruct(rc::Cpu&, DataIO io) {
	io.vtable() = CIV3_VTABLE(dataio_vtable);
}
CIV3_ADAPTER(dataio_destruct, civ3::engine::dataio_destruct);

// set_block(begin, last, last_size): the block from `begin` to the end of the
// field at `last`, which is `last_size` bytes. 0, or 1 without a change when
// an argument is 0 or `begin` is above `last` (compared signed).
uint32_t civ3::engine::dataio_set_block(rc::Cpu&, DataIO io, gaddr<void> first, gaddr<void> end, uint32_t last_size) {
	const gaddr<void> begin = first, last = end;
	if (!begin || !last || !last_size || civ3::above_signed(begin, last)) return 1;
	io.block_end().set(last.as<uint8_t>());
	io.block_begin().set(begin.as<uint8_t>());
	io.size() = static_cast<int32_t>(static_cast<uint32_t>(last.as<uint8_t>() - begin.as<uint8_t>()) + last_size);
	return 0;
}
CIV3_ADAPTER(dataio_set_block, civ3::engine::dataio_set_block);

// serialize(write, bytes): the record written at `bytes` if the low byte of
// `write` is not 0, else read from there, through the vtable.
uint32_t civ3::engine::dataio_serialize(rc::Cpu& c, DataIO io, bool write, gaddr<void> bytes) {
	return write ? io.write(c, bytes) : io.read(c, bytes);
}
CIV3_ADAPTER(dataio_serialize, civ3::engine::dataio_serialize);

// write(bytes): the record at `bytes`, its FOURCC, its size and the block,
// and its size with the header; 0 without a block or with a size below 1.
// Each field is read again after the writes before it, as the original reads
// it, for a record that overlaps the object.
uint32_t civ3::engine::dataio_write(rc::Cpu& c, const civ3::DataIO io, gaddr<void> bytes) {
	if (io.size() <= 0 || !io.block_begin().get()) return 0;
	const Bytes record(c, bytes);
	record.at<uint32_t>(0) = io.fourcc().get();
	record.at<int32_t>(4) = io.size().get();
	const uint32_t n = static_cast<uint32_t>(io.size().get());
	(record + DataIO::header).copy_forward(c, Bytes(io.block_begin()), n);
	return static_cast<uint32_t>(io.size().get()) + DataIO::header;
}
CIV3_ADAPTER(dataio_write, civ3::engine::dataio_write);

// read(bytes): the record at `bytes` into the block, as much of it as both
// have, and the record's size with the header, which can be larger than
// what it copied. A record of another FOURCC fails with a system error
// (dataio_fail(0, 3) takes 0 for "no code"). 0 without a block, with a size
// below 1 or with another FOURCC. A negative size in the record faults, as
// in the original.
uint32_t civ3::engine::dataio_read(rc::Cpu& c, const civ3::DataIO io, gaddr<void> bytes) {
	const int32_t size = io.size();
	if (size <= 0) return 0;
	const gaddr<uint8_t> block = io.block_begin().get();
	if (!block) return 0;
	const Bytes record(c, bytes);
	if (io.fourcc() != record.at<uint32_t>(0).get()) {
		platform::process::debug_output(c, civ3::to_platform(::civ3::source_literals::str_fourcc_mismatch.ptr()));
		direct<dataio_fail>(c, io, 0u, DataIO::out_of_sync);
		return 0;
	}
	const int32_t recorded = record.at<int32_t>(4);
	Bytes(c, block).copy_forward(c, record + DataIO::header, static_cast<uint32_t>(recorded <= size ? recorded : size));
	return static_cast<uint32_t>(recorded) + DataIO::header;
}
CIV3_ADAPTER(dataio_read, civ3::engine::dataio_read);

// fail(has_code, code): sets last_error and shows "DataIO operation <what>:
// <FOURCC>" in a message box. The error is `code`, or past_end when it is 0;
// without has_code it is system. Any error but past_end and out_of_sync is
// shown as a system error. Returns MessageBoxA's result.
uint32_t civ3::engine::dataio_fail(rc::Cpu& c, DataIO io, uint32_t has_code, uint32_t code) {
	constexpr uint32_t depth = 0x108;
	const uint32_t error = !has_code ? static_cast<uint32_t>(DataIO::system)
	                       : code    ? code
	                                 : static_cast<uint32_t>(DataIO::past_end);
	// The FOURCC as a string, and the message, which sprintf writes, in the
	// frame, and the calls below them.
	const Frame frame(c);
	const gaddr<uint32_t> name = frame.local<uint32_t>(depth).ptr();
	const gaddr<uint8_t> text = frame.local<uint8_t>(0x100).ptr();
	deref(c, name) = io.fourcc().get();
	frame.local<uint8_t>(depth - 4) = 0;
	const gaddr<const char> format = error == DataIO::past_end      ? ::source_literals::str_past_end.ptr()
	                        : error == DataIO::out_of_sync ? ::source_literals::str_out_of_sync.ptr()
	                                                       : ::source_literals::str_system_error.ptr();
	civ3::crt::format(c, text.as<char>(), format, civ3::crt::string_arg(c, name.as<const char>()));
	io.last_error() = static_cast<int32_t>(error);
	return civ3::platform_at<platform::dialog::message>(c, depth, no_window, civ3::to_platform(text), civ3::to_platform(::source_literals::str_dataio_error.ptr()), mb_ok);
}
CIV3_ADAPTER(dataio_fail, civ3::engine::dataio_fail);

// The record's size with its header (the vtable's record_size in the classes
// with one block).
uint32_t civ3::engine::dataio_record_size(rc::Cpu&, DataIO io) {
	return static_cast<uint32_t>(io.size().get()) + DataIO::header;
}
CIV3_ADAPTER(dataio_record_size, civ3::engine::dataio_record_size);

// The block's size. The linker shares its code with another class's method,
// whose vtables hold it.
uint32_t civ3::engine::dataio_size(rc::Cpu&, DataIO io) { return static_cast<uint32_t>(io.size().get()); }
CIV3_ADAPTER(dataio_size, civ3::engine::dataio_size);
