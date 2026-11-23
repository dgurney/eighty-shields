// Text-list items own their copied text only when the list has no arena.
#include "civ3/engine/snippets.h"
#include "civ3/guest/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(arena_alloc);

CIV3_THISCALL(text_list_fill_item, 1) {
	const civ3::TextListStaging list(c, c.ecx);
	const civ3::TextListItem item(c, A(0));
	item.key() = list.key().get();
	// The key may be on the adder's stack: the choice grid's picture or name
	// (text lists are the grid's alone: only choice_grid_construct names
	// their vtable), which its drawing reads in the show of the popup that
	// added it, and which its reset frees with the item before the next adds.
	civ3::frame_pointer_left(c, item.key().addr);
	const uint32_t text = list.text();
	if (!text) item.text() = 0;
	else {
		const uint32_t length = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))) + 1;
		const uint32_t arena = list.arena();
		const uint32_t buffer = arena ? civ3::call_method(c, civ3_arena_alloc, arena, {length}) :
			civ3::call(c, civ3_malloc, {length});
		item.text() = buffer;
		if (!buffer) return 4;
		rc::wr8(c.mem, buffer, 0);
		civ3::copy_forward(c, buffer, text, length);
	}
	item.kind() = list.kind().get();
	return 0;
}
CIV3_THISCALL(text_list_free_item, 1) {
	const civ3::TextListStaging list(c, c.ecx);
	if (!list.arena()) {
		const uint32_t text = civ3::TextListItem(c, A(0)).text();
		if (text) civ3::call(c, civ3_free, {text});
	}
	return 0;
}
