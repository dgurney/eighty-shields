// The Civilopedia's entries (civ3/include/civ3/ui/civilopedia_entry.h).

#include "civ3/ui/civilopedia_entry.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style1);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(window_fill_rect);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

Civilopedia the_form(rc::Cpu& c) { return {c, globals::civilopedia}; }

// jgl's pixel format: 1 for RGB565.
uint32_t rgb565(rc::Cpu& c, uint32_t depth) { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4); }

// A line of a text read, a node of the heap's.
struct LineLayout {
	uint32_t unknown_0;
	uint32_t next;
	uint32_t unknown_8;
	uint32_t text;
};
struct Line : View<Line, LineLayout> {
	using View::View;
	CIV3_FIELDS(unknown_0, next, unknown_8, text)
};

} // namespace

gaddr<char> civilopedia_entry_name(rc::Cpu&, CivilopediaEntry self) { return self.name().addr; }
gaddr<char> civilopedia_entry_small_icon(rc::Cpu&, CivilopediaEntry self) { return self.small_icon().addr; }

void civilopedia_read_paragraphs(rc::Cpu& c, gaddr<const char> path, gaddr<const char> key, TextReader reader,
                                 gaddr<uint32_t> lines, gaddr<int32_t> count, uint8_t skip_first) {
	const auto open = [&](uint32_t file) { return call_method(c, civ3_text_reader_open, reader.addr, {file, key.addr}); };
	const auto alloc = [&](uint32_t size) { return direct<crt::operator_new>(c, size).addr; };
	const auto release = [&](uint32_t block) { direct<crt::operator_delete>(c, gaddr<void>(block)); };
	rc::wr32(c.mem, lines.addr, 0);
	uint32_t failed = open(path.addr);
	if (failed && !crt::same_ignoring_case(c, path.addr, globals::str_civilopedia_file))
		failed = open(globals::str_civilopedia_file);
	if (failed) return;
	// The lines, a list.
	uint32_t head = 0, tail = 0, total = 0;
	int32_t n = 0;
	for (;;) {
		const uint32_t line = call_method(c, civ3_text_reader_read_line, reader.addr);
		const uint32_t size = length(c, line);
		if (!size || rc::rd8(c.mem, line) == '#') break;
		++n;
		total += size;
		const Line node(c, alloc(0x10));
		if (head) Line(c, tail).next() = node.addr;
		else head = node.addr;
		node.next() = 0;
		tail = node.addr;
		node.text() = alloc(size + 1);
		copy_str(c, node.text(), line);
	}
	uint32_t first = head;
	if (skip_first) {
		if (!n) return;
		first = Line(c, head).next();
		--n;
	}
	if (!n) return;
	// Each paragraph's lines joined into its first.
	const uint32_t joined = alloc(total + u32(n));
	uint32_t at = first;
	for (int32_t i = 0; i < n; ++i) {
		const Line node(c, at);
		if (rc::rd8(c.mem, node.text()) == '^') {
			char* text = ptr(c, node.text());
			std::memmove(text, text + 1, std::strlen(text + 1) + 1);
		}
		rc::wr8(c.mem, joined, 0);
		while (node.next() && rc::rd8(c.mem, Line(c, node.next()).text()) != '^') {
			const Line next(c, node.next());
			if (!rc::rd8(c.mem, joined)) copy_str(c, joined, node.text());
			std::memcpy(ptr(c, joined + length(c, joined)), " ", 2);
			copy_str(c, joined + length(c, joined), next.text());
			release(next.text());
			node.next() = next.next().get();
			release(next.addr);
			--n;
		}
		if (rc::rd8(c.mem, joined)) {
			release(node.text());
			node.text() = alloc(length(c, joined) + 1);
			copy_str(c, node.text(), joined);
		}
		at = node.next();
	}
	release(joined);
	rc::wr32(c.mem, lines.addr, alloc(u32(n) * 4));
	rc::wr32(c.mem, count.addr, u32(n));
	if (skip_first && head) {
		const uint32_t skipped = head;
		head = Line(c, head).next();
		release(skipped);
	}
	for (int32_t i = 0; i < n; ++i) {
		const Line node(c, head);
		rc::wr32(c.mem, rc::rd32(c.mem, lines.addr) + 4 * u32(i), node.text());
		head = node.next();
		release(node.addr);
	}
}

