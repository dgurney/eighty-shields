// The engine's memory helpers (docs/re/engine.md): the arena's allocation,
// `operator new(size, arena)`, and the wrappers of the C runtime's malloc,
// realloc, free and strcat, with the string clear that goes with them. The
// arena compares sizes signed.
//
// Steam's are compiled without optimisation, each in a frame of its own
// (civ3::enter_frame). GOG's compiler inlined the wrappers, and in the arena's
// allocation the message it shows before it ends the process; the frames and
// scratch registers they leave differ, and the code keeps each release's
// (override.h, civ3::push), as the arena serves objects all over the game.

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

// Shows `message` and ends the process, as both allocation failures do. The
// calls' return addresses are `box` and `end`.
[[noreturn]] void abort_with(rc::Cpu& c, uint32_t message, uint32_t caption, uint32_t box, uint32_t end) {
	civ3::call_import(c, civ3::imports::MessageBoxA, {no_window, message, caption, mb_ok}, box);
	civ3::call(c, civ3_exit, {out_of_heap}, end);
	rc::trap(c, end, "exit returned");
}

// operator new's failure, where the arena could not take the object: "out of
// heap space in new function". The return addresses are `at` and `at` + 7.
[[noreturn]] void new_failed(rc::Cpu& c, uint32_t at) {
	abort_with(c, civ3::globals::str_out_of_heap, civ3::globals::str_aborting, at, at + 7);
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

// The arena's message before it ends the process, in the game's temporary
// string: what it has and what was asked of it.
[[noreturn]] void heap_shortage(rc::Cpu& c, const civ3::Arena& arena, uint32_t size) {
	constexpr uint32_t self = civ3::entries::arena_alloc;
	civ3::call(c, civ3_temp_str_clear, {}, self + 0x8f);
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_heap_shortage}, self + 0x99);
	civ3::call(c, civ3_append_newline, {text}, self + 0xa6);
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_base_size}, self + 0xb3);
	c.ecx = arena.addr;
	c.edx = static_cast<uint32_t>(arena.size().get());
	civ3::call(c, civ3_temp_str_append_int, {c.edx}, self + 0xc2);
	civ3::call(c, civ3_append_newline, {text}, self + 0xcf);
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_free_size}, self + 0xdc);
	c.eax = arena.addr;
	c.ecx = static_cast<uint32_t>(arena.free().get());
	civ3::call(c, civ3_temp_str_append_int, {c.ecx}, self + 0xeb);
	civ3::call(c, civ3_append_newline, {text}, self + 0xf8);
	civ3::call(c, civ3_temp_str_append, {civ3::globals::str_requested_size}, self + 0x105);
	c.edx = size;
	civ3::call(c, civ3_temp_str_append_int, {size}, self + 0x111);
	abort_with(c, text, civ3::globals::str_heap_notice, self + 0x128, self + 0x12f);
}

} // namespace

// heap_alloc(size): malloc's block, or 0. Steam's only.
CIV3_CDECL(heap_alloc) {
	const uint32_t size = A(0);
	civ3::enter_frame(c, 0x40);
	c.eax = size;
	const uint32_t block = civ3::call(c, civ3_malloc, {size}, civ3::entries::heap_alloc + 0x12);
	civ3::leave_frame(c);
	return block;
}

// heap_realloc(block, size): realloc's block, or 0. Steam's only; its one
// caller, the arena, passes a third argument, which it ignores.
CIV3_CDECL(heap_realloc) {
	const uint32_t block = A(0), size = A(1);
	civ3::enter_frame(c, 0x40);
	c.eax = size;
	c.ecx = block;
	const uint32_t grown = civ3::call(c, civ3_realloc, {block, size}, civ3::entries::heap_realloc + 0x16);
	civ3::leave_frame(c);
	return grown;
}

