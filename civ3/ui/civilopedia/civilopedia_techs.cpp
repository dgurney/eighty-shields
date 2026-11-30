// The Civilopedia's entries of the techs (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/error_message.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/global.h"
#include "civ3/game/scenario.h"
#include "civ3/game/paths.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_large, "_LARGE");
CIV3_STRING(str_name_link, "$LINK<%s=%d>");

} // namespace source_literals
} // namespace

#include "civ3/crt/format.h"
#include "civ3/ui/civilopedia_records.h"

#include <algorithm>
#include <cstring>

#include "civ3/game/biq/tech.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::ui {

using namespace civilopedia_page;

namespace {

// The tops of one to four advances' boxes, by how many they are.
constexpr int32_t advance_tops[5][4] = {
    {}, {0x1c8}, {0x1ae, 0x1e2}, {0x195, 0x1c8, 0x1fa}, {0x17b, 0x1ae, 0x1e2, 0x216}};

// The heading of a row of what a tech allows, by the kind of its entries;
// none for the others'.
uint32_t row_label(int32_t kind) {
	switch (kind) {
	case CivilopediaEntry::bonus_resource:
	case CivilopediaEntry::luxury_resource:
	case CivilopediaEntry::strategic_resource: return labels::resources;
	case CivilopediaEntry::government: return labels::govts;
	case CivilopediaEntry::improvement: return labels::city_imps;
	case CivilopediaEntry::worker_job: return labels::actions;
	case CivilopediaEntry::unit: return labels::units_section;
	case CivilopediaEntry::great_wonder: return labels::gr_wonders;
	case CivilopediaEntry::small_wonder: return labels::sm_wonders;
	default: return 0;
	}
}

} // namespace

} // namespace civ3::ui

civ3::CivilopediaEntry* civ3::CivilopediaTech::delete_entry(uint32_t flags) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

void civ3::CivilopediaTech::destruct() {
	CivilopediaEntry* self = this;
	ui::civilopedia_page::destruct(self);
}

