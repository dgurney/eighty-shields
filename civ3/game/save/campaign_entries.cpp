// The campaigns' record's vector of entries (civ3/include/civ3/game/hall_of_fame.h's
// CampaignEntries, MSVC 6's std::vector<CampaignEntry>) and the record's and
// an entry's DataIO slots. The vector's members and the algorithms they use
// are the library's, an entry 0x348 bytes: its copy assignment (the version,
// the three names as strcpy copies them and the fields between) and its copy
// constructor (the DataIO's fields, then the same fields whole). Their
// allocations and the entries' destructors are what the game sees of them,
// in the library's order.

#include "civ3/engine/saved_fields.h"
#include "civ3/game/campaign_entries.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/source_literals.h"
#include "civ3/globals.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/exe_names.h"
#include "civ3/raw.h"

#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <utility>

namespace {
using civ3::CampaignEntries;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
constexpr uint32_t size = CampaignEntry::size;
constexpr uint32_t name_size = sizeof(CampaignEntry::name);
// The entries a record's read and reset keep beyond its count.
constexpr int32_t spare = 10;

// The entries from `first` to `last`, by their count.
int32_t count(CampaignEntry* first, CampaignEntry* last) {
	return (reinterpret_cast<uint8_t*>(last) - reinterpret_cast<uint8_t*>(first)) / static_cast<int32_t>(size);
}
void assign_fields(CampaignEntry* to, CampaignEntry* from) {
	to->campaign = from->campaign;
	to->score = from->score;
	to->unknown_12c = from->unknown_12c;
	to->civilization = from->civilization;
	to->difficulty = from->difficulty;
	to->victory = from->victory;
	to->race = from->race;
}

// The entry's members from the name on, in the original's order; the
// names' strcpy runs on through them.
enum class EntryText : uint32_t { name = 0, civilization_name = 8, difficulty_name = 9 };

// The assignment strcpys each name. A name that fills its 0x104 bytes
// without a NUL, as only an edited record file holds, copies on byte by
// byte from the source's members after it into the destination's, to the
// first NUL: the bytes the members' own copies write after it. The
// original's goes on past the entry into the heap beside it; the rewrite's
// stops at the entry's end, the last name then the source's, without a NUL.
void copy_name(CampaignEntry* dst, CampaignEntry* src, EntryText first) {
	using Members = std::array<std::pair<uint8_t*, size_t>, 10>;
	const auto members = [](CampaignEntry* e) {
		const auto text = [](auto& f) { return std::pair{civ3::raw_bytes(f.ptr()), sizeof(f)}; };
		const auto word = [](int32_t& f) { return std::pair{civ3::raw_bytes(&f), sizeof(int32_t)}; };
		return Members{text(e->name), word(e->campaign), word(e->score), word(e->unknown_12c), word(e->civilization),
		               word(e->difficulty), word(e->victory), word(e->race), text(e->civilization_name), text(e->difficulty_name)};
	};
	const Members to = members(dst), from = members(src);
	for (size_t k = static_cast<size_t>(first); k < std::size(to); ++k)
		for (size_t i = 0; i < to[k].second; ++i) {
			const uint8_t b = from[k].first[i];
			to[k].first[i] = b;
			if (!b) return;
		}
}

void assign(CampaignEntry* dst, CampaignEntry* src) {
	dst->version = src->version;
	copy_name(dst, src, EntryText::name);
	assign_fields(dst, src);
	copy_name(dst, src, EntryText::civilization_name);
	copy_name(dst, src, EntryText::difficulty_name);
}

// An entry copied into the vector's storage at `dst`, where nothing lives.
void construct_copy(CampaignEntry* dst, CampaignEntry* src) {
	if (!dst) return;
	new (dst) CampaignEntry(*src);
}

// Each entry of the range destroyed, as the original's call of its slot 0
// with 0 does: its destructor without the free.
void destroy(CampaignEntry* first, CampaignEntry* last) {
	for (CampaignEntry* e = first; e != last; e = (e + 1)) std::destroy_at(e);
}

CampaignEntry* construct_range(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to) {
	for (; first != last; first = (first + 1), to = (to + 1)) construct_copy(static_cast<CampaignEntry*>(to), static_cast<CampaignEntry*>(first));
	return to;
}
void construct_n(CampaignEntry* to, uint32_t n, CampaignEntry* value) {
	for (; n; --n, to = (to + 1)) construct_copy(static_cast<CampaignEntry*>(to), value);
}
CampaignEntry* copy_range(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to) {
	for (; first != last; first = (first + 1), to = (to + 1)) assign(static_cast<CampaignEntry*>(to), static_cast<CampaignEntry*>(first));
	return to;
}
CampaignEntry* copy_back(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to) {
	while (last != first) {
		last = (last + -1);
		to = (to + -1);
		assign(static_cast<CampaignEntry*>(to), static_cast<CampaignEntry*>(last));
	}
	return to;
}
void fill(CampaignEntry* first, CampaignEntry* last, CampaignEntry* value) {
	for (; first != last; first = (first + 1)) assign(static_cast<CampaignEntry*>(first), value);
}

int32_t vector_size(CampaignEntries* v) { return v->first ? count(v->first, v->last) : 0; }

// insert(pos, n, value): where the room past the last is short of n, a new
// block of the size and the larger of the size and n, the entries before
// pos, the n copies and those after it built there, the old ones destroyed
// and their block freed; else the entries moved up by n and the copies
// assigned and built where the move leaves room.
void insert(CampaignEntries* v, CampaignEntry* pos, uint32_t n, CampaignEntry* value) {
	CampaignEntry* last = v->last;
	const int32_t count_n = static_cast<int32_t>(n);
	if (static_cast<uint32_t>(count(last, v->end)) < n) {
		CampaignEntry* first = v->first;
		const uint32_t old = first ? static_cast<uint32_t>(count(first, last)) : 0;
		const int32_t total = static_cast<int32_t>((first && n < old ? old : n) + old);
		CampaignEntry* block =
			static_cast<CampaignEntry*>(civ3::crt::operator_new(static_cast<uint32_t>(total < 0 ? 0 : total) * size));
		CampaignEntry* to = construct_range(first, pos, block);
		construct_n(to, n, value);
		to = (to + count_n);
		construct_range(pos, v->last, to);
		destroy(v->first, v->last);
		civ3::crt::operator_delete(v->first);
		v->end = (block + total);
		const uint32_t kept = v->first ? static_cast<uint32_t>(count(v->first, v->last)) : 0;
		v->first = block;
		v->last = (block + static_cast<int32_t>(n + kept));
	} else if (static_cast<uint32_t>(count(pos, last)) < n) {
		construct_range(pos, last, (pos + count_n));
		CampaignEntry* after = v->last;
		construct_n(after, n - static_cast<uint32_t>(count(pos, after)), value);
		fill(pos, v->last, value);
		v->last = (v->last + count_n);
	} else if (n) {
		construct_range((last + -count_n), last, last);
		copy_back(pos, (v->last + -count_n), v->last);
		fill(pos, (pos + count_n), value);
		v->last = (v->last + count_n);
	}
}

// erase(first, last): the entries after the range moved down over it, those
// it leaves at the end destroyed. Returns `first`.
CampaignEntry* erase(CampaignEntries* v, CampaignEntry* first, CampaignEntry* last) {
	CampaignEntry* end = copy_range(last, v->last, first);
	destroy(end, v->last);
	v->last = end;
	return first;
}

// resize(n, value): copies of `value` added at the end, as insert's, or the
// entries past n erased.
void resize(CampaignEntries* v, uint32_t n, CampaignEntry* value) {
	if (static_cast<uint32_t>(vector_size(v)) < n) insert(v, v->last, n - static_cast<uint32_t>(vector_size(v)), value);
	else if (v->first) erase(v, (v->first + static_cast<int32_t>(n)), v->last);
}

// An entry in the original's frame, after its constructor. The original's
// last_error is the stack's dword there, which no constructor sets and the
// copies take into each entry; nothing reads an entry's (DataIO's code only
// sets it, on a failure, and the records keep none of the DataIO), so this
// one's is no error.
CampaignEntry* temporary(CampaignEntry* e) {
	e->last_error = 0;
	return e;
}

} // namespace

