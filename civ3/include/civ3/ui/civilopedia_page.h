// What the Civilopedia's entries of the scenario's records share (the
// resources', governments', buildings' and unit types',
// civ3/include/civ3/ui/civilopedia_records.h): a page's drawing on the form,
// an entry's pictures, its links to what it requires and its end.
#pragma once

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"

#include <algorithm>
#include <cstring>

CIV3_RECOMPILED(color_from_rgb);
CIV3_RECOMPILED(crt_isprint);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(resource_is_strategic);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_scaled);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style1);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(window_fill_rect);

namespace civ3::ui::civilopedia_page {

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
inline int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

constexpr uint32_t temp = globals::temp_str;
constexpr uint32_t black = 0x80000000, blue = 0x8000001f;
// The form's fonts by what the pages draw with them: a title's, a
// heading's and the text's, whose three styles follow it.
constexpr uint32_t title_font = 1, heading_font = 2, text_font = 3;

// A record's entry's record.
inline Field<uint32_t> record_at(CivilopediaEntry self) { return CivilopediaRecordEntry(self.mem, self.addr).record_at(); }

// The domestic advisor's icons of a tile's yields, which the pages show
// beside their numbers.
inline Sprite commerce_icon(const rc::Cpu& c) { return {c, globals::domestic_icons + Sprite::size}; }
inline Sprite shield_icon(const rc::Cpu& c) { return {c, globals::domestic_icons + 3 * Sprite::size}; }
inline Sprite food_icon(const rc::Cpu& c) { return {c, globals::domestic_icons + 5 * Sprite::size}; }

// A resource's kind, as its entry's: asked of its record, a luxury first.
inline int32_t resource_kind(rc::Cpu& c, uint32_t depth, biq::Resource r) {
	if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, r.addr))) return CivilopediaEntry::luxury_resource;
	return static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_strategic, r.addr)) ? CivilopediaEntry::strategic_resource
	                                                                                      : CivilopediaEntry::bonus_resource;
}

inline biq::Resource resource(const rc::Cpu& c, int32_t r) {
	return Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(r)];
}

// A page being drawn on the form's surface. Its calls go below `depth`,
// under what its builder keeps in its frame.
struct Page {
	rc::Cpu& c;
	uint32_t depth;
	Civilopedia pedia;
	uint32_t surface;

	Page(rc::Cpu& cpu, uint32_t below)
	    : c(cpu), depth(below), pedia(cpu, globals::civilopedia), surface(pedia.form().surface().addr) {}

	uint32_t font(uint32_t k) const { return pedia.fonts()[k]; }
	int32_t baseline(uint32_t k) const { return DrawingFont(c, font(k)).baseline_height(); }
	uint32_t length(uint32_t text) const { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

	uint32_t label(uint32_t offset) const {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	}
	// jgl's IsRGB565, which chooses between a colour's two encodings.
	bool rgb565() const { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; }
	void text_colour(uint32_t rgb) const { method_at(c, depth, civ3_surface_set_style0, surface, {rgb, ~0u, 2, 2}); }
	void link_colour(uint32_t rgb) const { method_at(c, depth, civ3_surface_set_style1, surface, {rgb, ~0u, 2, 2}); }
	// The text's font and its three styles.
	void text_fonts() const {
		const uint32_t first = text_font;
		method_at(c, depth, civ3_surface_set_font, surface, {font(first), font(first + 1), font(first + 2), font(first + 3)});
	}
	// Blue links (the colour made from its parts) in the text's fonts.
	void blue_links() const {
		link_colour(call_at(c, depth, civ3_color_from_rgb, {0, 0, 0xff}));
		text_fonts();
	}
	// The same, the colour as it is, after jgl was asked its format for
	// nothing.
	void plain_blue_links() const {
		rgb565();
		link_colour(blue);
		text_fonts();
	}

	void draw_sprite(Sprite sprite, int32_t x, int32_t y) const {
		method_at(c, depth, civ3_sprite_draw, sprite.addr, {surface, u32(x), u32(y), 0});
	}
	// One of the pages' cover-ups, over what the page has nothing of.
	void cover(uint32_t k) const { draw_sprite(Sprite(c, globals::civilopedia_covers + Sprite::size * k), -0xac, -0xb); }
	// A text in a font, and in the surface's, where there is one.
	void text_in(uint32_t f, uint32_t text, int32_t x, int32_t y) const {
		if (text) method_at(c, depth, civ3_surface_draw_text_at, surface, {f, text, u32(x), u32(y), length(text)});
	}
	void text(uint32_t text, int32_t x, int32_t y) const {
		if (text) method_at(c, depth, civ3_surface_draw_text, surface, {text, u32(x), u32(y), length(text)});
	}
	void text_right(uint32_t text, int32_t x, int32_t y) const {
		method_at(c, depth, civ3_surface_draw_text_right, surface, {text, u32(x), u32(y), length(text)});
	}
	// A text on one line of a width from (x, y): the y after it.
	int32_t fitted(uint32_t text, int32_t x, int32_t y, int32_t width) const {
		return s32(method_at(c, depth, civ3_surface_draw_text_fit, surface, {text, u32(x), u32(y), u32(width)}));
	}
	int32_t text_width(uint32_t text) const { return s32(method_at(c, depth, civ3_surface_text_width, surface, {text})); }
	// A text wrapped to a width from (x, y): the y after it.
	int32_t wrapped(uint32_t text, int32_t x, int32_t y, int32_t width) const {
		return s32(method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {text, u32(x), u32(y), u32(width)}));
	}
	// An entry's paragraphs down the page from (x, y): each wrapped, or
	// fitted where it starts with '^', without it unless `keep_caret`. The y
	// after them.
	int32_t paragraphs_from(int32_t x, int32_t y, Field<uint32_t> lines, Field<int32_t> count, bool keep_caret) const {
		for (int32_t i = 0; i < count; ++i) {
			const uint32_t line = rc::rd32(c.mem, lines + 4 * u32(i));
			const bool fitted = rc::rd8(c.mem, line) == '^';
			y = s32(method_at(c, depth, fitted ? civ3_surface_draw_text_fit : civ3_surface_draw_wrapped_at, surface,
			                  {fitted && !keep_caret ? line + 1 : line, u32(x), u32(y), 0x1a3}));
		}
		return y;
	}
	// The same from the page's top.
	void paragraphs(Field<uint32_t> lines, Field<int32_t> count, bool keep_caret = false, int32_t x = 0x36) const {
		paragraphs_from(x, 0x77, lines, count, keep_caret);
	}

