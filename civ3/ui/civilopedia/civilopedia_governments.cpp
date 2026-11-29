// The Civilopedia's entries of the governments (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/guest/frame.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/government.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

biq::Government government(CivilopediaEntry self) {
	return civ3::the_scenario().governments()[self.record()];
}

} // namespace

CivilopediaEntry civilopedia_government_delete(CivilopediaEntry self, uint32_t flags) {
	return delete_entry<civilopedia_government_destruct>(self, flags);
}

void civilopedia_government_destruct(CivilopediaEntry self) {
	destruct(self, CIV3_VTABLE(civilopedia_government_vtable));
}

void civilopedia_government_page(CivilopediaEntry self) {
	uint8_t key_storage[0x104]{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x280;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(depth);
	const biq::Government g = government(self);
	record_at(self) = g.ptr();
	page.head(self, 0x80002ceb);
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		page.plain_blue_links();
		page.paragraphs(self.more_lines(), self.more_count());
		return;
	}
	const DrawingFont heading = *page.font(heading_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x1ed);
	const int32_t tech_y = page.baseline(heading_font) + 0x1fe;
	page.text(page.label(labels::advances), 0x35, tech_y);
	bool no_tech = true, allows_nothing = true;
	if (g.required_tech() != -1 && page.pedia.link(CivilopediaEntry::tech, g.required_tech()) != -1) {
		no_tech = false;
		page.draw_link(page.pedia.link(CivilopediaEntry::tech, g.required_tech()), 0xf2, tech_y);
		page.add_link(page.pedia.link(CivilopediaEntry::tech, g.required_tech()), 0xf2, tech_y);
	}
	page.plain_blue_links();
	// Its paragraphs that start with '^' keep it here, unlike the other
	// pages'.
	page.paragraphs(self.lines(), self.line_count(), true);
	page.text_in(heading, page.label(labels::allows_heading), 0x33, 0x25f);
	// What it allows, in a row: one in the middle, more spread from end to
	// end.
	if (const int32_t count = self.allowed_count()) {
		allows_nothing = false;
		CivilopediaAllowed allowed = *self.allowed();
		const int32_t y = page.baseline(heading_font) + 0x263;
		if (count == 1) {
			page.draw_link(allowed.entry(), 0xf2, y);
			page.add_link(allowed.entry(), 0xf2, y);
		} else {
			for (int32_t i = 0; i < count; ++i) {
				const int32_t x = 0x17f / (count - 1) * i + 0x21;
				page.draw_link(allowed.entry(), x, y);
				page.add_link(allowed.entry(), x, y);
				allowed = *allowed.next();
			}
		}
	}
	if (no_tech) page.cover(7);
	if (allows_nothing) page.cover(5);
}

void civilopedia_government_link(CivilopediaEntry self) {
	allow_by(self, CivilopediaEntry::tech, government(self).required_tech());
}

void civilopedia_government_picture(CivilopediaEntry self, int32_t x, int32_t y) {
	// The surface and sprite of the entry's own file, and below them those
	// of the picture that stands for it, where the original's frame has
	// them; the calls go below them.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<Sprite> sprite_storage{};
	const Sprite sprite = civ3::local_view<Sprite>(sprite_storage);
	civ3::storage_t<Surface> other_surface_storage{};
	const Surface other_surface = civ3::local_view<Surface>(other_surface_storage);
	civ3::storage_t<Sprite> other_sprite_storage{};
	const Sprite other_sprite = civ3::local_view<Sprite>(other_sprite_storage);
	const auto draw = [&](Sprite picture) {
		civ3::engine::sprite_draw(picture, form_surface(), static_cast<uint32_t>(x + 1), static_cast<uint32_t>(y + 1), civ3::Palette(0));
	};
	civ3::engine::surface_construct(surface);
	civ3::engine::sprite_construct(sprite.as<civ3::Sprite>());
	civ3::engine::surface_init(surface, 0x80, 0x80, 0, 1, 0, 0);
	if (!self.large_picture().get().empty()) {
		cut_whole(surface, sprite, self.large_picture().ptr());
		draw(sprite);
	} else if (const int32_t tech = government(self).required_tech(); tech != -1) {
		// Its tech's picture.
		civ3::engine::sprite_construct(other_sprite.as<civ3::Sprite>());
		civ3::ui::tech_picture(the_tech_tree().advisor().form(), tech, other_sprite.as<civ3::Sprite>());
		draw(other_sprite);
		civ3::engine::sprite_release(other_sprite.as<civ3::Sprite>());
		end_sprite(other_sprite);
	} else {
		// The concepts'.
		civ3::engine::surface_construct(other_surface);
		civ3::engine::sprite_construct(other_sprite.as<civ3::Sprite>());
		civ3::engine::surface_init(other_surface, 0x80, 0x80, 0, 1, 0, 0);
		cut_whole(other_surface, other_sprite, ::civ3::source_literals::str_concepts_large.ptr());
		draw(other_sprite);
		civ3::engine::surface_release(other_surface);
		civ3::engine::sprite_release(other_sprite.as<civ3::Sprite>());
		end_sprite(other_sprite);
		civ3::engine::surface_destruct(other_surface);
	}
	end_sprite(sprite);
	civ3::engine::surface_destruct(surface);
}

void civilopedia_government_icon(CivilopediaEntry self, int32_t x, int32_t y, Form window) {
	// The surface and sprite of a file's picture, where the original's
	// frame has them; the calls go below them.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<Sprite> sprite_storage{};
	const Sprite sprite = civ3::local_view<Sprite>(sprite_storage);
	const auto draw = [&](Sprite picture) {
		civ3::engine::sprite_draw(picture, window_surface(window), static_cast<uint32_t>(x + 2), static_cast<uint32_t>(y + 2), civ3::Palette(0));
	};
	small_ground(window, x, y, 0x80005dd7);
	civ3::engine::surface_construct(surface);
	civ3::engine::sprite_construct(sprite.as<civ3::Sprite>());
	civ3::engine::surface_init(surface, 0x80, 0x80, 0, 1, 0, 0);
	if (!self.small_picture().get().empty()) {
		cut_whole(surface, sprite, self.small_picture().ptr());
		draw(sprite);
	} else if (const int32_t tech = government(self).required_tech(); tech != -1) {
		// Its tech's small picture, which the game holds.
		draw(tech_icons()[tech]);
	} else {
		cut_whole(surface, sprite, ::civ3::source_literals::str_concepts_small.ptr());
		draw(sprite);
		civ3::engine::surface_release(surface);
		civ3::engine::sprite_release(sprite.as<civ3::Sprite>());
	}
	end_sprite(sprite);
	civ3::engine::surface_destruct(surface);
}

} // namespace civ3::ui

