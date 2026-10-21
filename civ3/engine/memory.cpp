// The engine's memory helpers (docs/re/engine.md): the arena's allocation,
// `operator new(size, arena)`, and the wrappers of the C runtime's malloc,
// realloc, free and strcat, with the string clear that goes with them. The
// arena compares sizes signed.
//
// The arena serves objects all over the game, whose code runs on the same
// stack afterwards, so these leave there what later code reads of the
// original's frames (tools/recomp/data/kept.json) and call at the original's
// depths, with the registers the original holds, which the callees save.
// Steam's are compiled without optimisation, each in a frame of its own
// whose pointer, in ebp, its callees save. GOG's compiler inlined the
// wrappers, and in the arena's allocation the message it shows before it
// ends the process.

#include "civ3/engine/arena.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(malloc);
CIV3_RECOMPILED(append_newline);
CIV3_HAND_WRITTEN(exit);
CIV3_HAND_WRITTEN(arena_alloc);

namespace {

constexpr uint32_t text = civ3::globals::temp_str;

// MessageBoxA's arguments: no owner window, and MB_OK.
constexpr uint32_t no_window = 0, mb_ok = 0;
// exit's code when the heap runs out.
constexpr uint32_t out_of_heap = 3;

// Shows `message` and ends the process, as both allocation failures do, with
// the calls `depth` bytes below the entry esp.
[[noreturn]] void abort_with(rc::Cpu& c, uint32_t depth, uint32_t message, uint32_t caption) {
	civ3::call_indirect_at(c, depth, rc::rd32(c.mem, civ3::imports::MessageBoxA), {no_window, message, caption, mb_ok});
	civ3::call_at(c, depth, civ3_exit, {out_of_heap});
	rc::trap(c, rc::rd32(c.mem, c.esp), "exit returned");
}

// operator new's failure, where the arena could not take the object: "out of
// heap space in new function".
[[noreturn]] void new_failed(rc::Cpu& c, uint32_t depth) {
	abort_with(c, depth, civ3::globals::str_out_of_heap, civ3::globals::str_aborting);
}

// The original's arena keeps `next` where it was when realloc moves its
// buffer, so the blocks it handed out before, and the next one, point into
// freed memory (docs/re/engine.md, "The arena"). The code keeps that, and
// logs it, to find out whether the game ever gets there.
void note_moved(const civ3::Arena& arena, uint32_t buffer, uint32_t grown) {
	if (grown != buffer && arena.next().get() != buffer)
		RC_WARN("arena %08x: realloc moved its buffer from %08x to %08x, but next (%08x) and the blocks before it "
		        "still point into the old one",
		        arena.addr, buffer, grown, arena.next().get());
}

} // namespace

#ifdef CIV3_RELEASE_STEAM

CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(realloc);
CIV3_RECOMPILED(temp_str_clear);
CIV3_RECOMPILED(temp_str_append);
CIV3_RECOMPILED(temp_str_append_int);
CIV3_HAND_WRITTEN(strcat);
CIV3_HAND_WRITTEN(heap_alloc);
CIV3_HAND_WRITTEN(heap_realloc);

namespace {

// Where Steam's arena allocation calls from.
constexpr uint32_t arena_alloc_depth = 0x5c;

// The arena's message before it ends the process, in the game's temporary
// string: what it has and what was asked of it.
[[noreturn]] void heap_shortage(rc::Cpu& c, const civ3::Arena& arena, uint32_t size) {
	constexpr uint32_t depth = arena_alloc_depth;
	civ3::call_at(c, depth, civ3_temp_str_clear);
	civ3::call_at(c, depth, civ3_temp_str_append, {civ3::globals::str_heap_shortage});
	civ3::call_at(c, depth, civ3_append_newline, {text});
	civ3::call_at(c, depth, civ3_temp_str_append, {civ3::globals::str_base_size});
	civ3::call_at(c, depth, civ3_temp_str_append_int, {static_cast<uint32_t>(arena.size().get())});
	civ3::call_at(c, depth, civ3_append_newline, {text});
	civ3::call_at(c, depth, civ3_temp_str_append, {civ3::globals::str_free_size});
	civ3::call_at(c, depth, civ3_temp_str_append_int, {static_cast<uint32_t>(arena.free().get())});
	civ3::call_at(c, depth, civ3_append_newline, {text});
	civ3::call_at(c, depth, civ3_temp_str_append, {civ3::globals::str_requested_size});
	civ3::call_at(c, depth, civ3_temp_str_append_int, {size});
	abort_with(c, depth, text, civ3::globals::str_heap_notice);
}

} // namespace

