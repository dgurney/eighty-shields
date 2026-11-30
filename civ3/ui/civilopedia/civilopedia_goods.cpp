// The Civilopedia's entries of the resources (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/guest/global.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/crt/format.h"
#include "civ3/ui/civilopedia_records.h"

#include <charconv>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

void temp_append(const char* s) { civ3::temp_str().append(s); }
void temp_append_at(char* s) { civ3::temp_str().append(cstr::view(s)); }

// The section's label that heads the entries of a kind in the list of what
// a resource allows, for the kinds that have one.
uint32_t allowed_heading(int32_t kind) {
	switch (kind) {
	case CivilopediaEntry::improvement: return labels::city_improvements;
	case CivilopediaEntry::worker_job: return labels::worker_actions;
	case CivilopediaEntry::unit: return labels::units_section;
	case CivilopediaEntry::great_wonder: return labels::great_wonders;
	case CivilopediaEntry::small_wonder: return labels::small_wonders;
	default: return 0;
	}
}

// The map's sprite of the resource, which stands for a picture it has no
// file of.
Sprite* map_sprite(CivilopediaEntry* self) {
	return the_map_renderer().resource_sprite(resource(self->record)->icon, false);
}

} // namespace

CivilopediaEntry* civilopedia_good_construct(CivilopediaEntry* self, int32_t record) {
	new (self) CivilopediaGood;
	self->allowed = nullptr;
	self->allowed_count = 0;
	self->kind = resource_kind(resource(record));
	biq::Resource* r = resource(record);
	self->more_count = -1;
	self->line_count = -1;
	record_at(self) = r;
	self->record = record;
	self->lines = 0;
	self->more_lines = 0;
	self->name.assign(r->name.view());
	self->name[0x3f] = 0;
	self->key.assign(static_cast<biq::Resource*>(record_at(self))->civilopedia_entry.view());
	self->key[0x3f] = 0;
	return self;
}

} // namespace civ3::ui

civ3::CivilopediaEntry* civ3::CivilopediaGood::delete_entry(uint32_t flags) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	return ui::civilopedia_page::delete_entry<ui::civilopedia_good_destruct>(self, flags);
}

namespace civ3::ui {

void civilopedia_good_destruct(CivilopediaEntry* self) { destruct(self); }

} // namespace civ3::ui

