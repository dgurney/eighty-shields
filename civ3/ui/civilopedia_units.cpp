// The Civilopedia's entries of the unit types (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/ui/civilopedia_page.h"


namespace civ3::ui {

namespace {

CIV3_GLOBAL(unit_icons, unit_icons, gaddr<Sprite>);

using namespace civilopedia_page;

biq::UnitType unit_type(const rc::Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }

// The units' icon of the type, which stands for a picture it has no file
// of.
Sprite unit_icon(const rc::Cpu& c, CivilopediaEntry self) {
	return unit_icons(c)[u32(unit_type(c, self.record()).icon())];
}

} // namespace

CivilopediaEntry civilopedia_unit_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	return delete_entry<civilopedia_unit_destruct>(c, self, flags);
}

void civilopedia_unit_destruct(rc::Cpu& c, CivilopediaEntry self) { destruct(c, self, CIV3_VTABLE(civilopedia_unit_vtable)); }

void civilopedia_unit_page(rc::Cpu& c, CivilopediaEntry self) {
	uint8_t key_storage[0x104]{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x288;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(c, depth);
	const biq::UnitType t = unit_type(c, self.record());
	record_at(self) = t.ptr();
	page.head(self, 0x80000010);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		page.paragraphs(self.more_lines(), self.more_count());
		return;
	}
	const DrawingFont heading = *page.font(heading_font), plain = *page.font(text_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x20a);
	int32_t y = page.baseline(heading_font) + 0x21c;
	page.text(page.label(labels::advances), 0x35, y - 1);
	bool requires_nothing = true;
	const int32_t tech = t.required_tech();
	if (tech != -1 && page.pedia.link(CivilopediaEntry::tech, tech) != -1) {
		requires_nothing = false;
		page.draw_link(page.pedia.link(CivilopediaEntry::tech, tech), 0xf2, y);
		page.add_link(page.pedia.link(CivilopediaEntry::tech, tech), 0xf2, y);
	}
	y += 0x4e;
	page.text_in(plain, page.label(labels::resources), 0x35, y - 1);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	for (int32_t k = 0; k < 3; ++k) {
		const int32_t needed = t.required_resources()[u32(k)];
		if (needed == -1) break;
		if (page.pedia.link(resource_kind(c, depth, resource(c, needed)), needed) == -1) continue;
		requires_nothing = false;
		const int32_t place = page.pedia.link(resource_kind(c, depth, resource(c, needed)), needed);
		page.link_at(place, k * 0x1a3 / 4 + 0x8a, y);
	}
	page.blue_links();
	// Its figures in two columns: attack, defence and movement (an air
	// unit's range), then those it has of the rest, which start higher for
	// more than three lines.
	page.text_in(heading, page.label(labels::stats), 0x33, 0x1ab);
	y = page.baseline(heading_font) + 0x1b7;
	page.format_number(labels::attack, t.attack());
	y = page.wrapped(civ3::temp_str(c).ptr(), 0x33, y, 0x96);
	page.format_number(labels::defense, t.defence());
	y = page.wrapped(civ3::temp_str(c).ptr(), 0x33, y, 0x96);
	if (t.unit_class() == biq::UnitType::air) page.format_number(labels::operational_range, t.operational_range());
	else page.format_number(labels::movement, t.movement());
	page.wrapped(civ3::temp_str(c).ptr(), 0x33, y, 0x96);
	const int32_t lines = (t.population_cost() != 0 ? 1 : 0) + (t.bombard_strength() != 0 ? 3 : 0) +
	                      (t.air_defence() > 0 ? 1 : 0) + (t.capacity() != 0 ? 1 : 0);
	y = 0x1c1 - (lines > 3 ? (lines * 3 - 9) * 4 : 0);
	const auto figure = [&](uint32_t label_offset, int32_t v) {
		page.format_number(label_offset, v);
		y = page.wrapped(civ3::temp_str(c).ptr(), 0xd5, y, 0x96);
	};
	if (t.population_cost() != 0) figure(labels::population_cost, t.population_cost());
	if (t.bombard_strength() != 0) {
		figure(labels::bombard, t.bombard_strength());
		figure(labels::bombard_range, t.bombard_range());
		figure(labels::rate_of_fire, t.rate_of_fire());
	}
	if (t.air_defence() > 0) figure(labels::anti_air_defense, t.air_defence());
	if (t.capacity() != 0) figure(labels::transport_capacity, t.capacity());
	// What it upgrades to: the first up its chain that the screen's player's
	// civilization may build, or the barbarians', where it may not build
	// this one.
	const auto may_build = [&](Player player, int32_t type) {
		return static_cast<uint8_t>(civ3::direct_at<civ3::players::may_build_unit_type>(c, depth,
			player, type, 0)) != 0;
	};
	const auto screen_player = [&] { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())); };
	int32_t upgrade = t.upgrade_to();
	while (upgrade != -1) {
		const Player builder = may_build(screen_player(), self.record()) ? screen_player() : player(c, 0);
		if (may_build(builder, upgrade)) break;
		upgrade = unit_type(c, upgrade).upgrade_to();
	}
	const bool upgrades = upgrade != -1 && page.pedia.link(CivilopediaEntry::unit, upgrade) != -1;
	int32_t upgrade_width = 0;
	if (upgrades) {
		page.format_link(labels::upgrades_to, page.pedia.link(CivilopediaEntry::unit, upgrade));
		upgrade_width = page.text_width(civ3::temp_str(c).ptr()) + 0x28;
	}
	// Its cost and its upgrade side by side in the middle, the shield after
	// the cost.
	page.format_number(labels::cost, static_cast<int32_t>(u32(t.shield_cost()) * 10) / 10);
	const Sprite shield = shield_icon(c);
	const int32_t cost_width = page.text_width(civ3::temp_str(c).ptr()) + shield.width();
	const int32_t x = (0x1a3 - cost_width - upgrade_width) / 2 + 0x33;
	page.icon_after_text(shield, x, 0x17b);
	page.wrapped(civ3::temp_str(c).ptr(), x, 0x17b, 0x1a3);
	if (upgrades) {
		page.format_link(labels::upgrades_to, page.pedia.link(CivilopediaEntry::unit, upgrade));
		page.text(civ3::temp_str(c).ptr(), cost_width + x + 0x28, 0x17b);
	}
	page.paragraphs(self.lines(), self.line_count());
	if (requires_nothing) page.cover(6);
}

