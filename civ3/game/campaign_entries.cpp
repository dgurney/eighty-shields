// The campaigns' record's vector of entries (civ3/include/civ3/game/hall_of_fame.h's
// CampaignEntries, MSVC 6's std::vector<CampaignEntry>) and the record's and
// an entry's DataIO slots. The vector's members and the algorithms they use
// are the library's, an entry 0x348 bytes: its copy assignment (the version,
// the three names as strcpy copies them and the fields between) and its copy
// constructor (the DataIO's fields, then the same fields whole). Their
// allocations and the entries' destructors, slot 0 of their vtables, are
// what the game sees of them, in the library's order.

#include "civ3/game/native/campaign_entries.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Bytes;
using civ3::Frame;
using civ3::gaddr;
using civ3::CampaignEntries;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
using rc::Cpu;

constexpr uint32_t size = CampaignEntry::size;
constexpr uint32_t name_size = sizeof(CampaignEntry::Layout::name);
// The entries a record's read and reset keep beyond its count.
constexpr int32_t spare = 10;

// The entries from `first` to `last`, by their count.
int32_t count(uint32_t first, uint32_t last) { return static_cast<int32_t>(last - first) / static_cast<int32_t>(size); }

void assign_fields(CampaignEntry to, CampaignEntry from) {
	to.campaign() = from.campaign().get();
	to.score() = from.score().get();
	to.unknown_12c() = from.unknown_12c().get();
	to.civilization() = from.civilization().get();
	to.difficulty() = from.difficulty().get();
	to.victory() = from.victory().get();
	to.race() = from.race().get();
}

void copy_name(Bytes to, Bytes from) {
	for (uint32_t i = 0;; ++i) {
		const uint8_t byte = from.at<uint8_t>(i);
		to.at<uint8_t>(i) = byte;
		if (!byte) return;
	}
}

void assign(Cpu& c, uint32_t to, uint32_t from) {
	const CampaignEntry dst(c, to), src(c, from);
	dst.version() = src.version().get();
	copy_name(Bytes(c, dst.name().addr), Bytes(c, src.name().addr));
	assign_fields(dst, src);
	copy_name(Bytes(c, dst.civilization_name().addr), Bytes(c, src.civilization_name().addr));
	copy_name(Bytes(c, dst.difficulty_name().addr), Bytes(c, src.difficulty_name().addr));
}

void construct_copy(Cpu& c, uint32_t to, uint32_t from) {
	if (!to) return;
	const CampaignEntry dst(c, to), src(c, from);
	dst.io().last_error() = src.io().last_error().get();
	dst.io().fourcc() = src.io().fourcc().get();
	dst.io().size() = src.io().size().get();
	dst.io().reserved() = src.io().reserved().get();
	dst.io().block_begin().set(src.io().block_begin().get());
	dst.io().block_end().set(src.io().block_end().get());
	dst.version() = src.version().get();
	Bytes(c, dst.name().addr).copy_forward(c, Bytes(c, src.name().addr), name_size);
	assign_fields(dst, src);
	Bytes(c, dst.civilization_name().addr).copy_forward(c, Bytes(c, src.civilization_name().addr), name_size);
	Bytes(c, dst.difficulty_name().addr).copy_forward(c, Bytes(c, src.difficulty_name().addr), name_size);
	dst.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
}

// Each entry of the range is destroyed through its DataIO's deleting destructor.
void destroy(Cpu& c, uint32_t depth, uint32_t first, uint32_t last) {
	for (uint32_t e = first; e != last; e += size) CampaignEntry(c, e).delete_instance_at(c, depth, 0u);
}

