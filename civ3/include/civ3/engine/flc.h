// The engine's FLC animations: the files, the object that holds one in
// memory, and the player base class that decodes its frames into a sprite.
// Units, leaderheads' backgrounds and other animated art are FLC files,
// Autodesk's FLIC format with Civ3's fields in the header's reserved bytes:
// the frames are in rows of `directions`, each `frames_per_direction` long.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/virtual.h"

#include "civ3/engine/files.h"
#include "civ3/guest/view.h"
#include "civ3/guest/virtual.h"

namespace civ3 {

// The file's header, 128 bytes, as Autodesk's FLC has it up to oframe2 and
// Civ3 fills the reserved bytes after it.
#pragma pack(push, 1)
struct FlcHeaderLayout {
	uint32_t size;                     // 0x00, the file's bytes
	uint16_t magic;                    // 0x04, FlcHeader::flc_magic
	uint16_t frames;                   // 0x06, without the ring frame
	uint16_t width;                    // 0x08
	uint16_t height;                   // 0x0a
	uint16_t depth;                    // 0x0c, bits per pixel: 8
	uint16_t flags;                    // 0x0e
	uint32_t speed;                    // 0x10
	uint16_t reserved0;                // 0x14
	uint32_t created;                  // 0x16
	uint32_t creator;                  // 0x1a, FlcHeader::civ3_creator for Civ3's own files
	uint32_t updated;                  // 0x1e
	uint32_t updater;                  // 0x22
	uint16_t aspect_dx;                // 0x26
	uint16_t aspect_dy;                // 0x28
	uint16_t ext_flags;                // 0x2a
	uint16_t keyframes;                // 0x2c
	uint16_t total_frames;             // 0x2e
	uint32_t req_memory;               // 0x30
	uint16_t max_regions;              // 0x34
	uint16_t transp_num;               // 0x36
	uint8_t reserved1[0x50 - 0x38];    // 0x38
	uint32_t oframe1;                  // 0x50, the first frame's offset in the file
	uint32_t oframe2;                  // 0x54, the second's
	// Civ3's fields, which the decoder makes up for other FLC files.
	uint32_t civ3_58;                  // 0x58, 0x1c in a made-up header
	uint32_t civ3_5c;                  // 0x5c, 0 in a made-up header
	uint16_t directions;               // 0x60, the rows of frames: 1 in a made-up header
	uint16_t frames_per_direction;     // 0x62, the frames in each row: all of them in a made-up header
	uint16_t left;                     // 0x64, where the sprite's picture starts in the frame
	uint16_t top;                      // 0x66
	uint16_t sprite_width;             // 0x68, the frame's width and height in a made-up header
	uint16_t sprite_height;            // 0x6a
	uint32_t direction_ms;             // 0x6c, the milliseconds a direction's frames take: a unit's art's frame lasts this / frames_per_direction
	uint32_t direction_mask;           // 0x70, the directions the file has, by bit; 0 for all
	uint8_t reserved2[0x80 - 0x74];    // 0x74
};
#pragma pack(pop)
static_assert(offsetof(FlcHeaderLayout, magic) == 0x04);
static_assert(offsetof(FlcHeaderLayout, frames) == 0x06);
static_assert(offsetof(FlcHeaderLayout, width) == 0x08);
static_assert(offsetof(FlcHeaderLayout, height) == 0x0a);
static_assert(offsetof(FlcHeaderLayout, depth) == 0x0c);
static_assert(offsetof(FlcHeaderLayout, creator) == 0x1a);
static_assert(offsetof(FlcHeaderLayout, oframe1) == 0x50);
static_assert(offsetof(FlcHeaderLayout, civ3_58) == 0x58);
static_assert(offsetof(FlcHeaderLayout, civ3_5c) == 0x5c);
static_assert(offsetof(FlcHeaderLayout, directions) == 0x60);
static_assert(offsetof(FlcHeaderLayout, frames_per_direction) == 0x62);
static_assert(offsetof(FlcHeaderLayout, left) == 0x64);
static_assert(offsetof(FlcHeaderLayout, top) == 0x66);
static_assert(offsetof(FlcHeaderLayout, sprite_width) == 0x68);
static_assert(offsetof(FlcHeaderLayout, sprite_height) == 0x6a);
static_assert(offsetof(FlcHeaderLayout, direction_mask) == 0x70);
static_assert(sizeof(FlcHeaderLayout) == 0x80);

struct FlcHeader : View<FlcHeader, FlcHeaderLayout> {
	using View::View;
	CIV3_FIELDS(size, magic, frames, width, height, depth, creator, oframe1, civ3_58, civ3_5c, directions,
	            frames_per_direction, left, top, sprite_width, sprite_height, direction_ms, direction_mask)

