// The campaigns' record's vector of entries (civ3/include/civ3/game/hall_of_fame.h's
// CampaignEntries, MSVC 6's std::vector<CampaignEntry>) and the record's and
// an entry's DataIO slots. The vector's members and the algorithms they use
// are the library's, an entry 0x348 bytes: its copy assignment (the version,
// the three names as strcpy copies them and the fields between) and its copy
// constructor (the DataIO's fields, then the same fields whole). Their
// allocations and the entries' destructors, slot 0 of their vtables, are
// what the game sees of them, in the library's order.

#include "civ3/engine/saved_fields.h"
#include "civ3/game/campaign_entries.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/frame.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/override.h"
#include "civ3/raw.h"

#include <array>
#include <cstddef>
#include <iterator>
#include <utility>

namespace {
using civ3::gaddr;
using civ3::CampaignEntries;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
constexpr uint32_t size = CampaignEntry::size;
constexpr uint32_t name_size = sizeof(CampaignEntry::Layout::name);
// The entries a record's read and reset keep beyond its count.
constexpr int32_t spare = 10;

// The entries from `first` to `last`, by their count.
int32_t count(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last) {
	return (last.as<uint8_t>() - first.as<uint8_t>()) / static_cast<int32_t>(size);
}
void assign_fields(CampaignEntry to, CampaignEntry from) {
	to.campaign() = from.campaign().get();
	to.score() = from.score().get();
	to.unknown_12c() = from.unknown_12c().get();
	to.civilization() = from.civilization().get();
	to.difficulty() = from.difficulty().get();
	to.victory() = from.victory().get();
	to.race() = from.race().get();
}


// The entry's members from the name on, in the original's order; the
// names' strcpy runs on through them.
enum class EntryText : uint32_t { name = 0, civilization_name = 8, difficulty_name = 9 };

// The assignment strcpys each name. A name that fills its 0x104 bytes
// without a NUL, as only an edited record file holds, copies on byte by
// byte from the source's members after it into the destination's, to the
// first NUL; past the entry it would reach the heap beside it.
void copy_name(CampaignEntry dst, CampaignEntry src, EntryText first) {
	using Members = std::array<std::pair<uint8_t*, size_t>, 10>;
	const auto members = [](const CampaignEntry& e) {
		const auto text = [](auto& f) { return std::pair{civ3::raw_bytes(f.ptr()), sizeof(f)}; };
		const auto word = [](civ3::Field<int32_t> f) { return std::pair{civ3::raw_bytes(f.ptr()), sizeof(int32_t)}; };
		return Members{text(e.name()), word(e.campaign()), word(e.score()), word(e.unknown_12c()), word(e.civilization()),
		               word(e.difficulty()), word(e.victory()), word(e.race()), text(e.civilization_name()), text(e.difficulty_name())};
	};
	const Members to = members(dst), from = members(src);
	for (size_t k = static_cast<size_t>(first); k < std::size(to); ++k)
		for (size_t i = 0; i < to[k].second; ++i) {
			const uint8_t b = from[k].first[i];
			to[k].first[i] = b;
			if (!b) return;
		}
	platform::fatal("a campaign entry's name past the entry");
}

void assign(CampaignEntry dst, CampaignEntry src) {
	dst.version() = src.version().get();
	copy_name(dst, src, EntryText::name);
	assign_fields(dst, src);
	copy_name(dst, src, EntryText::civilization_name);
	copy_name(dst, src, EntryText::difficulty_name);
}

void construct_copy(CampaignEntry dst, CampaignEntry src) {
	if (!dst) return;
	dst.io().last_error() = src.io().last_error().get();
	dst.io().fourcc() = src.io().fourcc().get();
	dst.io().size() = src.io().size().get();
	dst.io().reserved() = src.io().reserved().get();
	dst.io().block_begin().set(src.io().block_begin().get());
	dst.io().block_end().set(src.io().block_end().get());
	dst.version() = src.version().get();
	dst.name() = src.name();
	assign_fields(dst, src);
	dst.civilization_name() = src.civilization_name();
	dst.difficulty_name() = src.difficulty_name();
	dst.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
}

// Each entry of the range is destroyed through its DataIO's deleting destructor.
void destroy(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last) {
	for (gaddr<CampaignEntry> e = first; e != last; e = e.plus(1)) CampaignEntry(e).delete_instance(0u);
}

gaddr<CampaignEntry> construct_range(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to) {
	for (; first != last; first = first.plus(1), to = to.plus(1)) construct_copy(CampaignEntry(to), CampaignEntry(first));
	return to;
}
void construct_n(gaddr<CampaignEntry> to, uint32_t n, CampaignEntry value) {
	for (; n; --n, to = to.plus(1)) construct_copy(CampaignEntry(to), value);
}
gaddr<CampaignEntry> copy_range(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to) {
	for (; first != last; first = first.plus(1), to = to.plus(1)) assign(CampaignEntry(to), CampaignEntry(first));
	return to;
}
gaddr<CampaignEntry> copy_back(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to) {
	while (last != first) {
		last = last.plus(-1);
		to = to.plus(-1);
		assign(CampaignEntry(to), CampaignEntry(last));
	}
	return to;
}
void fill(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, CampaignEntry value) {
	for (; first != last; first = first.plus(1)) assign(CampaignEntry(first), value);
}

int32_t vector_size(const CampaignEntries& v) { return v.first() ? count(v.first().get(), v.last().get()) : 0; }

// insert(pos, n, value): where the room past the last is short of n, a new
// block of the size and the larger of the size and n, the entries before
// pos, the n copies and those after it built there, the old ones destroyed
// and their block freed; else the entries moved up by n and the copies
// assigned and built where the move leaves room.
void insert(CampaignEntries v, gaddr<CampaignEntry> pos, uint32_t n, CampaignEntry value) {
	const gaddr<CampaignEntry> last = v.last().get();
	const int32_t count_n = static_cast<int32_t>(n);
	if (static_cast<uint32_t>(count(last, v.end().get())) < n) {
		const gaddr<CampaignEntry> first = v.first().get();
		const uint32_t old = first ? static_cast<uint32_t>(count(first, last)) : 0;
		const int32_t total = static_cast<int32_t>((first && n < old ? old : n) + old);
		const gaddr<CampaignEntry> block =
			civ3::crt::operator_new(static_cast<uint32_t>(total < 0 ? 0 : total) * size)
				.as<CampaignEntry>();
		gaddr<CampaignEntry> to = construct_range(first, pos, block);
		construct_n(to, n, value);
		to = to.plus(count_n);
		construct_range(pos, v.last().get(), to);
		destroy(v.first().get(), v.last().get());
		civ3::crt::operator_delete(v.first().get());
		v.end().set(block.plus(total));
		const uint32_t kept = v.first() ? static_cast<uint32_t>(count(v.first().get(), v.last().get())) : 0;
		v.first().set(block);
		v.last().set(block.plus(static_cast<int32_t>(n + kept)));
	} else if (static_cast<uint32_t>(count(pos, last)) < n) {
		construct_range(pos, last, pos.plus(count_n));
		const gaddr<CampaignEntry> after = v.last().get();
		construct_n(after, n - static_cast<uint32_t>(count(pos, after)), value);
		fill(pos, v.last().get(), value);
		v.last().set(v.last().get().plus(count_n));
	} else if (n) {
		construct_range(last.plus(-count_n), last, last);
		copy_back(pos, v.last().get().plus(-count_n), v.last().get());
		fill(pos, pos.plus(count_n), value);
		v.last().set(v.last().get().plus(count_n));
	}
}

// erase(first, last): the entries after the range moved down over it, those
// it leaves at the end destroyed. Returns `first`.
gaddr<CampaignEntry> erase(CampaignEntries v, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last) {
	const gaddr<CampaignEntry> end = copy_range(last, v.last().get(), first);
	destroy(end, v.last().get());
	v.last().set(end);
	return first;
}

// resize(n, value): copies of `value` added at the end, as insert's, or the
// entries past n erased.
void resize(CampaignEntries v, uint32_t n, CampaignEntry value) {
	if (static_cast<uint32_t>(vector_size(v)) < n) insert(v, v.last().get(), n - static_cast<uint32_t>(vector_size(v)), value);
	else if (v.first()) erase(v, v.first().get().plus(static_cast<int32_t>(n)), v.last().get());
}

// An entry where the original's frame has one: made as its constructor
// makes it, a DataIO with the entry's vtable, "GMRC", cleared; and its
// destructor. The original's last_error is the stack's dword there, which
// no constructor sets and the copies take into each entry; nothing reads an
// entry's (DataIO's code only sets it, on a failure, and the records keep
// none of the DataIO), so this one's is no error.
CampaignEntry temporary(CampaignEntry e) {
	civ3::engine::dataio_construct(e.io());
	e.io().last_error() = 0;
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	e.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_gmrc.get()), true);
	civ3::game::campaign_entry_clear(e);
	return e;
}
void temporary_end(const CampaignEntry& e) {
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	civ3::engine::dataio_destruct(e.io());
}

