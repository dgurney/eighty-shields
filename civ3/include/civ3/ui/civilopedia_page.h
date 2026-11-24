// What the Civilopedia's entries of the scenario's records share (the
// resources', governments', buildings' and unit types',
// civ3/include/civ3/ui/civilopedia_records.h): a page's drawing on the form,
// an entry's pictures, its links to what it requires and its end.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/source_literals.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "platform/dialog.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/regions.h"

#include <algorithm>
#include <cstring>

namespace civ3::ui::civilopedia_page {

CIV3_STRING(str_label_number, "%s: %d");
CIV3_STRING(str_label_link, "%s: $LINK<%s=%d>");
CIV3_STRING(str_links_limit, "Maximum hypertext links exceeded!");

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
inline int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

constexpr uint32_t black = 0x80000000, blue = 0x8000001f;
// The form's fonts by what the pages draw with them: a title's, a
// heading's and the text's, whose three styles follow it.
constexpr uint32_t title_font = 1, heading_font = 2, text_font = 3;

// A record's entry's record.
inline Field<uint32_t> record_at(CivilopediaEntry self) { return CivilopediaRecordEntry(self.mem, self.addr).record_at(); }

// The domestic advisor's icons of a tile's yields, which the pages show
// beside their numbers.
inline Sprite commerce_icon(const rc::Cpu& c) { return domestic_icons(c)[1]; }
inline Sprite shield_icon(const rc::Cpu& c) { return domestic_icons(c)[3]; }
inline Sprite food_icon(const rc::Cpu& c) { return domestic_icons(c)[5]; }

// A resource's kind, as its entry's: asked of its record, a luxury first.
inline int32_t resource_kind(rc::Cpu& c, uint32_t depth, biq::Resource r) {
	if (civ3::direct_at<civ3::biq::resource::is_luxury>(c, depth,
		civ3::biq::Resource(c, r.addr))) return CivilopediaEntry::luxury_resource;
	return static_cast<uint8_t>(civ3::direct_at<civ3::biq::resource::is_strategic>(c, depth,
		civ3::biq::Resource(c, r.addr))) ? CivilopediaEntry::strategic_resource
	                                                                                      : CivilopediaEntry::bonus_resource;
}

inline biq::Resource resource(const rc::Cpu& c, int32_t r) {
	return the_scenario(c).resources()[u32(r)];
}

// A page being drawn on the form's surface. Its calls go below `depth`,
// under what its builder keeps in its frame.
struct Page {
	rc::Cpu& c;
	uint32_t depth;
	Civilopedia pedia;
	Surface surface;

	Page(rc::Cpu& cpu, uint32_t below)
	    : c(cpu), depth(below), pedia(the_civilopedia(cpu)), surface(pedia.form().surface()) {}

	uint32_t font(uint32_t k) const { return pedia.fonts()[k]; }
	int32_t baseline(uint32_t k) const { return DrawingFont(c, font(k)).baseline_height(); }
	uint32_t length(uint32_t text) const { return static_cast<uint32_t>(::civ3::Bytes(c, text).str().size()); }

