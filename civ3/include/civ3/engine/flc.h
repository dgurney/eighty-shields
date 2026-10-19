// The engine's FLC animations (docs/re/engine.md, "FLC animations"): the
// files, the object that holds one in memory, and the player base class that
// decodes its frames into a sprite. Units, leaderheads' backgrounds and other
// animated art are FLC files, Autodesk's FLIC format with Civ3's fields in
// the header's reserved bytes: the frames are in rows of `directions`, each
// `frames_per_direction` long.
#pragma once

#include "civ3/view.h"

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
	uint32_t civ3_6c;                  // 0x6c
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
	CIV3_FIELD(size) CIV3_FIELD(magic) CIV3_FIELD(frames) CIV3_FIELD(width) CIV3_FIELD(height) CIV3_FIELD(depth)
	CIV3_FIELD(creator) CIV3_FIELD(oframe1) CIV3_FIELD(civ3_58) CIV3_FIELD(civ3_5c) CIV3_FIELD(directions)
	CIV3_FIELD(frames_per_direction) CIV3_FIELD(left) CIV3_FIELD(top) CIV3_FIELD(sprite_width)
	CIV3_FIELD(sprite_height) CIV3_FIELD(direction_mask)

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
	CIV3_FIELD(size) CIV3_FIELD(type) CIV3_FIELD(count)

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

// A sprite of the engine's, 0x2c bytes, which holds one of jgl's sprites
// (docs/re/jgl.md, 2.5): the decoder writes the frames into it.
struct SpriteLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x00
	uint32_t jgl_sprite;               // 0x04, JglSprite's slots below
};
static_assert(offsetof(SpriteLayout, jgl_sprite) == 0x04);
static_assert(sizeof(SpriteLayout) <= 0x2c);

struct Sprite : View<Sprite, SpriteLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(jgl_sprite)

	// The size of one, as the players' caches have them in an array.
	static constexpr uint32_t size = 0x2c;
};

// The vtable slots of jgl's sprites that the decoder calls, all thiscall.
namespace jgl_sprite {
inline constexpr uint32_t pixels = 0x20;   // (): its pixels, a byte each
inline constexpr uint32_t written = 0x24;  // (1), after the decoder has written them
inline constexpr uint32_t width = 0x30;    // ()
inline constexpr uint32_t height = 0x34;   // ()
} // namespace jgl_sprite

struct Flc;

// The player of an FLC (vtable Steam 0x006824c0), 0x44 bytes: the FLC it
// plays, and the sprite that the direction's frames decode into, one after
// the other; with the cache, the first frame of each direction is a sprite
// of its own, which the frame's chunks are copied from instead.
struct FlcPlayerLayout {
	uint32_t vtable;                   // 0x00
	gaddr<Flc> flc;                    // 0x04, or null
	uint8_t sprite[0x34 - 0x08];       // 0x08, a Sprite
	uint32_t cache;                    // 0x34, Sprites, one a direction, or null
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
	CIV3_FIELD(vtable) CIV3_FIELD(flc) CIV3_FIELD(cache) CIV3_FIELD(chunk) CIV3_FIELD(frame) CIV3_FIELD(direction)

	static constexpr uint32_t sprite_at = static_cast<uint32_t>(offsetof(FlcPlayerLayout, sprite));
	Sprite sprite() const { return {mem, addr + sprite_at}; }
};

// The engine's mapped file (Steam 0x0064dd70), 0x14 bytes: a file mapped
// into memory whole.
struct MappedFileLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x00, its slot 0 the scalar deleting destructor
	gaddr<uint8_t> view;               // 0x04, the file's bytes
	uint32_t handle;                   // 0x08, the file's, for GetFileSize
};
static_assert(offsetof(MappedFileLayout, view) == 0x04);
static_assert(offsetof(MappedFileLayout, handle) == 0x08);
static_assert(sizeof(MappedFileLayout) <= 0x14);

struct MappedFile : View<MappedFile, MappedFileLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(view) CIV3_FIELD(handle)

	static constexpr uint32_t size = 0x14;
	// open(path, 1): whether it is mapped.
	static constexpr uint32_t read_only = 1;
};

// The engine's palette (Steam 0x0060f580), 0x58 bytes, which holds one of
// jgl's (docs/re/jgl.md, 2.6) once its slot 0 has made it.
struct PaletteLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x00, slot 0 (): makes `jgl_palette`
	uint32_t jgl_palette;              // 0x04, or null
};
static_assert(offsetof(PaletteLayout, jgl_palette) == 0x04);
static_assert(sizeof(PaletteLayout) <= 0x58);