uint32_t construct_range(Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
	for (; first != last; first += size, to += size) construct_copy(c, to, first);
	return to;
}
void construct_n(Cpu& c, uint32_t to, uint32_t n, uint32_t value) {
	for (; n; --n, to += size) construct_copy(c, to, value);
}
uint32_t copy_range(Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
	for (; first != last; first += size, to += size) assign(c, to, first);
	return to;
}
uint32_t copy_back(Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
	while (last != first) {
		last -= size;
		to -= size;
		assign(c, to, last);
	}
	return to;
}
void fill(Cpu& c, uint32_t first, uint32_t last, uint32_t value) {
	for (; first != last; first += size) assign(c, first, value);
}

int32_t vector_size(const CampaignEntries& v) { return v.first() ? count(v.first().get(), v.last().get()) : 0; }

// insert(pos, n, value): where the room past the last is short of n, a new
// block of the size and the larger of the size and n, the entries before
// pos, the n copies and those after it built there, the old ones destroyed
// and their block freed; else the entries moved up by n and the copies
// assigned and built where the move leaves room.
void insert(Cpu& c, uint32_t depth, CampaignEntries v, uint32_t pos, uint32_t n, uint32_t value) {
	const uint32_t last = v.last().get();
	if (static_cast<uint32_t>(count(last, v.end().get())) < n) {
		const uint32_t first = v.first().get();
		const uint32_t old = first ? static_cast<uint32_t>(count(first, last)) : 0;
		const int32_t total = static_cast<int32_t>((first && n < old ? old : n) + old);
		const uint32_t block =
			civ3::direct_at<civ3::crt::operator_new>(c, depth, static_cast<uint32_t>(total < 0 ? 0 : total) * size).addr;
		uint32_t to = construct_range(c, first, pos, block);
		construct_n(c, to, n, value);
		to += n * size;
		construct_range(c, pos, v.last().get(), to);
		destroy(c, depth, v.first().get(), v.last().get());
		civ3::direct_at<civ3::crt::operator_delete>(c, depth, civ3::gaddr<void>(v.first().get()));
		v.end().set(block + static_cast<uint32_t>(total) * size);
		const uint32_t kept = v.first() ? static_cast<uint32_t>(count(v.first().get(), v.last().get())) : 0;
		v.first().set(block);
		v.last().set(block + (n + kept) * size);
	} else if (static_cast<uint32_t>(count(pos, last)) < n) {
		construct_range(c, pos, last, pos + n * size);
		const uint32_t after = v.last().get();
		construct_n(c, after, n - static_cast<uint32_t>(count(pos, after)), value);
		fill(c, pos, v.last().get(), value);
		v.last().set(v.last().get() + n * size);
	} else if (n) {
		const uint32_t shift = n * size;
		construct_range(c, last - shift, last, last);
		copy_back(c, pos, v.last().get() - shift, v.last().get());
		fill(c, pos, pos + shift, value);
		v.last().set(v.last().get() + shift);
	}
}

// erase(first, last): the entries after the range moved down over it, those
// it leaves at the end destroyed. Returns `first`.
uint32_t erase(Cpu& c, uint32_t depth, CampaignEntries v, uint32_t first, uint32_t last) {
	const uint32_t end = copy_range(c, last, v.last().get(), first);
	destroy(c, depth, end, v.last().get());
	v.last().set(end);
	return first;
}

// resize(n, value): copies of `value` added at the end, as insert's, or the
// entries past n erased.
void resize(Cpu& c, uint32_t depth, CampaignEntries v, uint32_t n, uint32_t value) {
	if (static_cast<uint32_t>(vector_size(v)) < n) insert(c, depth, v, v.last().get(), n - static_cast<uint32_t>(vector_size(v)), value);
	else if (v.first()) erase(c, depth, v, v.first().get() + n * size, v.last().get());
}

// An entry where the original's frame has one: made as its constructor
// makes it, a DataIO with the entry's vtable, "GMRC", cleared; and its
// destructor. The original's last_error is the stack's dword there, which
// no constructor sets and the copies take into each entry; nothing reads an
// entry's (DataIO's code only sets it, on a failure, and the records keep
// none of the DataIO), so this one's is no error.
CampaignEntry temporary(Cpu& c, uint32_t depth, CampaignEntry e) {
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, e.io());
	e.io().last_error() = 0;
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
	e.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_gmrc.get()), true);
	civ3::direct_at<civ3::game::campaign_entry_clear>(c, depth, e);
	return e;
}
void temporary_end(Cpu& c, uint32_t depth, const CampaignEntry& e) {
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, e.io());
}