	static constexpr uint16_t flc_magic = 0xaf12;
	static constexpr uint32_t civ3_creator = 0xf1f1f2f2;
	// What the decoder makes up for a file of another creator.
	static constexpr uint32_t made_up_58 = 0x1c;
};

// A chunk: its bytes, with the header, and its type. A frame (FlcChunk::frame)
// holds its chunks after a header of 16 bytes; the others' data follow at +6.
#pragma pack(push, 1)
struct FlcChunkLayout {
	uint32_t size;                     // 0x00
	uint16_t type;                     // 0x04
	uint16_t count;                    // 0x06, a frame's chunks, a palette's packets, a delta's lines
};
#pragma pack(pop)
static_assert(offsetof(FlcChunkLayout, type) == 0x04);
static_assert(offsetof(FlcChunkLayout, count) == 0x06);
static_assert(sizeof(FlcChunkLayout) == 0x08);

struct FlcChunk : View<FlcChunk, FlcChunkLayout> {
	using View::View;
	CIV3_FIELDS(size, type, count)

	// The chunk types the decoder knows; it skips the others.
	enum Type : uint16_t {
		color_256 = 4,       // the palette, 8 bits a channel
		delta_flc = 7,       // lines of word packets
		color_64 = 11,       // the palette, 6 bits a channel, which the decoder does not scale
		delta_fli = 12,      // lines of byte packets, which the decoder ignores
		black = 13,          // the frame cleared
		byte_run = 15,       // the whole frame, run-length encoded
		fli_copy = 16,       // the whole frame, uncompressed
		frame = 0xf1fa,      // a frame, which holds the other chunks
	};
	// Where a frame's first chunk starts.
	static constexpr uint32_t frame_header = 0x10;
	// Where the data of the others start, but for delta_flc's, which follow
	// its line count.
	static constexpr uint32_t data = 0x06;
};

// A sprite of the engine's, 0x2c bytes, which holds one of jgl's sprites:
// the decoder writes the frames into it.
struct SpriteLayout {
	vptr vtable;                       // 0x00
	gaddr<struct JglSprite> jgl_sprite; // 0x04, JglSprite's slots below
	gaddr<int8_t> path;                // 0x08, a deferred PCX file, or null
	gaddr<struct Palette> palette;     // 0x0c, owned, or null
	int32_t trimmed_width;             // 0x10, without the transparent edges a capture trims (sprite_capture8)
	int32_t trimmed_height;            // 0x14
	int32_t width;                     // 0x18, the rectangle captured
	int32_t height;                    // 0x1c
	int32_t origin_x;                  // 0x20, added to a draw's destination
	int32_t origin_y;                  // 0x24
	uint32_t flags;                    // 0x28, sprite's creation flags
};
static_assert(offsetof(SpriteLayout, jgl_sprite) == 0x04);
static_assert(offsetof(SpriteLayout, trimmed_width) == 0x10);
static_assert(offsetof(SpriteLayout, width) == 0x18);
static_assert(offsetof(SpriteLayout, height) == 0x1c);
static_assert(offsetof(SpriteLayout, path) == 0x08);
static_assert(offsetof(SpriteLayout, palette) == 0x0c);
static_assert(offsetof(SpriteLayout, origin_x) == 0x20);
static_assert(offsetof(SpriteLayout, origin_y) == 0x24);
static_assert(offsetof(SpriteLayout, flags) == 0x28);
static_assert(sizeof(SpriteLayout) == 0x2c);

struct Sprite : View<Sprite, SpriteLayout> {
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
	using View::View;
	CIV3_FIELDS(vtable, jgl_sprite, path, palette, trimmed_width, trimmed_height, width, height, origin_x, origin_y, flags)
	CIV3_VIRTUAL(delete_vector, 0, gaddr<void>(uint32_t))