void civilopedia_entry_sort_links(rc::Cpu& c, CivilopediaEntry self) {
	if (!self.links().get()) return;
	// The kinds in the order shown. Each kind's links are put before those
	// found earlier, and its first found is the one the next kind follows.
	enum { techs, governments, small_wonders, great_wonders, improvements, units, resources, worker_jobs, groups };
	uint32_t first[groups] = {}, last[groups] = {};
	const Civilopedia form = the_form(c);
	for (uint32_t at = self.links().get(); at;) {
		const CivilopediaLink link(c, at);
		const uint32_t next = link.next();
		int group = -1;
		switch (form.entry(link.entry()).kind().get()) {
		case CivilopediaEntry::bonus_resource:
		case CivilopediaEntry::luxury_resource:
		case CivilopediaEntry::strategic_resource: group = resources; break;
		case CivilopediaEntry::government: group = governments; break;
		case CivilopediaEntry::improvement: group = improvements; break;
		case CivilopediaEntry::tech: group = techs; break;
		case CivilopediaEntry::worker_job: group = worker_jobs; break;
		case CivilopediaEntry::unit: group = units; break;
		case CivilopediaEntry::great_wonder: group = great_wonders; break;
		case CivilopediaEntry::small_wonder: group = small_wonders; break;
		}
		if (group >= 0) {
			if (!first[group]) last[group] = at;
			link.next() = first[group];
			first[group] = at;
		}
		at = next;
	}
	uint32_t list = first[worker_jobs];
	for (int group = resources; group >= techs; --group)
		if (first[group]) {
			CivilopediaLink(c, last[group]).next() = list;
			list = first[group];
		}
	self.links().set(list);
}

void civilopedia_entry_draw_link(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, int32_t style) {
	const Civilopedia form = the_form(c);
	const uint32_t surface = form.surface(), temp = globals::temp_str;
	uint32_t name = self.name().addr;
	const auto width = [&](uint32_t text) { return static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {text})); };
	// The name in temp_str, cut a byte more each time and "..." after it,
	// until it is no wider than `room`.
	const auto cut = [&](int32_t room) {
		uint32_t end = temp + length(c, name) - 1;
		do {
			copy_str(c, temp, name);
			rc::wr8(c.mem, end--, 0);
			std::memcpy(ptr(c, temp + length(c, temp)), "...", 4);
		} while (width(temp) > room);
		name = temp;
	};
	call_virtual(c, self.addr, CivilopediaEntry::small_icon_slot, {u32(x), u32(y), form.addr});
	const uint32_t font = form.fonts()[2];
	call_method(c, civ3_surface_set_font, surface, {font, 0, 0, 0});
	switch (style) {
	case 1:
	case 2: {
		const int32_t spare = 0x21 - DrawingFont(c, Surface(c, surface).fonts()[0]).baseline_height() -
		                      DrawingFont(c, font).baseline_height();
		call_method(c, civ3_surface_draw_text_at, surface, {font, name, u32(x + 0x25), u32(spare / 2 + y), length(c, name)});
		break;
	}
	case 3:
		if (width(name) > 0x82) cut(0x82);
		call_method(c, civ3_surface_draw_text_right, surface, {name, u32(x + 0x24), u32(y + 0x26), length(c, name)});
		break;
	case 4:
		if (width(name) >= 0x82) cut(0x82);
		call_method(c, civ3_surface_draw_text, surface, {name, u32(x), u32(y + 0x26), length(c, name)});
		break;
	case 5:
		call_method(c, civ3_surface_draw_text_fit, surface, {name, u32(x - 0x2e), u32(y + 0x26), 0x5a});
		break;
	case 6:
		if (width(name) >= 0x5a) cut(0x5a);
		call_method(c, civ3_surface_draw_text_centered, surface, {name, u32(x - 0x1a), u32(y + 0x26), 0x5a, length(c, name)});
		break;
	default:
		call_method(c, civ3_surface_draw_text, surface, {name, u32(x - width(name) / 2 + 0x13), u32(y + 0x26), length(c, name)});
		break;
	}
}