// heap_free(block): frees a block, but for null; always 0. Steam's only.
CIV3_CDECL(heap_free) {
	const uint32_t block = A(0);
	civ3::enter_frame(c, 0x40);
	if (block) {
		c.eax = block;
		civ3::call(c, civ3_free, {block}, civ3::entries::heap_free + 0x1c);
	}
	civ3::leave_frame(c);
	return 0;
}

// string_clear(s): the empty string at s, which it returns. Steam's only.
CIV3_CDECL(string_clear) {
	const uint32_t s = A(0);
	civ3::enter_frame(c, 0x40);
	rc::wr8(c.mem, s, 0);
	civ3::leave_frame(c);
	return s;
}

// string_append(s, more): strcat's. Steam's only.
CIV3_CDECL(string_append) {
	const uint32_t s = A(0), more = A(1);
	civ3::enter_frame(c, 0x40);
	c.eax = more;
	c.ecx = s;
	const uint32_t r = civ3::call(c, civ3_strcat, {s, more}, civ3::entries::string_append + 0x16);
	civ3::leave_frame(c);
	return r;
}

// arena_alloc(size): the next `size` bytes of the arena. One that is short
// grows by 0x400 bytes at a time until they fit, but for a fixed one, which
// returns 0; a growth that fails ends the process. The buffer can move as it
// grows, and `next` is not moved with it.
CIV3_THISCALL(arena_alloc, 1) {
	constexpr uint32_t self = civ3::entries::arena_alloc;
	const auto size = static_cast<int32_t>(A(0));
	const civ3::Arena arena(c, c.ecx);
	const uint32_t frame = civ3::enter_frame(c, 0x4c);
	rc::wr32(c.mem, frame - 4, arena.addr);
	for (;;) {
		c.eax = arena.addr;
		c.ecx = static_cast<uint32_t>(arena.free().get());
		if (arena.free() >= size) break;
		c.edx = arena.addr;
		if (arena.flags() & civ3::Arena::fixed) {
			civ3::leave_frame(c);
			return 0;
		}
		const uint32_t buffer = arena.buffer().get();
		const uint32_t grown_size = static_cast<uint32_t>(arena.size().get()) + civ3::Arena::growth;
		c.eax = arena.addr;
		c.ecx = buffer;
		c.edx = grown_size;
		const uint32_t grown = civ3::call(c, civ3_heap_realloc, {buffer, grown_size, 0}, self + 0x4c);
		rc::wr32(c.mem, frame - 0xc, grown);
		if (!grown) heap_shortage(c, arena, static_cast<uint32_t>(size));
		note_moved(arena, buffer, grown);
		arena.buffer().set(grown);
		arena.size() += civ3::Arena::growth;
		arena.free() += civ3::Arena::growth;
	}
	const uint32_t block = arena.next().get();
	rc::wr32(c.mem, frame - 8, block);
	arena.next().set(block + static_cast<uint32_t>(size));
	arena.free() -= size;
	c.ecx = c.edx = arena.addr;
	civ3::leave_frame(c);
	return block;
}

// arena_new(size, arena): operator new(size, arena), the block of an object
// in the arena, or malloc's for none (0 if it fails). It leaves the arena in
// object_arena, for the constructor to keep in the object, or 0 for malloc's
// block (docs/re/engine.md, "Objects in an arena").
CIV3_CDECL(arena_new) {
	constexpr uint32_t self = civ3::entries::arena_new;
	const uint32_t size = A(0), arena = A(1);
	const uint32_t frame = civ3::enter_frame(c, 0x44);
	if (arena) {
		c.eax = size;
		c.ecx = arena;
		const uint32_t block = civ3::call(c, civ3_arena_alloc, {size}, self + 0x1b);
		rc::wr32(c.mem, frame - 4, block);
		if (!block) new_failed(c, self + 0x46);
		c.ecx = arena;
		rc::wr32(c.mem, civ3::globals::object_arena, arena);
		civ3::leave_frame(c);
		return block;
	}
	c.edx = size;
	const uint32_t block = civ3::call(c, civ3_heap_alloc, {size}, self + 0x56);
	rc::wr32(c.mem, frame - 4, block);
	if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);
	civ3::leave_frame(c);
	return block;
}