// The library's helpers, each the original's own function.

CampaignEntry* civ3::CampaignEntry::assign(CampaignEntry* from) {
	CampaignEntry* to = this;
	::assign(to, from);
	return to;
}

std::string civ3::CampaignEntry::name_text() const {
	return civ3::TextRead()
	    .from(name)
	    .from(campaign)
	    .from(score)
	    .from(unknown_12c)
	    .from(civilization)
	    .from(difficulty)
	    .from(victory)
	    .from(race)
	    .from(civilization_name)
	    .from(difficulty_name)
	    .take();
}

std::string civ3::CampaignEntry::civilization_name_text() const {
	return civ3::TextRead()
	    .from(civilization_name)
	    .from(difficulty_name)
	    .take();
}

std::string civ3::CampaignEntry::difficulty_name_text() const {
	return civ3::TextRead()
	    .from(difficulty_name)
	    .take();
}

void civ3::CampaignEntries::destroy(CampaignEntry* first, CampaignEntry* last) {
	::destroy(first, last);
}

namespace civ3::game {

void campaign_entries_fill(CampaignEntry* first, CampaignEntry* last, CampaignEntry* value) {
	fill(first, last, value);
}

CampaignEntry* campaign_entries_copy_backward(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to) {
	return copy_back(first, last, to);
}

CampaignEntry* campaign_entries_copy(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to) {
	return copy_range(first, last, to);
}

} // namespace civ3::game