void civ3::CivilopediaTech::draw_page() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	civ3::FixedString<0x104> key_buffer{};
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	char* const key = key_buffer.ptr();
	ui::civilopedia_page::Page page(depth);
	Civilopedia* pedia = page.pedia;
	ScrollBar* rows_bar = &pedia->row_scroll, *columns_bar = &pedia->column_scroll;
	biq::Tech* tech = &civ3::the_scenario().techs[self->record];
	ui::civilopedia_page::record_at(self) = tech;
	page.head(self, 0x80002108);
	page.read_texts(self, reader, key);
	if (ui::civilopedia_page::Page::describes(self)) {
		static_cast<::civ3::Window*>(rows_bar)->close();
		static_cast<::civ3::Window*>(columns_bar)->close();
		pedia->page_scrolled = 0;
		page.paragraphs(self->more_lines, self->more_count);
		return;
	}
	const auto kind_of = [&](CivilopediaAllowed* n) -> int32_t { return pedia->entry(n->entry)->kind; };
	const auto next = [&](CivilopediaAllowed* n) { return static_cast<CivilopediaAllowed*>(n->next); };
	const auto first_allowed = [&] { return static_cast<CivilopediaAllowed*>(self->allowed); };

	// The techs it requires, in the box of as many.
	int32_t required = 0;
	while (required < 4 && tech->prerequisites[required] != -1) ++required;
	page.text_in(page.font(ui::civilopedia_page::heading_font), page.label(labels::requires_heading), 0x33, 0xf3);
	if (required) {
		page.draw_sprite(&pedia->advance_boxes[static_cast<int32_t>(static_cast<uint32_t>(4 - required) * 2)], 0x6e, 0x108);
		for (int32_t k = 0; k < required; ++k) {
			const int32_t place = pedia->link(CivilopediaEntry::tech, tech->prerequisites[k]);
			if (place != -1) page.link_at(place, 0x7d, ui::advance_tops[required][k] - 0x66, 3);
		}
	}

	// The techs it allows, the first run of them in its list: in the box
	// of as many, or more than four as their names, each a link.
	if (char* const text = page.label(labels::allows_heading))
		civ3::engine::surface_draw_text_right_with_font(page.surface, page.font(ui::civilopedia_page::heading_font), text, 0x1d6, 0xf3, static_cast<int32_t>(page.length(text)));
	CivilopediaAllowed* techs = first_allowed();
	while (techs && kind_of(techs) != CivilopediaEntry::tech) techs = next(techs);
	int32_t allowed = 0;
	for (CivilopediaAllowed* n = techs; n && kind_of(n) == CivilopediaEntry::tech; n = next(n)) ++allowed;
	if (allowed > 4) {
		int32_t y = 0x108;
		for (int32_t k = 0; k < allowed; ++k, techs = next(techs)) {
			civ3::temp_str()[0] = 0;
			civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_name_link.ptr(), civ3::crt::string_arg(pedia->entry(techs->entry)->name.ptr()), static_cast<int32_t>(static_cast<uint32_t>(techs->entry)));
			y = static_cast<int32_t>(civ3::engine::surface_draw_wrapped_right(page.surface, civ3::temp_str().ptr(), 0x1f4, y, 0x85));
		}
	} else if (allowed) {
		page.draw_sprite(&pedia->advance_boxes[static_cast<int32_t>(static_cast<uint32_t>(4 - allowed) * 2 + 1)], 0x11a, 0x108);
		for (int32_t k = 0; k < allowed; ++k, techs = next(techs))
			page.link_at(techs->entry, 0x16e, ui::advance_tops[allowed][k] - 0x66, 4);
	}
	draw_link(0xf5, 0x162, 5);

	// The rest of what it allows: a row per run of a kind, three rows of
	// four at a time, which the two scroll bars move.
	page.text_in(page.font(ui::civilopedia_page::heading_font), page.label(labels::allows_heading), 0x33, 0x20e);
	bool only_techs = true;
	int32_t rows = 0, widest = 0, run = 0, last = -1;
	for (CivilopediaAllowed* n = first_allowed(); n; n = next(n)) {
		const int32_t kind = kind_of(n);
		if (kind == CivilopediaEntry::tech) continue;
		only_techs = false;
		if (kind != last) {
			widest = std::max(widest, run);
			run = 0;
			++rows;
			last = kind;
		}
		++run;
	}
	widest = std::max(widest, run);
	if (!pedia->page_scrolled) {
		if (rows > 3) {
			civ3::ui::scroll_bar_defaults_large();
			rows_bar->set_range(0, rows - 3);
			static_cast<::civ3::Window*>(rows_bar)->open(0);
			pedia->row = 0;
		}
		if (widest > 4) {
			civ3::ui::scroll_bar_defaults_large();
			columns_bar->set_range(0, widest - 4);
			static_cast<::civ3::Window*>(columns_bar)->open(0);
			pedia->column = 0;
		}
		pedia->page_scrolled = 1;
	}
	// A run longer than the columns shown goes on as the next row.
	CivilopediaAllowed* n = first_allowed();
	while (n && kind_of(n) == CivilopediaEntry::tech) n = next(n);
	int32_t y = 0x227;
	for (int32_t row = 0; row < rows && row < pedia->row + 3; ++row) {
		page.plain_blue_links();
		const int32_t kind = kind_of(n);
		civ3::temp_str()[0] = 0;
		if (const uint32_t heading = ui::row_label(kind)) civ3::temp_str().assign(cstr::view((page.label(heading))));
		if (row >= pedia->row) page.text(civ3::temp_str().ptr(), 0x33, y + 3 + (row == pedia->row ? 1 : 0));
		int32_t x = 0x85;
		for (int32_t at = 0; at < pedia->column + 4 && kind_of(n) == kind; ++at) {
			if (row >= pedia->row && at >= pedia->column) {
				page.link_at(n->entry, x, y, 6);
				x += 0x64;
			}
			n = next(n);
			if (!n) break;
		}
		if (row >= pedia->row) y += 0x32;
	}

	page.plain_blue_links();
	const bool blank = page.blank(self);
	if (!blank) page.paragraphs(self->lines, self->line_count);
	if (only_techs) page.cover(0);
	if (blank) page.cover(1);
}

