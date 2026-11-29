// The Civilopedia's entries of the resources (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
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

void temp_append(const char* s) { ::civ3::Bytes(civ3::temp_str().ptr() + civ3::bytes_of(civ3::temp_str()).str().size()).copy(s, std::strlen(s) + 1); }
void temp_append_at(gaddr<char> s) { ::civ3::Bytes(civ3::temp_str().ptr() + static_cast<uint32_t>(civ3::bytes_of(civ3::temp_str()).str().size())).strcpy(::civ3::Bytes(s)); }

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
Sprite map_sprite(CivilopediaEntry self) {
	return map_renderer_resource_sprite(the_map_renderer(), resource(self.record()).icon().get(), false);
}

} // namespace

CivilopediaEntry civilopedia_good_construct(CivilopediaEntry self, int32_t record) {
	self.vtable() = CIV3_VTABLE(civilopedia_good_vtable);
	self.allowed() = nullptr;
	self.allowed_count() = 0;
	self.kind() = resource_kind(resource(record));
	const biq::Resource r = resource(record);
	self.more_count() = -1;
	self.line_count() = -1;
	record_at(self) = r.ptr();
	self.record() = record;
	self.lines() = 0;
	self.more_lines() = 0;
	civ3::bytes_of(self.name()).strcpy(civ3::bytes_of(r.name()));
	self.name().bytes()[0x3f].set(0);
	civ3::bytes_of(self.key()).strcpy(civ3::bytes_of(biq::Resource(record_at(self).get().as<biq::Resource>()).civilopedia_entry()));
	self.key().bytes()[0x3f].set(0);
	return self;
}

CivilopediaEntry civilopedia_good_delete(CivilopediaEntry self, uint32_t flags) {
	return delete_entry<civilopedia_good_destruct>(self, flags);
}

void civilopedia_good_destruct(CivilopediaEntry self) { destruct(self, CIV3_VTABLE(civilopedia_good_vtable)); }

void civilopedia_good_page(CivilopediaEntry self) {
	uint8_t key_storage[0x104]{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x298;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(depth);
	const biq::Resource r = resource(self.record());
	record_at(self) = r.ptr();
	page.head(self, 0x80004163);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		page.paragraphs(self.more_lines(), self.more_count());
		return;
	}
	const DrawingFont heading = *page.font(heading_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x1b8);
	const int32_t tech_y = page.baseline(heading_font) + 0x1c9;
	page.text(page.label(labels::advances), 0x35, tech_y);
	const int32_t tech = r.required_tech();
	if (tech != -1 && page.pedia.link(CivilopediaEntry::tech, tech) != -1) {
		page.draw_link(page.pedia.link(CivilopediaEntry::tech, tech), 0xf2, tech_y);
		page.add_link(page.pedia.link(CivilopediaEntry::tech, tech), 0xf2, tech_y);
	}
	page.blue_links();
	page.text_in(heading, page.label(labels::tile_bonus), 0x33, 0x160);
	// The tile's bonus of each yield, right of its icon; a bonus but 1 a
	// little further left.
	const auto bonus = [&](Field<int32_t> amount, Sprite icon, int32_t x) {
		civ3::temp_str().bytes()[0] = 0;
		civ3::crt::format(civ3::temp_str().ptr(), ::civ3::source_literals::str_plus_number.ptr(), static_cast<int32_t>(static_cast<uint32_t>(amount)));
		page.draw_sprite(icon, x, page.baseline(text_font) / 2 - icon.height() / 2 + 0x179);
		civ3::engine::surface_draw_text_right(page.surface, civ3::temp_str().ptr(), static_cast<uint32_t>(x - (amount != 1 ? 3 : 1)), 0x179, static_cast<int32_t>(page.length(civ3::temp_str().ptr())));
	};
	bonus(r.food(), food_icon(), 0xc9);
	bonus(r.shields(), shield_icon(), 0xfb);
	bonus(r.commerce(), commerce_icon(), 0x12d);
	page.paragraphs(self.lines(), self.line_count());
	page.text_in(heading, page.label(labels::allows_heading), 0x33, 0x229);
	if (self.allowed_count() == 0) {
		page.cover(3);
		return;
	}
	// What it allows, a paragraph per kind: "{<kind>:} " and a link per
	// entry. The buildings that are parts of the spaceship are one link to
	// the spaceship's concept, where the first of them stands.
	int32_t y = page.baseline(heading_font) + 0x237, group = -1;
	bool spaceship = false;
	CivilopediaAllowed allowed = *self.allowed();
	for (int32_t i = 0; i < self.allowed_count(); ++i) {
		const CivilopediaEntry e = page.pedia.entry(allowed.entry());
		if (e.kind() != group) {
			civ3::temp_str().bytes()[0] = 0;
			temp_append("{");
			if (const uint32_t offset = allowed_heading(e.kind())) temp_append_at(page.label(offset));
			temp_append(":} ");
			group = e.kind();
		}
		const bool last = i >= self.allowed_count() - 1;
		const civ3::gaddr<biq::Building> buildings = civ3::the_scenario().buildings().get();
		if (e.kind() == CivilopediaEntry::improvement && biq::Building(buildings.plus(e.record())).spaceship_part() != -1) {
			if (!spaceship) {
				temp_append("$LINK<");
				temp_append_at(page.label(labels::spaceship_components));
				temp_append("=");
				temp_append("GCON_Spaceship");
				temp_append(">");
				if (!last) temp_append(", ");
				spaceship = true;
			}
		} else {
			temp_append("$LINK<");
			temp_append_at(e.name().ptr());
			temp_append("=");
			// _itoa in decimal.
			char place[12];
			*std::to_chars(place, place + 11, allowed.entry().get()).ptr = 0;
			temp_append(place);
			temp_append(">");
			if (!last) temp_append(", ");
		}
		allowed = *allowed.next();
		if (allowed && group != page.pedia.entry(allowed.entry()).kind()) y = page.wrapped(civ3::temp_str().ptr(), 0x36, y, 0x1a3);
	}
	page.wrapped(civ3::temp_str().ptr(), 0x36, y, 0x1a3);
}

void civilopedia_good_link(CivilopediaEntry self) {
	allow_by(self, CivilopediaEntry::tech, biq::Resource(record_at(self).get().as<biq::Resource>()).required_tech());
}

void civilopedia_good_picture(CivilopediaEntry self, int32_t x, int32_t y) {
	if (self.large_picture().get().empty()) draw_scaled(map_sprite(self), form_surface(), x - 7, y - 7, 0x80);
	else draw_file(self.large_picture().ptr(), form_surface(), x + 1, y + 1);
}

void civilopedia_good_icon(CivilopediaEntry self, int32_t x, int32_t y, Form window) {
	small_ground(window, x, y, 0x80007ee7);
	if (self.small_picture().get().empty()) draw_scaled(map_sprite(self), window_surface(window), x + 2, y + 2, 0x20);
	else draw_file(self.small_picture().ptr(), window_surface(window), x + 2, y + 2);
}

int32_t resource_pedia_section(int32_t good) {
	const biq::Resource r = civ3::the_scenario().resources()[static_cast<uint32_t>(good)];
	if (biq::resource::is_luxury(r)) return 2;
	return biq::resource::is_strategic(r) ? 3 : 1;
}

} // namespace civ3::ui