int32_t civ3::CampaignEntries::size() {
	CampaignEntries* entries = this;
	return vector_size(entries);
}

void civ3::CampaignEntries::insert(CampaignEntry* pos, uint32_t n, CampaignEntry* value) {
	CampaignEntries* entries = this;
	::insert(entries, pos, n, value);
}

CampaignEntry* civ3::CampaignEntries::erase(CampaignEntry* first, CampaignEntry* last) {
	CampaignEntries* entries = this;
	return ::erase(entries, first, last);
}

void civ3::CampaignEntries::resize(uint32_t n, CampaignEntry* value) {
	CampaignEntries* entries = this;
	::resize(entries, n, value);
}

// The vector's allocator, an empty class's byte that nothing reads, is 0
// (the original copies a byte of its frame that nothing writes).
civ3::CampaignEntries::CampaignEntries() {
	allocator = 0;
	first = nullptr;
	last = nullptr;
	end = nullptr;
}
civ3::CampaignEntries::~CampaignEntries() {
	CampaignEntries* entries = this;
	::destroy(entries->first, entries->last);
	civ3::crt::operator_delete(entries->first);
	entries->first = nullptr;
	entries->last = nullptr;
	entries->end = nullptr;
}

// The vector emptied and made ten cleared entries long.
void civ3::CampaignEntries::reset() {
	CampaignEntries* entries = this;
	::erase(entries, entries->first, entries->last);
	CampaignEntry fill_storage;
	::resize(entries, CampaignEntries::least, temporary(&fill_storage));
}

// An entry: cleared (its names empty, its fields 0, its version 1) and its
// FOURCC set.
uint32_t civ3::CampaignEntry::clear() {
	CampaignEntry* e = this;
	for (civ3::FixedString<name_size>* name : {&e->name, &e->civilization_name, &e->difficulty_name})
		std::memset(name->data(), 0, name_size);
	e->campaign = 0;
	e->score = 0;
	e->unknown_12c = 0;
	e->civilization = 0;
	e->difficulty = 0;
	e->victory = 0;
	e->race = 0;
	e->version = 1;
	return 0;
}
uint32_t civ3::CampaignEntry::set_fourcc(const char* text) {
	CampaignEntry* e = this;
	if (!text) return 0;
	const uint32_t fourcc = civ3::record_code(civ3::raw_bytes(text), true);
	e->fourcc = fourcc;
	return fourcc;
}

// An entry: "GMRC", cleared.
civ3::CampaignEntry::CampaignEntry() {
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_gmrc.get()), true);
	clear();
}
// The copy: the DataIO's fields after the vtable, then the entry's own.
civ3::CampaignEntry::CampaignEntry(const CampaignEntry& src) : DataIO(src) {
	version = src.version;
	name = src.name;
	assign_fields(this, const_cast<CampaignEntry*>(&src));
	civilization_name = src.civilization_name;
	difficulty_name = src.difficulty_name;
}