void civ3::CivilopediaGood::draw_page() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	civ3::FixedString<0x104> key_buffer{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x298;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	char* const key = key_buffer.ptr();
	ui::civilopedia_page::Page page(depth);
	biq::Resource* r = ui::civilopedia_page::resource(self->record);
	ui::civilopedia_page::record_at(self) = r;
	page.head(self, 0x80004163);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (ui::civilopedia_page::Page::describes(self)) {
		page.paragraphs(self->more_lines, self->more_count);
		return;
	}
	DrawingFont* heading = page.font(ui::civilopedia_page::heading_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x1b8);
	const int32_t tech_y = page.baseline(ui::civilopedia_page::heading_font) + 0x1c9;
	page.text(page.label(labels::advances), 0x35, tech_y);
	const int32_t tech = r->required_tech;
	if (tech != -1 && page.pedia->link(CivilopediaEntry::tech, tech) != -1) {
		page.draw_link(page.pedia->link(CivilopediaEntry::tech, tech), 0xf2, tech_y);
		page.add_link(page.pedia->link(CivilopediaEntry::tech, tech), 0xf2, tech_y);
	}
	page.blue_links();
	page.text_in(heading, page.label(labels::tile_bonus), 0x33, 0x160);
	// The tile's bonus of each yield, right of its icon; a bonus but 1 a
	// little further left.
	const auto bonus = [&](int32_t amount, Sprite* icon, int32_t x) {
		civ3::temp_str()[0] = 0;
		civ3::crt::format(civ3::temp_str().ptr(), ::civ3::source_literals::str_plus_number.ptr(), static_cast<int32_t>(static_cast<uint32_t>(amount)));
		page.draw_sprite(icon, x, page.baseline(ui::civilopedia_page::text_font) / 2 - icon->height / 2 + 0x179);
		civ3::engine::surface_draw_text_right(page.surface, civ3::temp_str().ptr(), static_cast<uint32_t>(x - (amount != 1 ? 3 : 1)), 0x179, static_cast<int32_t>(page.length(civ3::temp_str().ptr())));
	};
	bonus(r->food, ui::civilopedia_page::food_icon(), 0xc9);
	bonus(r->shields, ui::civilopedia_page::shield_icon(), 0xfb);
	bonus(r->commerce, ui::civilopedia_page::commerce_icon(), 0x12d);
	page.paragraphs(self->lines, self->line_count);
	page.text_in(heading, page.label(labels::allows_heading), 0x33, 0x229);
	if (self->allowed_count == 0) {
		page.cover(3);
		return;
	}
	// What it allows, a paragraph per kind: "{<kind>:} " and a link per
	// entry. The buildings that are parts of the spaceship are one link to
	// the spaceship's concept, where the first of them stands.
	int32_t y = page.baseline(ui::civilopedia_page::heading_font) + 0x237, group = -1;
	bool spaceship = false;
	CivilopediaAllowed* allowed = self->allowed;
	for (int32_t i = 0; i < self->allowed_count; ++i) {
		CivilopediaEntry* e = page.pedia->entry(allowed->entry);
		if (e->kind != group) {
			civ3::temp_str()[0] = 0;
			ui::temp_append("{");
			if (const uint32_t offset = ui::allowed_heading(e->kind)) ui::temp_append_at(page.label(offset));
			ui::temp_append(":} ");
			group = e->kind;
		}
		const bool last = i >= self->allowed_count - 1;
		civ3::biq::Building* buildings = civ3::the_scenario().buildings;
		if (e->kind == CivilopediaEntry::improvement && (buildings + e->record)->spaceship_part != -1) {
			if (!spaceship) {
				ui::temp_append("$LINK<");
				ui::temp_append_at(page.label(labels::spaceship_components));
				ui::temp_append("=");
				ui::temp_append("GCON_Spaceship");
				ui::temp_append(">");
				if (!last) ui::temp_append(", ");
				spaceship = true;
			}
		} else {
			ui::temp_append("$LINK<");
			ui::temp_append_at(e->name.ptr());
			ui::temp_append("=");
			// _itoa in decimal.
			char place[12];
			*std::to_chars(place, place + 11, allowed->entry).ptr = 0;
			ui::temp_append(place);
			ui::temp_append(">");
			if (!last) ui::temp_append(", ");
		}
		allowed = allowed->next;
		if (allowed && group != page.pedia->entry(allowed->entry)->kind) y = page.wrapped(civ3::temp_str().ptr(), 0x36, y, 0x1a3);
	}
	page.wrapped(civ3::temp_str().ptr(), 0x36, y, 0x1a3);
}

void civ3::CivilopediaGood::link_entry() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	ui::civilopedia_page::allow_by(self, CivilopediaEntry::tech, static_cast<biq::Resource*>(ui::civilopedia_page::record_at(self))->required_tech);
}

void civ3::CivilopediaGood::draw_picture(int32_t x, int32_t y) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	if (self->large_picture.empty()) ui::civilopedia_page::draw_scaled(ui::map_sprite(self), ui::civilopedia_page::form_surface(), x - 7, y - 7, 0x80);
	else ui::civilopedia_page::draw_file(self->large_picture.ptr(), ui::civilopedia_page::form_surface(), x + 1, y + 1);
}

void civ3::CivilopediaGood::draw_icon(int32_t x, int32_t y, Form* window) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	ui::civilopedia_page::small_ground(window, x, y, 0x80007ee7);
	if (self->small_picture.empty()) ui::civilopedia_page::draw_scaled(ui::map_sprite(self), ui::civilopedia_page::window_surface(window), x + 2, y + 2, 0x20);
	else ui::civilopedia_page::draw_file(self->small_picture.ptr(), ui::civilopedia_page::window_surface(window), x + 2, y + 2);
}

namespace civ3::ui {

int32_t resource_pedia_section(int32_t good) {
	biq::Resource* r = &civ3::the_scenario().resources[static_cast<uint32_t>(good)];
	if (r->is_luxury()) return 2;
	return r->is_strategic() ? 3 : 1;
}

} // namespace civ3::ui

