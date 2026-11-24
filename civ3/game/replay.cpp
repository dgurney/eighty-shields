// The replay log (civ3/include/civ3/game/replay.h). Its lists are MSVC 6's
// std::list, whose nodes (`new 0xc`) the saved game's reader and the
// replay's screen walk: a head node without a value, which an empty list
// links to itself, and the nodes before it, as the original's inlined
// push_back and its helpers link them.

#include "civ3/game/native/replay.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/game/replay.h"


namespace {
namespace source_literals {

CIV3_STRING(str_rple, "RPLE");
CIV3_STRING(str_rpls, "RPLS");
CIV3_STRING(str_rplt, "RPLT");

} // namespace source_literals
} // namespace


namespace {

using civ3::Bytes;
using civ3::DataIO;
using civ3::Field;
using civ3::ListNode;
using civ3::Replay;
using civ3::ReplayEntry;
using civ3::ReplayTurn;
using civ3::gaddr;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }


uint32_t make_fourcc(const char* text) {
	return civ3::record_code(reinterpret_cast<const uint8_t*>(text), true);
}

uint32_t allocate(Cpu& c, uint32_t size, uint32_t depth = 0) {
	return civ3::direct_at<civ3::crt::operator_new>(c, depth, size).addr;
}

// A list's head node, linked to itself.
ListNode new_head(Cpu& c, uint32_t depth = 0) {
	const ListNode head{c, allocate(c, sizeof(ListNode::Layout), depth)};
	head.next() = head.addr;
	head.prev() = head.addr;
	return head;
}

// A node with `value` before `head`, the list's end; the original takes a
// null head or previous node as the new node itself.
void push_back(Cpu& c, ListNode head, gaddr<void> value, uint32_t depth = 0) {
	const ListNode prev(c, head.prev());
	const ListNode node{c, allocate(c, sizeof(ListNode::Layout), depth)};
	node.next() = head ? head.addr : node.addr;
	node.prev() = prev ? prev.addr : node.addr;
	head.prev() = node.addr;
	ListNode{c, node.prev()}.next() = node.addr;
	node.value() = value.addr;
}

// A turn as the original's constructors inline it, but for its turn: the
// DataIO's, its list of entries, `byte` (the original's copy of a byte of its
// frame or argument), and its record's FOURCC. Null where there is no
// memory, which the callers then write through.
ReplayTurn new_turn(Cpu& c, uint8_t byte, uint32_t depth = 0) {
	const ReplayTurn t{c, allocate(c, sizeof(ReplayTurn::Layout), depth)};
	if (!t) return t;
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, t.io());
	t.entries_allocator() = byte;
	t.entries() = new_head(c, depth).addr;
	t.entry_count() = 0;
	t.io().vtable() = CIV3_VTABLE(replay_turn_vtable).addr;
	t.unknown_20() = 1;
	t.cursor() = ListNode{c, t.entries()}.next().get();
	t.io().fourcc() = make_fourcc(::source_literals::str_rplt.get());
	return t;
}

ReplayEntry new_entry(Cpu& c) {
	const ReplayEntry e{c, allocate(c, sizeof(ReplayEntry::Layout))};
	if (!e) return e;
	civ3::direct<civ3::engine::dataio_construct>(c, e.io());
	e.x() = 0;
	e.y() = 0;
	e.io().vtable() = CIV3_VTABLE(replay_entry_vtable).addr;
	e.text() = 0;
	e.io().fourcc() = make_fourcc(::source_literals::str_rple.get());
	return e;
}

ReplayTurn last_turn(Cpu& c, Replay r) {
	return {c, ListNode(c, ListNode(c, r.turns()).prev()).value()};
}

// The records of a list's items through their vtables' slot, `bytes` on
// after each: the sum, or 0 as soon as one is not above 0. The list's
// cursor walks it.
template <bool Write>
int32_t each(Cpu& c, Field<uint32_t> cursor, uint32_t head, uint32_t bytes, int32_t total) {
	for (cursor = ListNode{c, head}.next().get(); cursor != head; cursor = ListNode{c, cursor}.next().get()) {
		const DataIO item(c, ListNode(c, cursor).value());
		const int32_t n = static_cast<int32_t>(Write ? item.write(c, bytes) : item.record_size(c));
		if (n <= 0) return 0;
		total += n;
		bytes += u32(n);
	}
	return total;
}

