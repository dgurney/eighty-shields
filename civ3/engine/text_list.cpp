// Text-list items own their copied text only when the list has no arena.
#include "civ3/engine/native/text_list.h"
#include "civ3/engine/arena.h"
#include "civ3/guest/bytes.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/snippets.h"
#include "civ3/guest/override.h"

uint32_t civ3::engine::text_list_fill_item(rc::Cpu& c, const civ3::TextListStaging list, const civ3::TextListItem item) {
	item.key() = list.key().get();
	// The key may be on the adder's stack: the choice grid's picture or name
	// (text lists are the grid's alone: only choice_grid_construct names
	// their vtable), which its drawing reads in the show of the popup that
	// added it, and which its reset frees with the item before the next adds.
	civ3::frame_pointer_left(c, item.key().addr);
	const uint32_t text = list.text();
	const civ3::Bytes source(c, civ3::gaddr<const char>(text));
	if (!source) item.text() = 0;
	else {
		const uint32_t length = static_cast<uint32_t>(source.str().size()) + 1;
		const uint32_t arena = list.arena();
		const uint32_t buffer = arena ? civ3::direct<arena_alloc>(c, civ3::Arena(c, arena), static_cast<int32_t>(length)).addr :
			civ3::direct<civ3::crt::malloc>(c, length).addr;
		item.text() = buffer;
		if (!buffer) return 4;
		const civ3::Bytes destination(c, civ3::gaddr<char>(buffer));
		destination.at<uint8_t>(0) = 0;
		destination.copy_forward(c, source, length);
	}
	item.kind() = list.kind().get();
	return 0;
}
CIV3_ADAPTER(text_list_fill_item, civ3::engine::text_list_fill_item);
uint32_t civ3::engine::text_list_free_item(rc::Cpu& c, civ3::TextListStaging list, civ3::TextListItem item) {
	if (!list.arena()) {
		const uint32_t text = item.text();
		if (text) civ3::direct<civ3::crt::free>(c, text);
	}
	return 0;
}
CIV3_ADAPTER(text_list_free_item, civ3::engine::text_list_free_item);
