// The replay log (civ3/include/civ3/game/replay.h). Its lists are MSVC 6's
// std::list, whose nodes (`new 0xc`) the saved game's reader and the
// replay's screen walk: a head node without a value, which an empty list
// links to itself, and the nodes before it, as the original's inlined
// push_back and its helpers link them.

#include "civ3/game/replay.h"
#include "civ3/engine/dataio.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"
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
using civ3::Field;
using civ3::ListNode;
using civ3::Replay;
using civ3::ReplayEntry;
using civ3::ReplayTurn;
using civ3::gaddr;

uint32_t make_fourcc(const char* text) {
	return civ3::record_code(reinterpret_cast<const uint8_t*>(text), true);
}

// A list's head node, linked to itself.
ListNode new_head() {
	const ListNode head{civ3::crt::operator_new(sizeof(ListNode::Layout)).as<ListNode>()};
	head.next() = head;
	head.prev() = head;
	return head;
}

// A node with `value` before `head`, the list's end; the original takes a
// null head or previous node as the new node itself.
void push_back(ListNode head, gaddr<void> value) {
	const ListNode prev = *head.prev();
	const ListNode node{civ3::crt::operator_new(sizeof(ListNode::Layout)).as<ListNode>()};
	node.next() = head ? head : node;
	node.prev() = prev ? prev : node;
	head.prev() = node;
	node.prev()->next() = node;
	node.value() = value;
}

// A turn as the original's constructors inline it, but for its turn: the
// DataIO's, its list of entries and its record's FOURCC. Null where there is no
// memory, which the callers then write through.
ReplayTurn new_turn() {
	const ReplayTurn t{civ3::crt::operator_new(sizeof(ReplayTurn::Layout)).as<ReplayTurn>()};
	if (!t) return t;
	civ3::engine::dataio_construct(t.io());
	t.entries_allocator() = 0;
	t.entries() = new_head();
	t.entry_count() = 0;
	t.io().vtable() = CIV3_VTABLE(replay_turn_vtable);
	t.unknown_20() = 1;
	t.cursor() = t.entries()->next().get();
	t.io().fourcc() = make_fourcc(::source_literals::str_rplt.get());
	return t;
}

ReplayEntry new_entry() {
	const ReplayEntry e{civ3::crt::operator_new(sizeof(ReplayEntry::Layout)).as<ReplayEntry>()};
	if (!e) return e;
	civ3::engine::dataio_construct(e.io());
	e.x() = 0;
	e.y() = 0;
	e.io().vtable() = CIV3_VTABLE(replay_entry_vtable);
	e.text() = nullptr;
	e.io().fourcc() = make_fourcc(::source_literals::str_rple.get());
	return e;
}

ReplayTurn turn_of(ListNode node) { return ReplayTurn(node.value().get().as<ReplayTurn>()); }
ReplayTurn last_turn(Replay r) { return turn_of(*r.turns()->prev()); }

// The records of a list's items through their vtables' slot, `bytes` on
// after each: the sum, or 0 as soon as one is not above 0. The list's
// cursor walks it.
template <bool Write>
int32_t each(const civ3::Ptr<ListNode>& cursor, ListNode head, gaddr<uint8_t> bytes, int32_t total) {
	for (cursor.set(head.next().get()); cursor != head; cursor.set(cursor->next().get())) {
		const DataIO item(cursor->value().get().as<DataIO>());
		const int32_t n = static_cast<int32_t>(Write ? item.write(bytes) : item.record_size());
		if (n <= 0) return 0;
		total += n;
		if constexpr (Write) bytes += n;
	}
	return total;
}

// A text and its NUL, as the original's strlen and copy go.
uint32_t text_size(gaddr<const char> text) {
	return static_cast<uint32_t>(civ3::cstr::view(civ3::chars(text)).size()) + 1;
}

// A list's nodes after its head unlinked and freed one by one, its count
// taken down by each.
void free_nodes(ListNode head, Field<int32_t> count) {
	for (ListNode node = *head.next(); node != head;) {
		const ListNode n = node;
		node = *n.next();
		n.prev()->next() = n.next().get();
		n.next()->prev() = n.prev().get();
		civ3::crt::operator_delete(n.ptr());
		count -= 1;
	}
}

// The frames of the clear and of the first turn's add.

constexpr civ3::SavedRange<ReplayTurn> turn_block = CIV3_SAVED(ReplayTurn, turn, unknown_20);

// RPLE at 0x0058aca0 writes ten bytes from kind, including one padding
// byte and the low half of the text pointer. Only the trailing string
// identifies the text across processes (0x0058ad10).
constexpr uint32_t entry_payload_size = 10;

