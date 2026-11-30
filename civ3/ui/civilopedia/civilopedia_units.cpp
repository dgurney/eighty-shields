// The Civilopedia's entries of the unit types (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

// The units' icon of the type, which stands for a picture it has no file
// of.
Sprite* unit_icon(CivilopediaEntry* self) {
	return &the_unit_icons()[civ3::scenario::unit_type(self->record)->icon];
}

} // namespace

} // namespace civ3::ui

civ3::CivilopediaEntry* civ3::CivilopediaUnit::delete_entry(uint32_t flags) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	return ui::civilopedia_page::delete_entry<ui::civilopedia_unit_destruct>(self, flags);
}

namespace civ3::ui {

void civilopedia_unit_destruct(CivilopediaEntry* self) { destruct(self); }

} // namespace civ3::ui

void civ3::CivilopediaUnit::draw_page() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	uint8_t key_storage[0x104]{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x288;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	char* const key = reinterpret_cast<char*>(key_storage);
	ui::civilopedia_page::Page page(depth);
	biq::UnitType* t = civ3::scenario::unit_type(self->record);
	ui::civilopedia_page::record_at(self) = t;
	page.head(self, 0x80000010);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (ui::civilopedia_page::Page::describes(self)) {
		page.paragraphs(self->more_lines, self->more_count);
		return;
	}
	DrawingFont* heading = page.font(ui::civilopedia_page::heading_font), *plain = page.font(ui::civilopedia_page::text_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x20a);
	int32_t y = page.baseline(ui::civilopedia_page::heading_font) + 0x21c;
	page.text(page.label(labels::advances), 0x35, y - 1);
	bool requires_nothing = true;
	const int32_t tech = t->required_tech;
	if (tech != -1 && page.pedia->link(CivilopediaEntry::tech, tech) != -1) {
		requires_nothing = false;
		page.draw_link(page.pedia->link(CivilopediaEntry::tech, tech), 0xf2, y);
		page.add_link(page.pedia->link(CivilopediaEntry::tech, tech), 0xf2, y);
	}
	y += 0x4e;
	page.text_in(plain, page.label(labels::resources), 0x35, y - 1);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	for (int32_t k = 0; k < 3; ++k) {
		const int32_t needed = t->required_resources[k];
		if (needed == -1) break;
		if (page.pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed) == -1) continue;
		requires_nothing = false;
		const int32_t place = page.pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed);
		page.link_at(place, k * 0x1a3 / 4 + 0x8a, y);
	}
	page.blue_links();
	// Its figures in two columns: attack, defence and movement (an air
	// unit's range), then those it has of the rest, which start higher for
	// more than three lines.
	page.text_in(heading, page.label(labels::stats), 0x33, 0x1ab);
	y = page.baseline(ui::civilopedia_page::heading_font) + 0x1b7;
	page.format_number(labels::attack, t->attack);
	y = page.wrapped(civ3::temp_str().ptr(), 0x33, y, 0x96);
	page.format_number(labels::defense, t->defence);
	y = page.wrapped(civ3::temp_str().ptr(), 0x33, y, 0x96);
	if (t->unit_class == biq::UnitType::air) page.format_number(labels::operational_range, t->operational_range);
	else page.format_number(labels::movement, t->movement);
	page.wrapped(civ3::temp_str().ptr(), 0x33, y, 0x96);
	const int32_t lines = (t->population_cost != 0 ? 1 : 0) + (t->bombard_strength != 0 ? 3 : 0) +
	                      (t->air_defence > 0 ? 1 : 0) + (t->capacity != 0 ? 1 : 0);
	y = 0x1c1 - (lines > 3 ? (lines * 3 - 9) * 4 : 0);
	const auto figure = [&](uint32_t label_offset, int32_t v) {
		page.format_number(label_offset, v);
		y = page.wrapped(civ3::temp_str().ptr(), 0xd5, y, 0x96);
	};
	if (t->population_cost != 0) figure(labels::population_cost, t->population_cost);
	if (t->bombard_strength != 0) {
		figure(labels::bombard, t->bombard_strength);
		figure(labels::bombard_range, t->bombard_range);
		figure(labels::rate_of_fire, t->rate_of_fire);
	}
	if (t->air_defence > 0) figure(labels::anti_air_defense, t->air_defence);
	if (t->capacity != 0) figure(labels::transport_capacity, t->capacity);
	// What it upgrades to: the first up its chain that the screen's player's
	// civilization may build, or the barbarians', where it may not build
	// this one.
	const auto may_build = [&](Player* player, int32_t type) {
		return static_cast<uint8_t>(player->may_build_unit_type(type, 0)) != 0;
	};
	const auto screen_player = [&] { return player(static_cast<uint32_t>(civ3::the_main_screen().screen_player)); };
	int32_t upgrade = t->upgrade_to;
	while (upgrade != -1) {
		Player* builder = may_build(screen_player(), self->record) ? screen_player() : player(0);
		if (may_build(builder, upgrade)) break;
		upgrade = civ3::scenario::unit_type(upgrade)->upgrade_to;
	}
	const bool upgrades = upgrade != -1 && page.pedia->link(CivilopediaEntry::unit, upgrade) != -1;
	int32_t upgrade_width = 0;
	if (upgrades) {
		page.format_link(labels::upgrades_to, page.pedia->link(CivilopediaEntry::unit, upgrade));
		upgrade_width = page.text_width(civ3::temp_str().ptr()) + 0x28;
	}
	// Its cost and its upgrade side by side in the middle, the shield after
	// the cost.
	page.format_number(labels::cost, static_cast<int32_t>(static_cast<uint32_t>(t->shield_cost) * 10) / 10);
	Sprite* shield = ui::civilopedia_page::shield_icon();
	const int32_t cost_width = page.text_width(civ3::temp_str().ptr()) + shield->width;
	const int32_t x = (0x1a3 - cost_width - upgrade_width) / 2 + 0x33;
	page.icon_after_text(shield, x, 0x17b);
	page.wrapped(civ3::temp_str().ptr(), x, 0x17b, 0x1a3);
	if (upgrades) {
		page.format_link(labels::upgrades_to, page.pedia->link(CivilopediaEntry::unit, upgrade));
		page.text(civ3::temp_str().ptr(), cost_width + x + 0x28, 0x17b);
	}
	page.paragraphs(self->lines, self->line_count);
	if (requires_nothing) page.cover(6);
}