void civ3::CivilopediaTech::draw_link(int32_t x, int32_t y, int32_t style) {
	CivilopediaEntry* self = this;
	ui::civilopedia_page::Page page(0);
	char* const name = self->name.ptr();
	const auto set_font = [&] { civ3::engine::surface_set_font(page.surface, page.font(ui::civilopedia_page::heading_font), nullptr, nullptr, nullptr); };
	// The name in temp_str, cut until it fits with an ellipsis after it.
	const auto cut = [&] {
		for (uint32_t keep = page.length(name) - 1;; --keep) {
			civ3::temp_str().assign(cstr::view(name));
			civ3::temp_str().data()[static_cast<int32_t>(keep)] = 0;
			civ3::temp_str().append(::civ3::source_literals::str_ellipsis.get());
			if (page.text_width(civ3::temp_str().ptr()) <= 0x82) return;
		}
	};
	self->draw_icon(x, y, &the_civilopedia());
	switch (style) {
	case 1: {
		DrawingFont* default_font = page.surface->fonts[0];
		const int32_t top = (0x21 - default_font->baseline_height - page.baseline(ui::civilopedia_page::heading_font)) / 2;
		page.text_in(page.font(ui::civilopedia_page::heading_font), name, x + 0x25, top + y);
		page.format_number(labels::cost, static_cast<int32_t>(static_cast<uint32_t>(static_cast<biq::Tech*>(ui::civilopedia_page::record_at(self))->cost) * 10));
		page.text(civ3::temp_str().ptr(), x + 0x25, y + page.baseline(ui::civilopedia_page::heading_font) + top + 3);
		return;
	}
	case 2:
		page.text_in(page.font(ui::civilopedia_page::heading_font), name, x + 0x25, (0x24 - page.baseline(ui::civilopedia_page::heading_font)) / 2 + y);
		return;
	case 3:
		set_font();
		if (page.text_width(name) > 0x82) {
			cut();
			page.text_right(civ3::temp_str().ptr(), x + 0x24, y + 0x26);
		} else {
			page.text_right(name, x + 0x24, y + 0x26);
		}
		return;
	case 4:
		set_font();
		if (page.text_width(name) >= 0x82) {
			cut();
			page.text(civ3::temp_str().ptr(), x, y + 0x26);
		} else {
			page.text(name, x, y + 0x26);
		}
		return;
	case 5:
		set_font();
		page.fitted(name, x - 0x2e, y + 0x26, 0x82);
		return;
	default:
		set_font();
		page.text(name, x - page.text_width(name) / 2 + 0x13, y + 0x26);
		return;
	}
}

void civ3::CivilopediaTech::link_entry() {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t required = static_cast<biq::Tech*>(ui::civilopedia_page::record_at(self))->prerequisites[k];
		if (required == -1) return;
		ui::civilopedia_page::allow_by(self, CivilopediaEntry::tech, required);
	}
}

void civ3::CivilopediaTech::draw_picture(int32_t x, int32_t y) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	// The picture's sprite, where the original's frame has it; the calls
	// go below it.
	Sprite picture_storage{};
	Sprite* picture = &picture_storage;
	civ3::engine::sprite_construct(picture);
	civ3::ui::tech_picture(the_tech_tree().form(), self->record, picture);
	civ3::engine::sprite_draw(picture, ui::civilopedia_page::form_surface(), static_cast<uint32_t>(x + 1), static_cast<uint32_t>(y + 1), nullptr);
	civ3::engine::sprite_release(picture);
	ui::civilopedia_page::end_sprite(picture);
}

void civ3::CivilopediaTech::draw_icon(int32_t x, int32_t y, Form* form) {
	CivilopediaEntry* self = static_cast<civ3::CivilopediaEntry*>(this);
	ui::civilopedia_page::small_ground(form, x, y, 0x80004210);
	civ3::engine::sprite_draw(&tech_icons()[self->record], ui::civilopedia_page::window_surface(form), static_cast<uint32_t>(x + 2), static_cast<uint32_t>(y + 2), nullptr);
}

void civ3::CivilopediaTech::leave_page() {
	Civilopedia* pedia = &the_civilopedia();
	static_cast<::civ3::Window*>(&pedia->row_scroll)->close();
	pedia->row = 0;
	static_cast<::civ3::Window*>(&pedia->column_scroll)->close();
	pedia->column = 0;
	pedia->page_scrolled = 0;
}

// tech_picture(tech, sprite): the tech's large picture in `sprite`, 128 by
// 128, from the PediaIcons entry of its Civilopedia key and _LARGE, which
// the key's temp_str holds; a missing entry is the fatal
// PEDIAICONS_MISSING_ENTRY. Its `this` (the tech tree) is unread; its
// surface is a local 0x2c4 below the entry esp, as the original's.
void civ3::ui::tech_picture(Form*, int32_t tech, Sprite* sprite) {
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	civ3::engine::surface_construct(surface);
	civ3::temp_str().assign(civ3::the_scenario().techs[static_cast<uint32_t>(tech)].civilopedia.view());
	civ3::temp_str().append(::source_literals::str_large.get());
	const auto resolve = [&](const char* name) {
		return civ3::the_scenario().resolve(name, true);
	};
	if (!civ3::engine::text_open(resolve(::civ3::source_literals::str_pedia_icons.ptr()), civ3::temp_str().ptr())) {
		char* const line = civ3::engine::text_read_line();
		civ3::engine::pcx_read(surface, resolve(line), nullptr, 0, 0x100, 1);
		civ3::engine::sprite_copy_surface(sprite, surface, 0, 0, 0x80, 0x80, 1, 1);
		civ3::engine::surface_release(surface);
	} else {
		constexpr uint32_t none = 0xffffffffu;
		civ3::engine::text_param_string(0, resolve(::civ3::source_literals::str_pedia_icons.ptr()), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_string(1, civ3::temp_str().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::ui::error_message(::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
	}
	civ3::engine::surface_destruct(surface);
}