	uint32_t label(uint32_t offset) const {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			the_text_buffer(c), civ3::text_labels(c)[(offset) / 4].get()).addr;
	}
	// The pages' colours are RGB555's: the originals ask jgl's IsRGB565
	// (slot 0xb4) for each, even for black and for one of both formats,
	// which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	void text_colour(uint32_t rgb) const {
		direct_at<engine::surface_set_style0>(c, depth, surface, rgb, ~0u, 2, 2);
	}
	void link_colour(uint32_t rgb) const {
		direct_at<engine::surface_set_style1>(c, depth, surface, rgb, ~0u, 2, 2);
	}
	// The text's font and its three styles.
	void text_fonts() const {
		const uint32_t first = text_font;
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
			civ3::DrawingFont(c, font(first)), civ3::DrawingFont(c, font(first + 1)),
			civ3::DrawingFont(c, font(first + 2)), civ3::DrawingFont(c, font(first + 3)));
	}
	// Blue links (the colour made from its parts) in the text's fonts.
	void blue_links() const {
		link_colour(direct_at<engine::color_from_rgb>(c, depth, 0, 0, 0xff));
		text_fonts();
	}
	// The same, the colour as it is.
	void plain_blue_links() const {
		link_colour(blue);
		text_fonts();
	}

	void draw_sprite(Sprite sprite, int32_t x, int32_t y) const {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, sprite,
			surface, u32(x), u32(y), civ3::Palette(c, 0));
	}
	// One of the pages' cover-ups, over what the page has nothing of.
	void cover(uint32_t k) const { draw_sprite(civilopedia_covers(c)[k], -0xac, -0xb); }
	// A text in a font, and in the surface's, where there is one.
	void text_in(uint32_t f, uint32_t text, int32_t x, int32_t y) const {
		if (text)
			direct_at<engine::surface_draw_text_at>(c, depth, surface, DrawingFont(c, f),
				gaddr<const char>(text), u32(x), u32(y), static_cast<int32_t>(length(text)));
	}
	void text(uint32_t text, int32_t x, int32_t y) const {
		if (text)
			direct_at<engine::surface_draw_text>(c, depth, surface, gaddr<const char>(text), u32(x), u32(y),
				static_cast<int32_t>(length(text)));
	}
	void text_right(uint32_t text, int32_t x, int32_t y) const {
		direct_at<engine::surface_draw_text_right>(c, depth, surface, gaddr<const char>(text), u32(x), u32(y),
			static_cast<int32_t>(length(text)));
	}
	// A text on one line of a width from (x, y): the y after it.
	int32_t fitted(uint32_t text, int32_t x, int32_t y, int32_t width) const {
		return s32(direct_at<engine::surface_draw_text_fit>(c, depth, surface, gaddr<const char>(text), x, y, width));
	}
	int32_t text_width(uint32_t text) const {
		return s32(direct_at<engine::surface_text_width>(c, depth, surface, gaddr<const char>(text)));
	}
	// A text wrapped to a width from (x, y): the y after it.
	int32_t wrapped(uint32_t text, int32_t x, int32_t y, int32_t width) const {
		return s32(direct_at<engine::surface_draw_wrapped_at>(c, depth, surface, gaddr<const char>(text), x, y, width));
	}
	// An entry's paragraphs down the page from (x, y): each wrapped, or
	// fitted where it starts with '^', without it unless `keep_caret`. The y
	// after them.
	int32_t paragraphs_from(int32_t x, int32_t y, Field<uint32_t> lines, Field<int32_t> count, bool keep_caret) const {
		for (int32_t i = 0; i < count; ++i) {
			const uint32_t line = Bytes(c, lines.get()).at<gaddr<const char>>(4 * u32(i)).get();
			const bool caret = Bytes(c, line).at<uint8_t>(0) == '^';
			const uint32_t text = caret && !keep_caret ? line + 1 : line;
			y = caret ? fitted(text, x, y, 0x1a3) : wrapped(text, x, y, 0x1a3);
		}
		return y;
	}
	// The same from the page's top.
	void paragraphs(Field<uint32_t> lines, Field<int32_t> count, bool keep_caret = false, int32_t x = 0x36) const {
		paragraphs_from(x, 0x77, lines, count, keep_caret);
	}

	// "<label>: <number>".
	void format_number(uint32_t label_offset, int32_t v) const {
		civ3::temp_str(c).bytes()[0] = 0;
		const uint32_t name = label(label_offset);
		civ3::crt::format(c, civ3::temp_str(c).addr, str_label_number.ptr().addr, civ3::crt::string_arg(c, name), static_cast<int32_t>(u32(v)));
	}
	// "<label>: " and a link named after the entry at `place`.
	void format_link(uint32_t label_offset, int32_t place) const {
		civ3::temp_str(c).bytes()[0] = 0;
		const uint32_t name = label(label_offset);
		civ3::crt::format(c, civ3::temp_str(c).addr, str_label_link.ptr().addr,
			civ3::crt::string_arg(c, name),
			civ3::crt::string_arg(c, pedia.entry(place).name().addr),
			static_cast<int32_t>(u32(place)));
	}
	// An icon after temp_str's text, which starts at `x`, in the middle of
	// a line of the text's font at `y`.
	void icon_after_text(Sprite icon, int32_t x, int32_t y) const {
		const int32_t at = baseline(text_font) / 2 - icon.height() / 2 + y;
		draw_sprite(icon, text_width(civ3::temp_str(c).addr) + x, at);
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
		if (static_cast<int32_t>(surface.link_count()) > 0x28) {
			platform_at<platform::dialog::message>(c, depth, 0, str_links_limit.ptr().addr,
				civ3::source_literals::str_warning.ptr().addr, 0);
			return;
		}
		surface.link_targets()[surface.link_count()] = place;
		direct_at<region_map_add>(c, depth, surface.link_spots(), s32(surface.link_count()), 0, x, y,
		                          0x24, 0x24, gaddr<const char>(0u));
		++surface.link_count();
	}
	void link_at(int32_t place, int32_t x, int32_t y, int32_t style = 0) const {
		draw_link(place, x, y, style);
		add_link(place, x, y);
	}

	// The bar of the entry's kind, and its name on it at `y` in the title's
	// colour.
	void bar(CivilopediaEntry self) const { draw_sprite(pedia.bars()[u32(self.kind())], 0x1a, 0x3c); }
	void title(CivilopediaEntry self, uint32_t colour, int32_t y) const {
		text_colour(colour);
		text_in(font(title_font), self.name().addr, 0x33, y);
		text_colour(black);
	}
	// The page's head: the bar, the entry's large picture and its name at
	// `name_y`.
	void head(CivilopediaEntry self, uint32_t colour, int32_t name_y = 0x43) const {
		bar(self);
		self.draw_picture_at(c, depth, 0x20a, 0x30);
		title(self, colour, name_y);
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
		civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, civ3::TextReader(c, reader));
		direct_at<engine::text_reader_init>(c, depth, TextReader(c, reader), 0x400);
		civ3::direct_at<civ3::engine::text_reader_open>(c, depth, civ3::TextReader(c, reader), file, 0);
		if (self.line_count() == -1) read(self.key().addr, self.lines().addr, self.line_count().addr, self.kind() == 0);
		if (self.more_count() == -1) {
			::civ3::Bytes(c, key).copy("DESC_", 6);
			::civ3::Bytes(c, key + 5).strcpy(::civ3::Bytes(c, self.key().addr));
			read(key, self.more_lines().addr, self.more_count().addr, false);
		}
		TextReader(c, reader).vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, civ3::TextReader(c, reader));
	}
	// Whether none of the text's lines has something to show: a printable
	// character that is no mark of the text's.
	bool blank(CivilopediaEntry self) const {
		for (int32_t i = 0; i < self.line_count(); ++i) {
			const uint32_t line = Bytes(c, self.lines()).at<gaddr<const char>>(4 * u32(i)).get();
			if (!line) continue;
			const uint32_t n = length(line);
			for (uint32_t k = 0; k < n; ++k) {
				const int8_t ch = Bytes(c, line).at<int8_t>(k);
				if (crt::is_print(c, ch) && !std::strchr("^{}[]", ch)) return false;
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
	const CivilopediaEntry needed = the_civilopedia(c).entry(place);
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
	const int32_t place = the_civilopedia(c).link(kind, index);
	if (place != -1) allow(c, self, place);
}

// An entry's lines and their arrays freed, its text's then its second
// text's.
inline void free_texts(rc::Cpu& c, CivilopediaEntry self) {
	const auto free = [&](uint32_t block) { direct<crt::operator_delete>(c, gaddr<void>(block)); };
	const auto free_paragraphs = [&](Field<uint32_t> lines, Field<int32_t> count) {
		if (!lines) return;
		for (int32_t i = 0; i < count; ++i) free(Bytes(c, lines.get()).at<gaddr<const char>>(4 * u32(i)).get());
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
inline void destruct(rc::Cpu& c, CivilopediaEntry self, Vtable vtable) {
	self.vtable() = vtable;
	free_texts(c, self);
	free_allowed(c, self);
	self.vtable() = CIV3_VTABLE(civilopedia_entry_vtable);
}

// The frame of a picture's drawing: the surface its file is read into and
// the sprite cut from it, where the originals have them, and the depth
// their calls go below.
constexpr uint32_t icon_depth = 0x300, icon_surface_at = 0x2c4, icon_sprite_at = 0x2f0;

// A picture file read whole into `sprite` through `surface`: its height
// asked first, none without the surface's jgl surface.
inline void cut_whole(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t sprite, uint32_t name) {
	const uint32_t path =
	    direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true).addr;
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface), path, 0, 0, 0x100, 1);
	const auto jgl = [&] { return engine::WindowSurface(c, Surface(c, surface).jgl_surface().get()); };
	const uint32_t height = jgl() ? jgl().height_at(c, depth) : 0;
	const uint32_t width = jgl() ? jgl().width_at(c, depth) : 0;
	direct_at<engine::sprite_copy_surface>(c, depth, Sprite(c, sprite), Surface(c, surface),
		0, 0, s32(width), s32(height), 1, 1);
}

// The frame's sprite's end as the compiler wrote it for one that is a
// local: its class's vtable back, then its release.
inline void end_sprite(rc::Cpu& c, uint32_t depth, uint32_t sprite) {
	civ3::Sprite(c, sprite).vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, civ3::Sprite(c, sprite));
}

