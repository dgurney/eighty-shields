// The Civilopedia's entries of the techs (civ3/include/civ3/ui/civilopedia_records.h).

#include "civ3/crt/format.h"
#include "civ3/ui/civilopedia_records.h"

#include <algorithm>
#include <cstring>

#include "civ3/game/biq/tech.h"
#include "civ3/game/labels.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/scroll_bar.h"

CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(surface_draw_text_right_with_font);
CIV3_HAND_WRITTEN(surface_draw_wrapped_right);
CIV3_HAND_WRITTEN(tech_picture);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(error_message);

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

CivilopediaEntry civilopedia_tech_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	direct<civilopedia_tech_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void civilopedia_tech_destruct(rc::Cpu& c, CivilopediaEntry self) {
	destruct(c, self, globals::civilopedia_tech_vtable);
}

void civilopedia_tech_page(rc::Cpu& c, CivilopediaEntry self) {
	// The texts' reader and the second one's key, where the original's frame
	// has them; the calls go below them.
	constexpr uint32_t depth = 0x268;
	const uint32_t reader = c.esp - reader_at, key = c.esp - depth;
	const Page page(c, depth);
	const Civilopedia pedia = page.pedia;
	const uint32_t rows_bar = pedia.row_scroll().addr, columns_bar = pedia.column_scroll().addr;
	const biq::Tech tech = Ptr<biq::Tech>(c.mem, globals::scenario_techs)[u32(self.record())];
	record_at(self) = tech.addr;
	page.head(self, 0x80004208, 0x80002108);
	page.read_texts(self, reader, key);
	if (Page::describes(self)) {
		virtual_at(c, depth, rows_bar, Window::close);
		virtual_at(c, depth, columns_bar, Window::close);
		pedia.page_scrolled() = 0;
		page.paragraphs(self.more_lines(), self.more_count());
		return;
	}
	const auto kind_of = [&](CivilopediaAllowed n) -> int32_t { return pedia.entry(n.entry()).kind(); };
	const auto next = [&](CivilopediaAllowed n) { return CivilopediaAllowed(c, n.next().get()); };
	const auto first_allowed = [&] { return CivilopediaAllowed(c, self.allowed().get()); };

	// The techs it requires, in the box of as many.
	int32_t required = 0;
	while (required < 4 && tech.prerequisites()[u32(required)] != -1) ++required;
	page.text_in(page.font(heading_font), page.label(labels::requires_heading), 0x33, 0xf3);
	if (required) {
		page.draw_sprite(pedia.advance_boxes()[u32(4 - required) * 2], 0x6e, 0x108);
		for (int32_t k = 0; k < required; ++k) {
			const int32_t place = pedia.link(CivilopediaEntry::tech, tech.prerequisites()[u32(k)]);
			if (place != -1) page.link_at(place, 0x7d, advance_tops[required][k] - 0x66, 3);
		}
	}

	// The techs it allows, the first run of them in its list: in the box
	// of as many, or more than four as their names, each a link.
	if (const uint32_t text = page.label(labels::allows_heading))
		method_at(c, depth, civ3_surface_draw_text_right_with_font, page.surface,
		          {page.font(heading_font), text, 0x1d6, 0xf3, page.length(text)});
	CivilopediaAllowed techs = first_allowed();
	while (techs && kind_of(techs) != CivilopediaEntry::tech) techs = next(techs);
	int32_t allowed = 0;
	for (CivilopediaAllowed n = techs; n && kind_of(n) == CivilopediaEntry::tech; n = next(n)) ++allowed;
	if (allowed > 4) {
		int32_t y = 0x108;
		for (int32_t k = 0; k < allowed; ++k, techs = next(techs)) {
			rc::wr8(c.mem, temp, 0);
			civ3::crt::format(c, temp, globals::str_name_link,
				civ3::crt::string_arg(c, pedia.entry(techs.entry()).name().addr),
				static_cast<int32_t>(u32(techs.entry())));
			y = s32(method_at(c, depth, civ3_surface_draw_wrapped_right, page.surface, {temp, 0x1f4, u32(y), 0x85}));
		}
	} else if (allowed) {
		page.draw_sprite(pedia.advance_boxes()[u32(4 - allowed) * 2 + 1], 0x11a, 0x108);
		for (int32_t k = 0; k < allowed; ++k, techs = next(techs))
			page.link_at(techs.entry(), 0x16e, advance_tops[allowed][k] - 0x66, 4);
	}
	direct_at<civilopedia_tech_draw_link>(c, depth, self, 0xf5, 0x162, 5);

	// The rest of what it allows: a row per run of a kind, three rows of
	// four at a time, which the two scroll bars move.
	page.text_in(page.font(heading_font), page.label(labels::allows_heading), 0x33, 0x20e);
	bool only_techs = true;
	int32_t rows = 0, widest = 0, run = 0, last = -1;
	for (CivilopediaAllowed n = first_allowed(); n; n = next(n)) {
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
	if (!pedia.page_scrolled()) {
		if (rows > 3) {
			call_at(c, depth, civ3_scroll_bar_defaults_large);
			direct_at<scroll_bar_set_range>(c, depth, ScrollBar(c, rows_bar), 0, rows - 3);
			virtual_at(c, depth, rows_bar, Window::open, {0});
			pedia.row() = 0;
		}
		if (widest > 4) {
			call_at(c, depth, civ3_scroll_bar_defaults_large);
			direct_at<scroll_bar_set_range>(c, depth, ScrollBar(c, columns_bar), 0, widest - 4);
			virtual_at(c, depth, columns_bar, Window::open, {0});
			pedia.column() = 0;
		}
		pedia.page_scrolled() = 1;
	}
	// A run longer than the columns shown goes on as the next row.
	CivilopediaAllowed n = first_allowed();
	while (n && kind_of(n) == CivilopediaEntry::tech) n = next(n);
	int32_t y = 0x227;
	for (int32_t row = 0; row < rows && row < pedia.row() + 3; ++row) {
		page.plain_blue_links();
		const int32_t kind = kind_of(n);
		rc::wr8(c.mem, temp, 0);
		if (const uint32_t heading = row_label(kind)) copy_str(c, temp, page.label(heading));
		if (row >= pedia.row()) page.text(temp, 0x33, y + 3 + (row == pedia.row() ? 1 : 0));
		int32_t x = 0x85;
		for (int32_t at = 0; at < pedia.column() + 4 && kind_of(n) == kind; ++at) {
			if (row >= pedia.row() && at >= pedia.column()) {
				page.link_at(n.entry(), x, y, 6);
				x += 0x64;
			}
			n = next(n);
			if (!n) break;
		}
		if (row >= pedia.row()) y += 0x32;
	}

	page.plain_blue_links();
	const bool blank = page.blank(self);
	if (!blank) page.paragraphs(self.lines(), self.line_count());
	if (only_techs) page.cover(0);
	if (blank) page.cover(1);
}

void civilopedia_tech_draw_link(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, int32_t style) {
	const Page page(c, 0);
	const uint32_t name = self.name().addr;
	const auto set_font = [&] { call_method(c, civ3_surface_set_font, page.surface, {page.font(heading_font), 0, 0, 0}); };
	// The name in temp_str, cut until it fits with an ellipsis after it.
	const auto cut = [&] {
		for (uint32_t keep = page.length(name) - 1;; --keep) {
			copy_str(c, temp, name);
			rc::wr8(c.mem, temp + keep, 0);
			rc::wr32(c.mem, temp + page.length(temp), rc::rd32(c.mem, globals::str_ellipsis));
			if (page.text_width(temp) <= 0x82) return;
		}
	};
	self.call_virtual(c, CivilopediaEntry::icon_slot, {u32(x), u32(y), globals::civilopedia});
	switch (style) {
	case 1: {
		const uint32_t default_font = Surface(c, page.surface).fonts()[0];
		const int32_t top = (0x21 - DrawingFont(c, default_font).baseline_height() - page.baseline(heading_font)) / 2;
		page.text_in(page.font(heading_font), name, x + 0x25, top + y);
		page.format_number(labels::cost, s32(u32(biq::Tech(c, record_at(self)).cost()) * 10));
		page.text(temp, x + 0x25, y + page.baseline(heading_font) + top + 3);
		return;
	}
	case 2:
		page.text_in(page.font(heading_font), name, x + 0x25, (0x24 - page.baseline(heading_font)) / 2 + y);
		return;
	case 3:
		set_font();
		if (page.text_width(name) > 0x82) {
			cut();
			page.text_right(temp, x + 0x24, y + 0x26);
		} else {
			page.text_right(name, x + 0x24, y + 0x26);
		}
		return;
	case 4:
		set_font();
		if (page.text_width(name) >= 0x82) {
			cut();
			page.text(temp, x, y + 0x26);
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

void civilopedia_tech_link(rc::Cpu& c, CivilopediaEntry self) {
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t required = biq::Tech(c, record_at(self)).prerequisites()[k];
		if (required == -1) return;
		allow_by(c, self, CivilopediaEntry::tech, required);
	}
}

void civilopedia_tech_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	// The picture's sprite, where the original's frame has it; the calls
	// go below it.
	constexpr uint32_t depth = 0x38;
	const uint32_t picture = c.esp - depth;
	method_at(c, depth, civ3_sprite_construct, picture);
	method_at(c, depth, civ3_tech_picture, globals::tech_tree, {u32(self.record()), picture});
	method_at(c, depth, civ3_sprite_draw, picture, {form_surface(c), u32(x + 1), u32(y + 1), 0});
	method_at(c, depth, civ3_sprite_release, picture);
	end_sprite(c, depth, picture);
}

void civilopedia_tech_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t form) {
	small_ground(c, form, x, y, 0x80008410, 0x80004210);
	const uint32_t icons = rc::rd32(c.mem, globals::tech_icons);
	call_method(c, civ3_sprite_draw, icons + Sprite::size * u32(self.record()),
	            {window_surface(form), u32(x + 2), u32(y + 2), 0});
}

void civilopedia_tech_leave(rc::Cpu& c, CivilopediaEntry) {
	const Civilopedia pedia(c, globals::civilopedia);
	pedia.row_scroll().call_virtual(c, Window::close);
	pedia.row() = 0;
	pedia.column_scroll().call_virtual(c, Window::close);
	pedia.column() = 0;
	pedia.page_scrolled() = 0;
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_tech_delete, civ3::ui::civilopedia_tech_delete);
CIV3_ADAPTER(civilopedia_tech_destruct, civ3::ui::civilopedia_tech_destruct);
CIV3_ADAPTER(civilopedia_tech_page, civ3::ui::civilopedia_tech_page);
CIV3_ADAPTER(civilopedia_tech_draw_link, civ3::ui::civilopedia_tech_draw_link);
CIV3_ADAPTER(civilopedia_tech_link, civ3::ui::civilopedia_tech_link);
CIV3_ADAPTER(civilopedia_tech_picture, civ3::ui::civilopedia_tech_picture);
CIV3_ADAPTER(civilopedia_tech_icon, civ3::ui::civilopedia_tech_icon);
CIV3_ADAPTER(civilopedia_tech_leave, civ3::ui::civilopedia_tech_leave);

// tech_picture(tech, sprite): the tech's large picture in `sprite`, 128 by
// 128, from the PediaIcons entry of its Civilopedia key and _LARGE, which
// the key's temp_str holds; a missing entry is the fatal
// PEDIAICONS_MISSING_ENTRY. Its `this` (the tech tree) is unread; its
// surface is a local 0x2c4 below the entry esp, as the original's.
CIV3_THISCALL(tech_picture, 2) {
	const int32_t tech = static_cast<int32_t>(A(0));
	const uint32_t sprite = A(1), surface = c.esp - 0x2c4;
	constexpr uint32_t depth = 0x2cc, inner = 0x2c4;
	civ3::method_at(c, depth, civ3_surface_construct, surface);
	char* const key = civ3::ptr(c, civ3::globals::temp_str);
	key[0] = 0;
	std::strcat(key, civ3::ptr(c, civ3::Ptr<civ3::biq::Tech>(c.mem, civ3::globals::scenario_techs)[static_cast<uint32_t>(tech)].civilopedia().addr));
	std::strcat(key, civ3::ptr(c, civ3::globals::str_large));
	const auto resolve = [&](uint32_t at, uint32_t name) {
		return civ3::method_at(c, at, civ3_scenario_resolve, civ3::globals::scenario, {name, 1});
	};
	if (!civ3::call_at(c, depth, civ3_text_open, {resolve(depth + 4, civ3::globals::str_pedia_icons), civ3::globals::temp_str})) {
		const uint32_t line = civ3::call_at(c, inner, civ3_text_read_line);
		civ3::method_at(c, inner, civ3_pcx_read, surface, {resolve(inner, line), 0, 0, 0x100, 1});
		civ3::method_at(c, inner, civ3_sprite_copy_surface, sprite, {surface, 0, 0, 0x80, 0x80, 1, 1});
		civ3::method_at(c, inner, civ3_surface_release, surface);
	} else {
		constexpr uint32_t none = 0xffffffffu;
		civ3::call_at(c, inner, civ3_text_param_string, {0, resolve(inner + 8, civ3::globals::str_pedia_icons), none, none});
		civ3::call_at(c, inner + 0x10, civ3_text_param_string, {1, civ3::globals::temp_str, none, none});
		civ3::call_at(c, inner + 0x20, civ3_error_message, {civ3::globals::str_pedia_icons_missing_entry, 1});
	}
	civ3::method_at(c, inner, civ3_surface_destruct, surface);
	return c.eax;
}