#else

CIV3_HAND_WRITTEN(realloc);
CIV3_HAND_WRITTEN(_itoa);

namespace {

// The inlined string functions of GOG's message, as their instructions leave
// the registers.

// `or ecx, -1; xor eax, eax; repne scasb` from s: edi one past its NUL, ecx
// the complement of the bytes scanned. Returns the string's length.
uint32_t scan(rc::Cpu& c, uint32_t s) {
	const auto n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, s)));
	c.eax = 0;
	c.edi = s + n + 1;
	c.ecx = ~(n + 1);
	return n;
}

// strcat(text, digits), with the digits' length found first (into edx, with
// the NUL) and the bytes copied by `rep movsd` and `rep movsb`.
void append(rc::Cpu& c, uint32_t digits) {
	const uint32_t n = scan(c, digits) + 1;
	c.esi = digits;
	c.edx = n;
	const uint32_t end = text + scan(c, text);
	std::memcpy(civ3::ptr(c, end), civ3::ptr(c, digits), n);
	c.esi = digits + n;
	c.edi = end + n;
	c.ecx = 0;
}

// strcat(text, label) of a label of 12 bytes with its NUL, as three dwords,
// then _itoa(value, digits, 10), whose return address is `ret`.
void label_and_number(rc::Cpu& c, uint32_t label, uint32_t value, uint32_t digits, uint32_t ret) {
	const uint32_t end = text + scan(c, text);
	c.edx = rc::rd32(c.mem, label + 8);
	c.eax = rc::rd32(c.mem, label);
	c.ecx = rc::rd32(c.mem, label + 4);
	c.edi = end;
	civ3::push(c, 10);
	rc::wr32(c.mem, end, c.eax);
	c.eax = digits;
	civ3::push(c, digits);
	rc::wr32(c.mem, end + 4, c.ecx);
	rc::wr32(c.mem, end + 8, c.edx);
	c.ecx = value;
	civ3::push(c, value);
	civ3::call(c, civ3__itoa, {}, ret);
}

// The message as Steam's makes it, in the temporary string, before it ends the
// process. The calls' arguments stay on the stack until the last _itoa's are
// popped together; the numbers go through a buffer of the frame, `digits`.
[[noreturn]] void heap_shortage(rc::Cpu& c, const civ3::Arena& arena, uint32_t digits) {
	constexpr uint32_t self = civ3::entries::arena_alloc;
	constexpr uint32_t shortage_bytes = 33, requested = civ3::globals::str_requested_size;
	civ3::push(c, c.edi);
	rc::wr8(c.mem, text, 0);
	scan(c, text);
	c.esi = civ3::globals::str_heap_shortage;
	std::memcpy(civ3::ptr(c, text), civ3::ptr(c, c.esi), shortage_bytes);
	c.esi += shortage_bytes;
	c.edi = text + shortage_bytes;
	c.ecx = 0;
	civ3::push(c, text);
	civ3::call(c, civ3_append_newline, {}, self + 0x9c);
	label_and_number(c, civ3::globals::str_base_size, static_cast<uint32_t>(arena.size().get()), digits,
	                 self + 0xd2);
	civ3::push(c, text);
	append(c, digits);
	civ3::call(c, civ3_append_newline, {}, self + 0x108);
	label_and_number(c, civ3::globals::str_free_size, static_cast<uint32_t>(arena.free().get()), digits,
	                 self + 0x13e);
	append(c, digits);
	civ3::push(c, text);
	civ3::call(c, civ3_append_newline, {}, self + 0x174);
	// "Requested size: " is 17 bytes with its NUL: four dwords and a byte,
	// the byte through cl.
	const uint32_t end = text + scan(c, text);
	c.edx = rc::rd32(c.mem, requested + 8);
	c.eax = rc::rd32(c.mem, requested);
	c.ecx = rc::rd32(c.mem, requested + 4);
	c.edi = end;
	civ3::push(c, 10);
	rc::wr32(c.mem, end, c.eax);
	c.eax = rc::rd32(c.mem, requested + 12);
	rc::wr32(c.mem, end + 4, c.ecx);
	c.ecx = (c.ecx & ~0xFFu) | rc::rd8(c.mem, requested + 16);
	rc::wr32(c.mem, end + 8, c.edx);
	c.edx = digits;
	civ3::push(c, digits);
	civ3::push(c, c.ebx);
	rc::wr32(c.mem, end + 12, c.eax);
	rc::wr8(c.mem, end + 16, static_cast<uint8_t>(c.ecx));
	civ3::call(c, civ3__itoa, {}, self + 0x1b8);
	c.esp += 0x30;
	append(c, digits);
	abort_with(c, text, civ3::globals::str_heap_notice, self + 0x1f9, self + 0x200);
}

} // namespace

