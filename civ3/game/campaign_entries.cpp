// The campaigns' record's vector of entries (civ3/include/civ3/game/hall_of_fame.h's
// CampaignEntries, MSVC 6's std::vector<CampaignEntry>) and the record's and
// an entry's DataIO slots. The vector's members and the algorithms they use
// are the library's, an entry 0x348 bytes: its copy assignment (the version,
// the three names as strcpy copies them and the fields between) and its copy
// constructor (the DataIO's fields, then the same fields whole). Their
// allocations and the entries' destructors, slot 0 of their vtables, are
// what the game sees of them, in the library's order.

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(campaign_record_destruct);
CIV3_HAND_WRITTEN(campaign_entry_clear);
CIV3_HAND_WRITTEN(campaign_entries_reset);

namespace {

namespace globals = civ3::globals;
using civ3::CampaignEntries;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::DataIO;
using rc::Cpu;

constexpr uint32_t size = CampaignEntry::size;
// The bytes of a name, and where each is in an entry.
constexpr uint32_t name_size = 0x104, name_at = 0x20, civilization_name_at = 0x140, difficulty_name_at = 0x244;
// The fields from the campaign to the race, and the DataIO's after its vtable.
constexpr uint32_t fields_at = 0x124, fields_end = 0x140, io_fields_at = 4, io_fields_end = 0x1c;
// The entries a record's read and reset keep beyond its count.
constexpr int32_t spare = 10;

uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// strcpy's byte by byte copy, its NUL with it.
void copy_string(Cpu& c, uint32_t to, uint32_t from) {
	for (uint32_t i = 0;; ++i) {
		const uint8_t b = rc::rd8(c.mem, from + i);
		rc::wr8(c.mem, to + i, b);
		if (!b) return;
	}
}

// The entries from `first` to `last`, by their count.
int32_t count(uint32_t first, uint32_t last) { return static_cast<int32_t>(last - first) / static_cast<int32_t>(size); }

void assign(Cpu& c, uint32_t to, uint32_t from) {
	wr(c, to + 0x1c, rd(c, from + 0x1c));
	copy_string(c, to + name_at, from + name_at);
	for (uint32_t at = fields_at; at < fields_end; at += 4) wr(c, to + at, rd(c, from + at));
	copy_string(c, to + civilization_name_at, from + civilization_name_at);
	copy_string(c, to + difficulty_name_at, from + difficulty_name_at);
}

void construct_copy(Cpu& c, uint32_t to, uint32_t from) {
	if (!to) return;
	for (uint32_t at = io_fields_at; at < io_fields_end; at += 4) wr(c, to + at, rd(c, from + at));
	wr(c, to + 0x1c, rd(c, from + 0x1c));
	civ3::copy_forward(c, to + name_at, from + name_at, name_size);
	for (uint32_t at = fields_at; at < fields_end; at += 4) wr(c, to + at, rd(c, from + at));
	civ3::copy_forward(c, to + civilization_name_at, from + civilization_name_at, name_size);
	civ3::copy_forward(c, to + difficulty_name_at, from + difficulty_name_at, name_size);
	wr(c, to, globals::campaign_entry_vtable);
}

// Each entry of the range destroyed, through its vtable's slot 0 with 0.
void destroy(Cpu& c, uint32_t first, uint32_t last) {
	for (uint32_t e = first; e != last; e += size) civ3::call_virtual(c, e, 0, {0});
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
void insert(Cpu& c, CampaignEntries v, uint32_t pos, uint32_t n, uint32_t value) {
	const uint32_t last = v.last().get();
	if (static_cast<uint32_t>(count(last, v.end().get())) < n) {
		const uint32_t first = v.first().get();
		const uint32_t old = first ? static_cast<uint32_t>(count(first, last)) : 0;
		const int32_t total = static_cast<int32_t>((first && n < old ? old : n) + old);
		const uint32_t block =
			civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(total < 0 ? 0 : total) * size).addr;
		uint32_t to = construct_range(c, first, pos, block);
		construct_n(c, to, n, value);
		to += n * size;
		construct_range(c, pos, v.last().get(), to);
		destroy(c, v.first().get(), v.last().get());
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(v.first().get()));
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
uint32_t erase(Cpu& c, CampaignEntries v, uint32_t first, uint32_t last) {
	const uint32_t end = copy_range(c, last, v.last().get(), first);
	destroy(c, end, v.last().get());
	v.last().set(end);
	return first;
}

// resize(n, value): copies of `value` added at the end, as insert's, or the
// entries past n erased.
void resize(Cpu& c, CampaignEntries v, uint32_t n, uint32_t value) {
	if (static_cast<uint32_t>(vector_size(v)) < n) insert(c, v, v.last().get(), n - static_cast<uint32_t>(vector_size(v)), value);
	else if (v.first()) erase(c, v, v.first().get() + n * size, v.last().get());
}

// An entry where the original's frame has one: made as its constructor
// makes it, a DataIO with the entry's vtable, "GMRC", cleared; and its
// destructor. The original's last_error is the stack's dword there, which
// no constructor sets and the copies take into each entry; nothing reads an
// entry's (DataIO's code only sets it, on a failure, and the records keep
// none of the DataIO), so this one's is no error.
CampaignEntry temporary(Cpu& c, uint32_t at) {
	const CampaignEntry e(c, at);
	civ3::call_method(c, civ3_dataio_construct, e.addr);
	e.io().last_error() = 0;
	e.io().vtable() = globals::campaign_entry_vtable;
	e.io().fourcc() = civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {globals::str_gmrc, DataIO::mmio_toupper});
	civ3::call_method(c, civ3_campaign_entry_clear, e.addr);
	return e;
}
void temporary_end(Cpu& c, const CampaignEntry& e) {
	e.io().vtable() = globals::campaign_entry_vtable;
	civ3::call_method(c, civ3_dataio_destruct, e.addr);
}

// The work of a function whose frame holds such an entry, below it: what
// its calls leave below them stays out of the entry, which the copies take
// whole.
struct Below {
	Cpu& c;
	uint32_t depth;
	Below(Cpu& cpu, uint32_t d) : c(cpu), depth(d) { c.esp -= depth; }
	~Below() { c.esp += depth; }
	Below(const Below&) = delete;
	Below& operator=(const Below&) = delete;
};

// The fill entry of the reset and the read, where the original's frame has
// it.
constexpr uint32_t temporary_at = 0x354;

} // namespace

