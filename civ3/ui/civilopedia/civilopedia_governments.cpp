// The Civilopedia's entries of the governments (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/guest/global.h"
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

biq::Government* government(CivilopediaEntry* self) {
	return &civ3::the_scenario().governments[self->record];
}

} // namespace

} // namespace civ3::ui

civ3::CivilopediaEntry* civ3::CivilopediaGovernment::delete_entry(uint32_t flags) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	return ui::civilopedia_page::delete_entry<ui::civilopedia_government_destruct>(self, flags);
}

namespace civ3::ui {

void civilopedia_government_destruct(CivilopediaEntry* self) {
	destruct(self);
}

} // namespace civ3::ui

void civ3::CivilopediaGovernment::draw_page() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	uint8_t key_storage[0x104]{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x280;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	char* const key = reinterpret_cast<char*>(key_storage);
	ui::civilopedia_page::Page page(depth);
	biq::Government* g = ui::government(self);
	ui::civilopedia_page::record_at(self) = g;
	page.head(self, 0x80002ceb);
	page.read_texts(self, reader, key);
	if (ui::civilopedia_page::Page::describes(self)) {
		page.plain_blue_links();
		page.paragraphs(self->more_lines, self->more_count);
		return;
	}
	DrawingFont* heading = page.font(ui::civilopedia_page::heading_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x1ed);
	const int32_t tech_y = page.baseline(ui::civilopedia_page::heading_font) + 0x1fe;
	page.text(page.label(labels::advances), 0x35, tech_y);
	bool no_tech = true, allows_nothing = true;
	if (g->required_tech != -1 && page.pedia->link(CivilopediaEntry::tech, g->required_tech) != -1) {
		no_tech = false;
		page.draw_link(page.pedia->link(CivilopediaEntry::tech, g->required_tech), 0xf2, tech_y);
		page.add_link(page.pedia->link(CivilopediaEntry::tech, g->required_tech), 0xf2, tech_y);
	}
	page.plain_blue_links();
	// Its paragraphs that start with '^' keep it here, unlike the other
	// pages'.
	page.paragraphs(self->lines, self->line_count, true);
	page.text_in(heading, page.label(labels::allows_heading), 0x33, 0x25f);
	// What it allows, in a row: one in the middle, more spread from end to
	// end.
	if (const int32_t count = self->allowed_count) {
		allows_nothing = false;
		CivilopediaAllowed* allowed = self->allowed;
		const int32_t y = page.baseline(ui::civilopedia_page::heading_font) + 0x263;
		if (count == 1) {
			page.draw_link(allowed->entry, 0xf2, y);
			page.add_link(allowed->entry, 0xf2, y);
		} else {
			for (int32_t i = 0; i < count; ++i) {
				const int32_t x = 0x17f / (count - 1) * i + 0x21;
				page.draw_link(allowed->entry, x, y);
				page.add_link(allowed->entry, x, y);
				allowed = allowed->next;
			}
		}
	}
	if (no_tech) page.cover(7);
	if (allows_nothing) page.cover(5);
}

void civ3::CivilopediaGovernment::link_entry() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	ui::civilopedia_page::allow_by(self, CivilopediaEntry::tech, ui::government(self)->required_tech);
}

void civ3::CivilopediaGovernment::draw_picture(int32_t x, int32_t y) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	// The surface and sprite of the entry's own file, and below them those
	// of the picture that stands for it, where the original's frame has
	// them; the calls go below them.
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	Sprite sprite_storage{};
	Sprite* sprite = &sprite_storage;
	Surface other_surface_storage{};
	Surface* other_surface = &other_surface_storage;
	Sprite other_sprite_storage{};
	Sprite* other_sprite = &other_sprite_storage;
	const auto draw = [&](Sprite* picture) {
		civ3::engine::sprite_draw(picture, ui::civilopedia_page::form_surface(), static_cast<uint32_t>(x + 1), static_cast<uint32_t>(y + 1), nullptr);
	};
	civ3::engine::surface_construct(surface);
	civ3::engine::sprite_construct(static_cast<civ3::Sprite*>(sprite));
	civ3::engine::surface_init(surface, 0x80, 0x80, 0, 1, 0, 0);
	if (!self->large_picture.empty()) {
		ui::civilopedia_page::cut_whole(surface, sprite, self->large_picture.ptr());
		draw(sprite);
	} else if (const int32_t tech = ui::government(self)->required_tech; tech != -1) {
		// Its tech's picture.
		civ3::engine::sprite_construct(static_cast<civ3::Sprite*>(other_sprite));
		civ3::ui::tech_picture(the_tech_tree().form(), tech, static_cast<civ3::Sprite*>(other_sprite));
		draw(other_sprite);
		civ3::engine::sprite_release(static_cast<civ3::Sprite*>(other_sprite));
		ui::civilopedia_page::end_sprite(other_sprite);
	} else {
		// The concepts'.
		civ3::engine::surface_construct(other_surface);
		civ3::engine::sprite_construct(static_cast<civ3::Sprite*>(other_sprite));
		civ3::engine::surface_init(other_surface, 0x80, 0x80, 0, 1, 0, 0);
		ui::civilopedia_page::cut_whole(other_surface, other_sprite, ::civ3::source_literals::str_concepts_large.ptr());
		draw(other_sprite);
		civ3::engine::surface_release(other_surface);
		civ3::engine::sprite_release(static_cast<civ3::Sprite*>(other_sprite));
		ui::civilopedia_page::end_sprite(other_sprite);
		civ3::engine::surface_destruct(other_surface);
	}
	ui::civilopedia_page::end_sprite(sprite);
	civ3::engine::surface_destruct(surface);
}

void civ3::CivilopediaGovernment::draw_icon(int32_t x, int32_t y, Form* window) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	// The surface and sprite of a file's picture, where the original's
	// frame has them; the calls go below them.
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	Sprite sprite_storage{};
	Sprite* sprite = &sprite_storage;
	const auto draw = [&](Sprite* picture) {
		civ3::engine::sprite_draw(picture, ui::civilopedia_page::window_surface(window), static_cast<uint32_t>(x + 2), static_cast<uint32_t>(y + 2), nullptr);
	};
	ui::civilopedia_page::small_ground(window, x, y, 0x80005dd7);
	civ3::engine::surface_construct(surface);
	civ3::engine::sprite_construct(static_cast<civ3::Sprite*>(sprite));
	civ3::engine::surface_init(surface, 0x80, 0x80, 0, 1, 0, 0);
	if (!self->small_picture.empty()) {
		ui::civilopedia_page::cut_whole(surface, sprite, self->small_picture.ptr());
		draw(sprite);
	} else if (const int32_t tech = ui::government(self)->required_tech; tech != -1) {
		// Its tech's small picture, which the game holds.
		draw(&tech_icons()[tech]);
	} else {
		ui::civilopedia_page::cut_whole(surface, sprite, ::civ3::source_literals::str_concepts_small.ptr());
		draw(sprite);
		civ3::engine::surface_release(surface);
		civ3::engine::sprite_release(static_cast<civ3::Sprite*>(sprite));
	}
	ui::civilopedia_page::end_sprite(sprite);
	civ3::engine::surface_destruct(surface);
}

