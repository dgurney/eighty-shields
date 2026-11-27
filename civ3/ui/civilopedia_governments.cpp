// The Civilopedia's entries of the governments (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/guest/frame.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/government.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"


namespace civ3::ui {

namespace {

using namespace civilopedia_page;

biq::Government government(const rc::Cpu& c, CivilopediaEntry self) {
	return civ3::the_scenario(c).governments()[u32(self.record())];
}

} // namespace

CivilopediaEntry civilopedia_government_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	return delete_entry<civilopedia_government_destruct>(c, self, flags);
}

void civilopedia_government_destruct(rc::Cpu& c, CivilopediaEntry self) {
	destruct(c, self, CIV3_VTABLE(civilopedia_government_vtable));
}

void civilopedia_government_page(rc::Cpu& c, CivilopediaEntry self) {
	uint8_t key_storage[0x104]{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x280;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(c, depth);
	const biq::Government g = government(c, self);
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

void civilopedia_government_link(rc::Cpu& c, CivilopediaEntry self) {
	allow_by(c, self, CivilopediaEntry::tech, government(c, self).required_tech());
}

void civilopedia_government_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	// The surface and sprite of the entry's own file, and below them those
	// of the picture that stands for it, where the original's frame has
	// them; the calls go below them.
	constexpr uint32_t depth = 0x5d8;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<Sprite> sprite_storage{};
	const Sprite sprite = civ3::local_view<Sprite>(sprite_storage);
	civ3::storage_t<Surface> other_surface_storage{};
	const Surface other_surface = civ3::local_view<Surface>(other_surface_storage);
	civ3::storage_t<Sprite> other_sprite_storage{};
	const Sprite other_sprite = civ3::local_view<Sprite>(other_sprite_storage);
	const auto draw = [&](Sprite picture) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, picture,
			form_surface(c), u32(x + 1), u32(y + 1), civ3::Palette(c, 0));
	};
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, sprite.as<civ3::Sprite>());
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface, 0x80, 0x80, 0, 1, 0, 0);
	if (!self.large_picture().get().empty()) {
		cut_whole(c, depth, surface, sprite, self.large_picture().ptr());
		draw(sprite);
	} else if (const int32_t tech = government(c, self).required_tech(); tech != -1) {
		// Its tech's picture.
		civ3::direct_at<civ3::engine::sprite_construct>(c, depth, other_sprite.as<civ3::Sprite>());
		civ3::direct_at<civ3::ui::tech_picture>(c, depth, the_tech_tree(c), tech, other_sprite.as<civ3::Sprite>());
		draw(other_sprite);
		civ3::direct_at<civ3::engine::sprite_release>(c, depth, other_sprite.as<civ3::Sprite>());
		end_sprite(c, depth, other_sprite);
	} else {
		// The concepts'.
		civ3::direct_at<civ3::engine::surface_construct>(c, depth, other_surface);
		civ3::direct_at<civ3::engine::sprite_construct>(c, depth, other_sprite.as<civ3::Sprite>());
		civ3::direct_at<civ3::engine::surface_init>(c, depth, other_surface, 0x80, 0x80, 0, 1, 0,
			0);
		cut_whole(c, depth, other_surface, other_sprite, ::civ3::source_literals::str_concepts_large.ptr());
		draw(other_sprite);
		civ3::direct_at<civ3::engine::surface_release>(c, depth, other_surface);
		civ3::direct_at<civ3::engine::sprite_release>(c, depth, other_sprite.as<civ3::Sprite>());
		end_sprite(c, depth, other_sprite);
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, other_surface);
	}
	end_sprite(c, depth, sprite);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void civilopedia_government_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, Form window) {
	// The surface and sprite of a file's picture, where the original's
	// frame has them; the calls go below them.
	constexpr uint32_t depth = icon_depth;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<Sprite> sprite_storage{};
	const Sprite sprite = civ3::local_view<Sprite>(sprite_storage);
	const auto draw = [&](Sprite picture) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, picture,
			window_surface(window), u32(x + 2), u32(y + 2), civ3::Palette(c, 0));
	};
	small_ground(c, window, x, y, 0x80005dd7);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, sprite.as<civ3::Sprite>());
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface, 0x80, 0x80, 0, 1, 0, 0);
	if (!self.small_picture().get().empty()) {
		cut_whole(c, depth, surface, sprite, self.small_picture().ptr());
		draw(sprite);
	} else if (const int32_t tech = government(c, self).required_tech(); tech != -1) {
		// Its tech's small picture, which the game holds.
		draw(tech_icons(c)[u32(tech)]);
	} else {
		cut_whole(c, depth, surface, sprite, ::civ3::source_literals::str_concepts_small.ptr());
		draw(sprite);
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
		civ3::direct_at<civ3::engine::sprite_release>(c, depth, sprite.as<civ3::Sprite>());
	}
	end_sprite(c, depth, sprite);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_government_delete, civ3::ui::civilopedia_government_delete);
CIV3_ADAPTER(civilopedia_government_destruct, civ3::ui::civilopedia_government_destruct);
CIV3_ADAPTER(civilopedia_government_page, civ3::ui::civilopedia_government_page);
CIV3_ADAPTER(civilopedia_government_link, civ3::ui::civilopedia_government_link);
CIV3_ADAPTER(civilopedia_government_picture, civ3::ui::civilopedia_government_picture);
CIV3_ADAPTER(civilopedia_government_icon, civ3::ui::civilopedia_government_icon);
