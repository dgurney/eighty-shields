// The Civilopedia's sections' heads (civ3/include/civ3/ui/civilopedia_section.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/window_scroll.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/list_box.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(civilopedia_section_keys, char[17][64], {
	"MENU_Main",
	"MENU_Races",
	"MENU_Technologies",
	"MENU_Wonders",
	"MENU_Small_Wonders",
	"MENU_City_Improvements",
	"MENU_Governments",
	"MENU_Units",
	"MENU_Terraform_Imps",
	"MENU_Terrains",
	"MENU_Goods",
	"MENU_Game_Concepts",
	"MENU_Index",
	"GSMU_Bonus",
	"GSMU_Luxury",
	"GSMU_Strategic",
	"GSMU_Index"
});
CIV3_STRING(str_civilopedia_bonus_large, "art\\Civilopedia\\Icons\\bonuslarge.pcx");
CIV3_STRING(str_civilopedia_bonus_small, "art\\Civilopedia\\Icons\\bonussmall.pcx");
CIV3_STRING(str_civilopedia_cityimps_large, "art\\Civilopedia\\Icons\\cityimpslarge.pcx");
CIV3_STRING(str_civilopedia_cityimps_small, "art\\Civilopedia\\Icons\\cityimpssmall.pcx");
CIV3_STRING(str_civilopedia_govt_large, "art\\Civilopedia\\Icons\\govtlarge.pcx");
CIV3_STRING(str_civilopedia_govt_small, "art\\Civilopedia\\Icons\\govtsmall.pcx");
CIV3_STRING(str_civilopedia_lux_large, "art\\Civilopedia\\Icons\\luxlarge.pcx");
CIV3_STRING(str_civilopedia_lux_small, "art\\Civilopedia\\Icons\\luxsmall.pcx");
CIV3_STRING(str_civilopedia_menu_large, "art\\Civilopedia\\Icons\\menu_red large.pcx");
CIV3_STRING(str_civilopedia_menu_small, "art\\Civilopedia\\Icons\\menu_red small.pcx");
CIV3_STRING(str_civilopedia_races_large, "art\\Civilopedia\\Icons\\races\\menularge.pcx");
CIV3_STRING(str_civilopedia_races_small, "art\\Civilopedia\\Icons\\races\\menusmall.pcx");
CIV3_STRING(str_civilopedia_resources_large, "art\\Civilopedia\\Icons\\resourceslarge.pcx");
CIV3_STRING(str_civilopedia_resources_small, "art\\Civilopedia\\Icons\\resourcessmall.pcx");
CIV3_STRING(str_civilopedia_swonder_large, "art\\Civilopedia\\Icons\\swonderlarge.pcx");
CIV3_STRING(str_civilopedia_swonder_small, "art\\Civilopedia\\Icons\\swondersmall.pcx");
CIV3_STRING(str_civilopedia_tech_large, "art\\Civilopedia\\Icons\\techlarge.pcx");
CIV3_STRING(str_civilopedia_tech_small, "art\\Civilopedia\\Icons\\techsmall.pcx");
CIV3_STRING(str_civilopedia_terrain_large, "art\\Civilopedia\\Icons\\terrainlarge.pcx");
CIV3_STRING(str_civilopedia_terrain_small, "art\\Civilopedia\\Icons\\terrainsmall.pcx");
CIV3_STRING(str_civilopedia_unit_large, "art\\Civilopedia\\Icons\\unitlarge.pcx");
CIV3_STRING(str_civilopedia_unit_small, "art\\Civilopedia\\Icons\\unitsmall.pcx");
CIV3_STRING(str_civilopedia_wonders_large, "art\\Civilopedia\\Icons\\wonderslarge.pcx");
CIV3_STRING(str_civilopedia_wonders_small, "art\\Civilopedia\\Icons\\wonderssmall.pcx");
CIV3_STRING(str_civilopedia_worker_large, "art\\Civilopedia\\Icons\\workeractionslarge.pcx");
CIV3_STRING(str_civilopedia_worker_small, "art\\Civilopedia\\Icons\\workeractionssmall.pcx");

} // namespace source_literals
} // namespace

#include "civ3/ui/civilopedia_section.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_page.h"




