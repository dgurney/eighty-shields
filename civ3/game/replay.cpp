// The replay log (civ3/include/civ3/game/replay.h). Its lists are MSVC 6's
// std::list, whose nodes (`new 0xc`) the saved game's reader and the
// replay's screen walk: a head node without a value, which an empty list
// links to itself, and the nodes before it, as the original's inlined
// push_back and its helpers link them.

#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/game/replay.h"
#include "civ3/guest/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);

namespace {

using civ3::DataIO;
using civ3::Field;
using civ3::ListNode;
using civ3::Replay;
using civ3::ReplayEntry;
using civ3::ReplayTurn;
using civ3::gaddr;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }


uint32_t make_fourcc(Cpu& c, uint32_t text) {
	return civ3::record_code(c.mem + text, true);
}

uint32_t allocate(Cpu& c, uint32_t size) { return civ3::direct<civ3::crt::operator_new>(c, size).addr; }

// A list's head node, linked to itself.
uint32_t new_head(Cpu& c) {
	const ListNode head{c.mem, allocate(c, sizeof(ListNode::Layout))};
	head.next() = head.addr;
	head.prev() = head.addr;
	return head.addr;
}

// A node with `value` before `head`, the list's end; the original takes a
// null head or previous node as the new node itself.
void push_back(Cpu& c, uint32_t head, uint32_t value) {
	const uint32_t prev = ListNode{c.mem, head}.prev();
	const ListNode node{c.mem, allocate(c, sizeof(ListNode::Layout))};
	node.next() = head ? head : node.addr;
	node.prev() = prev ? prev : node.addr;
	ListNode{c.mem, head}.prev() = node.addr;
	ListNode{c.mem, node.prev()}.next() = node.addr;
	node.value() = value;
}

// A turn as the original's constructors inline it, but for its turn: the
// DataIO's, its list of entries, `byte` (the original's copy of a byte of its
// frame or argument), and its record's FOURCC. Null where there is no
// memory, which the callers then write through.
ReplayTurn new_turn(Cpu& c, uint8_t byte) {
	const ReplayTurn t{c.mem, allocate(c, sizeof(ReplayTurn::Layout))};
	if (!t) return t;
	civ3::call_method(c, civ3_dataio_construct, t.addr);
	t.entries_allocator() = byte;
	t.entries() = new_head(c);
	t.entry_count() = 0;
	t.io().vtable() = civ3::globals::replay_turn_vtable;
	t.unknown_20() = 1;
	t.cursor() = ListNode{c.mem, t.entries()}.next().get();
	t.io().fourcc() = make_fourcc(c, civ3::globals::str_rplt);
	return t;
}

ReplayEntry new_entry(Cpu& c) {
	const ReplayEntry e{c.mem, allocate(c, sizeof(ReplayEntry::Layout))};
	if (!e) return e;
	civ3::call_method(c, civ3_dataio_construct, e.addr);
	e.x() = 0;
	e.y() = 0;
	e.io().vtable() = civ3::globals::replay_entry_vtable;
	e.text() = 0;
	e.io().fourcc() = make_fourcc(c, civ3::globals::str_rple);
	return e;
}

ReplayTurn last_turn(const Replay& r) {
	return {r.mem, ListNode{r.mem, ListNode{r.mem, r.turns()}.prev()}.value()};
}

// The records of a list's items through their vtables' slot, `bytes` on
// after each: the sum, or 0 as soon as one is not above 0. The list's
// cursor walks it.
int32_t each(Cpu& c, Field<uint32_t> cursor, uint32_t head, DataIO::Slot slot, uint32_t bytes, int32_t total) {
	for (cursor = ListNode{c.mem, head}.next().get(); cursor != head; cursor = ListNode{c.mem, cursor}.next().get()) {
		const uint32_t item = ListNode{c.mem, cursor}.value();
		const int32_t n = static_cast<int32_t>(
			slot == DataIO::record_size_slot ? civ3::call_virtual(c, item, slot) : civ3::call_virtual(c, item, slot, {bytes}));
		if (n <= 0) return 0;
		total += n;
		bytes += u32(n);
	}
	return total;
}