	// "<label>: <number>".
	void format_number(uint32_t label_offset, int32_t v) const {
		rc::wr8(c.mem, temp, 0);
		const uint32_t name = label(label_offset);
		civ3::crt::format(c, temp, globals::str_label_number, civ3::crt::string_arg(c, name), static_cast<int32_t>(u32(v)));
	}
	// "<label>: " and a link named after the entry at `place`.
	void format_link(uint32_t label_offset, int32_t place) const {
		rc::wr8(c.mem, temp, 0);
		const uint32_t name = label(label_offset);
		civ3::crt::format(c, temp, globals::str_label_link,
			civ3::crt::string_arg(c, name),
			civ3::crt::string_arg(c, pedia.entry(place).name().addr),
			static_cast<int32_t>(u32(place)));
	}
	// An icon after temp_str's text, which starts at `x`, in the middle of
	// a line of the text's font at `y`.
	void icon_after_text(Sprite icon, int32_t x, int32_t y) const {
		const int32_t at = baseline(text_font) / 2 - icon.height() / 2 + y;
		draw_sprite(icon, text_width(temp) + x, at);
	}

	// The entry at `place` shown as a link at (x, y), its small picture and
	// its name, in a style of civilopedia_entry_draw_link's.
	void draw_link(int32_t place, int32_t x, int32_t y, int32_t style = 0) const {
		direct_at<civilopedia_entry_draw_link>(c, depth, pedia.entry(place), x, y, style);
	}
	// The picture's place made a link to the entry, one more of the
	// surface's. The page takes a link more than the surface has targets
	// for (0x28), so its last target is written over the first link's name.
	void add_link(int32_t place, int32_t x, int32_t y) const {
		const Surface s(c, surface);
		if (static_cast<int32_t>(s.link_count()) > 0x28) {
			import_at(c, depth, imports::MessageBoxA, {0, globals::str_links_limit, globals::str_warning, 0});
			return;
		}
		rc::wr32(c.mem, s.link_targets().addr + 4 * s.link_count(), u32(place));
		direct_at<region_map_add>(c, depth, RegionMap(c, surface + Surface::link_spots_at), s32(s.link_count()), 0, x, y,
		                          0x24, 0x24, gaddr<const char>(0u));
		++s.link_count();
	}
	void link_at(int32_t place, int32_t x, int32_t y, int32_t style = 0) const {
		draw_link(place, x, y, style);
		add_link(place, x, y);
	}

