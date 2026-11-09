// The Civilopedia's entries of the resources (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/ui/civilopedia_records.h"

#include <charconv>

#include "civ3/game/biq/building.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"

CIV3_RECOMPILED(map_resource_sprite);

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

void temp_append(rc::Cpu& c, const char* s) { std::memcpy(ptr(c, temp + std::strlen(ptr(c, temp))), s, std::strlen(s) + 1); }
void temp_append_at(rc::Cpu& c, uint32_t s) { copy_str(c, temp + static_cast<uint32_t>(std::strlen(ptr(c, temp))), s); }

// The section's label that heads the entries of a kind in the list of what
// a resource allows, for the kinds that have one.
uint32_t allowed_heading(int32_t kind) {
	switch (kind) {
	case Civilopedia::improvement: return labels::city_improvements;
	case Civilopedia::worker_job: return labels::worker_actions;
	case Civilopedia::unit_type: return labels::units_section;
	case Civilopedia::great_wonder: return labels::great_wonders;
	case Civilopedia::small_wonder: return labels::small_wonders;
	default: return 0;
	}
}

// The map's sprite of the resource, which stands for a picture it has no
// file of.
Sprite map_sprite(rc::Cpu& c, CivilopediaEntry self) {
	return {c, call_method(c, civ3_map_resource_sprite, globals::map_grid_object, {u32(resource(c, self.record()).icon()), 0})};
}

} // namespace

CivilopediaEntry civilopedia_good_construct(rc::Cpu& c, CivilopediaEntry self, int32_t record) {
	self.vtable() = globals::civilopedia_good_vtable;
	self.allows() = nullptr;
	self.allows_count() = 0;
	self.kind() = resource_kind(c, 0, resource(c, record));
	const biq::Resource r = resource(c, record);
	self.description_count() = -1;
	self.text_count() = -1;
	self.record_at() = r.addr;
	self.record() = record;
	self.text() = 0;
	self.description() = 0;
	copy_str(c, self.name().addr, r.name().addr);
	rc::wr8(c.mem, self.name().addr + 0x3f, 0);
	copy_str(c, self.key().addr, biq::Resource(c, self.record_at()).civilopedia_entry().addr);
	rc::wr8(c.mem, self.key().addr + 0x3f, 0);
	return self;
}

uint32_t civilopedia_good_delete(rc::Cpu& c, CivilopediaEntry self, int32_t flags) {
	return delete_entry<civilopedia_good_destruct>(c, self, flags);
}

void civilopedia_good_destruct(rc::Cpu& c, CivilopediaEntry self) { destruct(c, self, globals::civilopedia_good_vtable); }

