// The replay log (civ3/include/civ3/game/replay.h). Its lists are MSVC 6's
// std::list, whose nodes (`new 0xc`) the saved game's reader and the
// replay's screen walk: a head node without a value, which an empty list
// links to itself, and the nodes before it, as the original's inlined
// push_back and its helpers link them.

#include "civ3/game/replay.h"
#include "civ3/engine/dataio.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"
#include "civ3/word.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/saved_fields.h"
#include "civ3/game/game.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"

#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_rple, "RPLE");
CIV3_STRING(str_rpls, "RPLS");
CIV3_STRING(str_rplt, "RPLT");

} // namespace source_literals
} // namespace

namespace {

using civ3::DataIO;
using civ3::ListNode;
using civ3::Replay;
using civ3::ReplayEntry;
using civ3::ReplayTurn;

uint32_t make_fourcc(const char* text) {
	return civ3::record_code(reinterpret_cast<const uint8_t*>(text), true);
}

// A list's head node, linked to itself.
ListNode* new_head() {
	ListNode* head{static_cast<ListNode*>(civ3::crt::operator_new(sizeof(ListNode)))};
	head->next = head;
	head->prev = head;
	return head;
}

// A node with `value` before `head`, the list's end; the original takes a
// null head or previous node as the new node itself.
void push_back(ListNode* head, void* value) {
	ListNode* prev = head->prev;
	ListNode* node{static_cast<ListNode*>(civ3::crt::operator_new(sizeof(ListNode)))};
	node->next = head ? head : node;
	node->prev = prev ? prev : node;
	head->prev = node;
	node->prev->next = node;
	node->value = value;
}

// A turn as the original's constructors inline it, but for its turn: the
// DataIO's, its list of entries and its record's FOURCC. Null where there is no
// memory, which the callers then write through.
ReplayTurn* new_turn() {
	void* const block = civ3::crt::operator_new(sizeof(ReplayTurn));
	return block ? new (block) ReplayTurn : nullptr;
}

ReplayEntry* new_entry() {
	void* const block = civ3::crt::operator_new(sizeof(ReplayEntry));
	return block ? new (block) ReplayEntry : nullptr;
}

ReplayTurn* turn_of(ListNode* node) { return static_cast<ReplayTurn*>(node->value); }
ReplayTurn* last_turn(Replay* r) { return turn_of(r->turns->prev); }

// The records of a list's items through their vtables' slot, `bytes` on
// after each: the sum, or 0 as soon as one is not above 0. The list's
// cursor walks it.
template <bool Write>
int32_t each(civ3::GameState& rules_state, ListNode*& cursor, ListNode* head, uint8_t* bytes, int32_t total) {
	for (cursor = head->next; cursor != head; cursor = cursor->next) {
		DataIO* item(static_cast<DataIO*>(cursor->value));
		const int32_t n = static_cast<int32_t>(Write ? item->write(rules_state, bytes) : item->record_size(rules_state));
		if (n <= 0) return 0;
		total += n;
		if constexpr (Write) bytes += n;
	}
	return total;
}

// A text and its NUL, as the original's strlen and copy go.
uint32_t text_size(const char* text) {
	return static_cast<uint32_t>(civ3::cstr::view(text).size()) + 1;
}

// A list's nodes after its head unlinked and freed one by one, its count
// taken down by each.
void free_nodes(ListNode* head, int32_t& count) {
	for (ListNode* node = head->next; node != head;) {
		ListNode* n = node;
		node = n->next;
		n->prev->next = n->next;
		n->next->prev = n->prev;
		civ3::crt::operator_delete(n);
		count -= 1;
	}
}

// The frames of the clear and of the first turn's add.

constexpr civ3::SavedRange<ReplayTurn> turn_block = CIV3_SAVED(ReplayTurn, turn, unknown_20);

// RPLE at 0x0058aca0 writes ten bytes from kind, including one padding
// byte and the low half of the text pointer. Only the trailing string
// identifies the text across processes (0x0058ad10).
constexpr uint32_t entry_payload_size = 10;

void entry_fields(ReplayEntry* e, const civ3::SavedFields& fields) {
	fields.scalar(0, e->kind);
	fields.scalar(1, e->player);
	fields.scalar(2, e->x);
	fields.scalar(4, e->y);
	fields.scalar(6, e->other);
}

void set_entry_block(ReplayEntry* e) {
	e->block_begin = &e->kind;
	e->block_end = &e->other;
	e->size = entry_payload_size;
}

} // namespace

// A first turn, turn 0, at the end of the log's list (0x0058b000, which the
// clear jumps to). The turn's empty allocator is copied from an unset
// byte of the original's frame (0x0058b041). The replay writer does not
// save it (0x0058ade0), so use 0. Allocation failure writes at address 0.
void civ3::Replay::add_first_turn() {
	Replay* r = this;
	ReplayTurn* t = new_turn();

	t->unknown_20 = 1;
	t->turn = 0;
	push_back(r->turns, t);
	r->turn_count += 1;
}

