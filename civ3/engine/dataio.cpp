// The serialisation base class, DataIO: its
// constructor and destructor, the block a record holds (set_block), the
// record's write and read, the dispatch between them (serialize), its sizes
// and its error message. Every record of a saved game and a scenario goes
// through them.

#include "civ3/engine/native/dataio.h"
#include "platform/log.h"
#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/engine/saved_fields.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/palace.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/tutorial.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/advisor_foreign.h"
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

#if defined(__clang__)
#if __has_feature(memory_sanitizer)
#include <sanitizer/msan_interface.h>
#endif
#endif

namespace {

using civ3::DataIO;

// MessageBoxA's arguments: no owner window, and MB_OK.
constexpr uint32_t no_window = 0, mb_ok = 0;

// DataIO assignment copies the range pointers verbatim. In particular a
// city's improvements can still point at another CityBuildings' count.
// Resolve the fields relative to that block's first member.
template <class V>
bool transfer_block(DataIO io, const civ3::SavedRange<V>& range, civ3::Bytes payload, uint32_t count, bool writing) {
	const V owner = civ3::cast<V>(civ3::Bytes(io.block_begin()) - range.native_first);
	if (writing) payload.fill(0, count);
	civ3::detail::visit_saved_fields(owner, range.first, range.first + count, payload,
		[writing](civ3::Bytes field, civ3::Bytes file, uint32_t size) {
			if (writing) file.copy(field, size);
			else field.copy(file, size);
		});
	return true;
}

bool transfer_object_fields(DataIO io, civ3::Bytes payload, uint32_t count, bool writing) {
	const civ3::Vtable table = io.vtable();
	if (table == CIV3_VTABLE(main_screen_cnsl_vtable)) {
		civ3::ui::console_fields(io, {payload, count, writing});
		return true;
	}
	if (table == CIV3_VTABLE(bitmap_vtable))
		return transfer_block(io, civ3::bitmap_block, payload, count, writing);
	if (table == CIV3_VTABLE(city_buildings_vtable))
		return transfer_block(io, civ3::city_buildings_block, payload, count, writing);
	if (table == CIV3_VTABLE(citizen_vtable))
		return transfer_block(io, civ3::citizen_block, payload, count, writing);
	if (table == CIV3_VTABLE(continent_vtable))
		return transfer_block(io, civ3::continent_block, payload, count, writing);
	if (table == CIV3_VTABLE(culture_vtable))
		return transfer_block(io, civ3::culture_block, payload, count, writing);
	if (table == CIV3_VTABLE(espionage_base_vtable) || table == CIV3_VTABLE(espionage_vtable_1) || table == CIV3_VTABLE(espionage_vtable_2))
		return transfer_block(io, civ3::espionage_block, payload, count, writing);
	if (table == CIV3_VTABLE(palace_vtable))
		return transfer_block(io, civ3::palace_block, payload, count, writing);
	if (table == CIV3_VTABLE(tutorial_vtable))
		return transfer_block(io, civ3::tutorial_block, payload, count, writing);
	if (table == CIV3_VTABLE(foreign_advisor_dataio_vtable))
		return transfer_block(io, civ3::foreign_block, payload, count, writing);
	if (table == CIV3_VTABLE(mp_object_vtable))
		return transfer_block(io, civ3::mp_object_block, payload, count, writing);
	const bool airbase = table == CIV3_VTABLE(airfield_vtable);
	if (!airbase && table != CIV3_VTABLE(colony_vtable) && table != CIV3_VTABLE(outpost_vtable) &&
	    table != CIV3_VTABLE(radar_tower_vtable) && table != CIV3_VTABLE(victory_location_vtable)) return false;
	// Placement writes full dwords. In particular, victory_location_construct
	// (0x005dbce0) initializes the holder to dword -1.
	const civ3::MapBuilding building = io.as<civ3::MapBuilding>();
	const civ3::SavedFields fields(payload, count, writing);
	fields.scalar(0, building.id());
	fields.scalar(4, building.x_word());
	fields.scalar(8, building.y_word());
	fields.scalar(12, building.owner_word());
	if (airbase) fields.scalar(16, building.airlifted());
	return true;
}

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
	if (!transfer_object_fields(io, record + DataIO::header, n, true))
		(record + DataIO::header).copy_forward(c, Bytes(io.block_begin()), n);
#if defined(__clang__)
#if __has_feature(memory_sanitizer)
	// DataIO writes fixed records that carry unset fields zero-filled by
	// platform::heap (docs/re/heap.md, "The saves"). Clear shadow only on the
	// serialized output buffer so live game objects stay poisoned.
	__msan_unpoison((record + DataIO::header).host(), n);
#endif
#endif
	return static_cast<uint32_t>(io.size().get()) + DataIO::header;
}
CIV3_ADAPTER(dataio_write, civ3::engine::dataio_write);

std::optional<uint32_t> civ3::engine::dataio_payload_size(rc::Cpu& c, DataIO io, const Bytes& record) {
	if (io.fourcc() == record.at<uint32_t>(0).get()) {
		const int32_t size = record.at<int32_t>(4);
		// dataio_read's signed minimum at 0x004fcbf1 gives rep movsd at
		// 0x004fcbff a near-4 GiB copy for a negative length and faults.
		if (size < 0) platform::fatal("negative DataIO payload size %d", size);
		return static_cast<uint32_t>(size);
	}
	platform::process::debug_output(c, civ3::host_text(c, ::civ3::source_literals::str_fourcc_mismatch.ptr()));
	direct<dataio_fail>(c, io, 0u, DataIO::out_of_sync);
	return std::nullopt;
}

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
	const auto recorded = dataio_payload_size(c, io, record);
	if (!recorded) return 0;
	const uint32_t count = std::min(*recorded, static_cast<uint32_t>(size));
	if (!transfer_object_fields(io, record + DataIO::header, count, false))
		Bytes(c, block).copy_forward(c, record + DataIO::header, count);
	return *recorded + DataIO::header;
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
	char name[5]{};
	char text_buffer[256]{};
	const auto text = pointer_from_host<char>(c, text_buffer);
	const uint32_t fourcc = io.fourcc();
	std::memcpy(name, &fourcc, sizeof(fourcc));
	const gaddr<const char> format = error == DataIO::past_end      ? ::source_literals::str_past_end.ptr()
	                        : error == DataIO::out_of_sync ? ::source_literals::str_out_of_sync.ptr()
	                                                       : ::source_literals::str_system_error.ptr();
	civ3::crt::format(c, text.as<char>(), format, civ3::crt::string_arg(c, pointer_from_host<const char>(c, name)));
	io.last_error() = static_cast<int32_t>(error);
	return civ3::platform_at<platform::dialog::message>(c, depth, no_window, civ3::host_text(c, text), civ3::host_text(c, ::source_literals::str_dataio_error.ptr()), mb_ok);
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
