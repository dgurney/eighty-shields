// The engine's PCX decoders (docs/re/engine.md, "PCX images"): the file's
// header, and the engine's surface that the pixels are decoded into, which
// holds one of jgl's surfaces (docs/re/jgl.md, 2.4).
#pragma once

#include "civ3/view.h"

namespace civ3 {

// ZSoft's PCX header, 128 bytes, as far as the decoders read it.
#pragma pack(push, 1)
struct PcxHeaderLayout {
	uint8_t manufacturer;              // 0x00, PcxHeader::zsoft
	uint8_t version;                   // 0x01, 5 for a 256-colour palette at the end
	uint8_t encoding;                  // 0x02, PcxHeader::rle
	uint8_t bits_per_pixel;            // 0x03, 8 for the decoders' files
	uint16_t xmin;                     // 0x04
	uint16_t ymin;                     // 0x06
	uint16_t xmax;                     // 0x08
	uint16_t ymax;                     // 0x0a
	uint8_t pad0[0x41 - 0x0c];         // 0x0c, resolution and the 16-colour palette
	uint8_t planes;                    // 0x41
	uint16_t bytes_per_line;           // 0x42, of a plane, even
	uint8_t pad1[0x80 - 0x44];         // 0x44
};
#pragma pack(pop)
static_assert(offsetof(PcxHeaderLayout, version) == 0x01);
static_assert(offsetof(PcxHeaderLayout, encoding) == 0x02);
static_assert(offsetof(PcxHeaderLayout, bits_per_pixel) == 0x03);
static_assert(offsetof(PcxHeaderLayout, xmin) == 0x04);
static_assert(offsetof(PcxHeaderLayout, ymin) == 0x06);
static_assert(offsetof(PcxHeaderLayout, xmax) == 0x08);
static_assert(offsetof(PcxHeaderLayout, ymax) == 0x0a);
static_assert(offsetof(PcxHeaderLayout, planes) == 0x41);
static_assert(offsetof(PcxHeaderLayout, bytes_per_line) == 0x42);
static_assert(sizeof(PcxHeaderLayout) == 0x80);

struct PcxHeader : View<PcxHeader, PcxHeaderLayout> {
	using View::View;
	CIV3_FIELD(manufacturer) CIV3_FIELD(version) CIV3_FIELD(encoding) CIV3_FIELD(bits_per_pixel) CIV3_FIELD(xmin)
	CIV3_FIELD(ymin) CIV3_FIELD(xmax) CIV3_FIELD(ymax) CIV3_FIELD(planes) CIV3_FIELD(bytes_per_line)

	static constexpr uint32_t size = 0x80;
	static constexpr uint8_t zsoft = 0x0a, rle = 1;
	// The versions from which a file has the palette of 256 colours, which
	// the decoders read from the file's last 0x300 bytes.
	static constexpr uint8_t palette_version = 4;
	static constexpr uint32_t palette_bytes = 0x300;
	// A byte with both top bits is a run of its low six bits' count of the
	// byte after it.
	static constexpr uint8_t run = 0xc0, run_count = 0x3f;
};

// The engine's surface, which holds one of jgl's surfaces and is what the
// decoders and the dotted lines draw into; its methods are thiscall.
struct SurfaceLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x00, slot Surface::delegate
	uint32_t jgl_surface;              // 0x04, or null; jgl_surface's slots below
};
static_assert(offsetof(SurfaceLayout, jgl_surface) == 0x04);

struct Surface : View<Surface, SurfaceLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(jgl_surface)

	// Slot 4 (): another surface that this one stands for, or null; the
	// decoders decode into 16 bits only through one.
	static constexpr uint32_t delegate = 0x10;
};

// The vtable slots of jgl's surfaces (docs/re/jgl.md, 2.4) that the decoders
// and the lines call, all thiscall.
namespace jgl_surface {
inline constexpr uint32_t pixel8 = 0x14;      // (x, y): the pixel's address
inline constexpr uint32_t bits8 = 0x18;       // (): the pixels, locked
inline constexpr uint32_t pixel16 = 0x1c;     // (x, y), as pixel8
inline constexpr uint32_t bits16 = 0x20;      // (), as bits8
inline constexpr uint32_t unlock = 0x24;      // (1), after the caller has written them
inline constexpr uint32_t clip = 0xcc;        // (): the clip RECT
inline constexpr uint32_t pitch = 0xe0;       // (): in pixels
inline constexpr uint32_t format = 0xe4;      // (): its pixel format, the bits at +0 and the colour format at +4
} // namespace jgl_surface

// The clip RECT that jgl_surface::clip gives, and the pixel format that
// jgl_surface::format gives: 0 for RGB555, 1 for RGB565.
struct ClipLayout {
	int32_t left, top, right, bottom;
};
static_assert(sizeof(ClipLayout) == 0x10);
struct Clip : View<Clip, ClipLayout> {
	using View::View;
	CIV3_FIELD(left) CIV3_FIELD(top) CIV3_FIELD(right) CIV3_FIELD(bottom)
};

struct PixelFormatLayout {
	static constexpr bool partial = true;

	uint32_t bits;                     // 0x00
	uint32_t rgb565;                   // 0x04, 0 for RGB555, 1 for RGB565
};
static_assert(offsetof(PixelFormatLayout, rgb565) == 0x04);
struct PixelFormat : View<PixelFormat, PixelFormatLayout> {
	using View::View;
	CIV3_FIELD(bits) CIV3_FIELD(rgb565)
};

// jgl's palette's lookup tables of 256 pixels (docs/re/jgl.md, 2.6), which
// the 16-bit decoder and lines convert palette indices through.
namespace jgl_palette {
inline constexpr uint32_t lut555 = 0x18;      // ()
inline constexpr uint32_t lut565 = 0x1c;      // ()
} // namespace jgl_palette

} // namespace civ3