// The fill entry of the reset and the read, where the original's frame has
// it.
constexpr uint32_t temporary_at = 0x354;

} // namespace

// The library's helpers, each the original's own function.
namespace civ3::game {

CampaignEntry campaign_entry_assign(Cpu& c, CampaignEntry to, CampaignEntry from) {
	assign(c, to.addr, from.addr);
	return to;
}

CampaignEntry campaign_entry_construct_copy(Cpu& c, CampaignEntry to, CampaignEntry from) {
	construct_copy(c, to.addr, from.addr);
	return to;
}

void campaign_entries_destroy(Cpu& c, CampaignEntries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last) {
	destroy(c, 0, first.addr, last.addr);
}

gaddr<CampaignEntry> campaign_entries_construct_range(Cpu& c, CampaignEntries, gaddr<CampaignEntry> first,
                                                       gaddr<CampaignEntry> last, gaddr<CampaignEntry> to) {
	return construct_range(c, first.addr, last.addr, to.addr);
}

void campaign_entries_construct_n(Cpu& c, CampaignEntries, gaddr<CampaignEntry> to, uint32_t n, CampaignEntry value) {
	construct_n(c, to.addr, n, value.addr);
}

void campaign_entries_fill(Cpu& c, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, CampaignEntry value) {
	fill(c, first.addr, last.addr, value.addr);
}

gaddr<CampaignEntry> campaign_entries_copy_backward(Cpu& c, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last,
                                                     gaddr<CampaignEntry> to) {
	return copy_back(c, first.addr, last.addr, to.addr);
}

gaddr<CampaignEntry> campaign_entries_copy(Cpu& c, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last,
                                            gaddr<CampaignEntry> to) {
	return copy_range(c, first.addr, last.addr, to.addr);
}

int32_t campaign_entries_size(Cpu&, CampaignEntries entries) { return vector_size(entries); }

void campaign_entries_insert(Cpu& c, CampaignEntries entries, gaddr<CampaignEntry> pos, uint32_t n, CampaignEntry value) {
	insert(c, 0, entries, pos.addr, n, value.addr);
}

gaddr<CampaignEntry> campaign_entries_erase(Cpu& c, CampaignEntries entries, gaddr<CampaignEntry> first,
                                             gaddr<CampaignEntry> last) {
	return erase(c, 0, entries, first.addr, last.addr);
}

void campaign_entries_resize(Cpu& c, CampaignEntries entries, uint32_t n, CampaignEntry value) {
	resize(c, 0, entries, n, value.addr);
}

// The vector emptied and made ten cleared entries long.
void campaign_entries_reset(Cpu& c, CampaignEntries entries) {
	erase(c, temporary_at, entries, entries.first().get(), entries.last().get());
	const CampaignEntry fill = temporary(c, temporary_at, Frame(c).local<CampaignEntry>(temporary_at));
	resize(c, temporary_at, entries, CampaignEntries::least, fill.addr);
	temporary_end(c, temporary_at, fill);
}

} // namespace civ3::game

// An entry: cleared (its names empty, its fields 0, its version 1), its
// FOURCC set, and its destructor.
uint32_t civ3::game::campaign_entry_clear(rc::Cpu& c, CampaignEntry e) {
	for (const uint32_t address : {e.name().addr, e.civilization_name().addr, e.difficulty_name().addr})
		Bytes(c, address).fill(0, name_size);
	e.campaign() = 0;
	e.score() = 0;
	e.unknown_12c() = 0;
	e.civilization() = 0;
	e.difficulty() = 0;
	e.victory() = 0;
	e.race() = 0;
	e.version() = 1;
	return 0;
}
CIV3_ADAPTER(campaign_entry_clear, civ3::game::campaign_entry_clear);

