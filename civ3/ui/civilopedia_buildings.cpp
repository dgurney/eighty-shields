// The Civilopedia's entries of the buildings (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/building.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"

CIV3_RECOMPILED(city_form_building_icon);
CIV3_RECOMPILED(improvement_art_path);

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

biq::Building building(const rc::Cpu& c, int32_t b) { return Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)]; }

// A building's kind, as its entry's.
int32_t building_kind(biq::Building b) {
	if (b.characteristics() & biq::Building::wonder) return Civilopedia::great_wonder;
	return b.characteristics() & biq::Building::small_wonder ? Civilopedia::small_wonder : Civilopedia::improvement;
}

// The file of the building's picture among the improvements' art, large
// or small, as the screen's player's civilization has it: empty for none.
uint32_t art_path(rc::Cpu& c, CivilopediaEntry self, bool large) {
	const uint32_t art = rc::rd32(c.mem, globals::improvement_art) + 0x40 * u32(self.record());
	return call_method(c, civ3_improvement_art_path, art, {rc::rd32(c.mem, globals::screen_player), large});
}

// The city screen's icon of the building, which stands for a picture it
// has no file of.
Sprite city_icon(rc::Cpu& c, CivilopediaEntry self) {
	return {c, call_method(c, civ3_city_form_building_icon, globals::city_form, {u32(self.record()), 0})};
}

} // namespace

CivilopediaEntry civilopedia_building_construct(rc::Cpu& c, CivilopediaEntry self, int32_t record) {
	const biq::Building b = building(c, record);
	self.vtable() = globals::civilopedia_building_vtable;
	self.allows() = nullptr;
	self.allows_count() = 0;
	self.kind() = building_kind(b);
	self.record() = record;
	self.record_at() = b.addr;
	self.description_count() = -1;
	self.text_count() = -1;
	self.text() = 0;
	self.description() = 0;
	copy_str(c, self.name().addr, b.name().addr);
	rc::wr8(c.mem, self.name().addr + 0x3f, 0);
	copy_str(c, self.key().addr, b.civilopedia().addr);
	rc::wr8(c.mem, self.key().addr + 0x3f, 0);
	return self;
}

uint32_t civilopedia_building_delete(rc::Cpu& c, CivilopediaEntry self, int32_t flags) {
	return delete_entry<civilopedia_building_destruct>(c, self, flags);
}

void civilopedia_building_destruct(rc::Cpu& c, CivilopediaEntry self) {
	destruct(c, self, globals::civilopedia_building_vtable);
}