// The library's helpers, each the original's own function.
CIV3_THISCALL(campaign_entry_assign, 1) {
	assign(c, c.ecx, A(0));
	return c.ecx;
}
CIV3_CDECL(campaign_entry_construct_copy) {
	construct_copy(c, A(0), A(1));
	return A(0);
}
CIV3_THISCALL(campaign_entries_destroy, 2) {
	destroy(c, A(0), A(1));
	return c.eax;
}
CIV3_THISCALL(campaign_entries_construct_range, 3) { return construct_range(c, A(0), A(1), A(2)); }
CIV3_THISCALL(campaign_entries_construct_n, 3) {
	construct_n(c, A(0), A(1), A(2));
	return c.eax;
}
CIV3_CDECL(campaign_entries_fill) {
	fill(c, A(0), A(1), A(2));
	return c.eax;
}
CIV3_CDECL(campaign_entries_copy_backward) { return copy_back(c, A(0), A(1), A(2)); }
CIV3_CDECL(campaign_entries_copy) { return copy_range(c, A(0), A(1), A(2)); }
CIV3_THISCALL(campaign_entries_size, 0) { return static_cast<uint32_t>(vector_size(CampaignEntries(c, c.ecx))); }

CIV3_THISCALL(campaign_entries_insert, 3) {
	insert(c, CampaignEntries(c, c.ecx), A(0), A(1), A(2));
	return c.eax;
}
CIV3_THISCALL(campaign_entries_erase, 2) { return erase(c, CampaignEntries(c, c.ecx), A(0), A(1)); }
CIV3_THISCALL(campaign_entries_resize, 2) {
	resize(c, CampaignEntries(c, c.ecx), A(0), A(1));
	return c.eax;
}

// The vector emptied and made ten cleared entries long.
CIV3_THISCALL(campaign_entries_reset, 0) {
	const CampaignEntries v(c, c.ecx);
	const uint32_t at = c.esp - temporary_at;
	const Below below(c, temporary_at);
	erase(c, v, v.first().get(), v.last().get());
	const CampaignEntry fill = temporary(c, at);
	resize(c, v, CampaignEntries::least, fill.addr);
	temporary_end(c, fill);
	return c.eax;
}

// An entry: cleared (its names empty, its fields 0, its version 1), its
// FOURCC set, and its destructor.
CIV3_THISCALL(campaign_entry_clear, 0) {
	const CampaignEntry e(c, c.ecx);
	for (const uint32_t at : {name_at, civilization_name_at, difficulty_name_at}) std::memset(civ3::ptr(c, e.addr + at), 0, name_size);
	for (uint32_t at = fields_at; at < fields_end; at += 4) wr(c, e.addr + at, 0);
	e.version() = 1;
	return 0;
}
CIV3_THISCALL(campaign_entry_set_fourcc, 1) {
	if (!A(0)) return 0;
	const CampaignEntry e(c, c.ecx);
	e.io().fourcc() = civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {A(0), DataIO::mmio_toupper});
	return e.io().fourcc();
}
CIV3_THISCALL(campaign_entry_destruct, 0) {
	wr(c, c.ecx, globals::campaign_entry_vtable);
	return civ3::call_method(c, civ3_dataio_destruct, c.ecx);
}

