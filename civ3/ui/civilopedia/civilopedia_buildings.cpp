// The Civilopedia's entries of the buildings (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/ui/interface_art.h"
#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

namespace {

namespace source_literals {

CIV3_STRING(str_label_per_number, "%s %s: %d");

} // namespace source_literals
} // namespace

#include "civ3/crt/format.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia_records.h"

#include "civ3/game/biq/building.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

// A building's kind, as its entry's.
int32_t building_kind(biq::Building* b) {
	if (b->characteristics & biq::Building::wonder) return CivilopediaEntry::great_wonder;
	return b->characteristics & biq::Building::small_wonder ? CivilopediaEntry::small_wonder : CivilopediaEntry::improvement;
}

// The file of the building's picture among the improvements' art, large
// or small, as the screen's player's civilization has it: empty for none.
const char* art_path(CivilopediaEntry* self, bool large) {
	ImprovementArt* art = &the_improvement_art()[self->record];
	return art->path(the_main_screen().screen_player, large);
}

// The city screen's icon of the building, which stands for a picture it
// has no file of.
Sprite* city_icon(CivilopediaEntry* self) {
	return the_city_form().building_icon(self->record, false);
}

} // namespace

CivilopediaEntry* civilopedia_building_construct(CivilopediaEntry* self, int32_t record) {
	biq::Building* b = civ3::scenario::building(record);
	new (self) CivilopediaBuilding;
	self->allowed = nullptr;
	self->allowed_count = 0;
	self->kind = building_kind(b);
	self->record = record;
	record_at(self) = b;
	self->more_count = -1;
	self->line_count = -1;
	self->lines = 0;
	self->more_lines = 0;
	self->name.assign(b->name.view());
	self->name[0x3f] = 0;
	self->key.assign(b->civilopedia.view());
	self->key[0x3f] = 0;
	return self;
}

} // namespace civ3::ui

civ3::CivilopediaEntry* civ3::CivilopediaBuilding::delete_entry(uint32_t flags) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	return ui::civilopedia_page::delete_entry<ui::civilopedia_building_destruct>(self, flags);
}

namespace civ3::ui {

void civilopedia_building_destruct(CivilopediaEntry* self) {
	destruct(self);
}

} // namespace civ3::ui

void civ3::CivilopediaBuilding::draw_page() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	civ3::FixedString<0x104> key_buffer{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x28c;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	char* const key = key_buffer.ptr();
	ui::civilopedia_page::Page page(depth);
	biq::Building* b = civ3::scenario::building(self->record);
	ui::civilopedia_page::record_at(self) = b;
	page.head(self, 0x80004200);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (ui::civilopedia_page::Page::describes(self)) {
		page.paragraphs(self->more_lines, self->more_count);
		return;
	}
	DrawingFont* heading = page.font(ui::civilopedia_page::heading_font), *plain = page.font(ui::civilopedia_page::text_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x20a);
	int32_t y = page.baseline(ui::civilopedia_page::heading_font) + 0x21d;
	page.text_in(plain, page.label(labels::advances), 0x33, y - 2);
	bool requires_nothing = true;
	const int32_t tech = b->required_tech;
	if (tech != -1 && page.pedia->link(CivilopediaEntry::tech, tech) != -1) {
		requires_nothing = false;
		page.draw_link(page.pedia->link(CivilopediaEntry::tech, tech), 0xf2, y);
		page.add_link(page.pedia->link(CivilopediaEntry::tech, tech), 0xf2, y);
	}
	y += 0x4e;
	page.text_in(plain, page.label(labels::resources), 0x35, y - 2);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t needed = b->required_resources[k];
		if (needed == -1) break;
		if (page.pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed) == -1) continue;
		requires_nothing = false;
		const int32_t place = page.pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed);
		page.link_at(place, k ? 0x136 : 0xae, y);
	}
	page.blue_links();
	// Its figures, a line each.
	y = 0x18d;
	const auto line = [&] { y = page.wrapped(civ3::temp_str().ptr(), 0xb7, y, 0x1a3) + 6; };
	if (b->required_government != -1 && page.pedia->link(CivilopediaEntry::government, b->required_government) != -1) {
		page.format_link(labels::required_government, page.pedia->link(CivilopediaEntry::government, b->required_government));
		line();
	}
	page.format_number(labels::cost, static_cast<int32_t>(static_cast<uint32_t>(b->cost) * 10));
	page.icon_after_text(ui::civilopedia_page::shield_icon(), 0xb7, y);
	line();
	page.format_number(labels::maintenance, b->maintenance);
	page.icon_after_text(ui::civilopedia_page::commerce_icon(), 0xb7, y);
	line();
	if (b->culture != 0) {
		civ3::temp_str()[0] = 0;
		const char* const per_turn = page.label(labels::per_turn);
		const char* const culture = page.label(labels::culture);
		civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_label_per_number.ptr(), civ3::crt::string_arg(culture), civ3::crt::string_arg(per_turn), static_cast<int32_t>(static_cast<uint32_t>(b->culture)));
		page.icon_after_text(&culture_icon(), 0xb7, y);
		line();
	}
	if (b->obsolete_by != -1 && page.pedia->link(CivilopediaEntry::tech, b->obsolete_by) != -1) {
		page.format_link(labels::made_obsolete_by, page.pedia->link(CivilopediaEntry::tech, b->obsolete_by));
		page.wrapped(civ3::temp_str().ptr(), 0xb7, y, 0x1a3);
	}
	page.paragraphs(self->lines, self->line_count);
	if (requires_nothing) page.cover(6);
}

void civ3::CivilopediaBuilding::link_entry() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	biq::Building* b = static_cast<biq::Building*>(ui::civilopedia_page::record_at(self));
	ui::civilopedia_page::allow_by(self, CivilopediaEntry::tech, b->required_tech);
	if (const int32_t needed = b->required_building; needed != -1) ui::civilopedia_page::allow_by(self, ui::building_kind(civ3::scenario::building(needed)), needed);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	Civilopedia* pedia = &the_civilopedia();
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t needed = b->required_resources[k];
		if (needed == -1) break;
		if (pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed) == -1) continue;
		ui::civilopedia_page::allow(self, pedia->link(ui::civilopedia_page::resource_kind(ui::civilopedia_page::resource(needed)), needed));
	}
	ui::civilopedia_page::allow_by(self, CivilopediaEntry::government, b->required_government);
}

void civ3::CivilopediaBuilding::draw_picture(int32_t x, int32_t y) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	const char* const path = ui::art_path(self, true);
	if (!path[0]) ui::civilopedia_page::draw_scaled(ui::city_icon(self), ui::civilopedia_page::form_surface(), x - 7, y - 7, 0x80);
	else ui::civilopedia_page::draw_file(path, ui::civilopedia_page::form_surface(), x + 1, y + 1);
}

void civ3::CivilopediaBuilding::draw_icon(int32_t x, int32_t y, Form* window) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	ui::civilopedia_page::small_ground(window, x, y, 0x80007fe0);
	const char* const path = ui::art_path(self, false);
	if (!path[0]) ui::civilopedia_page::draw_scaled(ui::city_icon(self), ui::civilopedia_page::window_surface(window), x + 2, y + 2, 0x20);
	else ui::civilopedia_page::draw_file(path, ui::civilopedia_page::window_surface(window), x + 2, y + 2);
}

