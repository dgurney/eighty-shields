// Text-list items own their copied text only when the list has no arena.
#include "civ3/engine/text.h"
#include "civ3/ui/name_list.h"
#include "civ3/engine/arena.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/snippets.h"
#include "civ3/guest/override.h"
#include "civ3/raw.h"
#include "civ3/text.h"

#include <cstring>

uint32_t civ3::engine::text_list_fill_item(const civ3::NameList list, const civ3::PictureItem item) {
	item.picture() = list.name().get().as<civ3::Sprite>();
	const civ3::gaddr<const char> source = list.unknown_20().get().pointer<const char>();
	if (!source) item.text() = nullptr;
	else {
		const uint32_t length = static_cast<uint32_t>(std::strlen(civ3::chars(source))) + 1;
		const civ3::Arena arena = *list.arena();
		const civ3::gaddr<void> buffer = arena ? arena_alloc(arena, static_cast<int32_t>(length)) :
			civ3::crt::malloc(length);
		item.text() = buffer.as<char>();
		if (!buffer) return 4;
		std::memcpy(civ3::raw_bytes(buffer), civ3::chars(source), length);
	}
	item.kind() = list.tag().get();
	return 0;
}
uint32_t civ3::engine::text_list_free_item(civ3::NameList list, civ3::PictureItem item) {
	if (!list.arena()) {
		const civ3::gaddr<char> text = item.text();
		if (text) civ3::crt::free(text);
	}
	return 0;
}