// The log emptied: each turn's entries deleted (slot 0 with 1), the nodes
// of its list freed, the turn deleted; then the turns' nodes freed; and a
// first turn added.
void civ3::Replay::clear() {
	Replay* r = this;
	for (ListNode* node = r->turns->next; node != r->turns; node = node->next) {
		ReplayTurn* t = turn_of(node);
		for (ListNode* e = t->entries->next; e != t->entries; e = e->next) {
			ReplayEntry* entry(static_cast<ReplayEntry*>(e->value));
			if (entry) entry->delete_this(1);
		}
		free_nodes(t->entries, t->entry_count);
		t->delete_this(1);
	}
	free_nodes(r->turns, r->turn_count);
	r->add_first_turn();
}

// A turn's and an entry's destructors (the turn's leaves its entries to
// the clear) and the deleting destructors of the three.
civ3::ReplayTurn::~ReplayTurn() {
	ReplayTurn* t = this;
	free_nodes(t->entries, t->entry_count);
	crt::operator_delete(t->entries);
	t->entries = nullptr;
	t->entry_count = 0;
}

civ3::ReplayEntry::~ReplayEntry() {
	ReplayEntry* e = this;
	if (e->text) crt::operator_delete(e->text);
	e->x = -1;
	e->y = -1;
}

// A turn as the original's constructors inline it, but for its turn: the
// DataIO's, its list of entries and its record's FOURCC.
civ3::ReplayTurn::ReplayTurn() {
	entries_allocator = 0;
	entries = new_head();
	entry_count = 0;
	unknown_20 = 1;
	cursor = entries->next;
	fourcc = make_fourcc(::source_literals::str_rplt.get());
}
civ3::ReplayEntry::ReplayEntry() {
	x = 0;
	y = 0;
	text = nullptr;
	fourcc = make_fourcc(::source_literals::str_rple.get());
}
civ3::Replay::Replay() {
	Replay* r = this;
	r->turns = new_head();
	r->turn_count = 0;
	// The two lists' allocators, which the original's inlined constructors
	// take from a byte of its frame that nothing set (0x0058b137,
	// 0x0058b184); nothing reads them.
	r->turns_allocator = 0;

	ReplayTurn* first = new_turn();

	first->unknown_20 = 1;
	first->turn = 0;
	push_back(r->turns, first);
	r->turn_count += 1;
	r->fourcc = make_fourcc(::source_literals::str_rpls.get());
}

// The clear deletes the turns and their entries and adds a first turn,
// which the nodes' deletion here leaves allocated.
civ3::Replay::~Replay() {
	Replay* r = this;
	r->clear();
	free_nodes(r->turns, r->turn_count);
	crt::operator_delete(r->turns);
	r->turns = nullptr;
	r->turn_count = 0;
}

// The turns up to the game's added (0x0058b7b0, which add inlines): their
// bytes at 0x24 are a byte of the original's frame that nothing set, which
// nothing reads; their turn is the last's plus one, and so on, and a turn
// the heap had no memory for is written at 0.
void civ3::Replay::catch_up(civ3::GameState& rules_state) {
	Replay* r = this;
	ReplayTurn* last = last_turn(r);
	const int32_t behind = static_cast<int32_t>(static_cast<uint32_t>(rules_state.game.turn) - static_cast<uint32_t>(last->turn));
	for (int32_t k = 1; k <= behind; ++k) {
		ReplayTurn* t = new_turn();

		t->unknown_20 = 1;
		t->turn = static_cast<int32_t>(static_cast<uint32_t>(k) + static_cast<uint32_t>(last->turn));
		push_back(r->turns, t);
		r->turn_count += 1;
	}
}

// The turns caught up, then the cursor at the first turn's node: that
// turn (0x0058b8e0). Its argument is not read.
ReplayTurn* civ3::Replay::first_turn_caught_up(civ3::GameState& rules_state, const void*) {
	Replay* r = this;
	r->catch_up(rules_state);
	ListNode* node = r->turns->next;
	r->cursor = node;
	return turn_of(node);
}

// The cursor on to the next turn (0x0058be30): that turn, or none past the
// last, where the cursor is then the list's head.
ReplayTurn* civ3::Replay::next_turn() {
	Replay* r = this;
	ListNode* node = r->cursor->next;
	r->cursor = node;
	if (node == r->turns) return nullptr;
	return turn_of(node);
}

// The cursor back to the previous turn (0x0058be50): that turn, or none at
// the first, where the cursor stays.
ReplayTurn* civ3::Replay::previous_turn() {
	Replay* r = this;
	if (r->cursor == r->turns->next) return nullptr;
	ListNode* node = r->cursor->prev;
	r->cursor = node;
	return turn_of(node);
}

