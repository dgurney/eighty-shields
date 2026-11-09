// The Civilopedia's entries of the governments (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/government.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"

CIV3_RECOMPILED(tech_picture);

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

biq::Government government(const rc::Cpu& c, CivilopediaEntry self) {
	return Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(self.record())];
}

} // namespace

uint32_t civilopedia_government_delete(rc::Cpu& c, CivilopediaEntry self, int32_t flags) {
	return delete_entry<civilopedia_government_destruct>(c, self, flags);
}

void civilopedia_government_destruct(rc::Cpu& c, CivilopediaEntry self) {
	destruct(c, self, globals::civilopedia_government_vtable);
}

void civilopedia_government_draw_page(rc::Cpu& c, CivilopediaEntry self) {
	// The text reader and the description's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x280;
	const uint32_t reader = c.esp - reader_at, key = c.esp - 0x268;
	const Page page(c, depth);
	const biq::Government g = government(c, self);
	self.record_at() = g.addr;
	page.head(self, 0x800059cb, 0x80002ceb);
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		page.plain_blue_links();
		page.paragraphs(self.description(), self.description_count());
		return;
	}
	const uint32_t heading = page.font(Civilopedia::heading_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x1ed);
	const int32_t tech_y = page.font_height(Civilopedia::heading_font) + 0x1fe;
	page.text(page.label(labels::advances), 0x35, tech_y);
	bool no_tech = true, allows_nothing = true;
	if (g.required_tech() != -1 && page.link(Civilopedia::tech, g.required_tech()) != -1) {
		no_tech = false;
		page.draw_link(page.link(Civilopedia::tech, g.required_tech()), 0xf2, tech_y);
		page.add_link(page.link(Civilopedia::tech, g.required_tech()), 0xf2, tech_y);
	}
	page.plain_blue_links();
	// Its paragraphs that start with '^' keep it here, unlike the other
	// pages'.
	page.paragraphs(self.text(), self.text_count(), true);
	page.text_in(heading, page.label(labels::allows_heading), 0x33, 0x25f);
	// What it allows, in a row: one in the middle, more spread from end to
	// end.
	if (const int32_t count = self.allows_count()) {
		allows_nothing = false;
		CivilopediaAllowed allowed = *self.allows();
		const int32_t y = page.font_height(Civilopedia::heading_font) + 0x263;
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

void civilopedia_government_link_requirements(rc::Cpu& c, CivilopediaEntry self) {
	allow_by(c, self, Civilopedia::tech, government(c, self).required_tech());
}

void civilopedia_government_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	// The surface and sprite of the entry's own file, and below them those
	// of the picture that stands for it, where the original's frame has
	// them; the calls go below them.
	constexpr uint32_t depth = 0x5d8;
	const uint32_t surface = c.esp - icon_surface_at, sprite = c.esp - 0x5a8;
	const uint32_t other_surface = c.esp - 0x57c, other_sprite = c.esp - 0x5d4;
	const auto draw = [&](uint32_t picture) {
		method_at(c, depth, civ3_sprite_draw, picture, {form_surface(), u32(x + 1), u32(y + 1), 0});
	};
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_sprite_construct, sprite);
	method_at(c, depth, civ3_surface_init, surface, {0x80, 0x80, 0, 1, 0, 0});
	if (!self.large_icon().get().empty()) {
		cut_whole(c, depth, surface, sprite, self.large_icon().addr);
		draw(sprite);
	} else if (const int32_t tech = government(c, self).required_tech(); tech != -1) {
		// Its tech's picture.
		method_at(c, depth, civ3_sprite_construct, other_sprite);
		method_at(c, depth, civ3_tech_picture, globals::tech_pictures, {u32(tech), other_sprite});
		draw(other_sprite);
		method_at(c, depth, civ3_sprite_release, other_sprite);
		end_sprite(c, depth, other_sprite);
	} else {
		// The concepts'.
		method_at(c, depth, civ3_surface_construct, other_surface);
		method_at(c, depth, civ3_sprite_construct, other_sprite);
		method_at(c, depth, civ3_surface_init, other_surface, {0x80, 0x80, 0, 1, 0, 0});
		cut_whole(c, depth, other_surface, other_sprite, globals::str_concepts_large);
		draw(other_sprite);
		method_at(c, depth, civ3_surface_release, other_surface);
		method_at(c, depth, civ3_sprite_release, other_sprite);
		end_sprite(c, depth, other_sprite);
		method_at(c, depth, civ3_surface_destruct, other_surface);
	}
	end_sprite(c, depth, sprite);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void civilopedia_government_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window) {
	// The surface and sprite of a file's picture, where the original's
	// frame has them; the calls go below them.
	constexpr uint32_t depth = icon_depth;
	const uint32_t surface = c.esp - icon_surface_at, sprite = c.esp - icon_sprite_at;
	const auto draw = [&](uint32_t picture) {
		method_at(c, depth, civ3_sprite_draw, picture, {window_surface(window), u32(x + 2), u32(y + 2), 0});
	};
	small_ground(c, window, x, y, 0x8000bb97, 0x80005dd7);
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_sprite_construct, sprite);
	method_at(c, depth, civ3_surface_init, surface, {0x80, 0x80, 0, 1, 0, 0});
	if (!self.small_icon().get().empty()) {
		cut_whole(c, depth, surface, sprite, self.small_icon().addr);
		draw(sprite);
	} else if (const int32_t tech = government(c, self).required_tech(); tech != -1) {
		// Its tech's small picture, which the game holds.
		draw(rc::rd32(c.mem, globals::government_pictures) + Sprite::size * u32(tech));
	} else {
		cut_whole(c, depth, surface, sprite, globals::str_concepts_small);
		draw(sprite);
		method_at(c, depth, civ3_surface_release, surface);
		method_at(c, depth, civ3_sprite_release, sprite);
	}
	end_sprite(c, depth, sprite);
	method_at(c, depth, civ3_surface_destruct, surface);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_government_delete, civ3::ui::civilopedia_government_delete);
CIV3_ADAPTER(civilopedia_government_destruct, civ3::ui::civilopedia_government_destruct);
CIV3_ADAPTER(civilopedia_government_draw_page, civ3::ui::civilopedia_government_draw_page);
CIV3_ADAPTER(civilopedia_government_link_requirements, civ3::ui::civilopedia_government_link_requirements);
CIV3_ADAPTER(civilopedia_government_draw_large_icon, civ3::ui::civilopedia_government_draw_large_icon);
CIV3_ADAPTER(civilopedia_government_draw_small_icon, civ3::ui::civilopedia_government_draw_small_icon);
