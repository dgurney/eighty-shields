// The Civilopedia's sections' heads (civ3/include/civ3/ui/civilopedia_section.h).

#include "civ3/text.h"
#include "civ3/engine/window.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/list_box.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/global.h"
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
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

Civilopedia* the_form() { return &the_civilopedia(); }

// The form at 0x74 of the list, where its destructors take it, and its
// list's part.

// A list box's window's slots that show and close it.
// The rows a page shows.
constexpr int32_t page_rows = 0xf;

// The sections' pictures, by number.
const char* const large_icons[0x11] = {
    ::source_literals::str_civilopedia_menu_large.ptr(),      ::source_literals::str_civilopedia_races_large.ptr(),
    ::source_literals::str_civilopedia_tech_large.ptr(),      ::source_literals::str_civilopedia_wonders_large.ptr(),
    ::source_literals::str_civilopedia_swonder_large.ptr(),   ::source_literals::str_civilopedia_cityimps_large.ptr(),
    ::source_literals::str_civilopedia_govt_large.ptr(),      ::source_literals::str_civilopedia_unit_large.ptr(),
    ::source_literals::str_civilopedia_worker_large.ptr(),    ::source_literals::str_civilopedia_terrain_large.ptr(),
    ::source_literals::str_civilopedia_resources_large.ptr(), ::civ3::source_literals::str_concepts_large.ptr(),
    ::source_literals::str_civilopedia_menu_large.ptr(),      ::source_literals::str_civilopedia_bonus_large.ptr(),
    ::source_literals::str_civilopedia_lux_large.ptr(),       ::source_literals::str_civilopedia_resources_large.ptr(),
    ::source_literals::str_civilopedia_resources_large.ptr()};
const char* const small_icons[0x11] = {
    ::source_literals::str_civilopedia_menu_small.ptr(),      ::source_literals::str_civilopedia_races_small.ptr(),
    ::source_literals::str_civilopedia_tech_small.ptr(),      ::source_literals::str_civilopedia_wonders_small.ptr(),
    ::source_literals::str_civilopedia_swonder_small.ptr(),   ::source_literals::str_civilopedia_cityimps_small.ptr(),
    ::source_literals::str_civilopedia_govt_small.ptr(),      ::source_literals::str_civilopedia_unit_small.ptr(),
    ::source_literals::str_civilopedia_worker_small.ptr(),    ::source_literals::str_civilopedia_terrain_small.ptr(),
    ::source_literals::str_civilopedia_resources_small.ptr(), ::civ3::source_literals::str_concepts_small.ptr(),
    ::source_literals::str_civilopedia_menu_small.ptr(),      ::source_literals::str_civilopedia_bonus_small.ptr(),
    ::source_literals::str_civilopedia_lux_small.ptr(),       ::source_literals::str_civilopedia_resources_small.ptr(),
    ::source_literals::str_civilopedia_resources_small.ptr()};

// The title's green and the small picture's red.
constexpr uint32_t green = 0x80004000, red = 0x80007c00;

} // namespace

CivilopediaSection* civilopedia_section_construct(CivilopediaSection* self, int32_t number, uint32_t kinds, const char* name, int32_t kind) {
	CivilopediaEntry* e = self;
	new (self) CivilopediaSection;
	tagged_list_box_construct(&self->list, 1u);
	e->kind = kind;
	e->more_count = -1;
	e->line_count = -1;
	e->allowed = 0;
	e->allowed_count = 0;
	self->kinds = kinds;
	e->record = number;
	e->lines = 0;
	e->more_lines = 0;
	self->paged = 0;
	self->listed = 0;
	// The original leaves this unset on the heap, and its first choice
	// reads it; initialize to -1.
	self->chosen = -1;
	// Its name and key copied whole, then cut to their fields.
	e->copy_text(e->name, cstr::view(name));
	e->name[0x3f] = 0;
	e->copy_text(e->key, cstr::view(::source_literals::civilopedia_section_keys.get()[number]));
	e->key[0x3f] = 0;
	return self;
}

} // namespace civ3::ui