// The number of the cursor's turn (0x0058be70).
int32_t civ3::Replay::cursor_turn_number() {
	Replay* r = this;
	return turn_of(r->cursor)->turn;
}

// The turns caught up to the game's, then the last turn's number (0x0058be80).
int32_t civ3::Replay::last_turn_number(civ3::GameState& rules_state) {
	Replay* r = this;
	r->catch_up(rules_state);
	return last_turn(r)->turn;
}

void civ3::Replay::add(civ3::GameState& rules_state, uint8_t kind, int32_t player, int32_t x, int32_t y, const char* text, uint8_t other) {
	Replay* r = this;
	r->catch_up(rules_state);
	ReplayTurn* now = last_turn(r);
	ReplayEntry* e = new_entry();
	// The entry takes the byte and words of the arguments at 0x0058b70c,
	// 0x0058b71e and 0x0058b726.
	e->kind = kind;
	e->player = static_cast<uint8_t>(player);
	e->other = other;
	e->x = static_cast<int16_t>(x);
	e->y = static_cast<int16_t>(y);
	if (text) {
		const uint32_t n = text_size(text);
		char* const copy = static_cast<char*>(civ3::crt::operator_new(n));
		e->text = copy;
		std::memmove(civ3::raw_bytes(copy), civ3::raw_bytes(text), n);
	}
	push_back(now->entries, e);
	now->entry_count += 1;
	now->unknown_20 = 0;
}

namespace civ3::replay {

// The log's header: its FOURCC and its count of turns.
struct LogHeader {
	uint32_t fourcc;
	int32_t turn_count;
};
static_assert(sizeof(LogHeader) == 8);

} // namespace civ3::replay

// The FOURCC and the count of turns, then the turns.
uint32_t civ3::Replay::write(civ3::GameState& rules_state, void* a0) {
	Replay* r = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	civ3::store(civ3::raw_bytes(bytes), replay::LogHeader{r->fourcc, r->turn_count});
	return each<true>(rules_state, r->cursor, r->turns, bytes + 8, 8);
}

// Another FOURCC reads nothing. The log is cleared (which adds its first
// turn), then each turn is added and read; the count goes up before its
// read's result is tested. A turn's byte at 0x24 is the low byte of where it
// is read from, the original's argument slot.
uint32_t civ3::Replay::read(civ3::GameState& rules_state, void* a0) {
	Replay* r = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	const replay::LogHeader header = civ3::load<replay::LogHeader>(civ3::raw_bytes(bytes));
	if (r->fourcc != header.fourcc) return 0;
	const int32_t count = header.turn_count;
	uint8_t* at = bytes + 8;
	int32_t total = 8;
	r->clear();
	for (int32_t i = 0; i < count; ++i) {
		ReplayTurn* t = new_turn();
		const int32_t n = static_cast<int32_t>(t->read(rules_state, at));
		push_back(r->turns, t);
		r->turn_count += 1;
		if (n <= 0) return 0;
		total += n;
		at += n;
	}
	r->cursor = r->turns->next;
	return total;
}

uint32_t civ3::Replay::record_size(civ3::GameState& rules_state) {
	Replay* r = this;
	return each<false>(rules_state, r->cursor, r->turns, nullptr, 8);
}

// The turn's block (its turn and unknown_20), its count of entries, then
// the entries.
uint32_t civ3::ReplayTurn::write(civ3::GameState& rules_state, void* a0) {
	ReplayTurn* t = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	const int32_t n = static_cast<int32_t>(write_saved_record(t, t, turn_block, civ3::raw_bytes(bytes)));
	civ3::store(civ3::raw_bytes(bytes) + n, static_cast<int32_t>(t->entry_count));
	return each<true>(rules_state, t->cursor, t->entries, bytes + n + 4, n + 4);
}

// As the log's read, each entry added (the count up) before its read's
// result is tested; the entries are appended to those the turn has.
uint32_t civ3::ReplayTurn::read(civ3::GameState& rules_state, void* a0) {
	ReplayTurn* t = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	const int32_t n = static_cast<int32_t>(read_saved_record(t, t, turn_block, civ3::raw_bytes(bytes)));
	const int32_t count = civ3::load<int32_t>(civ3::raw_bytes(bytes) + n);
	uint8_t* at = bytes + n + 4;
	int32_t total = n + 4;
	for (int32_t i = 0; i < count; ++i) {
		ReplayEntry* e = new_entry();
		const int32_t m = static_cast<int32_t>(e->read(rules_state, at));
		push_back(t->entries, e);
		t->entry_count += 1;
		if (m <= 0) return 0;
		total += m;
		at += m;
	}
	t->cursor = t->entries->next;
	return total;
}

