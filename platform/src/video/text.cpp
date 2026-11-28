// Fonts (platform/text.h): TrueType fonts rendered with FreeType, aiming to
// reproduce the metrics and glyph placement of Windows' TrueType rasteriser,
// and text drawn on surfaces (platform/surface.h).
//
// The game loads LSANS.TTF ("Lucida Sans") and asks for sizes 6..42 px in 8
// styles; bold and italic are synthesised, as Windows does when a family has
// only a regular face.

#include "surface_internal.h"

#include "handles.h"

#include "platform/cp1252.h"
#include "platform/log.h"
#include "platform/text.h"
#include "platform/vfs.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_CACHE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_GASP_H
#include FT_MODULE_H

#include <cmath>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace platform::text {

namespace {

// FreeType's cache manager opens each font file once and keeps one FT_Size
// per pixel size for all the fonts that use it. g_ft_lock guards all
// FreeType state.
std::mutex g_ft_lock;
FT_Library g_ft = nullptr;
FTC_Manager g_cache = nullptr;
std::set<std::string> g_files; // host paths; an element's address is its FTC_FaceID
std::map<std::string, const std::string*> g_families; // lower-case family -> file
const std::string* g_fallback = nullptr;

FTC_FaceID face_id(const std::string* file) { return const_cast<std::string*>(file); }

FT_Error open_face(FTC_FaceID id, FT_Library lib, FT_Pointer, FT_Face* face) {
	return FT_New_Face(lib, static_cast<const std::string*>(id)->c_str(), 0, face);
}

void ft_init() {
	if (g_ft) return;
	if (FT_Init_FreeType(&g_ft)) platform::fatal("FreeType initialisation failed");
	// The v35 interpreter hints like GDI's classic TrueType rasteriser.
	FT_UInt v = 35;
	FT_Property_Set(g_ft, "truetype", "interpreter-version", &v);
	// Room for all the sizes the game uses (6..42 px).
	if (FTC_Manager_New(g_ft, 0, 64, 0, open_face, nullptr, &g_cache)) platform::fatal("FreeType cache initialisation failed");
}

FT_Face lookup_face(const std::string* file) {
	FT_Face face;
	return FTC_Manager_LookupFace(g_cache, face_id(file), &face) ? nullptr : face;
}

// Registers a font file under its family name; returns the family name.
std::string register_file(const std::string& host_path) {
	ft_init();
	const std::string* file = &*g_files.insert(host_path).first;
	const FT_Face face = lookup_face(file);
	if (!face || !face->family_name) return {};
	g_families[platform::cp1252::to_lower(face->family_name)] = file;
	if (!g_fallback) g_fallback = file;
	PLATFORM_DEBUG("font family '%s' -> %s", face->family_name, file->c_str());
	return face->family_name;
}

} // namespace

struct FontImpl {
	struct Glyph {
		int32_t left = 0, top = 0, width = 0, rows = 0, advance = 0;
		std::vector<uint8_t> coverage; // width * rows, 0..255
	};
	const std::string* file = nullptr;
	int32_t ppem = 0;
	bool bold = false, italic = false, underline = false, antialias = true;
	int32_t ascent = 0, descent = 0, height = 0, internal_leading = 0, external_leading = 0;
	int32_t underline_pos = 0, underline_thickness = 1;
	// Rendered glyphs, by character and whether they are aliased. FreeType's
	// glyph caches can't hold them: they load glyphs with no way to embolden
	// or slant the outline first, which is how bold and italic are made. A
	// flat table, as measuring looks up every character of the game's
	// labels, many times a frame.
	std::array<std::unique_ptr<Glyph>, 512> glyphs;