// A text and its NUL, as the original's strlen and copy go.
uint32_t text_size(Cpu& c, uint32_t text) {
	return static_cast<uint32_t>(Bytes(c, text).str().size()) + 1;
}


// A list's nodes after its head unlinked and freed one by one, its count
// taken down by each.
void free_nodes(Cpu& c, ListNode head, Field<int32_t> count, uint32_t depth = 0) {
	for (ListNode node(c, head.next()); node != head;) {
		const ListNode n = node;
		node = ListNode(c, n.next());
		ListNode{c, n.prev()}.next() = n.next().get();
		ListNode{c, n.next()}.prev() = n.prev().get();
		civ3::direct_at<civ3::crt::operator_delete>(c, depth, gaddr<void>(n.addr));
		count -= 1;
	}
}

// The frames of the clear and of the first turn's add.
constexpr uint32_t clear_frame = 0x14, first_turn_frame = 0x24;

// The turn's block, its turn and unknown_20. The entry's runs from its kind
// past its other player to the dword's end, through the padding and the low
// half of `text`, the heap address of its copy of the text, or 0: the write
// saves that half as the address has it (bytes that depend on the heap,
// docs/re/heap.md, "The saves"), and the read puts it in the text's low
// half, which read_entry then overwrites with its copy's address where a
// text follows. An entry saved without one has 0 there.
constexpr civ3::SavedRange<ReplayTurn> turn_block = CIV3_SAVED(ReplayTurn, turn, unknown_20);
constexpr civ3::SavedRange<ReplayEntry> entry_block = CIV3_SAVED_ADDRESSES(ReplayEntry, kind, other, 4, text);

} // namespace

namespace civ3::replay {

// A first turn, turn 0, at the end of the log's list (0x0058b000, which the
// clear jumps to). The turn's empty allocator is copied from an unset
// byte of the original's frame (0x0058b041). The replay writer does not
// save it (0x0058ade0), so use 0. Allocation failure writes at address 0.
void add_first_turn(Cpu& c, Replay r) {
	const ReplayTurn t = new_turn(c, 0, first_turn_frame);
	dead_stack_copied(c, t.entries_allocator().addr, 1);
	t.unknown_20() = 1;
	t.turn() = 0;
	push_back(c, ListNode(c, r.turns()), gaddr<void>(t.addr), first_turn_frame);
	r.turn_count() += 1;
}

// The log emptied: each turn's entries deleted (slot 0 with 1), the nodes
// of its list freed, the turn deleted; then the turns' nodes freed; and a
// first turn added.
void clear(Cpu& c, Replay r) {
	for (uint32_t node = ListNode(c, r.turns()).next(); node != r.turns().get(); node = ListNode(c, node).next()) {
		const ReplayTurn t(c, ListNode(c, node).value());
		for (uint32_t e = ListNode(c, t.entries()).next(); e != t.entries().get(); e = ListNode(c, e).next()) {
			const ReplayEntry entry(c, ListNode(c, e).value());
			if (entry) entry.delete_with_at(c, clear_frame, 1);
		}
		free_nodes(c, ListNode(c, t.entries()), t.entry_count(), clear_frame);
		t.delete_with_at(c, clear_frame, 1);
	}
	free_nodes(c, ListNode(c, r.turns()), r.turn_count(), clear_frame);
	add_first_turn(c, r);
}

// A turn's and an entry's destructors (the turn's leaves its entries to
// the clear) and the deleting destructors of the three.
void destruct_turn(Cpu& c, ReplayTurn t) {
	free_nodes(c, ListNode(c, t.entries()), t.entry_count());
	direct<crt::operator_delete>(c, gaddr<void>(t.entries().get()));
	t.entries() = 0;
	t.entry_count() = 0;
	civ3::direct<civ3::engine::dataio_destruct>(c, t.io());
}
uint32_t destruct_entry(Cpu& c, ReplayEntry e) {
	e.io().vtable() = CIV3_VTABLE(replay_entry_vtable).addr;
	if (e.text()) direct<crt::operator_delete>(c, gaddr<void>(e.text().get()));
	e.x() = -1;
	e.y() = -1;
	civ3::direct<civ3::engine::dataio_destruct>(c, e.io());
	return 0xffff;
}

} // namespace civ3::replay