namespace civ3::ui {

namespace {

using namespace civilopedia_page;

Civilopedia the_form(rc::Cpu& c) { return the_civilopedia(c); }

// The form at 0x74 of the list, where its destructors take it, and its
// list's part.
constexpr uint32_t list_form_at = 0x74, list_part_at = 0x5ec;
// A list box's window's slots that show and close it.
// The rows a page shows.
constexpr int32_t page_rows = 0xf;

// The sections' pictures, by number.
const uint32_t large_icons[0x11] = {
    ::source_literals::str_civilopedia_menu_large.ptr().addr,      ::source_literals::str_civilopedia_races_large.ptr().addr,
    ::source_literals::str_civilopedia_tech_large.ptr().addr,      ::source_literals::str_civilopedia_wonders_large.ptr().addr,
    ::source_literals::str_civilopedia_swonder_large.ptr().addr,   ::source_literals::str_civilopedia_cityimps_large.ptr().addr,
    ::source_literals::str_civilopedia_govt_large.ptr().addr,      ::source_literals::str_civilopedia_unit_large.ptr().addr,
    ::source_literals::str_civilopedia_worker_large.ptr().addr,    ::source_literals::str_civilopedia_terrain_large.ptr().addr,
    ::source_literals::str_civilopedia_resources_large.ptr().addr, ::civ3::source_literals::str_concepts_large.ptr().addr,
    ::source_literals::str_civilopedia_menu_large.ptr().addr,      ::source_literals::str_civilopedia_bonus_large.ptr().addr,
    ::source_literals::str_civilopedia_lux_large.ptr().addr,       ::source_literals::str_civilopedia_resources_large.ptr().addr,
    ::source_literals::str_civilopedia_resources_large.ptr().addr};
const uint32_t small_icons[0x11] = {
    ::source_literals::str_civilopedia_menu_small.ptr().addr,      ::source_literals::str_civilopedia_races_small.ptr().addr,
    ::source_literals::str_civilopedia_tech_small.ptr().addr,      ::source_literals::str_civilopedia_wonders_small.ptr().addr,
    ::source_literals::str_civilopedia_swonder_small.ptr().addr,   ::source_literals::str_civilopedia_cityimps_small.ptr().addr,
    ::source_literals::str_civilopedia_govt_small.ptr().addr,      ::source_literals::str_civilopedia_unit_small.ptr().addr,
    ::source_literals::str_civilopedia_worker_small.ptr().addr,    ::source_literals::str_civilopedia_terrain_small.ptr().addr,
    ::source_literals::str_civilopedia_resources_small.ptr().addr, ::civ3::source_literals::str_concepts_small.ptr().addr,
    ::source_literals::str_civilopedia_menu_small.ptr().addr,      ::source_literals::str_civilopedia_bonus_small.ptr().addr,
    ::source_literals::str_civilopedia_lux_small.ptr().addr,       ::source_literals::str_civilopedia_resources_small.ptr().addr,
    ::source_literals::str_civilopedia_resources_small.ptr().addr};

// The title's green and the small picture's red.
constexpr uint32_t green = 0x80004000, red = 0x80007c00;

} // namespace

CivilopediaSection civilopedia_section_construct(rc::Cpu& c, CivilopediaSection self, int32_t number, uint32_t kinds,
                                                 gaddr<const char> name, int32_t kind) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = CIV3_VTABLE(civilopedia_entry_vtable);
	direct<tagged_list_box_construct>(c, self.list(), 1u);
	e.kind() = kind;
	e.more_count() = -1;
	e.line_count() = -1;
	e.vtable() = CIV3_VTABLE(civilopedia_section_vtable);
	e.allowed().set(0);
	e.allowed_count() = 0;
	self.kinds() = kinds;
	e.record() = number;
	e.lines() = 0;
	e.more_lines() = 0;
	self.paged() = 0;
	self.listed() = 0;
	// The original leaves this as the heap had it, and its first choice
	// reads it (docs/re/departures.md, "A section's head's chosen row").
	self.chosen() = -1;
	// Its name and key copied whole, then cut to their fields.
	::civ3::Bytes(c, e.name().addr).strcpy(::civ3::Bytes(c, name.addr));
	e.name().bytes()[0x3f].set(0);
	::civ3::Bytes(c, e.key().addr).strcpy(::civ3::Bytes(c, elements(c, ::source_literals::civilopedia_section_keys.ptr())[u32(number)].addr));
	e.key().bytes()[0x3f].set(0);
	return self;
}

CivilopediaSection civilopedia_section_delete(rc::Cpu& c, CivilopediaSection self, uint32_t flags) {
	direct<civilopedia_section_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void civilopedia_section_destruct(rc::Cpu& c, CivilopediaSection self) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = CIV3_VTABLE(civilopedia_section_vtable);
	self.paged() = 0;
	self.listed() = 0;
	free_texts(c, e);
	free_allowed(c, e);
	const uint32_t list = self.list().addr;
	direct<list_box_clear>(c, self.list().box());
	direct<tagged_list_box_destruct>(c, Form(c, list + list_form_at));
	civ3::direct<civ3::ui::list_part_destruct>(c, civ3::ListBoxBase(c, list + list_part_at));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, list + list_form_at));
	e.vtable() = CIV3_VTABLE(civilopedia_entry_vtable);
}