struct Palette : View<Palette, PaletteLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(jgl_palette)

	static constexpr uint32_t size = 0x58;
	// Its vtable's slot 0, and jgl's palette's GetRGB and SetRGB
	// (buffer, first, count), with three bytes an entry.
	static constexpr uint32_t make = 0x00;
	static constexpr uint32_t jgl_get = 0x10, jgl_set = 0x14;
	static constexpr uint32_t entries = 0x100;
};

// The FLC (vtable Steam 0x00687740), 0x84 bytes: the file in memory, which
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
	uint32_t owned_5c;                 // 0x5c
	uint32_t owned_60;                 // 0x60
	gaddr<Palette> owned_64;           // 0x64
	gaddr<Palette> owned_68;           // 0x68
	uint32_t owned_6c;                 // 0x6c
	uint32_t owned_70;                 // 0x70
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
	CIV3_FIELD(player) CIV3_FIELD(data) CIV3_FIELD(directions) CIV3_FIELD(frames) CIV3_FIELD(load_flags)
	CIV3_FIELD(file) CIV3_FIELD(header) CIV3_FIELD(owned_5c) CIV3_FIELD(owned_60) CIV3_FIELD(owned_64)
	CIV3_FIELD(owned_68) CIV3_FIELD(owned_6c) CIV3_FIELD(owned_70) CIV3_FIELD(palette) CIV3_FIELD(own_palette)
	CIV3_FIELD(file_size)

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

// The engine's palette list (Steam 0x00ccd688, GOG
// 0x00caade8): a list template's instance, whose `add` makes a node and an
// item and has the list's slot 0 fill the item, which leaves the palette in
// `made`. GOG's compiler inlined `add` into open; Steam's calls it.
struct PaletteListLayout {
	uint32_t vtable;                   // 0x00, slot 0 (item): makes its palette into `made`
	uint32_t vbtable;                  // 0x04, [1] is the virtual base's offset from here
	uint32_t head;                     // 0x08, a PaletteListNode
	uint32_t current;                  // 0x0c
	int32_t count;                     // 0x10
	int32_t last;                      // 0x14, the index of the last one added
	uint32_t arena;                    // 0x18, that the nodes and items are made in, or null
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
	CIV3_FIELD(vtable) CIV3_FIELD(vbtable) CIV3_FIELD(head) CIV3_FIELD(current) CIV3_FIELD(count) CIV3_FIELD(last)
	CIV3_FIELD(arena) CIV3_FIELD(made)

	// The arena of the list's virtual base, which nodes and items are made in
	// when the list has none of its own: the base's second dword, the base at
	// the offset from the vbptr that the vbtable's second entry gives.
	uint32_t base_arena() const {
		const uint32_t vbptr = addr + static_cast<uint32_t>(offsetof(PaletteListLayout, vbtable));
		return rc::rd32(mem, vbptr + rc::rd32(mem, vbtable() + 4) + 4);
	}
};

// A node of the list, 0x1c bytes, in a circle through `next` and `prev`.
struct PaletteListNodeLayout {
	uint32_t vbtable;                  // 0x00
	uint32_t key;                      // 0x04, add's argument: 0
	uint32_t item;                     // 0x08
	uint32_t next;                     // 0x0c
	uint32_t prev;                     // 0x10
	uint32_t base_vtable;              // 0x14, the virtual base
	uint32_t base_arena;               // 0x18
};
static_assert(offsetof(PaletteListNodeLayout, item) == 0x08);
static_assert(offsetof(PaletteListNodeLayout, next) == 0x0c);
static_assert(offsetof(PaletteListNodeLayout, prev) == 0x10);
static_assert(offsetof(PaletteListNodeLayout, base_vtable) == 0x14);
static_assert(offsetof(PaletteListNodeLayout, base_arena) == 0x18);
static_assert(sizeof(PaletteListNodeLayout) == 0x1c);

struct PaletteListNode : View<PaletteListNode, PaletteListNodeLayout> {
	using View::View;
	CIV3_FIELD(vbtable) CIV3_FIELD(key) CIV3_FIELD(item) CIV3_FIELD(next) CIV3_FIELD(prev) CIV3_FIELD(base_vtable)
	CIV3_FIELD(base_arena)

	static constexpr uint32_t size = 0x1c;
	// An item's size.
	static constexpr uint32_t item_size = 0x10;
};

} // namespace civ3