	// Windows draws aliased text on surfaces of 8 bits a pixel or less;
	// elsewhere it smooths text unless the font's gasp table says not to.
	const Glyph& glyph(uint8_t ch, bool aliased) {
		aliased = aliased || !antialias;
		std::unique_ptr<Glyph>& cached = glyphs[ch | (aliased ? 0x100 : 0)];
		if (cached) return *cached;
		std::lock_guard lk(g_ft_lock);
		FTC_ScalerRec scaler{face_id(file), static_cast<FT_UInt>(ppem), static_cast<FT_UInt>(ppem), 1, 0, 0};
		FT_Size size;
		if (FTC_Manager_LookupSize(g_cache, &scaler, &size)) platform::fatal("cannot size font %s to %d px", file->c_str(), ppem);
		const FT_Face face = size->face;
		cached = std::make_unique<Glyph>();
		Glyph& g = *cached;
		const FT_UInt gi = FT_Get_Char_Index(face, platform::cp1252::to_unicode(ch));
		if (FT_Load_Glyph(face, gi, FT_LOAD_DEFAULT | (aliased ? FT_LOAD_TARGET_MONO : FT_LOAD_TARGET_NORMAL)) == 0) {
			FT_GlyphSlot slot = face->glyph;
			int32_t extra = 0;
			if (slot->format == FT_GLYPH_FORMAT_OUTLINE) {
				if (italic) {
					FT_Matrix shear{0x10000, 0x0366A, 0, 0x10000}; // ~12 degrees, like GDI's oblique
					FT_Outline_Transform(&slot->outline, &shear);
				}
				if (bold) {
					FT_Outline_EmboldenXY(&slot->outline, 64, 0);
					extra = 1;
				}
			}
			g.advance = static_cast<int32_t>((slot->advance.x + 32) >> 6) + extra;
			if (FT_Render_Glyph(slot, aliased ? FT_RENDER_MODE_MONO : FT_RENDER_MODE_NORMAL) == 0) {
				const FT_Bitmap& bm = slot->bitmap;
				g.left = slot->bitmap_left;
				g.top = slot->bitmap_top;
				g.width = static_cast<int32_t>(bm.width);
				g.rows = static_cast<int32_t>(bm.rows);
				g.coverage.resize(static_cast<size_t>(g.width) * g.rows);
				for (int32_t y = 0; y < g.rows; ++y) {
					const uint8_t* src = bm.buffer + static_cast<ptrdiff_t>(y) * bm.pitch;
					for (int32_t x = 0; x < g.width; ++x) {
						uint8_t v;
						if (bm.pixel_mode == FT_PIXEL_MODE_MONO) v = ((src[x >> 3] >> (7 - (x & 7))) & 1) ? 255 : 0;
						else v = src[x];
						g.coverage[static_cast<size_t>(y) * g.width + x] = v;
					}
				}
			}
		}
		return g;
	}

	// Aliased glyphs keep the smooth ones' advances, so text drawn on 8-bit
	// surfaces is as wide as it measures.
	int32_t advance(uint8_t ch) { return glyph(ch, false).advance; }

	int32_t text_width(std::string_view s) {
		int32_t w = 0;
		for (const char c : s) w += advance(static_cast<uint8_t>(c));
		return w;
	}
};

namespace {

struct FontObject {
	std::string face;
	int32_t height = 0;
	bool bold = false, italic = false, underline = false;
	// Made on first use, of the files loaded by then.
	std::unique_ptr<FontImpl> impl;
};

video::Handles<FontObject> g_fonts{0x04020000};

std::unique_ptr<FontImpl> make_impl(const FontObject& font) {
	std::lock_guard lk(g_ft_lock);
	ft_init();
	if (!g_fallback) {
		// The game's own font is always available as a fallback.
		register_file(platform::vfs::to_host(std::string(platform::vfs::kInstallRoot) + "\\Conquests\\LSANS.TTF").value().string());
	}
	const std::string* file = g_fallback;
	if (auto it = g_families.find(platform::cp1252::to_lower(font.face)); it != g_families.end()) file = it->second;
	else PLATFORM_DEBUG("font '%s' not available, using %s", font.face.c_str(), file ? file->c_str() : "none");
	const FT_Face face = file ? lookup_face(file) : nullptr;
	if (!face) {
		PLATFORM_ERROR("cannot load a font for '%s'", font.face.c_str());
		return nullptr;
	}
	auto f = std::make_unique<FontImpl>();
	f->file = file;
	const int32_t upem = face->units_per_EM;
	const TT_OS2* os2 = static_cast<TT_OS2*>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
	const TT_HoriHeader* hhea = static_cast<TT_HoriHeader*>(FT_Get_Sfnt_Table(face, FT_SFNT_HHEA));
	const int32_t win_asc = os2 ? os2->usWinAscent : face->ascender;
	const int32_t win_desc = os2 ? os2->usWinDescent : -face->descender;
	f->ppem = std::max(font.height ? font.height : 12, 1);
	auto scale = [&](int32_t v) { return static_cast<int32_t>(std::lround(static_cast<double>(v) * f->ppem / upem)); };
	f->ascent = scale(win_asc);
	f->descent = scale(win_desc);
	f->height = f->ascent + f->descent;
	f->internal_leading = f->height - f->ppem;
	if (hhea) {
		const int32_t gap = hhea->Line_Gap - ((win_asc + win_desc) - (hhea->Ascender - hhea->Descender));
		f->external_leading = std::max(0, scale(gap));
	}
	f->bold = font.bold;
	f->italic = font.italic;
	f->underline = font.underline;
	f->underline_pos = -scale(face->underline_position);
	f->underline_thickness = std::max(1, scale(face->underline_thickness));
	// Windows' standard font smoothing follows the font's gasp table.
	FT_Int gasp = FT_Get_Gasp(face, static_cast<FT_UInt>(f->ppem));
	f->antialias = (gasp == FT_GASP_NO_TABLE) || (gasp & FT_GASP_DO_GRAY);
	return f;
}

// Null where no file can be loaded for its face, which is tried again at the
// next use.
FontImpl* impl_of(FontObject& font) {
	if (!font.impl) font.impl = make_impl(font);
	return font.impl.get();
}

// The font that measures for `font`: the system font where it does not exist.
FontImpl* measured(Font font) {
	FontObject* f = g_fonts.find(font);
	return impl_of(f ? *f : *g_fonts.find(system_font()));
}

} // namespace