void civilopedia_section_draw_row(rc::Cpu& c, uint32_t form, int32_t id, int32_t, int32_t left, int32_t top) {
	the_form(c).entry(id).draw_icon(c, left, top, form);
}

void civilopedia_section_choose(rc::Cpu& c, int32_t id) {
	const Civilopedia form = the_form(c);
	const CivilopediaSection self(c, form.entry(form.current()).addr);
	if (self.chosen() == id) {
		self.chosen() = -1;
		self.list().box().window().window().close(c);
		direct<civilopedia_show_entry>(c, form, id, uint8_t{1});
		return;
	}
	self.paged() = 1;
	self.page() = civilopedia_first_letter(c, form.entry(id).name().addr);
	self.chosen() = id;
	form.step()->page() = self.page();
	direct<civilopedia_draw_alphabet>(c, form);
	civ3::direct<civ3::engine::window_blit>(c, civ3::Form(c, form.addr));
}

void civilopedia_section_page(rc::Cpu& c, CivilopediaSection self) {
	// The list's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x78;
	const uint32_t rect = Frame(c).local<UiRect>(0x50).addr;
	const Civilopedia form = the_form(c);
	const CivilopediaEntry e = self.entry();
	const ListBox list = self.list().box();
	const Page p(c, depth);
	p.head(e, green);
	p.plain_blue_links();
	if (form.step()->page() != 0) {
		self.paged() = 1;
		self.page() = static_cast<int8_t>(form.step()->page());
	}
	// The rows counted, and the first at or past the letter: its row and
	// what chooses it.
	int32_t rows = -1, row = 0, last = -1, chosen = -1;
	bool found = false;
	const auto count = [&](int32_t id, CivilopediaEntry entry) {
		const int8_t letter = civilopedia_first_letter(c, entry.name().addr);
		++rows;
		if (self.paged() && letter >= self.page() && !found) {
			self.page() = letter;
			found = true;
			row = rows;
			chosen = id;
		}
		last = id;
	};
	const auto lists = [&](int32_t i) {
		return i != e.place() && (self.kinds() & 1u << (u32(form.entry(i).kind()) & 0x1f)) != 0;
	};
	if (self.listed()) {
		for (int32_t i = 0; i < form.count(); ++i)
			if (lists(i)) count(i, form.entry(i));
	} else {
		civ3::direct_at<civ3::ui::scroll_bar_defaults_large>(c, depth);
		const int32_t bounds[4] = {0x36, 0x77, 0x1d9, 0x2b1};
		::civ3::Bytes(c, rect).copy(bounds, sizeof bounds);
		direct_at<tagged_list_box_set_up>(c, depth, self.list(), gaddr<void>(rect), form.count().get(), gaddr<void>(form.addr));
		list.row_draw() = ::civ3::code_of<&::civ3::ui::civilopedia_section_draw_row>().addr;
		const uint32_t part = list.base().addr;
		civ3::direct_at<civ3::ui::list_part_set_fonts>(c, depth, civ3::ListBoxBase(c, part),
			civ3::DrawingFont(c, form.fonts()[2]), 0, 0);
		// The colours are RGB555's: the original asks jgl's IsRGB565 (slot
		// 0xb4) for each, even for black, which answers 0
		// (jgl/include/jgl/surface.h, SurfaceFormat).
		civ3::direct_at<civ3::ui::list_set_normal_text_style>(c, depth, civ3::ListBoxBase(c, part),
			static_cast<int32_t>(0x80000000), -1, 1, 1);
		civ3::direct_at<civ3::ui::list_set_selected_text_style>(c, depth, civ3::ListBoxBase(c, part),
			static_cast<int32_t>(0x80000000), -1, 1, 1);
		civ3::direct_at<civ3::ui::list_set_alternate_text_style>(c, depth, civ3::ListBoxBase(c, part),
			static_cast<int32_t>(0x80000000), -1, 1, 1);
		list.unknown_40() = 0;
		list.unknown_18() = static_cast<int32_t>(0x80005960);
		list.row_color() = ~0u;
		list.unknown_20() = 0;
		civ3::direct_at<civ3::engine::window_set_margin>(c, depth, list.window().window(), 0);
		list.base().gap() = 0;
		list.look() |= 1;
		list.selecting() = 1;
		direct_at<list_box_select_row>(c, depth, list, -1, 1);
		list.on_select() = ::civ3::code_of<&::civ3::ui::civilopedia_section_choose>().addr;
		list.base().unknown_4c() = 0x26;
		list.base().text_indent() = 0x2f;
		const auto add = [&](int32_t i) {
			direct_at<tagged_list_box_add>(c, depth, self.list(), gaddr<const char>(form.entry(i).name().addr), i, 0u, 0u);
		};
		if (e.kind() == CivilopediaEntry::main_section) {
			// The sections that list entries. What chooses a row here is
			// the section's number, not its entry, as the original has it.
			for (uint32_t number = 0; number < 0x11; ++number) {
				const int32_t i = form.section(number);
				if (form.entry(i).kind() != CivilopediaEntry::section) continue;
				add(i);
				count(static_cast<int32_t>(number), form.entry(i));
			}
		} else {
			for (int32_t i = 0; i < form.count(); ++i)
				if (lists(i)) {
					add(i);
					count(i, form.entry(i));
				}
		}
	}
	if (self.paged() && !found) {
		self.page() = civilopedia_first_letter(c, form.entry(last).name().addr);
		row = rows - 1;
		chosen = last;
	}
	// The list's first row: the letter's, as far as the list scrolls.
	int32_t first = 0;
	if (rows >= page_rows) {
		const int32_t most = list.lines() - page_rows;
		first = row <= most ? row : most < -1 ? -1 : most;
	}
	direct_at<list_box_select>(c, depth, list, chosen);
	list.top() = first;
	list_box_set_up(c, list, form.addr, ListBox::always, depth);
	const int32_t range = list.lines() - page_rows;
	const uint32_t window = list.window().addr;
	civ3::direct_at<civ3::engine::window_scroll_v_range>(c, depth, list.window().window(), 0,
		range < 0 ? 0 : range);
	civ3::direct_at<civ3::engine::window_scroll_v_to>(c, depth, list.window().window(), first);
	list.window().window().flags() |= 0x80000;
	Window(c, window).open_at(c, depth, 0);
	if (!self.listed()) self.listed() = 1;
}