// arena_alloc(size), as Steam's (above), with the size in ebx and the arena
// in ebp.
CIV3_THISCALL(arena_alloc, 1) {
	constexpr uint32_t self = civ3::entries::arena_alloc;
	const auto size = static_cast<int32_t>(A(0));
	const civ3::Arena arena(c, c.ecx);
	const uint32_t digits = c.esp - 0x50;
	c.esp -= 0x50;
	civ3::push(c, c.ebx);
	c.ebx = static_cast<uint32_t>(size);
	civ3::push(c, c.ebp);
	c.ebp = arena.addr;
	civ3::push(c, c.esi);
	if (arena.free() < size) {
		c.esi = civ3::Arena::growth;
		do {
			if (arena.flags() & civ3::Arena::fixed) {
				c.esi = civ3::pop(c);
				c.ebp = civ3::pop(c);
				c.ebx = civ3::pop(c);
				c.esp += 0x50;
				return 0;
			}
			c.eax = static_cast<uint32_t>(arena.size().get()) + civ3::Arena::growth;
			c.ecx = arena.buffer().get();
			const uint32_t grown = civ3::call(c, civ3_realloc, {c.ecx, c.eax}, self + 0x2b);
			if (!grown) heap_shortage(c, arena, digits);
			note_moved(arena, arena.buffer().get(), grown);
			c.ecx = static_cast<uint32_t>(arena.free().get()) + civ3::Arena::growth;
			c.edx = static_cast<uint32_t>(arena.size().get()) + civ3::Arena::growth;
			arena.buffer().set(grown);
			c.eax = c.ecx;
			arena.size() = static_cast<int32_t>(c.edx);
			arena.free() = static_cast<int32_t>(c.ecx);
		} while (static_cast<int32_t>(c.eax) < size);
	}
	const uint32_t block = arena.next().get();
	c.esi = civ3::pop(c);
	arena.next().set(block + static_cast<uint32_t>(size));
	arena.free() -= size;
	c.ecx = static_cast<uint32_t>(arena.free().get());
	c.ebp = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp += 0x50;
	return block;
}

// arena_new(size, arena), as Steam's (above), with the arena in esi and the
// C runtime's malloc for heap_alloc, which GOG's compiler inlined.
CIV3_CDECL(arena_new) {
	constexpr uint32_t self = civ3::entries::arena_new;
	const uint32_t size = A(0), arena = A(1);
	civ3::push(c, c.esi);
	if (arena) {
		c.esi = arena;
		c.eax = size;
		c.ecx = arena;
		const uint32_t block = civ3::call(c, civ3_arena_alloc, {size}, self + 0x15);
		if (!block) new_failed(c, self + 0x35);
		rc::wr32(c.mem, civ3::globals::object_arena, arena);
		c.esi = civ3::pop(c);
		return block;
	}
	c.esi = arena;
	c.ecx = size;
	const uint32_t block = civ3::call(c, civ3_malloc, {size}, self + 0x46);
	if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);
	c.esi = civ3::pop(c);
	return block;
}

#endif