// heap_alloc(size): malloc's block, or 0. Steam's only.
CIV3_CDECL(heap_alloc) {
	const civ3::Holding ebp = civ3::frame_pointer(c);
	return civ3::call_at(c, 0x50, civ3_malloc, {A(0)});
}

// heap_realloc(block, size): realloc's block, or 0. Steam's only; its one
// caller, the arena, passes a third argument, which it ignores.
CIV3_CDECL(heap_realloc) {
	const civ3::Holding ebp = civ3::frame_pointer(c);
	return civ3::call_at(c, 0x50, civ3_realloc, {A(0), A(1)});
}

// heap_free(block): frees a block, but for null; always 0. Steam's only.
// Later code reads the registers the original saves.
CIV3_CDECL(heap_free) {
	const uint32_t block = A(0);
	civ3::leave(c, -0x48, c.ebx);
	civ3::leave(c, -0x4c, c.esi);
	civ3::leave(c, -0x50, c.edi);
	if (block) {
		const civ3::Holding ebp = civ3::frame_pointer(c);
		civ3::call_at(c, 0x50, civ3_free, {block});
	}
	return 0;
}

// string_clear(s): the empty string at s, which it returns. Steam's only.
// Later code reads the ebx the original saves.
CIV3_CDECL(string_clear) {
	const uint32_t s = A(0);
	civ3::leave(c, -0x48, c.ebx);
	rc::wr8(c.mem, s, 0);
	return s;
}

// string_append(s, more): strcat's. Steam's only. Later code reads the
// registers the original saves and the return address of its call.
CIV3_CDECL(string_append) {
	civ3::leave(c, -0x48, c.ebx);
	civ3::leave(c, -0x4c, c.esi);
	civ3::leave(c, -0x50, c.edi);
	return civ3::call_at(c, 0x50, civ3_strcat, {A(0), A(1)}, civ3::entries::string_append + 0x16);
}

// arena_alloc(size): the next `size` bytes of the arena. One that is short
// grows by 0x400 bytes at a time until they fit, but for a fixed one, which
// returns 0; a growth that fails ends the process. The buffer can move as it
// grows, and `next` is not moved with it.
CIV3_THISCALL(arena_alloc, 1) {
	const auto size = static_cast<int32_t>(A(0));
	const civ3::Arena arena(c, c.ecx);
	const civ3::Holding ebp = civ3::frame_pointer(c);
	while (arena.free() < size) {
		if (arena.flags() & civ3::Arena::fixed) return 0;
		const uint32_t buffer = arena.buffer().get();
		const uint32_t grown_size = static_cast<uint32_t>(arena.size().get() + civ3::Arena::growth);
		const uint32_t grown = civ3::call_at(c, arena_alloc_depth, civ3_heap_realloc, {buffer, grown_size, 0});
		if (!grown) heap_shortage(c, arena, static_cast<uint32_t>(size));
		note_moved(arena, buffer, grown);
		arena.buffer().set(grown);
		arena.size() += civ3::Arena::growth;
		arena.free() += civ3::Arena::growth;
	}
	const uint32_t block = arena.next().get();
	arena.next().set(block + static_cast<uint32_t>(size));
	arena.free() -= size;
	return block;
}

// arena_new(size, arena): operator new(size, arena), the block of an object
// in the arena, or malloc's for none (0 if it fails). It leaves the arena in
// object_arena, for the constructor to keep in the object, or 0 for malloc's
// block (docs/re/engine.md, "Objects in an arena").
CIV3_CDECL(arena_new) {
	constexpr uint32_t depth = 0x54;
	const uint32_t size = A(0), arena = A(1);
	const civ3::Holding ebp = civ3::frame_pointer(c);
	if (arena) {
		c.ecx = arena;
		const uint32_t block = civ3::call_at(c, depth, civ3_arena_alloc, {size});
		if (!block) new_failed(c, depth);
		rc::wr32(c.mem, civ3::globals::object_arena, arena);
		return block;
	}
	const uint32_t block = civ3::call_at(c, depth, civ3_heap_alloc, {size});
	if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);
	return block;
}

#else

CIV3_HAND_WRITTEN(realloc);
CIV3_HAND_WRITTEN(_itoa);

namespace {

// Where GOG's arena allocation calls realloc from, and where in its frame the
// buffer is that the message's numbers go through, whose address it passes
// on.
constexpr uint32_t arena_alloc_depth = 0x5c, digits_at = 0x50;

uint32_t text_end(const rc::Cpu& c) { return text + static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))); }

// The inlined string functions' copies, which never overlap here: the
// strings are the game's and the digits are in the frame.
void copy(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) { std::memcpy(civ3::ptr(c, dst), civ3::ptr(c, src), n); }