bool load_file(const char* file) {
	const auto host = platform::vfs::to_host(file);
	if (!host) return false;
	std::lock_guard lk(g_ft_lock);
	return !register_file(host->string()).empty();
}

Font create(std::string_view face, int32_t height, bool bold, bool italic, bool underline) {
	auto f = std::make_unique<FontObject>();
	f->face = face;
	f->height = height;
	f->bold = bold;
	f->italic = italic;
	f->underline = underline;
	return g_fonts.add(std::move(f));
}

void destroy(Font font) {
	if (font != system_font()) g_fonts.remove(font);
}

Font system_font() {
	static const Font font = create("System", 16, false, false, false);
	return font;
}

Metrics metrics(Font font) {
	const FontImpl* f = measured(font);
	if (!f) return {};
	return {f->height, f->ascent, f->descent, f->internal_leading, f->external_leading};
}

int32_t measure(Font font, std::string_view text) {
	FontImpl* f = measured(font);
	return f ? f->text_width(text) : 0;
}

} // namespace platform::text

namespace platform::surface {

void set_font(Handle surface, text::Font font) {
	Surface* s = find(surface);
	if (s && text::g_fonts.find(font)) s->font = font;
}

void set_text_color(Handle surface, Color color) {
	if (Surface* s = find(surface)) s->color = color;
}

void draw_text(Handle surface, int32_t x, int32_t y, std::string_view text) {
	Surface* found = find(surface);
	if (!found) return;
	const Surface& surf = *found;
	text::FontObject* font = text::g_fonts.find(surf.font);
	if (!font) return;
	text::FontImpl* found_impl = text::impl_of(*font);
	if (!found_impl) return;
	text::FontImpl& fi = *found_impl;
	const int32_t width = fi.text_width(text);
	const int32_t baseline = y;

	const bool to_index = surf.bpp == 8;
	const Color& c = surf.color;
	const uint32_t fg = c.indexed ? 0 : uint32_t{c.red} << 16 | uint32_t{c.green} << 8 | c.blue;
	uint8_t fg_index = 0;
	if (to_index) fg_index = c.indexed ? (c.index < 256 ? static_cast<uint8_t>(c.index) : 0) : nearest_index(surf, fg);
	const Rect& clip = surf.clip;

	int32_t pen = x;
	for (const char ch : text) {
		const auto& g = fi.glyph(static_cast<uint8_t>(ch), to_index);
		const int32_t gx = pen + g.left, gy = baseline - g.top;
		for (int32_t yy = 0; yy < g.rows; ++yy) {
			const int32_t py = gy + yy;
			if (py < clip.top || py >= clip.bottom) continue;
			for (int32_t xx = 0; xx < g.width; ++xx) {
				const int32_t px = gx + xx;
				if (px < clip.left || px >= clip.right) continue;
				const uint32_t a = g.coverage[static_cast<size_t>(yy) * g.width + xx];
				if (!a) continue;
				if (to_index) { // aliased: coverage is 0 or 255
					surf.row(py)[px] = fg_index;
					continue;
				}
				if (a == 255) {
					write_pixel(surf, px, py, fg);
					continue;
				}
				const uint32_t bg = read_pixel(surf, px, py);
				auto mix = [&](int sh) {
					const uint32_t f = (fg >> sh) & 255, b = (bg >> sh) & 255;
					return ((b * (255 - a) + f * a + 127) / 255) << sh;
				};
				write_pixel(surf, px, py, mix(16) | mix(8) | mix(0));
			}
		}
		pen += fi.advance(static_cast<uint8_t>(ch));
	}
	if (fi.underline) {
		const int32_t top = baseline + fi.underline_pos;
		for (int32_t t = 0; t < fi.underline_thickness; ++t)
			for (int32_t xx = x; xx < x + width; ++xx)
				if (xx >= clip.left && xx < clip.right && top + t >= clip.top && top + t < clip.bottom) {
					if (to_index) surf.row(top + t)[xx] = fg_index;
					else write_pixel(surf, xx, top + t, fg);
				}
	}
}

} // namespace platform::surface