// An entry's write and size (DataIO's slots 8 and 0x10): its version's
// block (the write sets it 1), its fields' from its name to its race, and
// its names' (the size only from version 1).
CIV3_THISCALL(campaign_entry_write, 1) {
	const CampaignEntry e(c, c.ecx);
	e.version() = 1;
	const uint32_t bytes = A(0);
	e.io().set_block(c, e.version().addr, e.version().addr, 4);
	uint32_t n = civ3::call_method(c, civ3_dataio_write, e.addr, {bytes});
	e.io().set_block(c, e.name().addr, e.race().addr, 4);
	n += civ3::call_method(c, civ3_dataio_write, e.addr, {bytes + n});
	e.io().set_block(c, e.civilization_name().addr, e.difficulty_name().addr, name_size);
	return n + civ3::call_method(c, civ3_dataio_write, e.addr, {bytes + n});
}
CIV3_THISCALL(campaign_entry_record_size, 0) {
	const CampaignEntry e(c, c.ecx);
	e.io().set_block(c, e.version().addr, e.version().addr, 4);
	uint32_t n = civ3::call_method(c, civ3_dataio_record_size, e.addr);
	e.io().set_block(c, e.name().addr, e.race().addr, 4);
	n += civ3::call_method(c, civ3_dataio_record_size, e.addr);
	if (e.version() >= 1) {
		e.io().set_block(c, e.civilization_name().addr, e.difficulty_name().addr, name_size);
		n += civ3::call_method(c, civ3_dataio_record_size, e.addr);
	}
	return n;
}

// The record's read, write and size (DataIO's slots 0xc, 8 and 0x10): its
// two dwords' blocks, then its entries in use through their vtables. The
// read makes the vector its count and ten more entries long first, of
// cleared ones. Each returns the record's bytes.
CIV3_THISCALL(campaign_record_read, 1) {
	const CampaignRecord r(c, c.ecx);
	const uint32_t bytes = A(0);
	const uint32_t at = c.esp - temporary_at;
	const Below below(c, temporary_at);
	r.io().set_block(c, r.unknown_1c().addr, r.unknown_1c().addr, 4);
	uint32_t n = civ3::call_method(c, civ3_dataio_read, r.addr, {bytes});
	r.io().set_block(c, r.count().addr, r.count().addr, 4);
	n += civ3::call_method(c, civ3_dataio_read, r.addr, {bytes + n});
	const CampaignEntry fill = temporary(c, at);
	const uint32_t target = static_cast<uint32_t>(r.count().get()) + static_cast<uint32_t>(spare);
	const CampaignEntries v = r.entries();
	const uint32_t have = static_cast<uint32_t>(vector_size(v));
	if (have < target) insert(c, v, v.last().get(), target - have, fill.addr);
	else if (v.first() && target < have) erase(c, v, v.first().get() + target * size, v.last().get());
	temporary_end(c, fill);
	for (int32_t i = 0; i < r.count(); ++i) n += r.entry(i).call_virtual(c, DataIO::read, {bytes + n});
	return n;
}
CIV3_THISCALL(campaign_record_write, 1) {
	const CampaignRecord r(c, c.ecx);
	const uint32_t bytes = A(0);
	r.io().set_block(c, r.unknown_1c().addr, r.unknown_1c().addr, 4);
	uint32_t n = civ3::call_method(c, civ3_dataio_write, r.addr, {bytes});
	r.io().set_block(c, r.count().addr, r.count().addr, 4);
	n += civ3::call_method(c, civ3_dataio_write, r.addr, {bytes + n});
	for (int32_t i = 0; i < r.count(); ++i) n += r.entry(i).call_virtual(c, DataIO::write, {bytes + n});
	return n;
}
CIV3_THISCALL(campaign_record_record_size, 0) {
	const CampaignRecord r(c, c.ecx);
	r.io().set_block(c, r.unknown_1c().addr, r.unknown_1c().addr, 4);
	uint32_t n = civ3::call_method(c, civ3_dataio_record_size, r.addr);
	r.io().set_block(c, r.count().addr, r.count().addr, 4);
	n += civ3::call_method(c, civ3_dataio_record_size, r.addr);
	for (int32_t i = 0; i < r.count(); ++i) n += r.entry(i).call_virtual(c, DataIO::record_size);
	return n;
}

// The record cleared: its entries reset, its dwords 0; and its deleting
// destructor (slot 0).
CIV3_THISCALL(campaign_record_clear, 0) {
	const CampaignRecord r(c, c.ecx);
	civ3::call_method(c, civ3_campaign_entries_reset, r.entries().addr);
	r.unknown_1c() = 0;
	r.count() = 0;
	return 0;
}
CIV3_THISCALL(campaign_record_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_campaign_record_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