namespace civilopedia {

void free_texts(rc::Cpu& c, CivilopediaEntry self) {
	const auto release = [&](uint32_t block) { direct<crt::operator_delete>(c, gaddr<void>(block)); };
	const auto free_lines = [&](Field<uint32_t> lines, Field<int32_t> count) {
		if (!lines) return;
		for (int32_t i = 0; i < count; ++i) release(rc::rd32(c.mem, lines + 4 * u32(i)));
		release(lines);
		lines = 0;
	};
	free_lines(self.text(), self.text_count());
	free_lines(self.description(), self.description_count());
	while (const uint32_t link = self.links().get()) {
		self.links().set(CivilopediaLink(c, link).next());
		release(link);
	}
}

void draw_head(rc::Cpu& c, uint32_t depth, CivilopediaEntry self, bool icon, int32_t name_y) {
	const Civilopedia form = the_form(c);
	const uint32_t surface = form.surface();
	method_at(c, depth, civ3_sprite_draw, form.bars()[u32(self.kind())].addr, {surface, 0x1a, 0x3c, 0});
	if (icon) virtual_at(c, depth, self.addr, CivilopediaEntry::large_icon_slot, {0x20a, 0x30});
	method_at(c, depth, civ3_surface_set_style0, surface, {rgb565(c, depth) == 1 ? 0x80008000 : 0x80004000, ~0u, 2, 2});
	const uint32_t name = self.name().addr;
	method_at(c, depth, civ3_surface_draw_text_at, surface, {form.fonts()[1], name, 0x33, u32(name_y), length(c, name)});
	rgb565(c, depth);
	method_at(c, depth, civ3_surface_set_style0, surface, {0x80000000, ~0u, 2, 2});
	rgb565(c, depth);
	method_at(c, depth, civ3_surface_set_style1, surface, {0x8000001f, ~0u, 2, 2});
	method_at(c, depth, civ3_surface_set_font, surface, {form.fonts()[3], form.fonts()[4], form.fonts()[5], form.fonts()[6]});
}

void read_texts(rc::Cpu& c, uint32_t depth, CivilopediaEntry self, uint32_t reader, uint32_t key, bool skip_first) {
	if (self.text_count() != -1 && self.description_count() != -1) return;
	const uint32_t path = the_form(c).texts_path().addr;
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_text_reader_init, reader, {0x400});
	method_at(c, depth, civ3_text_reader_open, reader, {path, 0});
	const auto read = [&](uint32_t section, Field<uint32_t> lines, Field<int32_t> count, bool skip) {
		direct_at<civilopedia_read_paragraphs>(c, depth, gaddr<const char>(path), gaddr<const char>(section), TextReader(c, reader),
		                                       gaddr<uint32_t>(lines.addr), gaddr<int32_t>(count.addr), uint8_t{skip});
	};
	if (self.text_count() == -1) read(self.key().addr, self.text(), self.text_count(), skip_first);
	if (self.description_count() == -1) {
		std::memcpy(ptr(c, key), "DESC_", 6);
		copy_str(c, key + 5, self.key().addr);
		read(key, self.description(), self.description_count(), false);
	}
	Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

int32_t draw_paragraphs(rc::Cpu& c, uint32_t depth, Field<uint32_t> lines, Field<int32_t> count, int32_t y) {
	const uint32_t surface = the_form(c).surface();
	for (int32_t i = 0; i < count; ++i) {
		const uint32_t line = rc::rd32(c.mem, lines + 4 * u32(i));
		y = static_cast<int32_t>(rc::rd8(c.mem, line) == '^'
		                             ? method_at(c, depth, civ3_surface_draw_text_fit, surface, {line + 1, 0x36, u32(y), 0x1a3})
		                             : method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {line, 0x36, u32(y), 0x1a3}));
	}
	return y;
}

