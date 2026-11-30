// The serialisation base class, DataIO: its
// constructor and destructor, the block a record holds (set_block), the
// record's write and read, the dispatch between them (serialize), its sizes
// and its error message. Every record of a saved game and a scenario goes
// through them.

#include "civ3/engine/dataio.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/guest/vtable.h"
#include "platform/log.h"
#include "civ3/ui/main_screen.h"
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

// DataIO assignment copies the range pointers verbatim. In particular a
// city's improvements can still point at another CityBuildings' count.
// Resolve the fields relative to that block's first member.
template <class V>
bool transfer_block(DataIO* io, const civ3::SavedRange<V>& range, uint8_t* payload, uint32_t count, bool writing) {
	V* owner = reinterpret_cast<V*>(io->block_begin - static_cast<int32_t>(range.native_first));
	if (writing) std::memset(payload, 0, count);
	civ3::detail::visit_saved_fields(*owner, range.first, range.first + count, payload,
		[writing](uint8_t* field, uint8_t* file, uint32_t size) {
			if (writing) std::memmove(file, field, size);
			else std::memmove(field, file, size);
		});
	return true;
}

bool transfer_object_fields(DataIO* io, uint8_t* payload, uint32_t count, bool writing) {
	const civ3::Vtable table = io->vtable();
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
	civ3::MapBuilding* building = static_cast<civ3::MapBuilding*>(io);
	const civ3::SavedFields fields(payload, count, writing);
	fields.scalar(0, building->id);
	fields.scalar(4, building->x_word);
	fields.scalar(8, building->y_word);
	fields.scalar(12, building->owner_word);
	if (airbase) fields.scalar(16, building->airlifted);
	return true;
}

} // namespace

civ3::DataIO::DataIO() {
	block_begin = 0;
	block_end = 0;
	size = 0;
	reserved = 0;
	fourcc = civ3::fourcc("XXXX");
}
civ3::Vtable civ3::DataIO::dataio_class() const { return CIV3_VTABLE(dataio_vtable); }
civ3::DataIO* civ3::DataIO::delete_this(uint32_t flags) { return civ3::game::dataio_delete(this, flags); }
uint32_t civ3::DataIO::serialize_record(bool to_bytes, void* bytes) { return engine::dataio_serialize(this, to_bytes, bytes); }
uint32_t civ3::DataIO::write(void* bytes) { return engine::dataio_write(this, bytes); }
uint32_t civ3::DataIO::read(void* bytes) { return engine::dataio_read(this, bytes); }
uint32_t civ3::DataIO::record_size() {
	civ3::detail::vtable_purecall_trap("dataio_vtable", DataIO::record_size_slot, "_purecall");
}
civ3::DataIO* civ3::engine::dataio_construct(DataIO* io) { return new (io) DataIO; }
// operator=: the other's fields after the vtable. `this`.
DataIO* civ3::engine::dataio_assign(DataIO* io, DataIO* other) {
	io->last_error = other->last_error;
	io->fourcc = other->fourcc;
	io->size = other->size;
	io->reserved = other->reserved;
	io->block_begin = other->block_begin;
	io->block_end = other->block_end;
	return io;
}
// The destructor, which only puts the base's vtable back; eax is the
// caller's.
void civ3::engine::dataio_destruct(DataIO* io) { io->DataIO::~DataIO(); }
// set_block(begin, last, last_size): the block from `begin` to the end of the
// field at `last`, which is `last_size` bytes. 0, or 1 without a change when
// an argument is 0 or `begin` is above `last` (compared signed).
uint32_t civ3::engine::dataio_set_block(DataIO* io, void* first, void* end, uint32_t last_size) {
	void* const begin = first, *last = end;
	if (!begin || !last || !last_size || civ3::above_signed(begin, last)) return 1;
	io->block_end = static_cast<uint8_t*>(last);
	io->block_begin = static_cast<uint8_t*>(begin);
	io->size = static_cast<int32_t>(static_cast<uint32_t>(static_cast<uint8_t*>(last) - static_cast<uint8_t*>(begin)) + last_size);
	return 0;
}
// serialize(write, bytes): the record written at `bytes` if the low byte of
// `write` is not 0, else read from there, through the vtable.
uint32_t civ3::engine::dataio_serialize(DataIO* io, bool write, void* bytes) {
	return write ? io->write(bytes) : io->read(bytes);
}
// write(bytes): the record at `bytes`, its FOURCC, its size and the block,
// and its size with the header; 0 without a block or with a size below 1.
// Each field is read again after the writes before it, as the original reads
// it, for a record that overlaps the object.
uint32_t civ3::engine::dataio_write(civ3::DataIO* io, void* bytes) {
	if (io->size <= 0 || !io->block_begin) return 0;
	uint8_t* const record = civ3::raw_bytes(bytes);
	store(record + offsetof(RecordHeader, fourcc), io->fourcc);
	store(record + offsetof(RecordHeader, size), io->size);
	const uint32_t n = static_cast<uint32_t>(io->size);
	if (!transfer_object_fields(io, record + DataIO::header, n, true))
		civ3::copy_forward(record + DataIO::header, civ3::raw_bytes(io->block_begin), n);
#if defined(__clang__)
#if __has_feature(memory_sanitizer)
	// DataIO writes fixed records that carry unset fields zero-filled by
	// platform::heap. Clear shadow only on the serialized output buffer so
	// live game objects stay poisoned.
	__msan_unpoison(record + DataIO::header, n);
#endif
#endif
	return static_cast<uint32_t>(io->size) + DataIO::header;
}
std::optional<uint32_t> civ3::engine::dataio_payload_size(DataIO* io, const uint8_t* record) {
	const RecordHeader header = load<RecordHeader>(record);
	if (io->fourcc == header.fourcc) {
		const int32_t size = header.size;
		// dataio_read's signed minimum at 0x004fcbf1 gives rep movsd at
		// 0x004fcbff a near-4 GiB copy for a negative length and faults.
		if (size < 0) platform::fatal("negative DataIO payload size %d", size);
		return static_cast<uint32_t>(size);
	}
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_fourcc_mismatch.ptr()));
	dataio_fail(io, 0u, DataIO::out_of_sync);
	return std::nullopt;
}