// As civilopedia_page::draw_file, but the sprite is released before the
// surface.
void civilopedia_section_picture(rc::Cpu& c, CivilopediaSection self, int32_t x, int32_t y) {
	constexpr uint32_t depth = icon_depth;
	const uint32_t surface = Frame(c).local<Surface>(icon_surface_at).addr, sprite = Frame(c).local<Sprite>(icon_sprite_at).addr;
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface));
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, civ3::Sprite(c, sprite));
	civ3::direct_at<civ3::engine::surface_init>(c, depth, civ3::Surface(c, surface), 0x80, 0x80, 0, 1, 0, 0);
	cut_whole(c, depth, surface, sprite, large_icons[u32(self.entry().record())]);
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, sprite), civ3::Surface(c, form_surface(c)),
		u32(x + 1), u32(y + 1), civ3::Palette(c, 0));
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, civ3::Sprite(c, sprite));
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface));
	end_sprite(c, depth, sprite);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
}

void civilopedia_section_icon(rc::Cpu& c, CivilopediaSection self, int32_t x, int32_t y, uint32_t form) {
	small_ground(c, form, x, y, red);
	draw_file_sized(c, small_icons[u32(self.entry().record())], 0x20, window_surface(form), x + 2, y + 2);
}

void civilopedia_section_leave(rc::Cpu& c, CivilopediaSection self) {
	self.chosen() = -1;
	self.list().box().window().window().close(c);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_section_construct, civ3::ui::civilopedia_section_construct);
CIV3_ADAPTER(civilopedia_section_delete, civ3::ui::civilopedia_section_delete);
CIV3_ADAPTER(civilopedia_section_destruct, civ3::ui::civilopedia_section_destruct);
CIV3_ADAPTER(civilopedia_section_draw_row, civ3::ui::civilopedia_section_draw_row);
CIV3_ADAPTER(civilopedia_section_choose, civ3::ui::civilopedia_section_choose);
CIV3_ADAPTER(civilopedia_section_page, civ3::ui::civilopedia_section_page);
CIV3_ADAPTER(civilopedia_section_picture, civ3::ui::civilopedia_section_picture);
CIV3_ADAPTER(civilopedia_section_icon, civ3::ui::civilopedia_section_icon);
CIV3_ADAPTER(civilopedia_section_leave, civ3::ui::civilopedia_section_leave);