namespace civ3::replay {

// The log's byte at 0x1c and its first turn's at 0x24 are a byte of the
// original's frame that nothing set, which nothing reads either.
Replay construct(Cpu& c, Replay r) {
	civ3::direct<civ3::engine::dataio_construct>(c, r.io());
	r.turns() = new_head(c).addr;
	r.turn_count() = 0;
	r.io().vtable() = CIV3_VTABLE(replay_vtable).addr;
	// The two lists' allocators, which the original's inlined constructors
	// take from a byte of its frame that nothing set (0x0058b137,
	// 0x0058b184); nothing reads them.
	r.turns_allocator() = 0;
	dead_stack_copied(c, r.turns_allocator().addr, 1);
	const ReplayTurn first = new_turn(c, 0);
	dead_stack_copied(c, first.entries_allocator().addr, 1);
	first.unknown_20() = 1;
	first.turn() = 0;
	push_back(c, ListNode(c, r.turns()), gaddr<void>(first.addr));
	r.turn_count() += 1;
	r.io().fourcc() = make_fourcc(::source_literals::str_rpls.get());
	return r;
}

// The clear deletes the turns and their entries and adds a first turn,
// which the nodes' deletion here leaves allocated.
void destruct(Cpu& c, Replay r) {
	r.io().vtable() = CIV3_VTABLE(replay_vtable).addr;
	direct<clear>(c, r);
	free_nodes(c, ListNode(c, r.turns()), r.turn_count());
	direct<crt::operator_delete>(c, gaddr<void>(r.turns().get()));
	r.turns() = 0;
	r.turn_count() = 0;
	civ3::direct<civ3::engine::dataio_destruct>(c, r.io());
}

// The turns up to the game's added (0x0058b7b0, which add inlines): their
// bytes at 0x24 are a byte of the original's frame that nothing set, which
// nothing reads; their turn is the last's plus one, and so on, and a turn
// the heap had no memory for is written at 0.
void catch_up(Cpu& c, Replay r) {
	const ReplayTurn last = last_turn(c, r);
	const int32_t behind = static_cast<int32_t>(u32(the_game(c).turn()) - u32(last.turn()));
	for (int32_t k = 1; k <= behind; ++k) {
		const ReplayTurn t = new_turn(c, 0);
		dead_stack_copied(c, t.entries_allocator().addr, 1);
		t.unknown_20() = 1;
		t.turn() = static_cast<int32_t>(u32(k) + u32(last.turn()));
		push_back(c, ListNode(c, r.turns()), gaddr<void>(t.addr));
		r.turn_count() += 1;
	}
}

// The turns caught up, then the cursor at the first turn's node: that
// turn (0x0058b8e0). Its argument is not read.
uint32_t first_turn_caught_up(Cpu& c, Replay r, uint32_t) {
	direct<catch_up>(c, r);
	const uint32_t node = ListNode(c, r.turns()).next();
	r.cursor() = node;
	return ListNode(c, node).value();
}

// The cursor on to the next turn (0x0058be30): that turn, or none past the
// last, where the cursor is then the list's head.
uint32_t next_turn(Cpu& c, Replay r) {
	const uint32_t node = ListNode(c, r.cursor()).next();
	r.cursor() = node;
	if (node == r.turns()) return 0;
	return ListNode(c, node).value();
}

// The cursor back to the previous turn (0x0058be50): that turn, or none at
// the first, where the cursor stays.
uint32_t previous_turn(Cpu& c, Replay r) {
	if (r.cursor() == ListNode(c, r.turns()).next()) return 0;
	const uint32_t node = ListNode(c, r.cursor()).prev();
	r.cursor() = node;
	return ListNode(c, node).value();
}

// The number of the cursor's turn (0x0058be70).
int32_t cursor_turn_number(Cpu& c, Replay r) { return ReplayTurn(c, ListNode(c, r.cursor()).value()).turn(); }

// The turns caught up to the game's, then the last turn's number (0x0058be80).
int32_t last_turn_number(Cpu& c, Replay r) {
	direct<catch_up>(c, r);
	return ReplayTurn(c, ListNode(c, ListNode(c, r.turns()).prev()).value()).turn();
}

void add(Cpu& c, Replay r, uint8_t kind, int32_t player, int32_t x, int32_t y, gaddr<const char> text,
         uint8_t other) {
	catch_up(c, r);
	const ReplayTurn now = last_turn(c, r);
	const ReplayEntry e = new_entry(c);
	// The entry takes the byte and words of the arguments at 0x0058b70c,
	// 0x0058b71e and 0x0058b726.
	e.kind() = kind;
	e.player() = static_cast<uint8_t>(player);
	e.other() = other;
	e.x() = static_cast<int16_t>(x);
	e.y() = static_cast<int16_t>(y);
	if (text.addr) {
		const uint32_t n = text_size(c, text.addr);
		const uint32_t copy = allocate(c, n);
		e.text() = copy;
		Bytes(c, copy).copy(Bytes(c, text), n);
	}
	push_back(c, ListNode(c, now.entries()), gaddr<void>(e.addr));
	now.entry_count() += 1;
	now.unknown_20() = 0;
}

// The FOURCC and the count of turns, then the turns.
int32_t write(Cpu& c, Replay r, gaddr<uint8_t> bytes) {
	Bytes(c, bytes).at<uint32_t>(0) = r.io().fourcc();
	Bytes(c, bytes).at<int32_t>(4) = r.turn_count();
	return each<true>(c, r.cursor(), r.turns(), bytes.addr + 8, 8);
}

// Another FOURCC reads nothing. The log is cleared (which adds its first
// turn), then each turn is added and read; the count goes up before its
// read's result is tested. A turn's byte at 0x24 is the low byte of where it
// is read from, the original's argument slot.
int32_t read(Cpu& c, Replay r, gaddr<const uint8_t> bytes) {
	if (r.io().fourcc() != Bytes(c, bytes).at<uint32_t>(0)) return 0;
	const int32_t count = Bytes(c, bytes).at<int32_t>(4);
	uint32_t at = bytes.addr + 8;
	int32_t total = 8;
	direct<clear>(c, r);
	for (int32_t i = 0; i < count; ++i) {
		const ReplayTurn t = new_turn(c, static_cast<uint8_t>(at));
		const int32_t n = static_cast<int32_t>(t.io().read(c, at));
		push_back(c, ListNode(c, r.turns()), gaddr<void>(t.addr));
		r.turn_count() += 1;
		if (n <= 0) return 0;
		total += n;
		at += u32(n);
	}
	r.cursor() = ListNode{c, r.turns()}.next().get();
	return total;
}

int32_t size(Cpu& c, Replay r) { return each<false>(c, r.cursor(), r.turns(), 0, 8); }

// The turn's block (its turn and unknown_20), its count of entries, then
// the entries.
int32_t write_turn(Cpu& c, ReplayTurn t, gaddr<uint8_t> bytes) {
	t.io().set_block(c, t, turn_block);
	const int32_t n = static_cast<int32_t>(civ3::direct<civ3::engine::dataio_write>(c, t.io(),
		bytes.addr));
	Bytes(c, bytes).at<int32_t>(u32(n)) = t.entry_count();
	return each<true>(c, t.cursor(), t.entries(), bytes.addr + u32(n) + 4, n + 4);
}

// As the log's read, each entry added (the count up) before its read's
// result is tested; the entries are appended to those the turn has.
int32_t read_turn(Cpu& c, ReplayTurn t, gaddr<const uint8_t> bytes) {
	t.io().set_block(c, t, turn_block);
	const int32_t n = static_cast<int32_t>(civ3::direct<civ3::engine::dataio_read>(c, t.io(),
		bytes.addr));
	const int32_t count = Bytes(c, bytes).at<int32_t>(u32(n));
	uint32_t at = bytes.addr + u32(n) + 4;
	int32_t total = n + 4;
	for (int32_t i = 0; i < count; ++i) {
		const ReplayEntry e = new_entry(c);
		const int32_t m = static_cast<int32_t>(e.io().read(c, at));
		push_back(c, ListNode(c, t.entries()), gaddr<void>(e.addr));
		t.entry_count() += 1;
		if (m <= 0) return 0;
		total += m;
		at += u32(m);
	}
	t.cursor() = ListNode{c, t.entries()}.next().get();
	return total;
}

int32_t turn_size(Cpu& c, ReplayTurn t) {
	t.io().set_block(c, t, turn_block);
	const int32_t n = static_cast<int32_t>(civ3::direct<civ3::engine::dataio_record_size>(c,
		t.io()));
	if (n <= 0) return 0;
	return each<false>(c, t.cursor(), t.entries(), 0, n + 4);
}

// The entry's block, from its kind to its other player's dword (with the
// padding and the low half of the text's address), then the text with its
// NUL, or a NUL alone. A result of 0 is a failure, compared unsigned.
int32_t write_entry(Cpu& c, ReplayEntry e, gaddr<uint8_t> bytes) {
	e.io().set_block(c, e, entry_block);
	const uint32_t n = civ3::direct<civ3::engine::dataio_write>(c, e.io(), bytes.addr);
	if (!n) return 0;
	if (const uint32_t text = e.text()) {
		const uint32_t m = text_size(c, text);
		(Bytes(c, bytes) + n).copy(Bytes(c, text), m);
		return static_cast<int32_t>(n + m);
	}
	Bytes(c, bytes).at<uint8_t>(n) = 0;
	return static_cast<int32_t>(n + 1);
}

// An empty text leaves the entry's text as the block's read left it.
int32_t read_entry(Cpu& c, ReplayEntry e, gaddr<const uint8_t> bytes) {
	e.io().set_block(c, e, entry_block);
	const uint32_t n = civ3::direct<civ3::engine::dataio_read>(c, e.io(), bytes.addr);
	if (!n) return 0;
	const uint32_t text = bytes.addr + n;
	if (!Bytes(c, text).at<uint8_t>(0)) return static_cast<int32_t>(n + 1);
	const uint32_t m = text_size(c, text);
	const uint32_t copy = allocate(c, m);
	e.text() = copy;
	Bytes(c, copy).copy(Bytes(c, text), m);
	return static_cast<int32_t>(n + m);
}

int32_t entry_size(Cpu& c, ReplayEntry e) {
	e.io().set_block(c, e, entry_block);
	const uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, e.io());
	if (!n) return 0;
	const uint32_t text = e.text();
	return static_cast<int32_t>(n + (text ? text_size(c, text) : 1));
}

} // namespace civ3::replay