uint32_t civ3::game::campaign_entry_set_fourcc(Cpu& c, CampaignEntry e, gaddr<const char> text) {
	if (!text.addr) return 0;
	const uint32_t fourcc = civ3::record_code(Bytes(c, text).contiguous_data(), true);
	e.io().fourcc() = fourcc;
	return fourcc;
}

void civ3::game::campaign_entry_destruct(Cpu& c, CampaignEntry e) {
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
	direct<engine::dataio_destruct>(c, e.io());
}

// An entry's write and size (DataIO's slots 8 and 0x10): its version's
// block (the write sets it 1), its fields' from its name to its race, and
// its names' (the size only from version 1).
uint32_t civ3::game::campaign_entry_write(Cpu& c, CampaignEntry e, gaddr<void> bytes) {
	e.version() = 1;
	e.io().set_block(c, e, civ3::campaign_entry_version);
	uint32_t n = civ3::direct<civ3::engine::dataio_write>(c, civ3::DataIO(c, e.addr), bytes);
	e.io().set_block(c, e, civ3::campaign_entry_fields);
	n += civ3::direct<civ3::engine::dataio_write>(c, civ3::DataIO(c, e.addr), bytes.addr + n);
	e.io().set_block(c, e, civ3::campaign_entry_names);
	return n + civ3::direct<civ3::engine::dataio_write>(c, civ3::DataIO(c, e.addr), bytes.addr + n);
}
uint32_t civ3::game::campaign_entry_record_size(rc::Cpu& c, const civ3::CampaignEntry e) {
	e.io().set_block(c, e, civ3::campaign_entry_version);
	uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, civ3::DataIO(c, e.addr));
	e.io().set_block(c, e, civ3::campaign_entry_fields);
	n += civ3::direct<civ3::engine::dataio_record_size>(c, civ3::DataIO(c, e.addr));
	if (e.version() >= 1) {
		e.io().set_block(c, e, civ3::campaign_entry_names);
		n += civ3::direct<civ3::engine::dataio_record_size>(c, civ3::DataIO(c, e.addr));
	}
	return n;
}
CIV3_ADAPTER(campaign_entry_record_size, civ3::game::campaign_entry_record_size);

// The record's read, write and size (DataIO's slots 0xc, 8 and 0x10): its
// two dwords' blocks, then its entries in use through their vtables. The
// read makes the vector its count and ten more entries long first, of
// cleared ones. Each returns the record's bytes.
uint32_t civ3::game::campaign_record_read(Cpu& c, CampaignRecord r, gaddr<void> bytes) {
	constexpr uint32_t depth = temporary_at;
	r.io().set_block_at(c, depth, r, civ3::campaign_record_first);
	uint32_t n = civ3::direct_at<civ3::engine::dataio_read>(c, depth, civ3::DataIO(c, r.addr), bytes);
	r.io().set_block_at(c, depth, r, civ3::campaign_record_count);
	n += civ3::direct_at<civ3::engine::dataio_read>(c, depth, civ3::DataIO(c, r.addr), bytes.addr + n);
	const CampaignEntry fill = temporary(c, depth, Frame(c).local<CampaignEntry>(temporary_at));
	const uint32_t target = static_cast<uint32_t>(r.count().get()) + static_cast<uint32_t>(spare);
	const CampaignEntries v = r.entries();
	const uint32_t have = static_cast<uint32_t>(vector_size(v));
	if (have < target) insert(c, depth, v, v.last().get(), target - have, fill.addr);
	else if (v.first() && target < have) erase(c, depth, v, v.first().get() + target * size, v.last().get());
	temporary_end(c, depth, fill);
	for (int32_t i = 0; i < r.count(); ++i) n += r.entry(i).io().read_at(c, depth, bytes.addr + n);
	return n;
}
uint32_t civ3::game::campaign_record_write(rc::Cpu& c, const civ3::CampaignRecord r, const uint32_t bytes) {
	r.io().set_block(c, r, civ3::campaign_record_first);
	uint32_t n = civ3::direct<civ3::engine::dataio_write>(c, civ3::DataIO(c, r.addr), bytes);
	r.io().set_block(c, r, civ3::campaign_record_count);
	n += civ3::direct<civ3::engine::dataio_write>(c, civ3::DataIO(c, r.addr), bytes + n);
	for (int32_t i = 0; i < r.count(); ++i) n += ::civ3::DataIO(c, r.entry(i).addr).write(c, bytes + n);
	return n;
}
CIV3_ADAPTER(campaign_record_write, civ3::game::campaign_record_write);
uint32_t civ3::game::campaign_record_record_size(rc::Cpu& c, const civ3::CampaignRecord r) {
	r.io().set_block(c, r, civ3::campaign_record_first);
	uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, civ3::DataIO(c, r.addr));
	r.io().set_block(c, r, civ3::campaign_record_count);
	n += civ3::direct<civ3::engine::dataio_record_size>(c, civ3::DataIO(c, r.addr));
	for (int32_t i = 0; i < r.count(); ++i) n += ::civ3::DataIO(c, r.entry(i).addr).record_size(c);
	return n;
}
CIV3_ADAPTER(campaign_record_record_size, civ3::game::campaign_record_record_size);

