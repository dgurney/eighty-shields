// GDI32 text: TrueType fonts rendered with FreeType, aiming to reproduce GDI
// metrics (TEXTMETRIC, extents) and glyph placement.
//
// The game registers LSANS.TTF ("Lucida Sans") through the old .fot route and
// asks for sizes 6..42 px in 8 styles; bold and italic are synthesised, as
// GDI does when a family has only a regular face.

#include "platform/surface.h"
#include "hle/gdi.h"

#include "platform/cp1252.h"
#include "platform/text.h"
#include "hle/user.h"
#include "hle/display.h"
#include "platform/vfs.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_CACHE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_GASP_H
#include FT_MODULE_H

#include <cerrno>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <set>

namespace hle::gdi {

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
	if (FT_Init_FreeType(&g_ft)) rc::fatal("FreeType initialisation failed");
	// The v35 interpreter hints like GDI's classic TrueType rasteriser.
	FT_UInt v = 35;
	FT_Property_Set(g_ft, "truetype", "interpreter-version", &v);
	// Room for all the sizes the game uses (6..42 px).
	if (FTC_Manager_New(g_ft, 0, 64, 0, open_face, nullptr, &g_cache)) rc::fatal("FreeType cache initialisation failed");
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
	RC_DEBUG("font family '%s' -> %s", face->family_name, file->c_str());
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
	bool bold = false, italic = false, underline = false, strikeout = false, antialias = true;
	int32_t ascent = 0, descent = 0, height = 0, internal_leading = 0, external_leading = 0;
	int32_t ave_width = 0, max_width = 0;
	int32_t underline_pos = 0, underline_thickness = 1;
	// Rendered glyphs, by character and whether they are aliased. FreeType's
	// glyph caches can't hold them: they load glyphs with no way to embolden
	// or slant the outline first, which is how bold and italic are made. A
	// flat table, as GetTextExtentPoint32 looks up every character of the
	// game's labels, many times a frame.
	std::array<std::unique_ptr<Glyph>, 512> glyphs;