// The fill entry of the reset and the read, where the original's frame has
// it.

} // namespace

// The library's helpers, each the original's own function.
namespace civ3::game {

CampaignEntry campaign_entry_assign(CampaignEntry to, CampaignEntry from) {
	assign(to, from);
	return to;
}

CampaignEntry campaign_entry_construct_copy(CampaignEntry to, CampaignEntry from) {
	construct_copy(to, from);
	return to;
}

void campaign_entries_destroy(CampaignEntries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last) {
	destroy(first, last);
}

gaddr<CampaignEntry> campaign_entries_construct_range(CampaignEntries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to) {
	return construct_range(first, last, to);
}

void campaign_entries_construct_n(CampaignEntries, gaddr<CampaignEntry> to, uint32_t n, CampaignEntry value) {
	construct_n(to, n, value);
}

void campaign_entries_fill(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, CampaignEntry value) {
	fill(first, last, value);
}

gaddr<CampaignEntry> campaign_entries_copy_backward(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to) {
	return copy_back(first, last, to);
}

gaddr<CampaignEntry> campaign_entries_copy(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to) {
	return copy_range(first, last, to);
}

int32_t campaign_entries_size(CampaignEntries entries) { return vector_size(entries); }

void campaign_entries_insert(CampaignEntries entries, gaddr<CampaignEntry> pos, uint32_t n, CampaignEntry value) {
	insert(entries, pos, n, value);
}

gaddr<CampaignEntry> campaign_entries_erase(CampaignEntries entries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last) {
	return erase(entries, first, last);
}

void campaign_entries_resize(CampaignEntries entries, uint32_t n, CampaignEntry value) {
	resize(entries, n, value);
}

// The vector emptied and made ten cleared entries long.
void campaign_entries_reset(CampaignEntries entries) {
	erase(entries, entries.first().get(), entries.last().get());
	civ3::storage_t<CampaignEntry> fill_storage{};
	const CampaignEntry fill = temporary(civ3::local_view<CampaignEntry>(fill_storage));
	resize(entries, CampaignEntries::least, fill);
	temporary_end(fill);
}

} // namespace civ3::game