civ3::CivilopediaEntry* civ3::CivilopediaSection::delete_entry(uint32_t flags) {
	CivilopediaSection* self = this;
	destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

void civ3::CivilopediaSection::destruct() {
	CivilopediaSection* self = this;
	CivilopediaEntry* e = self;
	self->paged = 0;
	self->listed = 0;
	ui::civilopedia_page::free_texts(e);
	ui::civilopedia_page::free_allowed(e);
	TaggedListBox* list = &self->list;
	self->list.box()->clear();
	ui::tagged_list_box_destruct(list->fixed_form());
	civ3::ui::list_part_destruct(list->fixed_part());
	civ3::engine::form_destruct(list->fixed_form());
}

namespace civ3::ui {

void civilopedia_section_draw_row(Form* form, int32_t id, int32_t, int32_t left, int32_t top, int32_t) {
	the_form()->entry(id)->draw_icon(left, top, form);
}

void civilopedia_section_choose(int32_t id) {
	Civilopedia* form = the_form();
	CivilopediaSection* self = static_cast<CivilopediaSection*>(form->entry(form->current));
	if (self->chosen == id) {
		self->chosen = -1;
		self->list.box()->window()->close();
		form->show_entry(id, uint8_t{1});
		return;
	}
	self->paged = 1;
	self->page = civilopedia_first_letter(form->entry(id)->name.ptr());
	self->chosen = id;
	form->step->page = self->page;
	form->draw_alphabet();
	civ3::engine::window_blit(static_cast<civ3::Form*>(form));
}

} // namespace civ3::ui

void civ3::CivilopediaSection::draw_page() {
	CivilopediaSection* self = this;
	// The list's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x78;
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	Civilopedia* form = ui::the_form();
	CivilopediaEntry* e = self;
	ListBox* list = self->list.box();
	ui::civilopedia_page::Page p(depth);
	p.head(e, ui::green);
	p.plain_blue_links();
	if (form->step->page != 0) {
		self->paged = 1;
		self->page = static_cast<int8_t>(form->step->page);
	}
	// The rows counted, and the first at or past the letter: its row and
	// what chooses it.
	int32_t rows = -1, row = 0, last = -1, chosen = -1;
	bool found = false;
	const auto count = [&](int32_t id, CivilopediaEntry* entry) {
		const int8_t letter = ui::civilopedia_first_letter(entry->name.ptr());
		++rows;
		if (self->paged && letter >= self->page && !found) {
			self->page = letter;
			found = true;
			row = rows;
			chosen = id;
		}
		last = id;
	};
	const auto lists = [&](int32_t i) {
		return i != e->place && (self->kinds & 1u << (static_cast<uint32_t>(form->entry(i)->kind) & 0x1f)) != 0;
	};
	if (self->listed) {
		for (int32_t i = 0; i < form->count; ++i)
			if (lists(i)) count(i, form->entry(i));
	} else {
		civ3::ui::scroll_bar_defaults_large();
		rect->left = 0x36;
		rect->top = 0x77;
		rect->right = 0x1d9;
		rect->bottom = 0x2b1;
		self->list.set_up(rect, form->count, form);
		list->row_draw = &::civ3::ui::civilopedia_section_draw_row;
		ListBoxBase* part = list->base();
		civ3::ui::list_part_set_fonts(part, static_cast<civ3::DrawingFont*>(form->fonts[2]), nullptr, nullptr);
		// The colours are RGB555's: the original asks jgl's IsRGB565 (slot
		// 0xb4) for each, even for black, which answers 0
		// (jgl/include/jgl/surface.h, SurfaceFormat).
		civ3::ui::list_set_normal_text_style(part, static_cast<int32_t>(0x80000000), -1, 1, 1);
		civ3::ui::list_set_selected_text_style(part, static_cast<int32_t>(0x80000000), -1, 1, 1);
		civ3::ui::list_set_alternate_text_style(part, static_cast<int32_t>(0x80000000), -1, 1, 1);
		list->unknown_40 = 0;
		list->unknown_18 = static_cast<int32_t>(0x80005960);
		list->row_color = ~0u;
		list->unknown_20 = 0;
		civ3::engine::window_set_margin(list->window(), 0);
		list->base()->gap = 0;
		list->look |= 1;
		list->selecting = 1;
		list->select_row(-1, 1);
		list->on_select = &::civ3::ui::civilopedia_section_choose;
		list->base()->unknown_4c = 0x26;
		list->base()->text_indent = 0x2f;
		const auto add = [&](int32_t i) {
			self->list.add(static_cast<const char*>(form->entry(i)->name.ptr()), i, 0u, 0u);
		};
		if (e->kind == CivilopediaEntry::main_section) {
			// The sections that list entries. What chooses a row here is
			// the section's number, not its entry, as the original has it.
			for (uint32_t number = 0; number < 0x11; ++number) {
				const int32_t i = form->section(number);
				if (form->entry(i)->kind != CivilopediaEntry::section) continue;
				add(i);
				count(static_cast<int32_t>(number), form->entry(i));
			}
		} else {
			for (int32_t i = 0; i < form->count; ++i)
				if (lists(i)) {
					add(i);
					count(i, form->entry(i));
				}
		}
	}
	if (self->paged && !found) {
		self->page = ui::civilopedia_first_letter(form->entry(last)->name.ptr());
		row = rows - 1;
		chosen = last;
	}
	// The list's first row: the letter's, as far as the list scrolls.
	int32_t first = 0;
	if (rows >= ui::page_rows) {
		const int32_t most = list->lines - ui::page_rows;
		first = row <= most ? row : most < -1 ? -1 : most;
	}
	list->select(chosen);
	list->top = first;
	list->set_up(form, ListBox::always);
	const int32_t range = list->lines - ui::page_rows;
	Window* window = list->window();
	civ3::engine::window_scroll_v_range(list->window(), 0, range < 0 ? 0 : range);
	civ3::engine::window_scroll_v_to(list->window(), first);
	list->window()->flags |= 0x80000;
	window->open(0);
	if (!self->listed) self->listed = 1;
}

// As civilopedia_page::draw_file, but the sprite is released before the
// surface.
void civ3::CivilopediaSection::draw_picture(int32_t x, int32_t y) {
	CivilopediaSection* self = this;
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	Sprite sprite_storage{};
	Sprite* sprite = &sprite_storage;
	civ3::engine::surface_construct(surface);
	civ3::engine::sprite_construct(static_cast<civ3::Sprite*>(sprite));
	civ3::engine::surface_init(surface, 0x80, 0x80, 0, 1, 0, 0);
	ui::civilopedia_page::cut_whole(surface, sprite, ui::large_icons[self->record]);
	civ3::engine::sprite_draw(static_cast<civ3::Sprite*>(sprite), ui::civilopedia_page::form_surface(), static_cast<uint32_t>(x + 1), static_cast<uint32_t>(y + 1), nullptr);
	civ3::engine::sprite_release(static_cast<civ3::Sprite*>(sprite));
	civ3::engine::surface_release(surface);
	ui::civilopedia_page::end_sprite(sprite);
	civ3::engine::surface_destruct(surface);
}

void civ3::CivilopediaSection::draw_icon(int32_t x, int32_t y, Form* form) {
	CivilopediaSection* self = this;
	ui::civilopedia_page::small_ground(form, x, y, ui::red);
	ui::civilopedia_page::draw_file_sized(ui::small_icons[self->record], 0x20, ui::civilopedia_page::window_surface(form), x + 2, y + 2);
}

void civ3::CivilopediaSection::leave_page() {
	CivilopediaSection* self = this;
	self->chosen = -1;
	self->list.box()->window()->close();
}