	CIV3_VIRTUAL(scalar_deleting_destructor, 0x00, void(uint32_t))

	// The size of one, as the players' caches have them in an array.
	static constexpr uint32_t size = 0x2c;
};

// The vtable slots of jgl's sprites that the decoder calls, all thiscall.
namespace jgl_sprite {
inline constexpr uint32_t palette = 0x14;  // (): its jgl palette (Palette::jgl_get and jgl_set)
inline constexpr uint32_t pixels = 0x20;   // (): its pixels, a byte each
inline constexpr uint32_t written = 0x24;  // (1), after the decoder has written them
inline constexpr uint32_t pitch = 0x2c;    // (): the bytes a row of its pixels takes
inline constexpr uint32_t width = 0x30;    // ()
inline constexpr uint32_t height = 0x34;   // ()
} // namespace jgl_sprite

struct FlcMediaObjectLayout { vptr vtable; };

struct JglSurface;
struct JglPalette;

struct JglSprite : View<JglSprite, FlcMediaObjectLayout> {
	using View::View;
	// The surfaces and palettes are pointers: their views are only declared
	// here, and a named virtual method's signature takes complete types.
	CIV3_VIRTUAL(load, 0x04, uint32_t(gaddr<const uint8_t>, uint32_t, uint32_t, uint32_t, uint32_t, gaddr<JglPalette>))
	CIV3_VIRTUAL(copy, 0x0c, void(gaddr<JglSprite>))
	CIV3_VIRTUAL(set_palette, 0x10, void(gaddr<JglPalette>))
	CIV3_VIRTUAL(palette, jgl_sprite::palette, gaddr<JglPalette>())
	CIV3_VIRTUAL(set_key, 0x18, void(uint32_t))
	CIV3_VIRTUAL(draw, 0x44, uint32_t(gaddr<JglSurface>, uint32_t, uint32_t, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_alpha, 0x50, uint32_t(gaddr<JglSprite>, gaddr<JglSurface>, gaddr<JglSurface>, uint32_t, uint32_t, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_masked, 0x58, uint32_t(gaddr<JglSprite>, gaddr<JglSurface>, uint32_t, uint32_t, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_direct, 0x5c, uint32_t(gaddr<JglSurface>, uint32_t, uint32_t, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_keyed, 0x74, uint32_t(gaddr<JglSurface>, uint32_t, uint32_t, uint32_t, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_shaded, 0x7c, uint32_t(gaddr<JglSurface>, uint32_t, uint32_t, gaddr<const uint16_t>, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_filtered, 0x84, uint32_t(gaddr<JglSurface>, uint32_t, uint32_t, gaddr<const uint8_t>, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_blended_scaled, 0x88, uint32_t(gaddr<JglSurface>, gaddr<JglSurface>, uint32_t, uint32_t,
	                                                uint32_t, uint32_t, uint32_t, gaddr<const uint8_t>, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_blended, 0x8c, uint32_t(gaddr<JglSurface>, gaddr<JglSurface>, uint32_t, uint32_t, gaddr<const uint8_t>, gaddr<JglPalette>))
	CIV3_VIRTUAL(draw_tinted, 0x94, uint32_t(gaddr<JglSurface>, uint32_t, uint32_t, uint32_t, gaddr<JglPalette>, uint32_t))
	CIV3_VIRTUAL(pixels, jgl_sprite::pixels, gaddr<uint8_t>())
	CIV3_VIRTUAL(pitch, jgl_sprite::pitch, uint32_t())
	CIV3_VIRTUAL(written, jgl_sprite::written, uint32_t(uint32_t))
	CIV3_VIRTUAL(width, jgl_sprite::width, uint32_t())
	CIV3_VIRTUAL(height, jgl_sprite::height, uint32_t())
};

inline JglSprite drawing_sprite(const rc::Cpu& c, Sprite sprite) { return {c, sprite.jgl_sprite()}; }

struct FlcAttachment : View<FlcAttachment, FlcMediaObjectLayout> {
	using View::View;
	CIV3_VIRTUAL(delete_owned_object, 0, uint32_t(uint32_t))
	CIV3_VIRTUAL(delete_drawable_attachment, 0x0c, uint32_t(uint32_t))
};

struct Flc;

// The player of an FLC, 0x44 bytes: the FLC it
// plays, and the sprite that the direction's frames decode into, one after
// the other; with the cache, the first frame of each direction is a sprite
// of its own, which the frame's chunks are copied from instead.
struct FlcPlayerLayout {
	vptr vtable;                       // 0x00
	gaddr<Flc> flc;                    // 0x04, or null
	uint8_t sprite[0x34 - 0x08];       // 0x08, a Sprite
	gaddr<Sprite> cache;               // 0x34, Sprites, one a direction, or null
	gaddr<uint8_t> chunk;              // 0x38, the next frame's
	int32_t frame;                     // 0x3c, the last frame decoded, in the direction's cycle
	int32_t direction;                 // 0x40, -1 for none yet
};
static_assert(offsetof(FlcPlayerLayout, flc) == 0x04);
static_assert(offsetof(FlcPlayerLayout, sprite) == 0x08);
static_assert(offsetof(FlcPlayerLayout, cache) == 0x34);
static_assert(offsetof(FlcPlayerLayout, chunk) == 0x38);
static_assert(offsetof(FlcPlayerLayout, frame) == 0x3c);
static_assert(offsetof(FlcPlayerLayout, direction) == 0x40);
static_assert(sizeof(FlcPlayerLayout) == 0x44);

struct FlcPlayer : View<FlcPlayer, FlcPlayerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, flc, cache, chunk, frame, direction)

	static constexpr uint32_t sprite_at = static_cast<uint32_t>(offsetof(FlcPlayerLayout, sprite));
	Sprite sprite() const { return member_at<Sprite>(sprite_at); }
};

// The engine's palette (0x005fbfa0), 0x58 bytes, which holds one of
// jgl's once its slot 0 has made it.
struct PaletteEffectLayout {
	int32_t index;
	gaddr<struct FlcAttachment> object;
	uint8_t active;
	uint8_t running;
	uint8_t pad[2];
	gaddr<void> buffer;
};
static_assert(offsetof(PaletteEffectLayout, object) == 4);
static_assert(offsetof(PaletteEffectLayout, active) == 8);
static_assert(offsetof(PaletteEffectLayout, running) == 9);
static_assert(offsetof(PaletteEffectLayout, buffer) == 12);
static_assert(sizeof(PaletteEffectLayout) == 16);

struct PaletteEffect : View<PaletteEffect, PaletteEffectLayout> {
	using View::View;
	CIV3_FIELDS(index, object, active, running, buffer)
};

struct PaletteLayout {
	vptr vtable;                       // 0x00, slot 0 (): makes `jgl_palette`
	gaddr<JglPalette> jgl_palette;     // 0x04, or null
	embed<PaletteEffect> effects[5];   // 0x08, palette animations
};
static_assert(offsetof(PaletteLayout, jgl_palette) == 0x04);
static_assert(offsetof(PaletteLayout, effects) == 0x08);
static_assert(sizeof(PaletteLayout) == 0x58);

struct Palette : View<Palette, PaletteLayout> {
	using View::View;
	CIV3_FIELDS(vtable, jgl_palette, effects)

	static constexpr uint32_t size = 0x58;
	// Its vtable's slot 0, and jgl's palette's GetRGB and SetRGB
	// (buffer, first, count), with three bytes an entry.
	static constexpr uint32_t make = 0x00;
	static constexpr uint32_t jgl_get = 0x10, jgl_set = 0x14;
	CIV3_VIRTUAL(make_palette, make, uint32_t())
	static constexpr uint32_t entries = 0x100;
};

// The FLC (vtable 0x0066a634), 0x84 bytes: the file in memory, which
// plays itself as its player, and the tables of its frames.
struct FlcLayout {
	embed<FlcPlayer> player;           // 0x00
	gaddr<uint8_t> data;               // 0x44, the file's bytes, the mapped file's or a copy
	gaddr<gaddr<uint8_t>> directions;  // 0x48, each direction's first frame
	gaddr<gaddr<uint8_t>> frames;      // 0x4c, the other frames, direction by direction
	uint32_t load_flags;               // 0x50, which the callers pass to open
	gaddr<MappedFile> file;            // 0x54, while the data is its view
	gaddr<FlcHeader> header;           // 0x58, the data's
	// Objects that close deletes, which the decoder never makes: through
	// slot 0 of their vtables (0x5c, 0x60), the palette's destructor (0x64,
	// 0x68) or slot 3 (0x6c, 0x70).
	gaddr<struct FlcAttachment> owned_5c; // 0x5c
	gaddr<struct FlcAttachment> owned_60; // 0x60
	gaddr<Palette> owned_64;           // 0x64
	gaddr<Palette> owned_68;           // 0x68
	gaddr<struct FlcAttachment> owned_6c; // 0x6c
	gaddr<struct FlcAttachment> owned_70; // 0x70
	gaddr<Palette> palette;            // 0x74, that the colour chunks load, or null
	gaddr<Palette> own_palette;        // 0x78, one the FLC made for itself
	uint32_t file_size;                // 0x7c
	uint32_t pad0;                     // 0x80
};
static_assert(offsetof(FlcLayout, data) == 0x44);
static_assert(offsetof(FlcLayout, directions) == 0x48);
static_assert(offsetof(FlcLayout, frames) == 0x4c);
static_assert(offsetof(FlcLayout, load_flags) == 0x50);
static_assert(offsetof(FlcLayout, file) == 0x54);
static_assert(offsetof(FlcLayout, header) == 0x58);
static_assert(offsetof(FlcLayout, owned_5c) == 0x5c);
static_assert(offsetof(FlcLayout, owned_70) == 0x70);
static_assert(offsetof(FlcLayout, palette) == 0x74);
static_assert(offsetof(FlcLayout, own_palette) == 0x78);
static_assert(offsetof(FlcLayout, file_size) == 0x7c);
static_assert(sizeof(FlcLayout) == 0x84);

struct Flc : View<Flc, FlcLayout> {
	using View::View;
	CIV3_FIELDS(player, data, directions, frames, load_flags, file, header, owned_5c, owned_60, owned_64, owned_68,
	            owned_6c, owned_70, palette, own_palette, file_size)
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))

	// open's and load's flags: keep a copy of the file rather than its view
	// (`copy`), and give the player a cache of each direction's first frame
	// (`cache`).
	static constexpr uint32_t copy = 4, cache = 2;
	// open's palette modes: a palette of the FLC's own, or a new one added to
	// the engine's palette list; otherwise the one open is given.
	static constexpr uint32_t own_palette_mode = 1, from_list = 2;

	// What open, load and index return.
	enum Error : uint32_t {
		ok = 0,
		has_palette = 3,     // a palette given with own_palette_mode
		out_of_memory = 4,
		not_found = 6,       // the file did not open
		not_loaded = 7,      // no file, or no data
		not_flc = 0x16,      // the magic is not FLC's
		not_8_bits = 0x17,
	};
};

// The virtual base of the objects that an arena can hold (the palette list,
// its nodes and its items): its vtable and the arena it was made in.
struct ArenaVirtualBaseLayout {
	vptr vtable;                       // 0x00
	gaddr<Arena> arena;                // 0x04
};
static_assert(sizeof(ArenaVirtualBaseLayout) == 8);
struct ArenaVirtualBase : View<ArenaVirtualBase, ArenaVirtualBaseLayout> {
	using View::View;
	CIV3_FIELDS(vtable, arena)

	// (flags): the scalar deleting destructor.
	CIV3_VIRTUAL(destroy, 0x00, void(uint32_t))
};

// The engine's palette list (0x00caade8): a list template's instance, whose
// `add` makes a node and an item and has the list's slot 0 fill the item,
// which leaves the palette in `made`. The compiler inlined `add` into open.
struct PaletteListItem;

struct PaletteListLayout {
	vptr vtable;                       // 0x00, slot 0 (item): makes its palette into `made`
	vptr vbtable;                      // 0x04, [1] is the virtual base's offset from here
	gaddr<struct PaletteListNode> head; // 0x08, a PaletteListNode
	gaddr<struct PaletteListNode> current; // 0x0c
	int32_t count;                     // 0x10
	int32_t last;                      // 0x14, the index of the last one added
	gaddr<Arena> arena;                // 0x18, that the nodes and items are made in, or null
	gaddr<Palette> made;               // 0x1c, the palette the last add made
};
static_assert(offsetof(PaletteListLayout, vbtable) == 0x04);
static_assert(offsetof(PaletteListLayout, head) == 0x08);
static_assert(offsetof(PaletteListLayout, current) == 0x0c);
static_assert(offsetof(PaletteListLayout, count) == 0x10);
static_assert(offsetof(PaletteListLayout, last) == 0x14);
static_assert(offsetof(PaletteListLayout, arena) == 0x18);
static_assert(offsetof(PaletteListLayout, made) == 0x1c);
static_assert(sizeof(PaletteListLayout) == 0x20);

struct PaletteList : View<PaletteList, PaletteListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, vbtable, head, current, count, last, arena, made)
	CIV3_VIRTUAL(make_item_palette, 0, uint32_t(gaddr<PaletteListItem>))

	// The list's virtual base, at the offset from the vbptr that the
	// vbtable's second entry gives, and its arena, which nodes and items are
	// made in when the list has none of its own.
	ArenaVirtualBase base() const { return vbtable().virtual_base<ArenaVirtualBase>(1); }
	Ptr<Arena> base_arena() const { return base().arena(); }
	// The complete constructor and deleting destructor use this fixed base.
	ArenaVirtualBase complete_base() const { return member_at<ArenaVirtualBase>(uint32_t{sizeof(Layout)}); }
	static PaletteList from_base(ArenaVirtualBase base) { return civ3::containing<PaletteList>(base, uint32_t{sizeof(Layout)}); }
	CIV3_VIRTUAL(free_item, 4, void(PaletteListItem))
};

// A node of the list, 0x1c bytes, in a circle through `next` and `prev`.
struct PaletteListNodeLayout {
	vptr vbtable;                      // 0x00
	uint32_t key;                      // 0x04, add's argument: 0
	gaddr<PaletteListItem> item;       // 0x08
	gaddr<struct PaletteListNode> next; // 0x0c
	gaddr<struct PaletteListNode> prev; // 0x10
	vptr base_vtable;                  // 0x14, the virtual base
	gaddr<Arena> base_arena;           // 0x18
};
static_assert(offsetof(PaletteListNodeLayout, item) == 0x08);
static_assert(offsetof(PaletteListNodeLayout, next) == 0x0c);
static_assert(offsetof(PaletteListNodeLayout, prev) == 0x10);
static_assert(offsetof(PaletteListNodeLayout, base_vtable) == 0x14);
static_assert(offsetof(PaletteListNodeLayout, base_arena) == 0x18);
static_assert(sizeof(PaletteListNodeLayout) == 0x1c);

struct PaletteListNode : View<PaletteListNode, PaletteListNodeLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, key, item, next, prev, base_vtable, base_arena)

	static constexpr uint32_t size = 0x1c;
	// An item's size.
	static constexpr uint32_t item_size = 0x10;
};

CIV3_GLOBAL(flc_object_arena, object_arena, gaddr<Arena>);
CIV3_GLOBAL(the_palette_list, palette_list, PaletteList);
CIV3_GLOBAL(flc_list_palette_ptr, flc_list_palette, gaddr<Palette>);

} // namespace civ3