uint32_t civ3::ReplayTurn::record_size(civ3::GameState& rules_state) {
	ReplayTurn* t = this;
	t->set_block(t, turn_block);
	const int32_t n = static_cast<int32_t>(t->DataIO::block_record_size());
	if (n <= 0) return 0;
	return each<false>(rules_state, t->cursor, t->entries, nullptr, n + 4);
}

uint32_t civ3::ReplayEntry::write(civ3::GameState&, void* a0) {
	ReplayEntry* e = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	set_entry_block(e);
	uint8_t* const record = civ3::raw_bytes(bytes);
	civ3::store(record, civ3::RecordHeader{e->fourcc, e->size});
	entry_fields(e, {record + DataIO::header, entry_payload_size, true});
	constexpr uint32_t n = DataIO::header + entry_payload_size;
	if (char* const text = e->text) {
		const uint32_t m = text_size(text);
		std::memmove(civ3::raw_bytes(bytes) + n, civ3::raw_bytes(text), m);
		return static_cast<int32_t>(n + m);
	}
	civ3::raw_bytes(bytes)[n] = 0;
	return static_cast<int32_t>(n + 1);
}

uint32_t civ3::ReplayEntry::read(civ3::GameState&, void* a0) {
	ReplayEntry* e = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	set_entry_block(e);
	uint8_t* const record = civ3::raw_bytes(bytes);
	const auto size = e->DataIO::payload_size(record);
	if (!size) return 0;
	entry_fields(e, {record + DataIO::header, std::min(*size, entry_payload_size), false});
	const uint32_t n = DataIO::header + *size;
	const char* const text = reinterpret_cast<const char*>((bytes + static_cast<int32_t>(n)));
	if (!civ3::raw_bytes(text)[0]) {
		e->text = nullptr;
		return static_cast<int32_t>(n + 1);
	}
	const uint32_t m = text_size(text);
	char* const copy = static_cast<char*>(civ3::crt::operator_new(m));
	e->text = copy;
	std::memmove(civ3::raw_bytes(copy), civ3::raw_bytes(text), m);
	return static_cast<int32_t>(n + m);
}

uint32_t civ3::ReplayEntry::record_size(civ3::GameState&) {
	ReplayEntry* e = this;
	set_entry_block(e);
	const uint32_t n = e->DataIO::block_record_size();
	if (!n) return 0;
	char* const text = e->text;
	return static_cast<int32_t>(n + (text ? text_size(text) : 1));
}

civ3::DataIO* civ3::Replay::delete_this(uint32_t flags) {
	Replay* self = this;
	self->~Replay();
	if (flags & 1) civ3::crt::operator_delete(self);
	return self;
}
civ3::DataIO* civ3::ReplayTurn::delete_this(uint32_t flags) {
	ReplayTurn* self = this;
	self->~ReplayTurn();
	if (flags & 1) civ3::crt::operator_delete(self);
	return self;
}
civ3::DataIO* civ3::ReplayEntry::delete_this(uint32_t flags) {
	ReplayEntry* self = this;
	self->~ReplayEntry();
	if (flags & 1) civ3::crt::operator_delete(self);
	return self;
}
// The first node is the sentinel's successor.
civ3::PtrListIterator* civ3::PtrList::begin(PtrListIterator* out) {
	PtrList* list = this;
	out->node = list->head->next;
	return out;
}
// Advance out past the erased node.
civ3::PtrListIterator* civ3::PtrList::erase(PtrListIterator* out, ListNode* node) {
	PtrList* list = this;
	ListNode* next = node->next;
	node->prev->next = next;
	next->prev = node->prev;
	civ3::crt::operator_delete(node);
	list->size -= 1;
	out->node = next;
	return out;
}
// Postfix increment writes the old node after moving the iterator. The
// callers at 0x00405ef8, 0x00405f45, 0x00406186 and 0x004063f3 read
// the returned iterator and overwrite EDX before reading it.
civ3::PtrListIterator* civ3::PtrListIterator::next(PtrListIterator* out, int32_t) {
	PtrListIterator* iterator = this;
	ListNode* node = iterator->node;
	iterator->node = node->next;
	out->node = node;
	return out;
}
civ3::PtrListIterator* civ3::PtrList::insert(PtrListIterator* out, ListNode* where, const uint32_t* value) {
	PtrList* list = this;
	ListNode* prev = where->prev;
	ListNode* node(static_cast<ListNode*>(civ3::crt::operator_new(sizeof(ListNode))));
	node->next = where;
	node->prev = prev ? prev : node;
	where->prev = node;
	node->prev->next = node;
	// 0x0058c200 tests the placement-new destination, a field of a node that
	// exists, before copying the value.
	node->value = (*reinterpret_cast<void* const*>(const_cast<uint32_t*>(value)));
	list->size += 1;
	out->node = node;
	return out;
}