// An entry: cleared (its names empty, its fields 0, its version 1), its
// FOURCC set, and its destructor.
uint32_t civ3::game::campaign_entry_clear(CampaignEntry e) {
	for (civ3::FixedString<name_size>* name : {&e.name(), &e.civilization_name(), &e.difficulty_name()})
		std::memset(name->data(), 0, name_size);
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
uint32_t civ3::game::campaign_entry_set_fourcc(CampaignEntry e, gaddr<const char> text) {
	if (!text) return 0;
	const uint32_t fourcc = civ3::record_code(civ3::raw_bytes(text), true);
	e.io().fourcc() = fourcc;
	return fourcc;
}

void civ3::game::campaign_entry_destruct(CampaignEntry e) {
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	engine::dataio_destruct(e.io());
}

// An entry's write and size (DataIO's slots 8 and 0x10): its version's
// block (the write sets it 1), its fields' from its name to its race, and
// its names' (the size only from version 1).
uint32_t civ3::game::campaign_entry_write(CampaignEntry e, gaddr<void> bytes) {
	e.version() = 1;
	uint32_t n = write_saved_record(e.io(), e, civ3::campaign_entry_version, civ3::raw_bytes(bytes));
	n += write_saved_record(e.io(), e, civ3::campaign_entry_fields, civ3::raw_bytes(bytes + n));
	return n + write_saved_record(e.io(), e, civ3::campaign_entry_names, civ3::raw_bytes(bytes + n));
}
uint32_t civ3::game::campaign_entry_record_size(const civ3::CampaignEntry e) {
	e.io().set_block(e, civ3::campaign_entry_version);
	uint32_t n = civ3::engine::dataio_record_size(e.as<civ3::DataIO>());
	e.io().set_block(e, civ3::campaign_entry_fields);
	n += civ3::engine::dataio_record_size(e.as<civ3::DataIO>());
	if (e.version() >= 1) {
		e.io().set_block(e, civ3::campaign_entry_names);
		n += civ3::engine::dataio_record_size(e.as<civ3::DataIO>());
	}
	return n;
}
// The record's read, write and size (DataIO's slots 0xc, 8 and 0x10): its
// two dwords' blocks, then its entries in use through their vtables. The
// read makes the vector its count and ten more entries long first, of
// cleared ones. Each returns the record's bytes.
uint32_t civ3::game::campaign_record_read(CampaignRecord r, gaddr<void> bytes) {
	uint32_t n = read_saved_record(r.io(), r, civ3::campaign_record_first, civ3::raw_bytes(bytes));
	n += read_saved_record(r.io(), r, civ3::campaign_record_count, civ3::raw_bytes(bytes + n));
	civ3::storage_t<CampaignEntry> fill_storage{};
	const CampaignEntry fill = temporary(civ3::local_view<CampaignEntry>(fill_storage));
	const uint32_t target = static_cast<uint32_t>(r.count().get()) + static_cast<uint32_t>(spare);
	const CampaignEntries v = r.entries();
	const uint32_t have = static_cast<uint32_t>(vector_size(v));
	if (have < target) insert(v, v.last().get(), target - have, fill);
	else if (v.first() && target < have) erase(v, v.first().get().plus(static_cast<int32_t>(target)), v.last().get());
	temporary_end(fill);
	for (int32_t i = 0; i < r.count(); ++i) n += r.entry(i).io().read(bytes + n);
	return n;
}
uint32_t civ3::game::campaign_record_write(const civ3::CampaignRecord r, const gaddr<uint8_t> bytes) {
	uint32_t n = write_saved_record(r.io(), r, civ3::campaign_record_first, civ3::raw_bytes(bytes));
	n += write_saved_record(r.io(), r, civ3::campaign_record_count, civ3::raw_bytes(bytes + n));
	for (int32_t i = 0; i < r.count(); ++i) n += r.entry(i).as<::civ3::DataIO>().write(bytes + n);
	return n;
}
uint32_t civ3::game::campaign_record_record_size(const civ3::CampaignRecord r) {
	r.io().set_block(r, civ3::campaign_record_first);
	uint32_t n = civ3::engine::dataio_record_size(r.as<civ3::DataIO>());
	r.io().set_block(r, civ3::campaign_record_count);
	n += civ3::engine::dataio_record_size(r.as<civ3::DataIO>());
	for (int32_t i = 0; i < r.count(); ++i) n += r.entry(i).as<::civ3::DataIO>().record_size();
	return n;
}
// The record cleared: its entries reset, its dwords 0; and its deleting
// destructor (slot 0).
uint32_t civ3::game::campaign_record_clear(const civ3::CampaignRecord r) {
	campaign_entries_reset(r.entries());
	r.unknown_1c() = 0;
	r.count() = 0;
	return 0;
}
CampaignRecord civ3::game::campaign_record_delete(CampaignRecord record, uint32_t flags) {
	hall_of_fame::record_destruct(record);
	if (flags & 1) crt::operator_delete(record.ptr());
	return record;
}