void draw_picture(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t sprite, uint32_t path, int32_t side,
                  uint32_t to, int32_t x, int32_t y, bool sprite_first) {
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_sprite_construct, sprite);
	method_at(c, depth, civ3_surface_init, surface, {u32(side), u32(side), 0, 1, 0, 0});
	if (path) {
		const uint32_t file =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(path), true).addr;
		method_at(c, depth, civ3_pcx_read, surface, {file, 0, 0, 0x100, 1});
	}
	// The whole picture, its height asked first (none without its jgl
	// surface).
	const auto jgl = [&] { return Surface(c, surface).jgl_surface().get(); };
	const uint32_t height = jgl() ? virtual_at(c, depth, jgl(), jgl_surface::height) : 0;
	const uint32_t width = jgl() ? virtual_at(c, depth, jgl(), jgl_surface::width) : 0;
	method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, 0, 0, width, height, 1, 1});
	method_at(c, depth, civ3_sprite_draw, sprite, {to, u32(x), u32(y), 0});
	if (sprite_first) {
		method_at(c, depth, civ3_sprite_release, sprite);
		method_at(c, depth, civ3_surface_release, surface);
	} else {
		method_at(c, depth, civ3_surface_release, surface);
		method_at(c, depth, civ3_sprite_release, sprite);
	}
	Field<uint32_t>(c.mem, sprite) = globals::sprite_vtable;
	method_at(c, depth, civ3_sprite_release, sprite);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void draw_small_square(rc::Cpu& c, uint32_t depth, uint32_t form, int32_t x, int32_t y) {
	const uint32_t red = rgb565(c, depth) == 1 ? 0x8000f800 : 0x80007c00;
	method_at(c, depth, civ3_window_fill_rect, form, {u32(x), u32(y), 0x24, 0x24, red});
}

int8_t first_letter(const rc::Cpu& c, uint32_t name) {
	const auto* text = ptr<uint8_t>(c, name);
	const auto upper = [&](uint32_t i) { return crt::to_upper(text[i]); };
	uint32_t at = 0;
	for (; at < 4 && upper(at) == static_cast<uint8_t>("THE "[at]); ++at) {}
	return static_cast<int8_t>(upper(at == 4 ? 4 : 0));
}

} // namespace civilopedia

namespace {

// The icons' frames: the surface and the sprite, where the originals have
// them; the calls go below `depth`.
struct IconFrame {
	uint32_t depth, surface, sprite;
};
IconFrame large_icon_frame(const rc::Cpu& c) { return {0x2f4, c.esp - 0x2c4, c.esp - 0x2f0}; }
IconFrame small_icon_frame(const rc::Cpu& c) { return {0x2fc, c.esp - 0x2c4, c.esp - 0x2f0}; }

CivilopediaEntry delete_entry(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

} // namespace

CivilopediaEntry civilopedia_concept_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	direct<civilopedia_concept_destruct>(c, self);
	return delete_entry(c, self, flags);
}

void civilopedia_concept_destruct(rc::Cpu& c, CivilopediaEntry self) {
	self.vtable() = globals::civilopedia_concept_vtable;
	civilopedia::free_texts(c, self);
	self.vtable() = globals::civilopedia_entry_vtable;
}

void civilopedia_concept_draw(rc::Cpu& c, CivilopediaEntry self) {
	// The text reader and the description's key, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x27c;
	const uint32_t reader = c.esp - 0x228, key = c.esp - 0x268;
	civilopedia::draw_head(c, depth, self, true, 0x43);
	civilopedia::read_texts(c, depth, self, reader, key, self.kind() == CivilopediaEntry::concept_kind);
	if (self.shown_more() && self.description_count() != 0)
		civilopedia::draw_paragraphs(c, depth, self.description(), self.description_count(), 0x77);
	else civilopedia::draw_paragraphs(c, depth, self.text(), self.text_count(), 0x77);
}

void civilopedia_concept_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y) {
	const IconFrame f = large_icon_frame(c);
	const uint32_t path = self.large_icon().get().empty() ? globals::str_civilopedia_concepts_large : self.large_icon().addr;
	civilopedia::draw_picture(c, f.depth, f.surface, f.sprite, path, 0x80, the_form(c).surface(), x + 1, y + 1, false);
}

