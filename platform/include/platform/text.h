// Fonts and the measures of text drawn in them: the font files loaded for the
// session, the fonts made of them, and their metrics and text widths, which
// decide the game's layout. Text drawn on a surface (platform/surface.h) is as
// wide as it is measured here. Glyphs are FreeType's, hinted and smoothed to
// match the metrics and placement of Windows' TrueType rasteriser.
//
// A font is a number, as the game keeps it in a 32-bit field: 0 for none.
// Each font made has a number of its own, never given again.
#pragma once

#include <cstdint>
#include <string_view>

namespace platform::text {

using Font = uint32_t;

// The TrueType file at the guest path `file` (a C string) made available,
// under its family name, to the fonts made for the rest of the session: false
// where it is not there or not a font.
bool load_file(const char* file);

// A font of the face (a family name: one of no file loaded takes the first
// file loaded, or else the game's LSANS.TTF), `height` pixels to the em (12
// for 0), bold, italic and underlined as asked. Where no file can be loaded
// for it at all, it measures 0 and draws nothing. Bold and italic are made from
// the regular face, as Windows makes them for a family that has only that.
Font create(std::string_view face, int32_t height, bool bold, bool italic, bool underline);
// The font no longer exists; the system font always does.
void destroy(Font font);
// The font of a surface whose text has no other, and the one that measures
// for a font that does not exist: "System" at 16 pixels.
Font system_font();

// A font's metrics as Windows' TEXTMETRICA has them, in pixels.
struct Metrics {
	int32_t height = 0, ascent = 0, descent = 0, internal_leading = 0, external_leading = 0;
};
// The metrics, and the width of `text` (code page 1252), in the font; in
// the system font where `font` does not exist.
Metrics metrics(Font font);
int32_t measure(Font font, std::string_view text);

} // namespace platform::text