// An entry's write and size (DataIO's slots 8 and 0x10): its version's
// block (the write sets it 1), its fields' from its name to its race, and
// its names' (the size only from version 1).
uint32_t civ3::CampaignEntry::write(civ3::GameState&, void* bytes) {
	CampaignEntry* e = this;
	e->version = 1;
	uint32_t n = write_saved_record(e, e, civ3::campaign_entry_version, civ3::raw_bytes(bytes));
	n += write_saved_record(e, e, civ3::campaign_entry_fields, civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n)));
	return n + write_saved_record(e, e, civ3::campaign_entry_names, civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n)));
}
uint32_t civ3::CampaignEntry::record_size(civ3::GameState&) {
	civ3::CampaignEntry* e = this;
	e->set_block(e, civ3::campaign_entry_version);
	uint32_t n = static_cast<civ3::DataIO*>(e)->DataIO::block_record_size();
	e->set_block(e, civ3::campaign_entry_fields);
	n += static_cast<civ3::DataIO*>(e)->DataIO::block_record_size();
	if (e->version >= 1) {
		e->set_block(e, civ3::campaign_entry_names);
		n += static_cast<civ3::DataIO*>(e)->DataIO::block_record_size();
	}
	return n;
}
// The record's read, write and size (DataIO's slots 0xc, 8 and 0x10): its
// two dwords' blocks, then its entries in use through their vtables. The
// read makes the vector its count and ten more entries long first, of
// cleared ones. Each returns the record's bytes.
uint32_t civ3::CampaignRecord::read(civ3::GameState& rules_state, void* bytes) {
	CampaignRecord* r = this;
	uint32_t n = read_saved_record(r, r, civ3::campaign_record_first, civ3::raw_bytes(bytes));
	n += read_saved_record(r, r, civ3::campaign_record_count, civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n)));
	{
		CampaignEntry fill_storage;
		CampaignEntry* fill = temporary(&fill_storage);
		const uint32_t target = static_cast<uint32_t>(r->count) + static_cast<uint32_t>(spare);
		CampaignEntries* v = &r->entries;
		const uint32_t have = static_cast<uint32_t>(vector_size(v));
		if (have < target) insert(v, v->last, target - have, fill);
		else if (v->first && target < have) erase(v, (v->first + static_cast<int32_t>(target)), v->last);
	}
	for (int32_t i = 0; i < r->count; ++i) n += r->entry(i)->read(rules_state, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n));
	return n;
}
uint32_t civ3::CampaignRecord::write(civ3::GameState& rules_state, void* a0) {
	civ3::CampaignRecord* r = this;
	uint8_t* const bytes = static_cast<uint8_t*>(a0);
	uint32_t n = write_saved_record(r, r, civ3::campaign_record_first, civ3::raw_bytes(bytes));
	n += write_saved_record(r, r, civ3::campaign_record_count, civ3::raw_bytes(bytes + static_cast<int32_t>(n)));
	for (int32_t i = 0; i < r->count; ++i) n += static_cast<::civ3::DataIO*>(r->entry(i))->write(rules_state, bytes + static_cast<int32_t>(n));
	return n;
}
uint32_t civ3::CampaignRecord::record_size(civ3::GameState& rules_state) {
	civ3::CampaignRecord* r = this;
	r->set_block(r, civ3::campaign_record_first);
	uint32_t n = static_cast<civ3::DataIO*>(r)->DataIO::block_record_size();
	r->set_block(r, civ3::campaign_record_count);
	n += static_cast<civ3::DataIO*>(r)->DataIO::block_record_size();
	for (int32_t i = 0; i < r->count; ++i) n += static_cast<::civ3::DataIO*>(r->entry(i))->record_size(rules_state);
	return n;
}
// The record cleared: its entries reset, its dwords 0; and its deleting
// destructor (slot 0).
uint32_t civ3::CampaignRecord::clear() {
	civ3::CampaignRecord* r = this;
	r->entries.reset();
	r->unknown_1c = 0;
	r->count = 0;
	return 0;
}
civ3::DataIO* civ3::CampaignRecord::delete_this(uint32_t flags) {
	CampaignRecord* record = this;
	record->~CampaignRecord();
	if (flags & 1) crt::operator_delete(record);
	return record;
}