void civilopedia_unit_link(rc::Cpu& c, CivilopediaEntry self) {
	const biq::UnitType t = biq::UnitType(c, record_at(self).get().as<biq::UnitType>());
	allow_by(c, self, CivilopediaEntry::tech, t.required_tech());
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	const Civilopedia pedia = the_civilopedia(c);
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t needed = t.required_resources()[k];
		if (needed == -1) break;
		if (pedia.link(resource_kind(c, 0, resource(c, needed)), needed) == -1) continue;
		allow(c, self, pedia.link(resource_kind(c, 0, resource(c, needed)), needed));
	}
}

void civilopedia_unit_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	if (self.large_picture().get().empty()) draw_scaled(c, unit_icon(c, self), form_surface(c), x - 7, y - 7, 0x80);
	else draw_file(c, self.large_picture().ptr(), form_surface(c), x + 1, y + 1);
}

void civilopedia_unit_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, Form window) {
	small_ground(c, window, x, y, blue);
	if (self.small_picture().get().empty()) draw_scaled(c, unit_icon(c, self), window_surface(window), x + 2, y + 2, 0x20);
	else draw_file(c, self.small_picture().ptr(), window_surface(window), x + 2, y + 2);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_unit_delete, civ3::ui::civilopedia_unit_delete);
CIV3_ADAPTER(civilopedia_unit_destruct, civ3::ui::civilopedia_unit_destruct);
CIV3_ADAPTER(civilopedia_unit_page, civ3::ui::civilopedia_unit_page);
CIV3_ADAPTER(civilopedia_unit_link, civ3::ui::civilopedia_unit_link);
CIV3_ADAPTER(civilopedia_unit_picture, civ3::ui::civilopedia_unit_picture);
CIV3_ADAPTER(civilopedia_unit_icon, civ3::ui::civilopedia_unit_icon);