// A text and its NUL, as the original's strlen and copy go.
uint32_t text_size(Cpu& c, uint32_t text) {
	return static_cast<uint32_t>(std::strlen(reinterpret_cast<const char*>(c.mem + text))) + 1;
}


// A list's nodes after its head unlinked and freed one by one, its count
// taken down by each.
void free_nodes(Cpu& c, uint32_t head, Field<int32_t> count) {
	for (uint32_t node = ListNode{c.mem, head}.next(); node != head;) {
		const ListNode n{c.mem, node};
		node = n.next();
		ListNode{c.mem, n.prev()}.next() = n.next().get();
		ListNode{c.mem, n.next()}.prev() = n.prev().get();
		civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(n.addr));
		count -= 1;
	}
}

// The work of a function below a frame of `depth` bytes.
struct Below {
	Cpu& c;
	uint32_t depth;
	Below(Cpu& cpu, uint32_t d) : c(cpu), depth(d) { c.esp -= depth; }
	~Below() { c.esp += depth; }
	Below(const Below&) = delete;
	Below& operator=(const Below&) = delete;
};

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

void first_turn(Cpu& c, Replay r, uint32_t entry);

// A first turn, turn 0, at the end of the log's list (0x0058b000, which the
// clear jumps to). A turn the heap had no memory for is written at 0.
void add_first_turn(Cpu& c, Replay r) { first_turn(c, r, c.esp); }

// It, from a frame whose entry esp is `entry`. The turn's byte at 0x24 is
// one of the original's frame that nothing set (0x0058b041), which nothing
// reads (replay_turn_write, 0x0058ade0, saves none of it): this one's is 0.
void first_turn(Cpu& c, Replay r, uint32_t entry) {
	const uint32_t esp = c.esp;
	c.esp = entry - first_turn_frame;
	const ReplayTurn t = new_turn(c, 0);
	dead_stack_copied(c, t.entries_allocator().addr, 1);
	Field<uint8_t>(c.mem, t.addr + 0x20) = 1;
	Field<int32_t>(c.mem, t.addr + 0x1c) = 0;
	push_back(c, r.turns(), t.addr);
	r.turn_count() += 1;
	c.esp = esp;
}

// The log emptied: each turn's entries deleted (slot 0 with 1), the nodes
// of its list freed, the turn deleted; then the turns' nodes freed; and a
// first turn added.
void clear(Cpu& c, Replay r) {
	{
		const Below below(c, clear_frame);
		for (uint32_t node = ListNode{c.mem, r.turns()}.next(); node != r.turns().get();
		     node = ListNode{c.mem, node}.next()) {
			const ReplayTurn t{c.mem, ListNode{c.mem, node}.value()};
			for (uint32_t e = ListNode{c.mem, t.entries()}.next(); e != t.entries().get(); e = ListNode{c.mem, e}.next())
				if (const uint32_t entry = ListNode{c.mem, e}.value()) call_virtual(c, entry, 0, {1});
			free_nodes(c, t.entries(), t.entry_count());
			call_virtual(c, t.addr, 0, {1});
		}
		free_nodes(c, r.turns(), r.turn_count());
	}
	first_turn(c, r, c.esp);
}

// A turn's and an entry's destructors (the turn's leaves its entries to
// the clear) and the deleting destructors of the three.
void destruct_turn(Cpu& c, ReplayTurn t) {
	free_nodes(c, t.entries(), t.entry_count());
	direct<crt::operator_delete>(c, gaddr<void>(t.entries().get()));
	t.entries() = 0;
	t.entry_count() = 0;
	call_method(c, civ3_dataio_destruct, t.addr);
}
void destruct_entry(Cpu& c, ReplayEntry e) {
	e.io().vtable() = globals::replay_entry_vtable;
	if (e.text()) direct<crt::operator_delete>(c, gaddr<void>(e.text().get()));
	e.x() = -1;
	e.y() = -1;
	c.eax = 0xffff;
	call_method(c, civ3_dataio_destruct, e.addr);
}

} // namespace civ3::replay

