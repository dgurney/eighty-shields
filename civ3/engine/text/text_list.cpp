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

uint32_t civ3::PictureList::fill_item(PictureItem* item) {
	PictureList* list = this;
	item->picture = list->picture;
	const char* const source = list->text;
	if (!source) item->text = nullptr;
	else {
		const uint32_t length = static_cast<uint32_t>(std::strlen(source)) + 1;
		civ3::Arena* arena = list->arena;
		void* const buffer = arena ? engine::arena_alloc(arena, static_cast<int32_t>(length)) :
			civ3::crt::malloc(length);
		item->text = static_cast<char*>(buffer);
		if (!buffer) return 4;
		std::memcpy(civ3::raw_bytes(buffer), source, length);
	}
	item->kind = list->kind;
	return 0;
}
void civ3::PictureList::free_item(PictureItem* item) {
	PictureList* list = this;
	if (!list->arena) {
		char* const text = item->text;
		if (text) civ3::crt::free(text);
	}
}