CIV3_ADAPTER(replay_construct, civ3::replay::construct);
CIV3_ADAPTER(replay_add_first_turn, civ3::replay::add_first_turn);
CIV3_ADAPTER(replay_clear, civ3::replay::clear);
CIV3_ADAPTER(replay_turn_destruct, civ3::replay::destruct_turn);
CIV3_ADAPTER(replay_entry_destruct, civ3::replay::destruct_entry);

civ3::Replay civ3::game::replay_delete(rc::Cpu& c, Replay self, uint32_t flags) {
	civ3::direct<civ3::replay::destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(replay_delete, civ3::game::replay_delete);
civ3::ReplayTurn civ3::game::replay_turn_delete(rc::Cpu& c, ReplayTurn self, uint32_t flags) {
	civ3::direct<civ3::replay::destruct_turn>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(replay_turn_delete, civ3::game::replay_turn_delete);
civ3::ReplayEntry civ3::game::replay_entry_delete(rc::Cpu& c, ReplayEntry self, uint32_t flags) {
	civ3::direct<civ3::replay::destruct_entry>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(replay_entry_delete, civ3::game::replay_entry_delete);
CIV3_ADAPTER(replay_destruct, civ3::replay::destruct);
CIV3_ADAPTER(replay_add, civ3::replay::add);
CIV3_ADAPTER(replay_catch_up, civ3::replay::catch_up);
CIV3_ADAPTER(replay_first_turn_caught_up, civ3::replay::first_turn_caught_up);
CIV3_ADAPTER(replay_next_turn, civ3::replay::next_turn);
CIV3_ADAPTER(replay_previous_turn, civ3::replay::previous_turn);
CIV3_ADAPTER(replay_cursor_turn_number, civ3::replay::cursor_turn_number);
CIV3_ADAPTER(replay_last_turn_number, civ3::replay::last_turn_number);
CIV3_ADAPTER(replay_write, civ3::replay::write);
CIV3_ADAPTER(replay_read, civ3::replay::read);
CIV3_ADAPTER(replay_record_size, civ3::replay::size);
CIV3_ADAPTER(replay_turn_write, civ3::replay::write_turn);
CIV3_ADAPTER(replay_turn_read, civ3::replay::read_turn);
CIV3_ADAPTER(replay_turn_size, civ3::replay::turn_size);
CIV3_ADAPTER(replay_entry_write, civ3::replay::write_entry);
CIV3_ADAPTER(replay_entry_read, civ3::replay::read_entry);
CIV3_ADAPTER(replay_entry_size, civ3::replay::entry_size);

// The first node is the sentinel's successor.
civ3::PtrListIterator civ3::game::ptr_list_begin(rc::Cpu& c, PtrList list, PtrListIterator out) {
	out.node() = ListNode(c, ListNode(c, list.head()).next());
	return out;
}
CIV3_ADAPTER(ptr_list_begin, civ3::game::ptr_list_begin);

// Advance out past the erased node.
civ3::PtrListIterator civ3::game::ptr_list_erase(rc::Cpu& c, PtrList list, PtrListIterator out, ListNode node) {
	const ListNode next(c, node.next());
	ListNode(c, node.prev()).next() = next.addr;
	next.prev() = node.prev().get();
	civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(node.addr));
	list.size() -= 1;
	out.node() = next;
	return out;
}
CIV3_ADAPTER(ptr_list_erase, civ3::game::ptr_list_erase);

// Postfix increment writes the old node after moving the iterator. The
// callers at 0x00405ef8, 0x00405f45, 0x00406186 and 0x004063f3 read
// the returned iterator and overwrite EDX before reading it.
civ3::PtrListIterator civ3::game::ptr_list_next(rc::Cpu& c, PtrListIterator iterator, PtrListIterator out, int32_t) {
	const ListNode node = *iterator.node();
	iterator.node() = ListNode(c, node.next());
	out.node() = node;
	return out;
}
CIV3_ADAPTER(ptr_list_next, civ3::game::ptr_list_next);

civ3::PtrListIterator civ3::game::ptr_list_insert(rc::Cpu& c, PtrList list, PtrListIterator out, ListNode where,
	gaddr<const uint32_t> value) {
	const uint32_t prev = where.prev();
	const ListNode node(c, allocate(c, sizeof(ListNode::Layout), 0xc));
	node.next() = where.addr;
	node.prev() = prev ? prev : node.addr;
	where.prev() = node.addr;
	ListNode(c, node.prev()).next() = node.addr;
	// 0x0058c200 tests the placement-new destination before copying the value.
	if (node.value().addr) node.value() = Bytes(c, value).at<uint32_t>(0).get();
	list.size() += 1;
	out.node() = node;
	return out;
}
CIV3_ADAPTER(ptr_list_insert, civ3::game::ptr_list_insert);