// A picture file drawn whole at (x, y) of `target`, read through a surface
// of `side` pixels square.
inline void draw_file_sized(rc::Cpu& c, uint32_t name, uint32_t side, uint32_t target, int32_t x, int32_t y) {
	const Surface surface = Frame(c).local<Surface>(icon_surface_at);
	const Sprite sprite = Frame(c).local<Sprite>(icon_sprite_at);
	civ3::direct_at<civ3::engine::surface_construct>(c, icon_depth, surface);
	civ3::direct_at<civ3::engine::sprite_construct>(c, icon_depth, sprite);
	civ3::direct_at<civ3::engine::surface_init>(c, icon_depth, surface, side, side, 0, 1, 0, 0);
	cut_whole(c, icon_depth, surface.addr, sprite.addr, name);
	civ3::direct_at<civ3::engine::sprite_draw>(c, icon_depth, sprite, civ3::Surface(c, target),
		u32(x), u32(y), civ3::Palette(c, 0));
	civ3::direct_at<civ3::engine::surface_release>(c, icon_depth, surface);
	civ3::direct_at<civ3::engine::sprite_release>(c, icon_depth, sprite);
	end_sprite(c, icon_depth, sprite.addr);
	civ3::direct_at<civ3::engine::surface_destruct>(c, icon_depth, surface);
}
inline void draw_file(rc::Cpu& c, uint32_t name, uint32_t target, int32_t x, int32_t y) {
	draw_file_sized(c, name, 0x80, target, x, y);
}