	// The bar of the entry's kind, and its name on it at `y` in the title's
	// colour (the one of the display's format).
	void bar(CivilopediaEntry self) const { draw_sprite(pedia.bars()[u32(self.kind())], 0x1a, 0x3c); }
	void title(CivilopediaEntry self, uint32_t rgb565_colour, uint32_t rgb555_colour, int32_t y) const {
		text_colour(rgb565() ? rgb565_colour : rgb555_colour);
		text_in(font(title_font), self.name().addr, 0x33, y);
		rgb565();
		text_colour(black);
	}
	// The page's head: the bar, the entry's large picture and its name at
	// `name_y`.
	void head(CivilopediaEntry self, uint32_t rgb565_colour, uint32_t rgb555_colour, int32_t name_y = 0x43) const {
		bar(self);
		virtual_at(c, depth, self.addr, CivilopediaEntry::picture_slot, {0x20a, 0x30});
		title(self, rgb565_colour, rgb555_colour, name_y);
	}

	// The entry's two texts read from the texts' file, where either is not
	// yet (-1): the key's section, without its first line for a kind of 0,
	// and DESC_<key>'s. `reader` and `key` are the builder's frame's text
	// reader and buffer for the key.
	void read_texts(CivilopediaEntry self, uint32_t reader, uint32_t key) const {
		if (self.line_count() != -1 && self.more_count() != -1) return;
		const uint32_t file = pedia.texts().addr;
		const auto read = [&](uint32_t section, uint32_t lines, uint32_t count, bool skip_first) {
			direct_at<civilopedia_entry_read_text>(c, depth, gaddr<const char>(file), gaddr<const char>(section),
			                                       TextReader(c, reader), gaddr<uint32_t>(lines), gaddr<int32_t>(count), skip_first);
		};
		method_at(c, depth, civ3_text_reader_construct, reader);
		method_at(c, depth, civ3_text_reader_init, reader, {0x400});
		method_at(c, depth, civ3_text_reader_open, reader, {file, 0});
		if (self.line_count() == -1) read(self.key().addr, self.lines().addr, self.line_count().addr, self.kind() == 0);
		if (self.more_count() == -1) {
			std::memcpy(ptr(c, key), "DESC_", 6);
			copy_str(c, key + 5, self.key().addr);
			read(key, self.more_lines().addr, self.more_count().addr, false);
		}
		Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
	}
	// Whether none of the text's lines has something to show: a printable
	// character that is no mark of the text's.
	bool blank(CivilopediaEntry self) const {
		for (int32_t i = 0; i < self.line_count(); ++i) {
			const uint32_t line = rc::rd32(c.mem, self.lines() + 4 * u32(i));
			if (!line) continue;
			const uint32_t n = length(line);
			for (uint32_t k = 0; k < n; ++k) {
				const auto ch = static_cast<int8_t>(rc::rd8(c.mem, line + k));
				if (call_at(c, depth, civ3_crt_isprint, {u32(ch)}) && !std::strchr("^{}[]", ch)) return false;
			}
		}
		return true;
	}
	// Whether the page shows the second text rather than the entry's facts.
	static bool describes(CivilopediaEntry self) { return self.shown_more() && self.more_count() != 0; }
};

// The frame of a page's builder: its text reader and, 0x40 or 0x50 bytes
// below it, the buffer of a section's key, where the originals have them.
constexpr uint32_t reader_at = 0x228;

// `self` put first in the list of what the entry at `place` allows.
inline void allow(rc::Cpu& c, CivilopediaEntry self, int32_t place) {
	const CivilopediaEntry needed = Civilopedia(c, globals::civilopedia).entry(place);
	const int32_t mine = self.place();
	const CivilopediaAllowed added(c, direct<crt::operator_new>(c, 0x10u).addr);
	added.entry() = mine;
	added.next().set(needed.allowed().get());
	needed.allowed().set(added.addr);
	++needed.allowed_count();
}
// The same in the list of a kind's `index`th record's entry, where the
// record is one (not -1) and has an entry.
inline void allow_by(rc::Cpu& c, CivilopediaEntry self, int32_t kind, int32_t index) {
	if (index == -1) return;
	const int32_t place = Civilopedia(c, globals::civilopedia).link(kind, index);
	if (place != -1) allow(c, self, place);
}