void civilopedia_building_draw_page(rc::Cpu& c, CivilopediaEntry self) {
	// The text reader and the description's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x28c;
	const uint32_t reader = c.esp - reader_at, key = c.esp - 0x268;
	const Page page(c, depth);
	const biq::Building b = building(c, self.record());
	self.record_at() = b.addr;
	page.head(self, 0x80008400, 0x80004200);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		page.paragraphs(self.description(), self.description_count());
		return;
	}
	const uint32_t heading = page.font(Civilopedia::heading_font), text_font = page.font(Civilopedia::text_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x20a);
	int32_t y = page.font_height(Civilopedia::heading_font) + 0x21d;
	page.text_in(text_font, page.label(labels::advances), 0x33, y - 2);
	bool requires_nothing = true;
	const int32_t tech = b.required_tech();
	if (tech != -1 && page.link(Civilopedia::tech, tech) != -1) {
		requires_nothing = false;
		page.draw_link(page.link(Civilopedia::tech, tech), 0xf2, y);
		page.add_link(page.link(Civilopedia::tech, tech), 0xf2, y);
	}
	y += 0x4e;
	page.text_in(text_font, page.label(labels::resources), 0x35, y - 2);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t needed = b.required_resources()[k];
		if (needed == -1) break;
		if (page.link(resource_kind(c, depth, resource(c, needed)), needed) == -1) continue;
		requires_nothing = false;
		const int32_t place = page.link(resource_kind(c, depth, resource(c, needed)), needed);
		page.link_at(place, k ? 0x136 : 0xae, y);
	}
	page.blue_links();
	// Its figures, a line each.
	y = 0x18d;
	const auto line = [&] { y = page.wrapped(temp, 0xb7, y, 0x1a3) + 6; };
	if (b.required_government() != -1 && page.link(Civilopedia::government, b.required_government()) != -1) {
		page.format_link(labels::required_government, page.link(Civilopedia::government, b.required_government()));
		line();
	}
	page.format_number(labels::cost, static_cast<int32_t>(u32(b.cost()) * 10));
	page.icon_after_text(shield_icon(c), 0xb7, y);
	line();
	page.format_number(labels::maintenance, b.maintenance());
	page.icon_after_text(commerce_icon(c), 0xb7, y);
	line();
	if (b.culture() != 0) {
		rc::wr8(c.mem, temp, 0);
		const uint32_t per_turn = page.label(labels::per_turn);
		const uint32_t culture = page.label(labels::culture);
		call_at(c, depth, civ3_format_text, {temp, globals::str_label_per_number, culture, per_turn, u32(b.culture())});
		page.icon_after_text(Sprite(c, globals::culture_icon), 0xb7, y);
		line();
	}
	if (b.obsolete_by() != -1 && page.link(Civilopedia::tech, b.obsolete_by()) != -1) {
		page.format_link(labels::made_obsolete_by, page.link(Civilopedia::tech, b.obsolete_by()));
		page.wrapped(temp, 0xb7, y, 0x1a3);
	}
	page.paragraphs(self.text(), self.text_count());
	if (requires_nothing) page.cover(6);
}

void civilopedia_building_link_requirements(rc::Cpu& c, CivilopediaEntry self) {
	const biq::Building b(c, self.record_at());
	allow_by(c, self, Civilopedia::tech, b.required_tech());
	if (const int32_t needed = b.required_building(); needed != -1) allow_by(c, self, building_kind(building(c, needed)), needed);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	const Civilopedia pedia(c, globals::civilopedia);
	const auto link = [&](int32_t kind, int32_t index) { return s32(rc::rd32(c.mem, pedia.links()[u32(kind)] + 4 * u32(index))); };
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t needed = b.required_resources()[k];
		if (needed == -1) break;
		if (link(resource_kind(c, 0, resource(c, needed)), needed) == -1) continue;
		allow(c, self, link(resource_kind(c, 0, resource(c, needed)), needed));
	}
	allow_by(c, self, Civilopedia::government, b.required_government());
}

void civilopedia_building_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	const uint32_t path = art_path(c, self, true);
	if (!rc::rd8(c.mem, path)) draw_scaled(c, city_icon(c, self), form_surface(), x - 7, y - 7, 0x80);
	else draw_file(c, path, form_surface(), x + 1, y + 1);
}

void civilopedia_building_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window) {
	small_ground(c, window, x, y, 0x8000ffe0, 0x80007fe0);
	const uint32_t path = art_path(c, self, false);
	if (!rc::rd8(c.mem, path)) draw_scaled(c, city_icon(c, self), window_surface(window), x + 2, y + 2, 0x20);
	else draw_file(c, path, window_surface(window), x + 2, y + 2);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_building_construct, civ3::ui::civilopedia_building_construct);
CIV3_ADAPTER(civilopedia_building_delete, civ3::ui::civilopedia_building_delete);
CIV3_ADAPTER(civilopedia_building_destruct, civ3::ui::civilopedia_building_destruct);
CIV3_ADAPTER(civilopedia_building_draw_page, civ3::ui::civilopedia_building_draw_page);
CIV3_ADAPTER(civilopedia_building_link_requirements, civ3::ui::civilopedia_building_link_requirements);
CIV3_ADAPTER(civilopedia_building_draw_large_icon, civ3::ui::civilopedia_building_draw_large_icon);
CIV3_ADAPTER(civilopedia_building_draw_small_icon, civ3::ui::civilopedia_building_draw_small_icon);