// read(bytes): the record at `bytes` into the block, as much of it as both
// have, and the record's size with the header, which can be larger than
// what it copied. A record of another FOURCC fails with a system error
// (dataio_fail(0, 3) takes 0 for "no code"). 0 without a block, with a size
// below 1 or with another FOURCC. A negative size in the record faults, as
// in the original.
uint32_t civ3::engine::dataio_read(civ3::DataIO* io, void* bytes) {
	const int32_t size = io->size;
	if (size <= 0) return 0;
	uint8_t* const block = io->block_begin;
	if (!block) return 0;
	uint8_t* const record = civ3::raw_bytes(bytes);
	const auto recorded = dataio_payload_size(io, record);
	if (!recorded) return 0;
	const uint32_t count = std::min(*recorded, static_cast<uint32_t>(size));
	if (!transfer_object_fields(io, record + DataIO::header, count, false))
		civ3::copy_forward(civ3::raw_bytes(block), record + DataIO::header, count);
	return *recorded + DataIO::header;
}
// fail(has_code, code): sets last_error and shows "DataIO operation <what>:
// <FOURCC>" in a message box. The error is `code`, or past_end when it is 0;
// without has_code it is system. Any error but past_end and out_of_sync is
// shown as a system error. Returns MessageBoxA's result.
uint32_t civ3::engine::dataio_fail(DataIO* io, uint32_t has_code, uint32_t code) {
	const uint32_t error = !has_code ? static_cast<uint32_t>(DataIO::system)
	                       : code    ? code
	                                 : static_cast<uint32_t>(DataIO::past_end);
	// The FOURCC as a string, and the message, which sprintf writes, in the
	// frame, and the calls below them.
	char name[5]{};
	char text_buffer[256]{};
	const auto text = pointer_from_host<char>(text_buffer);
	const uint32_t fourcc = io->fourcc;
	std::memcpy(name, &fourcc, sizeof(fourcc));
	const char* const format = error == DataIO::past_end      ? ::source_literals::str_past_end.ptr()
	                        : error == DataIO::out_of_sync ? ::source_literals::str_out_of_sync.ptr()
	                                                       : ::source_literals::str_system_error.ptr();
	civ3::crt::format(static_cast<char*>(text), format, civ3::crt::string_arg(pointer_from_host<const char>(name)));
	io->last_error = static_cast<int32_t>(error);
	return static_cast<uint32_t>(platform::dialog::message(civ3::host_text(text), civ3::host_text(::source_literals::str_dataio_error.ptr())));
}
// The record's size with its header (the vtable's record_size in the classes
// with one block).
uint32_t civ3::engine::dataio_record_size(DataIO* io) {
	return static_cast<uint32_t>(io->size) + DataIO::header;
}
// The block's size. The linker shares its code with another class's method,
// whose vtables hold it.
uint32_t civ3::engine::dataio_size(DataIO* io) { return static_cast<uint32_t>(io->size); }