	// GDI draws aliased text on surfaces of 8 bpp or less; elsewhere it
	// smooths text unless the font's gasp table says not to.
	const Glyph& glyph(uint8_t ch, bool aliased) {
		aliased = aliased || !antialias;
		std::unique_ptr<Glyph>& cached = glyphs[ch | (aliased ? 0x100 : 0)];
		if (cached) return *cached;
		std::lock_guard lk(g_ft_lock);
		FTC_ScalerRec scaler{face_id(file), static_cast<FT_UInt>(ppem), static_cast<FT_UInt>(ppem), 1, 0, 0};
		FT_Size size;
		if (FTC_Manager_LookupSize(g_cache, &scaler, &size)) rc::fatal("cannot size font %s to %d px", file->c_str(), ppem);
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

	// Aliased glyphs keep the smooth ones' advances, so text drawn on 8-bpp
	// surfaces is as wide as GetTextExtentPoint32 says.
	int32_t advance(uint8_t ch) { return glyph(ch, false).advance; }

	int32_t text_width(const uint8_t* s, uint32_t n) {
		int32_t w = 0;
		for (uint32_t i = 0; i < n; ++i) w += advance(s[i]);
		return w;
	}
};

namespace {

std::shared_ptr<FontImpl> make_impl(const LogFont& lf) {
	std::lock_guard lk(g_ft_lock);
	ft_init();
	if (!g_fallback) {
		// The game's own font is always available as a fallback.
		register_file(platform::vfs::to_host(std::string(platform::vfs::kInstallRoot) + "\\Conquests\\LSANS.TTF").value().string());
	}
	const std::string* file = g_fallback;
	if (auto it = g_families.find(platform::cp1252::to_lower(lf.face)); it != g_families.end()) file = it->second;
	else RC_DEBUG("font '%s' not available, using %s", lf.face.c_str(), file ? file->c_str() : "none");
	const FT_Face face = file ? lookup_face(file) : nullptr;
	if (!face) {
		RC_ERROR("cannot load a font for '%s'", lf.face.c_str());
		return nullptr;
	}
	auto f = std::make_shared<FontImpl>();
	f->file = file;
	const int32_t upem = face->units_per_EM;
	const TT_OS2* os2 = static_cast<TT_OS2*>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
	const TT_HoriHeader* hhea = static_cast<TT_HoriHeader*>(FT_Get_Sfnt_Table(face, FT_SFNT_HHEA));
	const int32_t win_asc = os2 ? os2->usWinAscent : face->ascender;
	const int32_t win_desc = os2 ? os2->usWinDescent : -face->descender;
	// lfHeight < 0: character (em) height; > 0: cell height (ascent + descent).
	int32_t ppem;
	if (lf.height < 0) ppem = -lf.height;
	else if (lf.height > 0) ppem = static_cast<int32_t>(std::lround(static_cast<double>(lf.height) * upem / (win_asc + win_desc)));
	else ppem = 12;
	f->ppem = std::max(ppem, 1);
	auto scale = [&](int32_t v) { return static_cast<int32_t>(std::lround(static_cast<double>(v) * f->ppem / upem)); };
	f->ascent = scale(win_asc);
	f->descent = scale(win_desc);
	f->height = f->ascent + f->descent;
	f->internal_leading = f->height - f->ppem;
	if (hhea) {
		const int32_t gap = hhea->Line_Gap - ((win_asc + win_desc) - (hhea->Ascender - hhea->Descender));
		f->external_leading = std::max(0, scale(gap));
	}
	f->bold = lf.weight >= 600;
	f->italic = lf.italic != 0;
	f->underline = lf.underline != 0;
	f->strikeout = lf.strikeout != 0;
	f->ave_width = os2 ? scale(os2->xAvgCharWidth) : f->ppem / 2;
	f->max_width = scale(static_cast<int32_t>(face->max_advance_width));
	if (f->bold) {
		++f->ave_width;
		++f->max_width;
	}
	f->underline_pos = -scale(face->underline_position);
	f->underline_thickness = std::max(1, scale(face->underline_thickness));
	// Windows' standard font smoothing follows the font's gasp table.
	FT_Int gasp = FT_Get_Gasp(face, static_cast<FT_UInt>(f->ppem));
	f->antialias = (gasp == FT_GASP_NO_TABLE) || (gasp & FT_GASP_DO_GRAY);
	return f;
}

std::shared_ptr<FontImpl> impl_of(uint32_t hfont) {
	auto font = get<Font>(hfont);
	if (!font) return nullptr;
	if (!font->impl) font->impl = make_impl(font->lf);
	return font->impl;
}

} // namespace

// ------------------------------------------------------- font resources

namespace {

// Windows writes a small .fot file that points at the .ttf; ours just
// contains the TrueType file's guest path. ERROR_FILE_EXISTS where it is
// there already, ERROR_ACCESS_DENIED where it cannot be written.
uint32_t write_font_resource(const std::string& fot, const std::string& ttf) {
	std::error_code ec;
	if (std::filesystem::exists(platform::vfs::to_host(fot).value(), ec)) return ERROR_FILE_EXISTS;
	const std::filesystem::path host = platform::vfs::to_host_write(fot, false).value();
	std::ofstream out(host, std::ios::binary);
	out << platform::vfs::absolute(ttf);
	out.close();
	if (!out) {
		RC_ERROR("cannot write %s: %s", host.string().c_str(), std::strerror(errno));
		return ERROR_ACCESS_DENIED;
	}
	platform::vfs::written(fot);
	return 0;
}

bool add_font_resource(const std::string& name) {
	auto host = platform::vfs::to_host(name);
	if (!host) return false;
	std::string ttf = host->string();
	if (platform::cp1252::to_lower(host->extension().string()) == ".fot") {
		std::ifstream in(*host, std::ios::binary);
		std::string guest_ttf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		auto t = platform::vfs::to_host(guest_ttf);
		if (!t) return false;
		ttf = t->string();
	}
	std::lock_guard lk(g_ft_lock);
	return !register_file(ttf).empty();
}

// The font that text measured in `font` in the DC `context` is measured in:
// the DC's own where `font` is no font, as SelectObject selects nothing then.
std::shared_ptr<FontImpl> font_of(uint32_t context, uint32_t hfont) {
	const auto dc = get<DC>(context);
	if (!dc) return nullptr;
	return impl_of(get<Font>(hfont) ? hfont : dc->hfont);
}

} // namespace

HLE_API("gdi32", CreateScalableFontResourceA, 4) {
	const uint32_t error = write_font_resource(cstr(A(1)), cstr(A(2)));
	if (error) set_last_error(error);
	return error ? 0 : 1;
}

HLE_API("gdi32", AddFontResourceA, 1) { return add_font_resource(cstr(A(0))) ? 1 : 0; }

HLE_API("gdi32", RemoveFontResourceA, 1) { return 1; }

HLE_API("gdi32", CreateFontIndirectA, 1) {
	const uint32_t p = A(0);
	platform::text::Spec spec;
	spec.height = static_cast<int32_t>(rd32(p));
	spec.width = static_cast<int32_t>(rd32(p + 4));
	spec.escapement = static_cast<int32_t>(rd32(p + 8));
	spec.orientation = static_cast<int32_t>(rd32(p + 12));
	spec.weight = static_cast<int32_t>(rd32(p + 16));
	spec.italic = rd8(p + 20) != 0;
	spec.underline = rd8(p + 21) != 0;
	spec.strikeout = rd8(p + 22) != 0;
	spec.charset = rd8(p + 23);
	spec.out_precision = rd8(p + 24);
	spec.clip_precision = rd8(p + 25);
	spec.quality = rd8(p + 26);
	spec.pitch_family = rd8(p + 27);
	spec.face = rc::read_cstr(p + 28, 32);
	return platform::text::create(c, spec);
}

// -------------------------------------------------------- metrics/draw

HLE_API("gdi32", GetTextMetricsA, 2) {
	auto dc = get<DC>(A(0));
	if (!dc) return 0;
	const std::optional<platform::text::Metrics> m = platform::text::metrics(c, A(0), dc->hfont);
	if (!m) return 0;
	const uint32_t p = A(1);
	std::memset(gw(p, 56), 0, 56);
	wr32(p + 0, static_cast<uint32_t>(m->height));
	wr32(p + 4, static_cast<uint32_t>(m->ascent));
	wr32(p + 8, static_cast<uint32_t>(m->descent));
	wr32(p + 12, static_cast<uint32_t>(m->internal_leading));
	wr32(p + 16, static_cast<uint32_t>(m->external_leading));
	wr32(p + 20, static_cast<uint32_t>(m->average_width));
	wr32(p + 24, static_cast<uint32_t>(m->maximum_width));
	wr32(p + 28, static_cast<uint32_t>(m->weight));
	wr32(p + 32, 0);  // tmOverhang (0 for TrueType)
	wr32(p + 36, 96); // tmDigitizedAspectX
	wr32(p + 40, 96);
	wr8(p + 44, 0x20);  // tmFirstChar
	wr8(p + 45, 0xFF);  // tmLastChar
	wr8(p + 46, 0x1F);  // tmDefaultChar
	wr8(p + 47, 0x20);  // tmBreakChar
	wr8(p + 48, m->italic);
	wr8(p + 49, m->underline);
	wr8(p + 50, m->strikeout);
	wr8(p + 51, 0x27);  // FF_SWISS | TMPF_TRUETYPE | TMPF_VECTOR | TMPF_FIXED_PITCH (set means variable pitch)
	wr8(p + 52, 0);     // ANSI_CHARSET
	return 1;
}

HLE_API("gdi32", GetTextExtentPoint32A, 4) {
	auto dc = get<DC>(A(0));
	if (!dc) return 0;
	const std::optional<platform::text::Extent> e = platform::text::extent(c, A(0), dc->hfont, A(1), A(2));
	if (!e) return 0;
	wr32(A(3), static_cast<uint32_t>(e->width));
	wr32(A(3) + 4, static_cast<uint32_t>(e->height));
	return 1;
}

HLE_API("gdi32", TextOutA, 5) { return platform::surface::draw_text(c, A(0), A(1), A(2), A(3), A(4)); }

} // namespace hle::gdi