// A sprite drawn to a square of `size` at (x, y) of `target`, scaled from
// the longer of its sides.
inline void draw_scaled(rc::Cpu& c, Sprite sprite, uint32_t target, int32_t x, int32_t y, uint32_t size) {
	const int32_t height = sprite.height(), width = sprite.width();
	direct<engine::sprite_draw_scaled>(c, sprite, Surface(c, target), u32(x), u32(y), size, size,
		u32(std::max(height, width)), Palette(c, 0));
}

// The form's surface, where the large pictures go, and a window's (none
// of none), where the small ones go.
inline uint32_t form_surface(const rc::Cpu& c) { return the_civilopedia(c).form().surface().addr; }
inline uint32_t window_surface(uint32_t window) { return window ? window + Form::surface_at : 0; }

// The square behind a small picture, in an RGB555 colour: the originals ask
// jgl's IsRGB565 (slot 0xb4), which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
inline void small_ground(rc::Cpu& c, uint32_t window, int32_t x, int32_t y, uint32_t colour) {
	direct<engine::window_fill_rect>(c, Form(c, window), u32(x), u32(y), 0x24, 0x24, colour);
}

// An entry deleted: destructed by its class's `Destruct`, and freed where
// `flags` say so.
template <auto Destruct> CivilopediaEntry delete_entry(rc::Cpu& c, CivilopediaEntry self, uint32_t flags) {
	direct<Destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

} // namespace civ3::ui::civilopedia_page
