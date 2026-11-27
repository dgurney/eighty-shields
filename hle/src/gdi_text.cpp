#include "hle/hle.h"
#include "platform/host/gdi.h"
#include "platform/surface.h"
#include "platform/text.h"

namespace hle {
using namespace platform::host::gdi;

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
	const std::optional<platform::text::Extent> e = platform::text::extent(c, A(0), dc->hfont, reinterpret_cast<const char*>(c.mem + A(1)), A(2));
	if (!e) return 0;
	wr32(A(3), static_cast<uint32_t>(e->width));
	wr32(A(3) + 4, static_cast<uint32_t>(e->height));
	return 1;
}

HLE_API("gdi32", TextOutA, 5) { return platform::surface::draw_text(c, A(0), A(1), A(2), reinterpret_cast<const char*>(c.mem + A(3)), A(4)); }

} // namespace hle