void entry_fields(ReplayEntry e, const civ3::SavedFields& fields) {
	fields.scalar(0, e.kind());
	fields.scalar(1, e.player());
	fields.scalar(2, e.x());
	fields.scalar(4, e.y());
	fields.scalar(6, e.other());
}

void set_entry_block(ReplayEntry e) {
	e.io().block_begin() = e.kind().ptr();
	e.io().block_end() = e.other().ptr();
	e.io().size() = entry_payload_size;
}

} // namespace

namespace civ3::replay {

// A first turn, turn 0, at the end of the log's list (0x0058b000, which the
// clear jumps to). The turn's empty allocator is copied from an unset
// byte of the original's frame (0x0058b041). The replay writer does not
// save it (0x0058ade0), so use 0. Allocation failure writes at address 0.
void add_first_turn(Replay r) {
	const ReplayTurn t = new_turn();

	t.unknown_20() = 1;
	t.turn() = 0;
	push_back(*r.turns(), t.ptr());
	r.turn_count() += 1;
}

// The log emptied: each turn's entries deleted (slot 0 with 1), the nodes
// of its list freed, the turn deleted; then the turns' nodes freed; and a
// first turn added.
void clear(Replay r) {
	for (ListNode node = *r.turns()->next(); node != *r.turns(); node = *node.next()) {
		const ReplayTurn t = turn_of(node);
		for (ListNode e = *t.entries()->next(); e != *t.entries(); e = *e.next()) {
			const ReplayEntry entry(e.value().get().as<ReplayEntry>());
			if (entry) entry.delete_with(1);
		}
		free_nodes(*t.entries(), t.entry_count());
		t.delete_with(1);
	}
	free_nodes(*r.turns(), r.turn_count());
	add_first_turn(r);
}

// A turn's and an entry's destructors (the turn's leaves its entries to
// the clear) and the deleting destructors of the three.
void destruct_turn(ReplayTurn t) {
	free_nodes(*t.entries(), t.entry_count());
	crt::operator_delete(t.entries().get());
	t.entries() = nullptr;
	t.entry_count() = 0;
	civ3::engine::dataio_destruct(t.io());
}
uint32_t destruct_entry(ReplayEntry e) {
	e.io().vtable() = CIV3_VTABLE(replay_entry_vtable);
	if (e.text()) crt::operator_delete(e.text().get());
	e.x() = -1;
	e.y() = -1;
	civ3::engine::dataio_destruct(e.io());
	return 0xffff;
}

} // namespace civ3::replay

