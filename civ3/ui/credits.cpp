// The credits' screen (civ3/include/civ3/ui/credits.h): its loaded parts
// let go of.

#include "civ3/override.h"
#include "civ3/ui/credits.h"

CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(credits_entry_destruct);

namespace civ3::ui {

namespace {

constexpr uint32_t entry_next = 0xac, entry_sprite = 0x80;
constexpr int32_t first_top = 0x54;

} // namespace

void credits_free(rc::Cpu& c, Credits self) {
	constexpr uint32_t depth = 0x10;
	for (uint32_t k = 0; k < 0x200; ++k) {
		const uint32_t at = self.stack().addr + 4 * k;
		if (const uint32_t block = rc::rd32(c.mem, at)) {
			call_at(c, depth, civ3_free, {block});
			rc::wr32(c.mem, at, 0);
		}
	}
	for (const uint32_t k : {0u, 2u, 1u, 3u}) {
		if (const uint32_t sprite = self.sprites()[k]) {
			virtual_at(c, depth, sprite, 0, {1});
			self.sprites()[k] = 0;
		}
	}
	while (const uint32_t entry = self.entries()) {
		self.entries() = rc::rd32(c.mem, entry + entry_next);
		method_at(c, depth, civ3_credits_entry_destruct, entry);
		call_at(c, depth, civ3_operator_delete, {entry});
	}
	self.count() = 0;
	self.top() = first_top;
}

void credits_entry_destruct(rc::Cpu& c, uint32_t entry) {
	const uint32_t sprite = entry + entry_sprite;
	rc::wr32(c.mem, sprite, globals::sprite_vtable);
	method_at(c, 0, civ3_sprite_release, sprite);
}

} // namespace civ3::ui

CIV3_ADAPTER(credits_free, civ3::ui::credits_free);
CIV3_ADAPTER(credits_entry_destruct, civ3::ui::credits_entry_destruct);