void civilopedia_concept_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t form) {
	const IconFrame f = small_icon_frame(c);
	civilopedia::draw_small_square(c, f.depth, form, x, y);
	const uint32_t path = self.small_icon().get().empty() ? globals::str_civilopedia_concepts_small : self.small_icon().addr;
	civilopedia::draw_picture(c, f.depth, f.surface, f.sprite, path, 0x20, form ? form + Form::surface_at : 0, x + 2, y + 2,
	                          false);
}

CivilopediaEntry civilopedia_invalid_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	direct<civilopedia_invalid_destruct>(c, self);
	return delete_entry(c, self, flags);
}

void civilopedia_invalid_destruct(rc::Cpu& c, CivilopediaEntry self) {
	self.vtable() = globals::civilopedia_invalid_vtable;
	civilopedia::free_texts(c, self);
	self.vtable() = globals::civilopedia_entry_vtable;
}

void civilopedia_invalid_draw(rc::Cpu& c, CivilopediaEntry self) {
	constexpr uint32_t depth = 0x27c;
	const uint32_t reader = c.esp - 0x228, key = c.esp - 0x268;
	civilopedia::draw_head(c, depth, self, false, 0x41);
	civilopedia::read_texts(c, depth, self, reader, key, self.kind() == CivilopediaEntry::concept_kind);
	int32_t y = civilopedia::draw_paragraphs(c, depth, self.text(), self.text_count(), 0x77);
	if (self.text_count() != 0) y += 0x14;
	civilopedia::draw_paragraphs(c, depth, self.description(), self.description_count(), y);
}

void civilopedia_invalid_draw_large_icon(rc::Cpu& c, CivilopediaEntry, int32_t x, int32_t y) {
	rgb565(c, 0);
	call_method(c, civ3_window_fill_rect, globals::civilopedia, {u32(x), u32(y), 0x82, 0x82, 0x80000000});
}

void civilopedia_invalid_draw_small_icon(rc::Cpu& c, CivilopediaEntry, int32_t x, int32_t y, uint32_t form) {
	civilopedia::draw_small_square(c, 0, form, x, y);
}

CivilopediaEntry civilopedia_entry_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	self.vtable() = globals::civilopedia_entry_vtable;
	return delete_entry(c, self, flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(civilopedia_entry_name, civ3::ui::civilopedia_entry_name);
CIV3_ADAPTER(civilopedia_entry_small_icon, civ3::ui::civilopedia_entry_small_icon);
CIV3_ADAPTER(civilopedia_read_paragraphs, civ3::ui::civilopedia_read_paragraphs);
CIV3_ADAPTER(civilopedia_entry_sort_links, civ3::ui::civilopedia_entry_sort_links);
CIV3_ADAPTER(civilopedia_entry_draw_link, civ3::ui::civilopedia_entry_draw_link);
CIV3_ADAPTER(civilopedia_concept_delete, civ3::ui::civilopedia_concept_delete);
CIV3_ADAPTER(civilopedia_concept_destruct, civ3::ui::civilopedia_concept_destruct);
CIV3_ADAPTER(civilopedia_concept_draw, civ3::ui::civilopedia_concept_draw);
CIV3_ADAPTER(civilopedia_concept_draw_large_icon, civ3::ui::civilopedia_concept_draw_large_icon);
CIV3_ADAPTER(civilopedia_concept_draw_small_icon, civ3::ui::civilopedia_concept_draw_small_icon);
CIV3_ADAPTER(civilopedia_invalid_delete, civ3::ui::civilopedia_invalid_delete);
CIV3_ADAPTER(civilopedia_invalid_destruct, civ3::ui::civilopedia_invalid_destruct);
CIV3_ADAPTER(civilopedia_invalid_draw, civ3::ui::civilopedia_invalid_draw);
CIV3_ADAPTER(civilopedia_invalid_draw_large_icon, civ3::ui::civilopedia_invalid_draw_large_icon);
CIV3_ADAPTER(civilopedia_invalid_draw_small_icon, civ3::ui::civilopedia_invalid_draw_small_icon);
CIV3_ADAPTER(civilopedia_entry_delete, civ3::ui::civilopedia_entry_delete);