void civ3::CivilopediaUnit::link_entry() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	biq::UnitType* t = static_cast<biq::UnitType*>(ui::civilopedia_page::record_at(self));
	ui::civilopedia_page::allow_by(self, CivilopediaEntry::tech, t->required_tech);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	Civilopedia* pedia = &the_civilopedia();
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t needed = t->required_resources[k];
		if (needed == -1) break;
		if (pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed) == -1) continue;
		ui::civilopedia_page::allow(self, pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed));
	}
}

void civ3::CivilopediaUnit::draw_picture(int32_t x, int32_t y) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	if (self->large_picture.empty()) ui::civilopedia_page::draw_scaled(ui::unit_icon(self), ui::civilopedia_page::form_surface(), x - 7, y - 7, 0x80);
	else ui::civilopedia_page::draw_file(self->large_picture.ptr(), ui::civilopedia_page::form_surface(), x + 1, y + 1);
}

void civ3::CivilopediaUnit::draw_icon(int32_t x, int32_t y, Form* window) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	ui::civilopedia_page::small_ground(window, x, y, ui::civilopedia_page::blue);
	if (self->small_picture.empty()) ui::civilopedia_page::draw_scaled(ui::unit_icon(self), ui::civilopedia_page::window_surface(window), x + 2, y + 2, 0x20);
	else ui::civilopedia_page::draw_file(self->small_picture.ptr(), ui::civilopedia_page::window_surface(window), x + 2, y + 2);
}