namespace civ3::replay {

// The log's byte at 0x1c and its first turn's at 0x24 are a byte of the
// original's frame that nothing set, which nothing reads either.
Replay construct(Cpu& c, Replay r) {
	call_method(c, civ3_dataio_construct, r.addr);
	r.turns() = new_head(c);
	r.turn_count() = 0;
	r.io().vtable() = globals::replay_vtable;
	// The two lists' allocators, which the original's inlined constructors
	// take from a byte of its frame that nothing set (0x0058b137,
	// 0x0058b184); nothing reads them.
	r.turns_allocator() = 0;
	dead_stack_copied(c, r.turns_allocator().addr, 1);
	const ReplayTurn first = new_turn(c, 0);
	dead_stack_copied(c, first.entries_allocator().addr, 1);
	first.unknown_20() = 1;
	first.turn() = 0;
	push_back(c, r.turns(), first.addr);
	r.turn_count() += 1;
	r.io().fourcc() = make_fourcc(c, globals::str_rpls);
	return r;
}

// The clear deletes the turns and their entries and adds a first turn,
// which the nodes' deletion here leaves allocated.
void destruct(Cpu& c, Replay r) {
	r.io().vtable() = globals::replay_vtable;
	direct<clear>(c, r);
	const uint32_t head = r.turns();
	for (uint32_t node = ListNode{c.mem, head}.next(); node != head;) {
		const ListNode n{c.mem, node};
		node = n.next();
		ListNode{c.mem, n.prev()}.next() = n.next().get();
		ListNode{c.mem, n.next()}.prev() = n.prev().get();
		direct<crt::operator_delete>(c, gaddr<void>(n.addr));
		r.turn_count() -= 1;
	}
	direct<crt::operator_delete>(c, gaddr<void>(r.turns().get()));
	r.turns() = 0;
	r.turn_count() = 0;
	call_method(c, civ3_dataio_destruct, r.addr);
}

// The turns up to the game's added (0x0058b7b0, which add inlines): their
// bytes at 0x24 are a byte of the original's frame that nothing set, which
// nothing reads; their turn is the last's plus one, and so on, and a turn
// the heap had no memory for is written at 0.
void catch_up(Cpu& c, Replay r) {
	const ReplayTurn last = last_turn(r);
	const int32_t behind = static_cast<int32_t>(u32(the_game(c).turn()) - u32(last.turn()));
	for (int32_t k = 1; k <= behind; ++k) {
		const ReplayTurn t = new_turn(c, 0);
		dead_stack_copied(c, t.entries_allocator().addr, 1);
		Field<uint8_t>(c.mem, t.addr + 0x20) = 1;
		Field<int32_t>(c.mem, t.addr + 0x1c) = static_cast<int32_t>(u32(k) + u32(last.turn()));
		push_back(c, r.turns(), t.addr);
		r.turn_count() += 1;
	}
}

// The turns caught up, then the cursor at the first turn's node: that
// turn (0x0058b8e0). Its argument is not read.
uint32_t first_turn_caught_up(Cpu& c, Replay r, uint32_t) {
	direct<catch_up>(c, r);
	const uint32_t node = Field<uint32_t>(c.mem, r.turns());
	r.cursor() = node;
	return Field<uint32_t>(c.mem, node + 8);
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

void add(Cpu& c, Replay r, uint8_t kind, uint8_t player, int16_t x, int16_t y, gaddr<const char> text,
         uint8_t other) {
	catch_up(c, r);
	const ReplayTurn now = last_turn(r);
	const ReplayEntry e = new_entry(c);
	Field<uint8_t>(c.mem, e.addr + 0x1c) = kind;
	Field<uint8_t>(c.mem, e.addr + 0x1d) = player;
	Field<uint8_t>(c.mem, e.addr + 0x22) = other;
	Field<int16_t>(c.mem, e.addr + 0x1e) = x;
	Field<int16_t>(c.mem, e.addr + 0x20) = y;
	if (text.addr) {
		const uint32_t n = text_size(c, text.addr);
		const uint32_t copy = allocate(c, n);
		Field<uint32_t>(c.mem, e.addr + 0x24) = copy;
		civ3::guest_copy(c.mem, copy, c.mem + text.addr, n);
	}
	push_back(c, now.entries(), e.addr);
	now.entry_count() += 1;
	now.unknown_20() = 0;
}

// The FOURCC and the count of turns, then the turns.
int32_t write(Cpu& c, Replay r, gaddr<uint8_t> bytes) {
	Field<uint32_t>(c.mem, bytes.addr) = r.io().fourcc();
	Field<int32_t>(c.mem, bytes.addr + 4) = r.turn_count();
	return each(c, r.cursor(), r.turns(), DataIO::write_slot, bytes.addr + 8, 8);
}

// Another FOURCC reads nothing. The log is cleared (which adds its first
// turn), then each turn is added and read; the count goes up before its
// read's result is tested. A turn's byte at 0x24 is the low byte of where it
// is read from, the original's argument slot.
int32_t read(Cpu& c, Replay r, gaddr<const uint8_t> bytes) {
	if (r.io().fourcc() != Field<uint32_t>(c.mem, bytes.addr)) return 0;
	const int32_t count = Field<int32_t>(c.mem, bytes.addr + 4);
	uint32_t at = bytes.addr + 8;
	int32_t total = 8;
	direct<clear>(c, r);
	for (int32_t i = 0; i < count; ++i) {
		const ReplayTurn t = new_turn(c, static_cast<uint8_t>(at));
		const int32_t n = static_cast<int32_t>(call_virtual(c, t.addr, DataIO::read_slot, {at}));
		push_back(c, r.turns(), t.addr);
		r.turn_count() += 1;
		if (n <= 0) return 0;
		total += n;
		at += u32(n);
	}
	r.cursor() = ListNode{c.mem, r.turns()}.next().get();
	return total;
}

int32_t size(Cpu& c, Replay r) { return each(c, r.cursor(), r.turns(), DataIO::record_size_slot, 0, 8); }

// The turn's block (its turn and unknown_20), its count of entries, then
// the entries.
int32_t write_turn(Cpu& c, ReplayTurn t, gaddr<uint8_t> bytes) {
	t.io().set_block(c, t, turn_block);
	const int32_t n = static_cast<int32_t>(call_method(c, civ3_dataio_write, t.addr, {bytes.addr}));
	Field<int32_t>(c.mem, bytes.addr + u32(n)) = t.entry_count();
	return each(c, t.cursor(), t.entries(), DataIO::write_slot, bytes.addr + u32(n) + 4, n + 4);
}

// As the log's read, each entry added (the count up) before its read's
// result is tested; the entries are appended to those the turn has.
int32_t read_turn(Cpu& c, ReplayTurn t, gaddr<const uint8_t> bytes) {
	t.io().set_block(c, t, turn_block);
	const int32_t n = static_cast<int32_t>(call_method(c, civ3_dataio_read, t.addr, {bytes.addr}));
	const int32_t count = Field<int32_t>(c.mem, bytes.addr + u32(n));
	uint32_t at = bytes.addr + u32(n) + 4;
	int32_t total = n + 4;
	for (int32_t i = 0; i < count; ++i) {
		const ReplayEntry e = new_entry(c);
		const int32_t m = static_cast<int32_t>(call_virtual(c, e.addr, DataIO::read_slot, {at}));
		push_back(c, t.entries(), e.addr);
		t.entry_count() += 1;
		if (m <= 0) return 0;
		total += m;
		at += u32(m);
	}
	t.cursor() = ListNode{c.mem, t.entries()}.next().get();
	return total;
}

int32_t turn_size(Cpu& c, ReplayTurn t) {
	t.io().set_block(c, t, turn_block);
	const int32_t n = static_cast<int32_t>(call_method(c, civ3_dataio_record_size, t.addr));
	if (n <= 0) return 0;
	return each(c, t.cursor(), t.entries(), DataIO::record_size_slot, 0, n + 4);
}

// The entry's block, from its kind to its other player's dword (with the
// padding and the low half of the text's address), then the text with its
// NUL, or a NUL alone. A result of 0 is a failure, compared unsigned.
int32_t write_entry(Cpu& c, ReplayEntry e, gaddr<uint8_t> bytes) {
	e.io().set_block(c, e, entry_block);
	const uint32_t n = call_method(c, civ3_dataio_write, e.addr, {bytes.addr});
	if (!n) return 0;
	if (const uint32_t text = e.text()) {
		const uint32_t m = text_size(c, text);
		civ3::guest_copy(c.mem, bytes.addr + n, c.mem + text, m);
		return static_cast<int32_t>(n + m);
	}
	Field<uint8_t>(c.mem, bytes.addr + n) = 0;
	return static_cast<int32_t>(n + 1);
}

// An empty text leaves the entry's text as the block's read left it.
int32_t read_entry(Cpu& c, ReplayEntry e, gaddr<const uint8_t> bytes) {
	e.io().set_block(c, e, entry_block);
	const uint32_t n = call_method(c, civ3_dataio_read, e.addr, {bytes.addr});
	if (!n) return 0;
	const uint32_t text = bytes.addr + n;
	if (!Field<uint8_t>(c.mem, text)) return static_cast<int32_t>(n + 1);
	const uint32_t m = text_size(c, text);
	const uint32_t copy = allocate(c, m);
	e.text() = copy;
	civ3::guest_copy(c.mem, copy, c.mem + text, m);
	return static_cast<int32_t>(n + m);
}

int32_t entry_size(Cpu& c, ReplayEntry e) {
	e.io().set_block(c, e, entry_block);
	const uint32_t n = call_method(c, civ3_dataio_record_size, e.addr);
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

CIV3_THISCALL(replay_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::direct<civ3::replay::destruct>(c, Replay(c, self));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self));
	return self;
}
CIV3_THISCALL(replay_turn_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::direct<civ3::replay::destruct_turn>(c, ReplayTurn(c, self));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self));
	return self;
}
CIV3_THISCALL(replay_entry_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::direct<civ3::replay::destruct_entry>(c, ReplayEntry(c, self));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(self));
	return self;
}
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