// The record cleared: its entries reset, its dwords 0; and its deleting
// destructor (slot 0).
uint32_t civ3::game::campaign_record_clear(rc::Cpu& c, const civ3::CampaignRecord r) {
	direct<campaign_entries_reset>(c, r.entries());
	r.unknown_1c() = 0;
	r.count() = 0;
	return 0;
}
CIV3_ADAPTER(campaign_record_clear, civ3::game::campaign_record_clear);
CampaignRecord civ3::game::campaign_record_delete(Cpu& c, CampaignRecord record, uint32_t flags) {
	direct<hall_of_fame::record_destruct>(c, record);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(record.addr));
	return record;
}
CIV3_ADAPTER(campaign_entry_assign, civ3::game::campaign_entry_assign);
CIV3_ADAPTER(campaign_entry_construct_copy, civ3::game::campaign_entry_construct_copy);
CIV3_ADAPTER(campaign_entries_destroy, civ3::game::campaign_entries_destroy);
CIV3_ADAPTER(campaign_entries_construct_range, civ3::game::campaign_entries_construct_range);
CIV3_ADAPTER(campaign_entries_construct_n, civ3::game::campaign_entries_construct_n);
CIV3_ADAPTER(campaign_entries_fill, civ3::game::campaign_entries_fill);
CIV3_ADAPTER(campaign_entries_copy_backward, civ3::game::campaign_entries_copy_backward);
CIV3_ADAPTER(campaign_entries_copy, civ3::game::campaign_entries_copy);
CIV3_ADAPTER(campaign_entries_size, civ3::game::campaign_entries_size);
CIV3_ADAPTER(campaign_entries_insert, civ3::game::campaign_entries_insert);
CIV3_ADAPTER(campaign_entries_erase, civ3::game::campaign_entries_erase);
CIV3_ADAPTER(campaign_entries_resize, civ3::game::campaign_entries_resize);
CIV3_ADAPTER(campaign_entries_reset, civ3::game::campaign_entries_reset);
CIV3_ADAPTER(campaign_entry_set_fourcc, civ3::game::campaign_entry_set_fourcc);
CIV3_ADAPTER(campaign_entry_destruct, civ3::game::campaign_entry_destruct);
CIV3_ADAPTER(campaign_entry_write, civ3::game::campaign_entry_write);
CIV3_ADAPTER(campaign_record_read, civ3::game::campaign_record_read);
CIV3_ADAPTER(campaign_record_delete, civ3::game::campaign_record_delete);