// The label of `bytes` with its NUL, which the compiler copies whole, and
// `value` after it, through _itoa into the digits, called `depth` bytes
// below the entry esp. xtoa saves esi and edi: where the last copy read, and
// the label's place; the digits' copy leaves them past what it copied.
void append_number(rc::Cpu& c, uint32_t label, uint32_t bytes, uint32_t value, uint32_t depth) {
	const uint32_t digits = c.esp - digits_at;
	const uint32_t end = text_end(c);
	copy(c, end, label, bytes);
	c.edi = end;
	civ3::call_at(c, depth, civ3__itoa, {value, digits, 10});
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, digits))) + 1;
	const uint32_t at = text_end(c);
	copy(c, at, digits, n);
	c.esi = digits + n;
	c.edi = at + n;
}

// The message as Steam's makes it, in the temporary string, before it ends the
// process. The calls' arguments stay on the stack until the last _itoa's are
// popped together. The callees save the registers as the original holds
// them: the arena allocation's ebx and ebp, and in esi and edi where the
// last copy read and wrote, which append_newline sees one past the string's
// NUL. It never returns, so they stay.
[[noreturn]] void heap_shortage(rc::Cpu& c, const civ3::Arena& arena, uint32_t size) {
	// "Heap shortage..." is copied as 33 bytes, the labels as 12 and
	// "Requested size: " as 17, with their NULs.
	constexpr uint32_t shortage_bytes = 33, label_bytes = 12, requested_bytes = 17;
	rc::wr8(c.mem, text, 0);
	copy(c, text, civ3::globals::str_heap_shortage, shortage_bytes);
	c.esi = civ3::globals::str_heap_shortage + shortage_bytes;
	c.edi = text + shortage_bytes;
	civ3::call_at(c, 0x60, civ3_append_newline, {text});
	append_number(c, civ3::globals::str_base_size, label_bytes, static_cast<uint32_t>(arena.size().get()), 0x64);
	civ3::call_at(c, 0x70, civ3_append_newline, {text});
	append_number(c, civ3::globals::str_free_size, label_bytes, static_cast<uint32_t>(arena.free().get()), 0x74);
	civ3::call_at(c, 0x80, civ3_append_newline, {text});
	append_number(c, civ3::globals::str_requested_size, requested_bytes, size, 0x84);
	abort_with(c, 0x60, text, civ3::globals::str_heap_notice);
}

} // namespace

// arena_alloc(size), as Steam's (above). It holds the size in ebx, the
// arena in ebp and the growth in esi, which realloc's callees save.
CIV3_THISCALL(arena_alloc, 1) {
	const auto size = static_cast<int32_t>(A(0));
	const civ3::Arena arena(c, c.ecx);
	const civ3::Holding ebx(c, &rc::Cpu::ebx, static_cast<uint32_t>(size)), ebp(c, &rc::Cpu::ebp, arena.addr),
		esi(c, &rc::Cpu::esi, static_cast<uint32_t>(civ3::Arena::growth));
	while (arena.free() < size) {
		if (arena.flags() & civ3::Arena::fixed) return 0;
		const uint32_t buffer = arena.buffer().get();
		const uint32_t grown_size = static_cast<uint32_t>(arena.size().get() + civ3::Arena::growth);
		const uint32_t grown = civ3::call_at(c, arena_alloc_depth, civ3_realloc, {buffer, grown_size});
		if (!grown) heap_shortage(c, arena, static_cast<uint32_t>(size));
		note_moved(arena, buffer, grown);
		arena.buffer().set(grown);
		arena.size() += civ3::Arena::growth;
		arena.free() += civ3::Arena::growth;
	}
	const uint32_t block = arena.next().get();
	arena.next().set(block + static_cast<uint32_t>(size));
	arena.free() -= size;
	return block;
}

// arena_new(size, arena), as Steam's (above), with the C runtime's malloc
// for heap_alloc, which GOG's compiler inlined. The callees save esi, which
// holds the arena.
CIV3_CDECL(arena_new) {
	constexpr uint32_t depth = 4;
	const uint32_t size = A(0), arena = A(1);
	const civ3::Holding esi(c, &rc::Cpu::esi, arena);
	if (arena) {
		c.ecx = arena;
		const uint32_t block = civ3::call_at(c, depth, civ3_arena_alloc, {size});
		if (!block) new_failed(c, depth);
		rc::wr32(c.mem, civ3::globals::object_arena, arena);
		return block;
	}
	const uint32_t block = civ3::call_at(c, depth, civ3_malloc, {size});
	if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);
	return block;
}

#endif
