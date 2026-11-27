// The Civilopedia's entries of the buildings (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/ui/interface_art.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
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

namespace civ3::ui {

namespace {

CIV3_GLOBAL(improvement_art, improvement_art, gaddr<ImprovementArt>);

using namespace civilopedia_page;

biq::Building building(int32_t b) { return civ3::the_scenario().buildings()[u32(b)]; }

// A building's kind, as its entry's.
int32_t building_kind(biq::Building b) {
	if (b.characteristics() & biq::Building::wonder) return CivilopediaEntry::great_wonder;
	return b.characteristics() & biq::Building::small_wonder ? CivilopediaEntry::small_wonder : CivilopediaEntry::improvement;
}

// The file of the building's picture among the improvements' art, large
// or small, as the screen's player's civilization has it: empty for none.
gaddr<const char> art_path(CivilopediaEntry self, bool large) {
	const ImprovementArt art = improvement_art()[u32(self.record())];
	return improvement_art_path(art, the_main_screen().screen_player().get(), large);
}

// The city screen's icon of the building, which stands for a picture it
// has no file of.
Sprite city_icon(CivilopediaEntry self) {
	return city_form_building_icon(civ3::the_city_form(), self.record().get(), false);
}

} // namespace

CivilopediaEntry civilopedia_building_construct(CivilopediaEntry self, int32_t record) {
	const biq::Building b = building(record);
	self.vtable() = CIV3_VTABLE(civilopedia_building_vtable);
	self.allowed() = nullptr;
	self.allowed_count() = 0;
	self.kind() = building_kind(b);
	self.record() = record;
	record_at(self) = b.ptr();
	self.more_count() = -1;
	self.line_count() = -1;
	self.lines() = 0;
	self.more_lines() = 0;
	civ3::bytes_of(self.name()).strcpy(civ3::bytes_of(b.name()));
	self.name().bytes()[0x3f].set(0);
	civ3::bytes_of(self.key()).strcpy(civ3::bytes_of(b.civilopedia()));
	self.key().bytes()[0x3f].set(0);
	return self;
}

CivilopediaEntry civilopedia_building_delete(CivilopediaEntry self, uint32_t flags) {
	return delete_entry<civilopedia_building_destruct>(self, flags);
}

void civilopedia_building_destruct(CivilopediaEntry self) {
	destruct(self, CIV3_VTABLE(civilopedia_building_vtable));
}

void civilopedia_building_page(CivilopediaEntry self) {
	uint8_t key_storage[0x104]{};
	// The text reader and the second text's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x28c;
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const gaddr<char> key = civ3::local_view<uint8_t[0x104]>(key_storage).ptr().as<char>();
	const Page page(depth);
	const biq::Building b = building(self.record());
	record_at(self) = b.ptr();
	page.head(self, 0x80004200);
	page.blue_links();
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		page.paragraphs(self.more_lines(), self.more_count());
		return;
	}
	const DrawingFont heading = *page.font(heading_font), plain = *page.font(text_font);
	page.text_in(heading, page.label(labels::requires_heading), 0x33, 0x20a);
	int32_t y = page.baseline(heading_font) + 0x21d;
	page.text_in(plain, page.label(labels::advances), 0x33, y - 2);
	bool requires_nothing = true;
	const int32_t tech = b.required_tech();
	if (tech != -1 && page.pedia.link(CivilopediaEntry::tech, tech) != -1) {
		requires_nothing = false;
		page.draw_link(page.pedia.link(CivilopediaEntry::tech, tech), 0xf2, y);
		page.add_link(page.pedia.link(CivilopediaEntry::tech, tech), 0xf2, y);
	}
	y += 0x4e;
	page.text_in(plain, page.label(labels::resources), 0x35, y - 2);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t needed = b.required_resources()[k];
		if (needed == -1) break;
		if (page.pedia.link(resource_kind(resource(needed)), needed) == -1) continue;
		requires_nothing = false;
		const int32_t place = page.pedia.link(resource_kind(resource(needed)), needed);
		page.link_at(place, k ? 0x136 : 0xae, y);
	}
	page.blue_links();
	// Its figures, a line each.
	y = 0x18d;
	const auto line = [&] { y = page.wrapped(civ3::temp_str().ptr(), 0xb7, y, 0x1a3) + 6; };
	if (b.required_government() != -1 && page.pedia.link(CivilopediaEntry::government, b.required_government()) != -1) {
		page.format_link(labels::required_government, page.pedia.link(CivilopediaEntry::government, b.required_government()));
		line();
	}
	page.format_number(labels::cost, static_cast<int32_t>(u32(b.cost()) * 10));
	page.icon_after_text(shield_icon(), 0xb7, y);
	line();
	page.format_number(labels::maintenance, b.maintenance());
	page.icon_after_text(commerce_icon(), 0xb7, y);
	line();
	if (b.culture() != 0) {
		civ3::temp_str().bytes()[0] = 0;
		const gaddr<const char> per_turn = page.label(labels::per_turn);
		const gaddr<const char> culture = page.label(labels::culture);
		civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_label_per_number.ptr(), civ3::crt::string_arg(culture), civ3::crt::string_arg(per_turn), static_cast<int32_t>(u32(b.culture())));
		page.icon_after_text(culture_icon(), 0xb7, y);
		line();
	}
	if (b.obsolete_by() != -1 && page.pedia.link(CivilopediaEntry::tech, b.obsolete_by()) != -1) {
		page.format_link(labels::made_obsolete_by, page.pedia.link(CivilopediaEntry::tech, b.obsolete_by()));
		page.wrapped(civ3::temp_str().ptr(), 0xb7, y, 0x1a3);
	}
	page.paragraphs(self.lines(), self.line_count());
	if (requires_nothing) page.cover(6);
}

void civilopedia_building_link(CivilopediaEntry self) {
	const biq::Building b = biq::Building(record_at(self).get().as<biq::Building>());
	allow_by(self, CivilopediaEntry::tech, b.required_tech());
	if (const int32_t needed = b.required_building(); needed != -1) allow_by(self, building_kind(building(needed)), needed);
	// Its resources, up to the first that is none; each one's kind is asked
	// again once it is known to have an entry.
	const Civilopedia pedia = the_civilopedia();
	for (uint32_t k = 0; k < 2; ++k) {
		const int32_t needed = b.required_resources()[k];
		if (needed == -1) break;
		if (pedia.link(resource_kind(resource(needed)), needed) == -1) continue;
		allow(self, pedia.link(resource_kind(resource(needed)), needed));
	}
	allow_by(self, CivilopediaEntry::government, b.required_government());
}

void civilopedia_building_picture(CivilopediaEntry self, int32_t x, int32_t y) {
	const gaddr<const char> path = art_path(self, true);
	if (!Bytes(path).at<uint8_t>(0).get()) draw_scaled(city_icon(self), form_surface(), x - 7, y - 7, 0x80);
	else draw_file(path, form_surface(), x + 1, y + 1);
}

void civilopedia_building_icon(CivilopediaEntry self, int32_t x, int32_t y, Form window) {
	small_ground(window, x, y, 0x80007fe0);
	const gaddr<const char> path = art_path(self, false);
	if (!Bytes(path).at<uint8_t>(0).get()) draw_scaled(city_icon(self), window_surface(window), x + 2, y + 2, 0x20);
	else draw_file(path, window_surface(window), x + 2, y + 2);
}

} // namespace civ3::ui