// ptr_list_begin(out): a std::list's first node, its head's next (the
// replay's and the unit art's lists, and the network game's). Returns out.
CIV3_THISCALL(ptr_list_begin, 1) {
	const uint32_t head = civ3::PtrList(c.mem, c.ecx).head();
	rc::wr32(c.mem, A(0), civ3::ListNode(c.mem, head).next());
	return A(0);
}

// ptr_list_erase(out, node): the node unlinked and freed, the list's size
// one less; returns out, the next node in it.
CIV3_THISCALL(ptr_list_erase, 2) {
	const civ3::PtrList list(c.mem, c.ecx);
	const uint32_t out = A(0);
	const civ3::ListNode node(c.mem, A(1));
	const uint32_t next = node.next();
	civ3::ListNode(c.mem, node.prev()).next() = next;
	civ3::ListNode(c.mem, node.next()).prev() = node.prev().get();
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(node.addr));
	list.size() -= 1;
	rc::wr32(c.mem, out, next);
	return out;
}

// ptr_list_next(out, int): an iterator's postfix ++ (`this` the iterator):
// its node in out, and the iterator at the node's next. Returns out.
CIV3_THISCALL(ptr_list_next, 2) {
	const uint32_t node = rc::rd32(c.mem, c.ecx);
	const uint32_t next = civ3::ListNode(c.mem, node).next();
	rc::wr32(c.mem, c.ecx, next);
	rc::wr32(c.mem, A(0), node);
	c.edx = node;
	return A(0);
}

// ptr_list_insert(out, where, value): a node of value made before `where`
// (of the list's head where `where` has no previous), the list's size one
// more. Returns out, the node in it.
CIV3_THISCALL(ptr_list_insert, 3) {
	const civ3::PtrList list(c.mem, c.ecx);
	const uint32_t out = A(0), value = A(2);
	const civ3::ListNode where(c.mem, A(1));
	const uint32_t prev = where.prev();
	const civ3::ListNode node(c.mem, civ3::direct_at<civ3::crt::operator_new>(c, 0xc, 0xc).addr);
	node.next() = where.addr;
	node.prev() = prev ? prev : node.addr;
	where.prev() = node.addr;
	civ3::ListNode(c.mem, node.prev()).next() = node.addr;
	// The placement new of the value tests its place, the node's 8, for
	// null, as the original does: never null here.
	if (node.addr + offsetof(civ3::ListNodeLayout, value)) node.value() = rc::rd32(c.mem, value);
	list.size() += 1;
	rc::wr32(c.mem, out, node.addr);
	return out;
}