// An entry's lines and their arrays freed, its text's then its second
// text's.
inline void free_texts(rc::Cpu& c, CivilopediaEntry self) {
	const auto free = [&](uint32_t block) { direct<crt::operator_delete>(c, gaddr<void>(block)); };
	const auto free_paragraphs = [&](Field<uint32_t> lines, Field<int32_t> count) {
		if (!lines) return;
		for (int32_t i = 0; i < count; ++i) free(rc::rd32(c.mem, lines + 4 * u32(i)));
		free(lines);
		lines = 0;
	};
	free_paragraphs(self.lines(), self.line_count());
	free_paragraphs(self.more_lines(), self.more_count());
}
// Its list of what it allows freed.
inline void free_allowed(rc::Cpu& c, CivilopediaEntry self) {
	while (const uint32_t first = self.allowed().get()) {
		self.allowed().set(CivilopediaAllowed(c, first).next().get());
		direct<crt::operator_delete>(c, gaddr<void>(first));
	}
}
// An entry's end: its texts and its list of what it allows freed; `vtable`
// its class's while it does, then the base's.
inline void destruct(rc::Cpu& c, CivilopediaEntry self, uint32_t vtable) {
	self.vtable() = vtable;
	free_texts(c, self);
	free_allowed(c, self);
	self.vtable() = globals::civilopedia_entry_vtable;
}

// The frame of a picture's drawing: the surface its file is read into and
// the sprite cut from it, where the originals have them, and the depth
// their calls go below.
constexpr uint32_t icon_depth = 0x300, icon_surface_at = 0x2c4, icon_sprite_at = 0x2f0;

// A picture file read whole into `sprite` through `surface`: its height
// asked first, none without the surface's jgl surface.
inline void cut_whole(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t sprite, uint32_t name) {
	const uint32_t path =
	    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
	method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1});
	const auto jgl = [&] { return Surface(c, surface).jgl_surface().get(); };
	const uint32_t height = jgl() ? virtual_at(c, depth, jgl(), jgl_surface::height) : 0;
	const uint32_t width = jgl() ? virtual_at(c, depth, jgl(), jgl_surface::width) : 0;
	method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, 0, 0, width, height, 1, 1});
}

// The frame's sprite's end as the compiler wrote it for one that is a
// local: its class's vtable back, then its release.
inline void end_sprite(rc::Cpu& c, uint32_t depth, uint32_t sprite) {
	Field<uint32_t>(c.mem, sprite) = globals::sprite_vtable;
	method_at(c, depth, civ3_sprite_release, sprite);
}

// A picture file drawn whole at (x, y) of `target`, read through a surface
// of `side` pixels square.
inline void draw_file_sized(rc::Cpu& c, uint32_t name, uint32_t side, uint32_t target, int32_t x, int32_t y) {
	const uint32_t surface = c.esp - icon_surface_at, sprite = c.esp - icon_sprite_at;
	method_at(c, icon_depth, civ3_surface_construct, surface);
	method_at(c, icon_depth, civ3_sprite_construct, sprite);
	method_at(c, icon_depth, civ3_surface_init, surface, {side, side, 0, 1, 0, 0});
	cut_whole(c, icon_depth, surface, sprite, name);
	method_at(c, icon_depth, civ3_sprite_draw, sprite, {target, u32(x), u32(y), 0});
	method_at(c, icon_depth, civ3_surface_release, surface);
	method_at(c, icon_depth, civ3_sprite_release, sprite);
	end_sprite(c, icon_depth, sprite);
	method_at(c, icon_depth, civ3_surface_destruct, surface);
}
inline void draw_file(rc::Cpu& c, uint32_t name, uint32_t target, int32_t x, int32_t y) {
	draw_file_sized(c, name, 0x80, target, x, y);
}

// A sprite drawn to a square of `size` at (x, y) of `target`, scaled from
// the longer of its sides.
inline void draw_scaled(rc::Cpu& c, Sprite sprite, uint32_t target, int32_t x, int32_t y, uint32_t size) {
	const int32_t height = sprite.height(), width = sprite.width();
	call_method(c, civ3_sprite_draw_scaled, sprite.addr, {target, u32(x), u32(y), size, size, u32(std::max(height, width)), 0});
}

// The form's surface, where the large pictures go, and a window's (none
// of none), where the small ones go.
inline uint32_t form_surface(const rc::Cpu& c) { return Civilopedia(c, globals::civilopedia).form().surface().addr; }
inline uint32_t window_surface(uint32_t window) { return window ? window + Form::surface_at : 0; }

// The square behind a small picture, in one of a colour's two encodings.
inline void small_ground(rc::Cpu& c, uint32_t window, int32_t x, int32_t y, uint32_t rgb565_colour, uint32_t rgb555_colour) {
	const bool rgb565 = call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4) == 1;
	call_method(c, civ3_window_fill_rect, window, {u32(x), u32(y), 0x24, 0x24, rgb565 ? rgb565_colour : rgb555_colour});
}

// An entry deleted: destructed by its class's `Destruct`, and freed where
// `flags` say so.
template <auto Destruct> CivilopediaEntry delete_entry(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	direct<Destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

} // namespace civ3::ui::civilopedia_page