void civilopedia_good_draw_page(rc::Cpu& c, CivilopediaEntry self) {
	// The text reader and the description's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x298;
	const uint32_t reader = c.esp - reader_at, key = c.esp - 0x278;
	const Page page(c, depth);
	const biq::Resource r = resource(c, self.record());
	self.record_at() = r.addr;
	page.head(self, 0x800082e3, 0x80004163);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		page.paragraphs(self.description(), self.description_count());
		return;
	}
	const uint32_t heading = page.font(Civilopedia::heading_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x1b8);
	const int32_t tech_y = page.font_height(Civilopedia::heading_font) + 0x1c9;
	page.text(page.label(labels::advances), 0x35, tech_y);
	const int32_t tech = r.required_tech();
	if (tech != -1 && page.link(Civilopedia::tech, tech) != -1) {
		page.draw_link(page.link(Civilopedia::tech, tech), 0xf2, tech_y);
		page.add_link(page.link(Civilopedia::tech, tech), 0xf2, tech_y);
	}
	page.blue_links();
	page.text_in(heading, page.label(labels::tile_bonus), 0x33, 0x160);
	// The tile's bonus of each yield, right of its icon; a bonus but 1 a
	// little further left.
	const auto bonus = [&](Field<int32_t> amount, Sprite icon, int32_t x) {
		rc::wr8(c.mem, temp, 0);
		call_at(c, depth, civ3_format_text, {temp, globals::str_plus_number, u32(amount)});
		page.draw_sprite(icon, x, page.font_height(Civilopedia::text_font) / 2 - icon.height() / 2 + 0x179);
		method_at(c, depth, civ3_surface_draw_text_right, page.surface,
		          {temp, u32(x - (amount != 1 ? 3 : 1)), 0x179, page.length(temp)});
	};
	bonus(r.food(), food_icon(c), 0xc9);
	bonus(r.shields(), shield_icon(c), 0xfb);
	bonus(r.commerce(), commerce_icon(c), 0x12d);
	page.paragraphs(self.text(), self.text_count());
	page.text_in(heading, page.label(labels::allows_heading), 0x33, 0x229);
	if (self.allows_count() == 0) {
		page.cover(3);
		return;
	}
	// What it allows, a paragraph per kind: "{<kind>:} " and a link per
	// entry. The buildings that are parts of the spaceship are one link to
	// the spaceship's concept, where the first of them stands.
	int32_t y = page.font_height(Civilopedia::heading_font) + 0x237, group = -1;
	bool spaceship = false;
	CivilopediaAllowed allowed = *self.allows();
	for (int32_t i = 0; i < self.allows_count(); ++i) {
		const CivilopediaEntry e = page.pedia.entry(allowed.entry());
		if (e.kind() != group) {
			rc::wr8(c.mem, temp, 0);
			temp_append(c, "{");
			if (const uint32_t offset = allowed_heading(e.kind())) temp_append_at(c, page.label(offset));
			temp_append(c, ":} ");
			group = e.kind();
		}
		const bool last = i >= self.allows_count() - 1;
		const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
		if (e.kind() == Civilopedia::improvement && buildings[u32(e.record())].spaceship_part() != -1) {
			if (!spaceship) {
				temp_append(c, "$LINK<");
				temp_append_at(c, page.label(labels::spaceship_components));
				temp_append(c, "=");
				temp_append(c, "GCON_Spaceship");
				temp_append(c, ">");
				if (!last) temp_append(c, ", ");
				spaceship = true;
			}
		} else {
			temp_append(c, "$LINK<");
			temp_append_at(c, e.name().addr);
			temp_append(c, "=");
			// _itoa in decimal.
			char place[12];
			*std::to_chars(place, place + 11, allowed.entry().get()).ptr = 0;
			temp_append(c, place);
			temp_append(c, ">");
			if (!last) temp_append(c, ", ");
		}
		allowed = *allowed.next();
		if (allowed && group != page.pedia.entry(allowed.entry()).kind()) y = page.wrapped(temp, 0x36, y, 0x1a3);
	}
	page.wrapped(temp, 0x36, y, 0x1a3);
}

void civilopedia_good_link_requirements(rc::Cpu& c, CivilopediaEntry self) {
	allow_by(c, self, Civilopedia::tech, biq::Resource(c, self.record_at()).required_tech());
}

void civilopedia_good_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	if (self.large_icon().get().empty()) draw_scaled(c, map_sprite(c, self), form_surface(), x - 7, y - 7, 0x80);
	else draw_file(c, self.large_icon().addr, form_surface(), x + 1, y + 1);
}

void civilopedia_good_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window) {
	small_ground(c, window, x, y, 0x8000fde7, 0x80007ee7);
	if (self.small_icon().get().empty()) draw_scaled(c, map_sprite(c, self), window_surface(window), x + 2, y + 2, 0x20);
	else draw_file(c, self.small_icon().addr, window_surface(window), x + 2, y + 2);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_good_construct, civ3::ui::civilopedia_good_construct);
CIV3_ADAPTER(civilopedia_good_delete, civ3::ui::civilopedia_good_delete);
CIV3_ADAPTER(civilopedia_good_destruct, civ3::ui::civilopedia_good_destruct);
CIV3_ADAPTER(civilopedia_good_draw_page, civ3::ui::civilopedia_good_draw_page);
CIV3_ADAPTER(civilopedia_good_link_requirements, civ3::ui::civilopedia_good_link_requirements);
CIV3_ADAPTER(civilopedia_good_draw_large_icon, civ3::ui::civilopedia_good_draw_large_icon);
CIV3_ADAPTER(civilopedia_good_draw_small_icon, civ3::ui::civilopedia_good_draw_small_icon);