namespace platform::text {

Install install(rc::Cpu& c, uint32_t resource, uint32_t file) {
	const uint32_t error = hle::gdi::write_font_resource(hle::cstr(resource), hle::cstr(file));
	if (error && error != hle::ERROR_FILE_EXISTS) return Install::unwritable;
	if (!hle::gdi::add_font_resource(hle::cstr(resource))) return Install::unreadable;
	changed(c);
	return Install::ok;
}

// RemoveFontResourceA's: the session's fonts stay registered.
void uninstall(rc::Cpu&, uint32_t) {}

void changed(rc::Cpu&) { hle::user::post_to_window(0xFFFF, 0x1D, 0, 0); } // HWND_BROADCAST, WM_FONTCHANGE

uint32_t create(rc::Cpu&, const Spec& spec) {
	auto f = std::make_shared<hle::gdi::Font>();
	hle::gdi::LogFont& lf = f->lf;
	lf.height = spec.height;
	lf.width = spec.width;
	lf.escapement = spec.escapement;
	lf.orientation = spec.orientation;
	lf.weight = spec.weight;
	lf.italic = spec.italic;
	lf.underline = spec.underline;
	lf.strikeout = spec.strikeout;
	lf.charset = spec.charset;
	lf.out_precision = spec.out_precision;
	lf.clip_precision = spec.clip_precision;
	lf.quality = spec.quality;
	lf.pitch_family = spec.pitch_family;
	lf.face = spec.face;
	return hle::gdi::new_object(f);
}

bool destroy(rc::Cpu&, uint32_t font) { return hle::gdi::delete_object(font); }

uint32_t open_context(rc::Cpu&) { return hle::gdi::new_memory_dc(); }
bool close_context(rc::Cpu&, uint32_t context) { return hle::gdi::delete_dc(context); }

std::optional<Metrics> metrics(rc::Cpu&, uint32_t context, uint32_t font) {
	const auto fi = hle::gdi::font_of(context, font);
	if (!fi) return std::nullopt;
	Metrics m;
	m.height = fi->height;
	m.ascent = fi->ascent;
	m.descent = fi->descent;
	m.internal_leading = fi->internal_leading;
	m.external_leading = fi->external_leading;
	m.average_width = fi->ave_width;
	m.maximum_width = fi->max_width;
	m.weight = fi->bold ? 700 : 400;
	m.italic = fi->italic;
	m.underline = fi->underline;
	m.strikeout = fi->strikeout;
	return m;
}

std::optional<Extent> extent(rc::Cpu&, uint32_t context, uint32_t font, uint32_t text, uint32_t length) {
	const auto fi = hle::gdi::font_of(context, font);
	if (!fi) return std::nullopt;
	return Extent{fi->text_width(hle::gm() + text, length), fi->height};
}

} // namespace platform::text

