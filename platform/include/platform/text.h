// Fonts and the measures of text drawn in them: the font files installed for
// the session, the fonts made of them, and their metrics and text widths,
// which decide the game's layout. The HLE implements it (FreeType's fonts,
// hle/src/gdi_text.cpp), and its Win32 functions (AddFontResourceA,
// CreateFontIndirectA, GetTextMetricsA, GetTextExtentPoint32A and the others)
// are adapters on it, so that text drawn on a surface (TextOutA) is as wide
// as it is measured here.
//
// A font is a handle that the drawing contexts take (SelectObject); text is
// measured in a measuring context, a drawing context of no window, which
// keeps its own selection: measuring leaves it as it was. The tester's
// definitions (tools/tester/platform/text.cpp) call the stubs of the Win32
// functions each one stands for, as jgl.dll's originals call them.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace rc { struct Cpu; }

namespace platform::text {

// What an install gives: a TrueType file added for the session's text, the
// resource file that names it not written, or the file not a font.
enum class Install { ok, unwritable, unreadable };
// The TrueType font file `file` added for the session's text through
// `resource`, the font resource file that names it (Windows' old route for
// TrueType fonts, a .fot file, written where it is missing); then every
// window told that the fonts changed. Guest paths, as C strings.
Install install(rc::Cpu& c, const char* resource, const char* file);
// The resource's fonts no longer installed.
void uninstall(rc::Cpu& c, const char* resource);
// Every window told that the fonts changed (WM_FONTCHANGE).
void changed(rc::Cpu& c);

// A font, as a LOGFONTA asks for one: its height (below 0 the em's, above
// the cell's, in pixels), weight (700 is bold) and the rest, and its face.
struct Spec {
	int32_t height = 0, width = 0, escapement = 0, orientation = 0, weight = 0;
	bool italic = false, underline = false, strikeout = false;
	uint8_t charset = 0, out_precision = 0, clip_precision = 0, quality = 0, pitch_family = 0;
	std::string face;
};
uint32_t create(rc::Cpu& c, const Spec& spec);
bool destroy(rc::Cpu& c, uint32_t font);

// A measuring context (0 where none can be made), and its end.
uint32_t open_context(rc::Cpu& c);
bool close_context(rc::Cpu& c, uint32_t context);

// A font's metrics as TEXTMETRICA has them, in pixels.
struct Metrics {
	int32_t height = 0, ascent = 0, descent = 0, internal_leading = 0, external_leading = 0;
	int32_t average_width = 0, maximum_width = 0, weight = 0;
	bool italic = false, underline = false, strikeout = false;
};
// The font's metrics measured in the context, in the context's own font
// where `font` is none (as SelectObject selects no font then): none where
// the context is none, or the font's face has no file.
std::optional<Metrics> metrics(rc::Cpu& c, uint32_t context, uint32_t font);
// The width and height of `length` characters (code page 1252) at `text` in
// the font, measured in the context as metrics measures.
struct Extent {
	int32_t width = 0, height = 0;
};
std::optional<Extent> extent(rc::Cpu& c, uint32_t context, uint32_t font, const char* text, uint32_t length);

} // namespace platform::text
