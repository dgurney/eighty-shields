// The engine's memory helpers (docs/re/engine.md): the arena's allocation,
// `operator new(size, arena)`, and the wrappers of the C runtime's malloc,
// realloc, free and strcat, with the string clear that goes with them. The
// arena compares sizes signed.
//
// GOG's compiler inlined the wrappers, and in the arena's allocation the
// message it shows before it ends the process.

#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/override.h"

#include <charconv>
#include <cstring>

CIV3_RECOMPILED(append_newline);
CIV3_RECOMPILED(exit);
CIV3_HAND_WRITTEN(arena_alloc);

namespace {

constexpr uint32_t text = civ3::globals::temp_str;

// MessageBoxA's arguments: no owner window, and MB_OK.
constexpr uint32_t no_window = 0, mb_ok = 0;
// exit's code when the heap runs out.
constexpr uint32_t out_of_heap = 3;

// Shows `message` and ends the process, as both allocation failures do.
[[noreturn]] void abort_with(rc::Cpu& c, uint32_t message, uint32_t caption) {
	civ3::call_import(c, civ3::imports::MessageBoxA, {no_window, message, caption, mb_ok});
	civ3::call(c, civ3_exit, {out_of_heap});
	rc::trap(c, rc::rd32(c.mem, c.esp), "exit returned");
}

// operator new's failure, where the arena could not take the object: "out of
// heap space in new function".
[[noreturn]] void new_failed(rc::Cpu& c) {
	abort_with(c, civ3::globals::str_out_of_heap, civ3::globals::str_aborting);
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

CIV3_RECOMPILED(temp_str_clear);
CIV3_RECOMPILED(temp_str_append);
CIV3_RECOMPILED(temp_str_append_int);
CIV3_HAND_WRITTEN(heap_alloc);
CIV3_HAND_WRITTEN(heap_realloc);

namespace {

// The arena's message before it ends the process, in the game's temporary
// string: what it has and what was asked of it.
[[noreturn]] void heap_shortage(rc::Cpu& c, const civ3::Arena& arena, uint32_t size) {
	civ3::call(c, civ3_temp_str_clear);
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_heap_shortage});
	civ3::call(c, civ3_append_newline, {text});
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_base_size});
	civ3::call(c, civ3_temp_str_append_int, {static_cast<uint32_t>(arena.size().get())});
	civ3::call(c, civ3_append_newline, {text});
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_free_size});
	civ3::call(c, civ3_temp_str_append_int, {static_cast<uint32_t>(arena.free().get())});
	civ3::call(c, civ3_append_newline, {text});
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_requested_size});
	civ3::call(c, civ3_temp_str_append_int, {size});
	abort_with(c, text, civ3::globals::str_heap_notice);
}

} // namespace

// heap_alloc(size): malloc's block, or 0. Steam's only.
CIV3_CDECL(heap_alloc) { return civ3::direct<civ3::crt::malloc>(c, A(0)).addr; }

// heap_realloc(block, size): realloc's block, or 0. Steam's only; its one
// caller, the arena, passes a third argument, which it ignores.
CIV3_CDECL(heap_realloc) { return civ3::direct<civ3::crt::realloc>(c, A(0), A(1)).addr; }

// heap_free(block): frees a block, but for null; always 0. Steam's only.
CIV3_CDECL(heap_free) {
	if (const uint32_t block = A(0)) civ3::direct<civ3::crt::free>(c, block);
	return 0;
}

// string_clear(s): the empty string at s, which it returns. Steam's only.
CIV3_CDECL(string_clear) {
	const uint32_t s = A(0);
	rc::wr8(c.mem, s, 0);
	return s;
}

// string_append(s, more): strcat's. Steam's only.
CIV3_CDECL(string_append) {
	const uint32_t s = A(0), more = A(1);
	civ3::copy_str(c, s + static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))), more);
	return s;
}