namespace civ3::replay {

// The log's byte at 0x1c and its first turn's at 0x24 are a byte of the
// original's frame that nothing set, which nothing reads either.
Replay construct(Replay r) {
	civ3::engine::dataio_construct(r.io());
	r.turns() = new_head();
	r.turn_count() = 0;
	r.io().vtable() = CIV3_VTABLE(replay_vtable);
	// The two lists' allocators, which the original's inlined constructors
	// take from a byte of its frame that nothing set (0x0058b137,
	// 0x0058b184); nothing reads them.
	r.turns_allocator() = 0;

	const ReplayTurn first = new_turn();

	first.unknown_20() = 1;
	first.turn() = 0;
	push_back(*r.turns(), first.ptr());
	r.turn_count() += 1;
	r.io().fourcc() = make_fourcc(::source_literals::str_rpls.get());
	return r;
}

// The clear deletes the turns and their entries and adds a first turn,
// which the nodes' deletion here leaves allocated.
void destruct(Replay r) {
	r.io().vtable() = CIV3_VTABLE(replay_vtable);
	clear(r);
	free_nodes(*r.turns(), r.turn_count());
	crt::operator_delete(r.turns().get());
	r.turns() = nullptr;
	r.turn_count() = 0;
	civ3::engine::dataio_destruct(r.io());
}

// The turns up to the game's added (0x0058b7b0, which add inlines): their
// bytes at 0x24 are a byte of the original's frame that nothing set, which
// nothing reads; their turn is the last's plus one, and so on, and a turn
// the heap had no memory for is written at 0.
void catch_up(Replay r) {
	const ReplayTurn last = last_turn(r);
	const int32_t behind = static_cast<int32_t>(static_cast<uint32_t>(the_game().turn()) - static_cast<uint32_t>(last.turn()));
	for (int32_t k = 1; k <= behind; ++k) {
		const ReplayTurn t = new_turn();

		t.unknown_20() = 1;
		t.turn() = static_cast<int32_t>(static_cast<uint32_t>(k) + static_cast<uint32_t>(last.turn()));
		push_back(*r.turns(), t.ptr());
		r.turn_count() += 1;
	}
}

// The turns caught up, then the cursor at the first turn's node: that
// turn (0x0058b8e0). Its argument is not read.
ReplayTurn first_turn_caught_up(Replay r, gaddr<const void>) {
	catch_up(r);
	const ListNode node = *r.turns()->next();
	r.cursor() = node;
	return turn_of(node);
}

// The cursor on to the next turn (0x0058be30): that turn, or none past the
// last, where the cursor is then the list's head.
ReplayTurn next_turn(Replay r) {
	const ListNode node = *r.cursor()->next();
	r.cursor() = node;
	if (node == *r.turns()) return ReplayTurn::none();
	return turn_of(node);
}

// The cursor back to the previous turn (0x0058be50): that turn, or none at
// the first, where the cursor stays.
ReplayTurn previous_turn(Replay r) {
	if (r.cursor() == r.turns()->next().get()) return ReplayTurn::none();
	const ListNode node = *r.cursor()->prev();
	r.cursor() = node;
	return turn_of(node);
}

// The number of the cursor's turn (0x0058be70).
int32_t cursor_turn_number(Replay r) { return turn_of(*r.cursor()).turn(); }

// The turns caught up to the game's, then the last turn's number (0x0058be80).
int32_t last_turn_number(Replay r) {
	catch_up(r);
	return last_turn(r).turn();
}

void add(Replay r, uint8_t kind, int32_t player, int32_t x, int32_t y, gaddr<const char> text, uint8_t other) {
	catch_up(r);
	const ReplayTurn now = last_turn(r);
	const ReplayEntry e = new_entry();
	// The entry takes the byte and words of the arguments at 0x0058b70c,
	// 0x0058b71e and 0x0058b726.
	e.kind() = kind;
	e.player() = static_cast<uint8_t>(player);
	e.other() = other;
	e.x() = static_cast<int16_t>(x);
	e.y() = static_cast<int16_t>(y);
	if (text) {
		const uint32_t n = text_size(text);
		const gaddr<char> copy = civ3::crt::operator_new(n).as<char>();
		e.text() = copy;
		std::memmove(civ3::raw_bytes(copy), civ3::raw_bytes(text), n);
	}
	push_back(*now.entries(), e.ptr());
	now.entry_count() += 1;
	now.unknown_20() = 0;
}

// The log's header: its FOURCC and its count of turns.
struct LogHeader {
	uint32_t fourcc;
	int32_t turn_count;
};
static_assert(sizeof(LogHeader) == 8);

// The FOURCC and the count of turns, then the turns.
int32_t write(Replay r, gaddr<uint8_t> bytes) {
	civ3::store(civ3::raw_bytes(bytes), LogHeader{r.io().fourcc(), r.turn_count()});
	return each<true>(r.cursor(), *r.turns(), bytes + 8, 8);
}

// Another FOURCC reads nothing. The log is cleared (which adds its first
// turn), then each turn is added and read; the count goes up before its
// read's result is tested. A turn's byte at 0x24 is the low byte of where it
// is read from, the original's argument slot.
int32_t read(Replay r, gaddr<uint8_t> bytes) {
	const LogHeader header = civ3::load<LogHeader>(civ3::raw_bytes(bytes));
	if (r.io().fourcc() != header.fourcc) return 0;
	const int32_t count = header.turn_count;
	gaddr<uint8_t> at = bytes + 8;
	int32_t total = 8;
	clear(r);
	for (int32_t i = 0; i < count; ++i) {
		const ReplayTurn t = new_turn();
		const int32_t n = static_cast<int32_t>(t.io().read(at));
		push_back(*r.turns(), t.ptr());
		r.turn_count() += 1;
		if (n <= 0) return 0;
		total += n;
		at += n;
	}
	r.cursor() = r.turns()->next().get();
	return total;
}

int32_t size(Replay r) { return each<false>(r.cursor(), *r.turns(), nullptr, 8); }

// The turn's block (its turn and unknown_20), its count of entries, then
// the entries.
int32_t write_turn(ReplayTurn t, gaddr<uint8_t> bytes) {
	const int32_t n = static_cast<int32_t>(write_saved_record(t.io(), t, turn_block, civ3::raw_bytes(bytes)));
	civ3::store(civ3::raw_bytes(bytes) + n, static_cast<int32_t>(t.entry_count()));
	return each<true>(t.cursor(), *t.entries(), bytes + n + 4, n + 4);
}

// As the log's read, each entry added (the count up) before its read's
// result is tested; the entries are appended to those the turn has.
int32_t read_turn(ReplayTurn t, gaddr<uint8_t> bytes) {
	const int32_t n = static_cast<int32_t>(read_saved_record(t.io(), t, turn_block, civ3::raw_bytes(bytes)));
	const int32_t count = civ3::load<int32_t>(civ3::raw_bytes(bytes) + n);
	gaddr<uint8_t> at = bytes + n + 4;
	int32_t total = n + 4;
	for (int32_t i = 0; i < count; ++i) {
		const ReplayEntry e = new_entry();
		const int32_t m = static_cast<int32_t>(e.io().read(at));
		push_back(*t.entries(), e.ptr());
		t.entry_count() += 1;
		if (m <= 0) return 0;
		total += m;
		at += m;
	}
	t.cursor() = t.entries()->next().get();
	return total;
}

int32_t turn_size(ReplayTurn t) {
	t.io().set_block(t, turn_block);
	const int32_t n = static_cast<int32_t>(civ3::engine::dataio_record_size(t.io()));
	if (n <= 0) return 0;
	return each<false>(t.cursor(), *t.entries(), nullptr, n + 4);
}

int32_t write_entry(ReplayEntry e, gaddr<uint8_t> bytes) {
	set_entry_block(e);
	uint8_t* const record = civ3::raw_bytes(bytes);
	civ3::store(record, civ3::RecordHeader{e.io().fourcc().get(), e.io().size().get()});
	entry_fields(e, {record + DataIO::header, entry_payload_size, true});
	constexpr uint32_t n = DataIO::header + entry_payload_size;
	if (const gaddr<char> text = e.text()) {
		const uint32_t m = text_size(text);
		std::memmove(civ3::raw_bytes(bytes) + n, civ3::raw_bytes(text), m);
		return static_cast<int32_t>(n + m);
	}
	civ3::raw_bytes(bytes)[n] = 0;
	return static_cast<int32_t>(n + 1);
}

int32_t read_entry(ReplayEntry e, gaddr<uint8_t> bytes) {
	set_entry_block(e);
	uint8_t* const record = civ3::raw_bytes(bytes);
	const auto size = engine::dataio_payload_size(e.io(), record);
	if (!size) return 0;
	entry_fields(e, {record + DataIO::header, std::min(*size, entry_payload_size), false});
	const uint32_t n = DataIO::header + *size;
	const gaddr<const char> text = (bytes + static_cast<int32_t>(n)).as<const char>();
	if (!civ3::raw_bytes(text)[0]) {
		e.text() = nullptr;
		return static_cast<int32_t>(n + 1);
	}
	const uint32_t m = text_size(text);
	const gaddr<char> copy = civ3::crt::operator_new(m).as<char>();
	e.text() = copy;
	std::memmove(civ3::raw_bytes(copy), civ3::raw_bytes(text), m);
	return static_cast<int32_t>(n + m);
}

int32_t entry_size(ReplayEntry e) {
	set_entry_block(e);
	const uint32_t n = civ3::engine::dataio_record_size(e.io());
	if (!n) return 0;
	const gaddr<char> text = e.text();
	return static_cast<int32_t>(n + (text ? text_size(text) : 1));
}

} // namespace civ3::replay

