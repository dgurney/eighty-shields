// The engine's memory helpers: the arena's allocation,
// `operator new(size, arena)`. The arena compares sizes signed.
//
// The compiler inlined the engine's wrappers of the C runtime's malloc,
// realloc and free, and in the arena's allocation the message it shows
// before it ends the process.

#include "platform/log.h"
#include "civ3/crt/host.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using civ3::gaddr;
namespace source_literals {

CIV3_STRING(str_aborting, "Aborting");
CIV3_STRING(str_base_size, "Base size: ");
CIV3_STRING(str_free_size, "Free size: ");
CIV3_STRING(str_heap_notice, "Heap Notice!!");
CIV3_STRING(str_heap_shortage, "Aborting due to a heap shortage!");
CIV3_STRING(str_out_of_heap, "out of heap space in new function");
CIV3_STRING(str_requested_size, "Requested size: ");

} // namespace source_literals
} // namespace

#include "platform/dialog.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/guest/override.h"

#include <charconv>
#include <cstdlib>


namespace {


// MessageBoxA's arguments: no owner window, and MB_OK.
constexpr uint32_t no_window = 0, mb_ok = 0;
// exit's code when the heap runs out.
constexpr uint32_t out_of_heap = 3;

// Shows `message` and ends the process, as both allocation failures do.
[[noreturn]] void abort_with(rc::Cpu& c, gaddr<const char> message, gaddr<const char> caption) {
	platform::dialog::message(c, no_window, civ3::host_text(c, message), civ3::host_text(c, caption), mb_ok);
	civ3::direct<civ3::crt::exit>(c, out_of_heap);
	std::abort();
}

// operator new's failure, where the arena could not take the object: "out of
// heap space in new function".
[[noreturn]] void new_failed(rc::Cpu& c) {
	abort_with(c, ::source_literals::str_out_of_heap.ptr(), ::source_literals::str_aborting.ptr());
}

// The original's arena keeps `next` where it was when realloc moves its
// buffer, so the blocks it handed out before, and the next one, point into
// freed memory. The code keeps that, and
// logs it, to find out whether the game ever gets there.
void note_moved(const civ3::Arena& arena, gaddr<uint8_t> buffer, civ3::gaddr<void> grown) {
	if (grown != buffer && arena.next().get() != buffer)
		PLATFORM_WARN("arena %p: realloc moved its buffer from %p to %p, but next (%p) and the blocks before it "
		        "still point into the old one",
		        static_cast<void*>(&arena.native()), static_cast<const void*>(civ3::host_text(buffer)), static_cast<const void*>(civ3::host_text(grown)),
		        static_cast<const void*>(civ3::host_text(arena.next().get())));
}

} // namespace

namespace {

civ3::Bytes text_end(const civ3::Bytes& text) {
	return text + static_cast<uint32_t>(text.str().size());
}

// The label's fixed-width copy, followed by the value as _itoa writes it.
void append_number(const civ3::Bytes& text, const char* label, uint32_t bytes, uint32_t value) {
	text_end(text).copy(label, bytes);
	char digits[12];
	*std::to_chars(digits, digits + sizeof digits - 1, static_cast<int32_t>(value)).ptr = 0;
	text_end(text).strcpy(digits);
}

// The arena's message before it ends the process, in the game's temporary
// string: what it has and what was asked of it, built with the temporary
// string's functions, which the compiler inlined.
[[noreturn]] void heap_shortage(rc::Cpu& c, const civ3::Arena& arena, uint32_t size) {
	// "Heap shortage..." is copied as 33 bytes, the labels as 12 and
	// "Requested size: " as 17, with their NULs.
	constexpr uint32_t shortage_bytes = 33, label_bytes = 12, requested_bytes = 17;
	const civ3::Bytes text = civ3::bytes_of(civ3::temp_str(c));
	text.at<uint8_t>(0) = 0;
	text.copy(::source_literals::str_heap_shortage.get(), shortage_bytes);
	civ3::direct<civ3::engine::append_newline>(c, text.ptr<char>());
	append_number(text, ::source_literals::str_base_size.get(), label_bytes, static_cast<uint32_t>(arena.size().get()));
	civ3::direct<civ3::engine::append_newline>(c, text.ptr<char>());
	append_number(text, ::source_literals::str_free_size.get(), label_bytes, static_cast<uint32_t>(arena.free().get()));
	civ3::direct<civ3::engine::append_newline>(c, text.ptr<char>());
	append_number(text, ::source_literals::str_requested_size.get(), requested_bytes, size);
	abort_with(c, text.ptr<char>(), ::source_literals::str_heap_notice.ptr());
}

} // namespace

// arena_alloc(size): the next `size` bytes of the arena. One that is short
// grows by 0x400 bytes at a time until they fit, but for a fixed one, which
// returns 0; a growth that fails ends the process. The buffer can move as it
// grows, and `next` is not moved with it.
civ3::gaddr<uint8_t> civ3::engine::arena_alloc(rc::Cpu& c, Arena arena, int32_t size) {
	while (arena.free() < size) {
		if (arena.flags() & civ3::Arena::fixed) return 0;
		const gaddr<uint8_t> buffer = arena.buffer().get();
		const uint32_t grown_size = static_cast<uint32_t>(arena.size().get() + civ3::Arena::growth);
		const civ3::gaddr<void> grown = civ3::direct<civ3::crt::realloc>(c, buffer, grown_size);
		if (!grown) heap_shortage(c, arena, static_cast<uint32_t>(size));
		note_moved(arena, buffer, grown);
		arena.buffer().set(grown.as<uint8_t>());
		arena.size() += civ3::Arena::growth;
		arena.free() += civ3::Arena::growth;
	}
	const gaddr<uint8_t> block = arena.next().get();
	arena.next().set(block + static_cast<uint32_t>(size));
	arena.free() -= size;
	return block;
}

// arena_new(size, arena): operator new(size, arena), the block of an object
// in the arena, or malloc's for none (0 if it fails). It leaves the arena in
// object_arena, for the constructor to keep in the object, or 0 for malloc's
// block.
civ3::gaddr<void> civ3::new_in_arena(rc::Cpu& c, uint32_t size, civ3::Arena arena) {
	if (arena) {
		const civ3::gaddr<uint8_t> block = civ3::direct<civ3::engine::arena_alloc>(c, arena, static_cast<int32_t>(size));
		if (!block) new_failed(c);
		object_arena(c).set(arena);
		return block;
	}
	const civ3::gaddr<void> block = civ3::direct<civ3::crt::malloc>(c, size);
	if (block) object_arena(c) = nullptr;
	return block;
}

civ3::gaddr<void> civ3::engine::arena_new(rc::Cpu& c, uint32_t size, Arena arena) {
	return civ3::new_in_arena(c, size, arena);
}

CIV3_ADAPTER(arena_alloc, civ3::engine::arena_alloc);
CIV3_ADAPTER(arena_new, civ3::engine::arena_new);