namespace platform::surface {
using namespace hle;
using namespace hle::gdi;

uint32_t draw_text(rc::Cpu&, uint32_t context, uint32_t origin_x, uint32_t origin_y, uint32_t text, uint32_t count) {
	auto dc = get<DC>(context);
	if (!dc) return 0;
	auto fi = impl_of(dc->hfont);
	if (!fi) return 0;
	int32_t x = static_cast<int32_t>(origin_x), y = static_cast<int32_t>(origin_y);
	const uint8_t* s = gm() + text;
	const uint32_t n = count;
	Surface surf;
	if (!surface_of(*dc, &surf)) return 0;

	const int32_t width = fi->text_width(s, n);
	// TA_BASELINE = 24, TA_BOTTOM = 8, TA_TOP = 0; TA_CENTER = 6, TA_RIGHT = 2.
	const uint32_t va = dc->text_align & 24, ha = dc->text_align & 6;
	int32_t baseline = y;
	if (va == 0) baseline = y + fi->ascent;
	else if (va == 8) baseline = y - fi->descent;
	if (ha == 6) x -= width / 2;
	else if (ha == 2) x -= width;

	const bool to_index = !surf.screen && surf.bitmap->bpp == 8;
	const uint32_t fg = direct_rgb(dc->text_color);
	const uint8_t fg_index = to_index ? nearest_index(*surf.bitmap, dc->text_color) : 0;
	const Rect cell{x, baseline - fi->ascent, x + width, baseline + fi->descent};
	const Rect area = cell.intersect(surf.clip);

	if (dc->bk_mode == 2 && !area.empty()) { // OPAQUE, in the default white: the game never calls SetBkColor
		for (int32_t yy = area.top; yy < area.bottom; ++yy)
			for (int32_t xx = area.left; xx < area.right; ++xx) write_pixel(surf, xx, yy, 0xFFFFFF);
	}

	int32_t pen = x;
	for (uint32_t i = 0; i < n; ++i) {
		const auto& g = fi->glyph(s[i], to_index);
		const int32_t gx = pen + g.left, gy = baseline - g.top;
		for (int32_t yy = 0; yy < g.rows; ++yy) {
			const int32_t py = gy + yy;
			if (py < surf.clip.top || py >= surf.clip.bottom) continue;
			for (int32_t xx = 0; xx < g.width; ++xx) {
				const int32_t px = gx + xx;
				if (px < surf.clip.left || px >= surf.clip.right) continue;
				const uint32_t a = g.coverage[static_cast<size_t>(yy) * g.width + xx];
				if (!a) continue;
				if (to_index) { // aliased: coverage is 0 or 255
					surf.bitmap->row(py)[px] = fg_index;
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
		pen += fi->advance(s[i]);
	}
	if (fi->underline || fi->strikeout) {
		auto hline = [&](int32_t yy) {
			for (int32_t t = 0; t < fi->underline_thickness; ++t)
				for (int32_t xx = x; xx < x + width; ++xx)
					if (xx >= surf.clip.left && xx < surf.clip.right && yy + t >= surf.clip.top && yy + t < surf.clip.bottom) {
						if (to_index) surf.bitmap->row(yy + t)[xx] = fg_index;
						else write_pixel(surf, xx, yy + t, fg);
					}
		};
		if (fi->underline) hline(baseline + fi->underline_pos);
		if (fi->strikeout) hline(baseline - fi->ascent / 3);
	}
	screen_damage(surf, cell.intersect(surf.clip));
	if (surf.screen) hle::display::present();
	return 1;
}

} // namespace platform::surface