// arena_alloc(size): the next `size` bytes of the arena. One that is short
// grows by 0x400 bytes at a time until they fit, but for a fixed one, which
// returns 0; a growth that fails ends the process. The buffer can move as it
// grows, and `next` is not moved with it.
CIV3_THISCALL(arena_alloc, 1) {
	const auto size = static_cast<int32_t>(A(0));
	const civ3::Arena arena(c, c.ecx);
	while (arena.free() < size) {
		if (arena.flags() & civ3::Arena::fixed) return 0;
		const uint32_t buffer = arena.buffer().get();
		const uint32_t grown_size = static_cast<uint32_t>(arena.size().get() + civ3::Arena::growth);
		const uint32_t grown = civ3::call(c, civ3_heap_realloc, {buffer, grown_size, 0});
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
	const uint32_t size = A(0), arena = A(1);
	if (arena) {
		const uint32_t block = civ3::call_method(c, civ3_arena_alloc, arena, {size});
		if (!block) new_failed(c);
		rc::wr32(c.mem, civ3::globals::object_arena, arena);
		return block;
	}
	const uint32_t block = civ3::call(c, civ3_heap_alloc, {size});
	if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);
	return block;
}

#else

namespace {

uint32_t text_end(const rc::Cpu& c) { return text + static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))); }

// The inlined string functions' copies, which never overlap here: the
// strings are the game's.
void copy(rc::Cpu& c, uint32_t dst, const char* src, uint32_t n) { std::memcpy(civ3::ptr(c, dst), src, n); }

// The label of `bytes` with its NUL, which the compiler copies whole, and
// `value` after it in decimal, as _itoa writes it.
void append_number(rc::Cpu& c, uint32_t label, uint32_t bytes, uint32_t value) {
	copy(c, text_end(c), civ3::ptr(c, label), bytes);
	char digits[12];
	*std::to_chars(digits, digits + sizeof digits - 1, static_cast<int32_t>(value)).ptr = 0;
	copy(c, text_end(c), digits, static_cast<uint32_t>(std::strlen(digits)) + 1);
}

// The message as Steam's makes it, in the temporary string, before it ends the
// process.
[[noreturn]] void heap_shortage(rc::Cpu& c, const civ3::Arena& arena, uint32_t size) {
	// "Heap shortage..." is copied as 33 bytes, the labels as 12 and
	// "Requested size: " as 17, with their NULs.
	constexpr uint32_t shortage_bytes = 33, label_bytes = 12, requested_bytes = 17;
	rc::wr8(c.mem, text, 0);
	copy(c, text, civ3::ptr(c, civ3::globals::str_heap_shortage), shortage_bytes);
	civ3::call(c, civ3_append_newline, {text});
	append_number(c, civ3::globals::str_base_size, label_bytes, static_cast<uint32_t>(arena.size().get()));
	civ3::call(c, civ3_append_newline, {text});
	append_number(c, civ3::globals::str_free_size, label_bytes, static_cast<uint32_t>(arena.free().get()));
	civ3::call(c, civ3_append_newline, {text});
	append_number(c, civ3::globals::str_requested_size, requested_bytes, size);
	abort_with(c, text, civ3::globals::str_heap_notice);
}

} // namespace

// arena_alloc(size), as Steam's (above).
CIV3_THISCALL(arena_alloc, 1) {
	const auto size = static_cast<int32_t>(A(0));
	const civ3::Arena arena(c, c.ecx);
	while (arena.free() < size) {
		if (arena.flags() & civ3::Arena::fixed) return 0;
		const uint32_t buffer = arena.buffer().get();
		const uint32_t grown_size = static_cast<uint32_t>(arena.size().get() + civ3::Arena::growth);
		const uint32_t grown = civ3::direct<civ3::crt::realloc>(c, buffer, grown_size).addr;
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
// for heap_alloc, which GOG's compiler inlined.
CIV3_CDECL(arena_new) {
	const uint32_t size = A(0), arena = A(1);
	if (arena) {
		const uint32_t block = civ3::call_method(c, civ3_arena_alloc, arena, {size});
		if (!block) new_failed(c);
		rc::wr32(c.mem, civ3::globals::object_arena, arena);
		return block;
	}
	const uint32_t block = civ3::direct<civ3::crt::malloc>(c, size).addr;
	if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);
	return block;
}

#endif