civ3::Replay civ3::game::replay_delete(Replay self, uint32_t flags) {
	civ3::replay::destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::ReplayTurn civ3::game::replay_turn_delete(ReplayTurn self, uint32_t flags) {
	civ3::replay::destruct_turn(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::ReplayEntry civ3::game::replay_entry_delete(ReplayEntry self, uint32_t flags) {
	civ3::replay::destruct_entry(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The first node is the sentinel's successor.
civ3::PtrListIterator civ3::game::ptr_list_begin(PtrList list, PtrListIterator out) {
	out.node() = list.head()->next().get();
	return out;
}
// Advance out past the erased node.
civ3::PtrListIterator civ3::game::ptr_list_erase(PtrList list, PtrListIterator out, ListNode node) {
	const ListNode next = *node.next();
	node.prev()->next() = next;
	next.prev() = node.prev().get();
	civ3::crt::operator_delete(node.ptr());
	list.size() -= 1;
	out.node() = next;
	return out;
}
// Postfix increment writes the old node after moving the iterator. The
// callers at 0x00405ef8, 0x00405f45, 0x00406186 and 0x004063f3 read
// the returned iterator and overwrite EDX before reading it.
civ3::PtrListIterator civ3::game::ptr_list_next(PtrListIterator iterator, PtrListIterator out, int32_t) {
	const ListNode node = *iterator.node();
	iterator.node() = node.next().get();
	out.node() = node;
	return out;
}
civ3::PtrListIterator civ3::game::ptr_list_insert(PtrList list, PtrListIterator out, ListNode where, gaddr<const uint32_t> value) {
	const gaddr<ListNode> prev = where.prev();
	const ListNode node(civ3::crt::operator_new(sizeof(ListNode::Layout)).as<ListNode>());
	node.next() = where;
	node.prev() = prev ? prev : node.ptr();
	where.prev() = node;
	node.prev()->next() = node;
	// 0x0058c200 tests the placement-new destination before copying the value.
	if (node.value().ptr()) node.value() = deref(value.as<const gaddr<void>>()).get();
	list.size() += 1;
	out.node() = node;
	return out;
}
