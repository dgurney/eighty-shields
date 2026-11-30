#pragma once

#include "civ3/guest/override.h"
#include "civ3/engine/arena_list.h"
#include "civ3/engine/files.h"
#include "civ3/guest/view.h"
#include "civ3/guest/native.h"

// The engine's FLC animations: the files, the object that holds one in
// memory, and the player base class that decodes its frames into a sprite.
// Units, leaderheads' backgrounds and other animated art are FLC files,
// Autodesk's FLIC format with Civ3's fields in the header's reserved bytes:
// the frames are in rows of `directions`, each `frames_per_direction` long.
#include "jgl/object.h"
#include "jgl/sprite.h"

namespace civ3 {
struct BitmapInfo;

using JglSprite = jgl::Sprite;
using JglPalette = jgl::Palette;
using JglSurface = jgl::Surface;

// What an FLC's close and a palette's release delete through slot 0 of its
// vtable, or an FLC's close through slot 3. Nothing of the game makes one,
// so nothing more of its class is known.
struct FlcAttachment {
	virtual uint32_t delete_owned_object(uint32_t) = 0;
	virtual void unknown_04() = 0;
	virtual void unknown_08() = 0;
	virtual uint32_t delete_drawable_attachment(uint32_t) = 0;
};

// The file's header, 128 bytes, as Autodesk's FLC has it up to oframe2 and
// Civ3 fills the reserved bytes after it.
#pragma pack(push, 1)
struct FlcHeader {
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
	CIV3_FIELDS(size, magic, frames, width, height, depth, creator, oframe1, civ3_58, civ3_5c, directions,
	            frames_per_direction, left, top, sprite_width, sprite_height, direction_ms, direction_mask)

	static constexpr uint16_t flc_magic = 0xaf12;
	static constexpr uint32_t civ3_creator = 0xf1f1f2f2;
	// What the decoder makes up for a file of another creator.
	static constexpr uint32_t made_up_58 = 0x1c;
};
#pragma pack(pop)
static_assert(offsetof(FlcHeader, magic) == 0x04);
static_assert(offsetof(FlcHeader, frames) == 0x06);
static_assert(offsetof(FlcHeader, width) == 0x08);
static_assert(offsetof(FlcHeader, height) == 0x0a);
static_assert(offsetof(FlcHeader, depth) == 0x0c);
static_assert(offsetof(FlcHeader, creator) == 0x1a);
static_assert(offsetof(FlcHeader, oframe1) == 0x50);
static_assert(offsetof(FlcHeader, civ3_58) == 0x58);
static_assert(offsetof(FlcHeader, civ3_5c) == 0x5c);
static_assert(offsetof(FlcHeader, directions) == 0x60);
static_assert(offsetof(FlcHeader, frames_per_direction) == 0x62);
static_assert(offsetof(FlcHeader, left) == 0x64);
static_assert(offsetof(FlcHeader, top) == 0x66);
static_assert(offsetof(FlcHeader, sprite_width) == 0x68);
static_assert(offsetof(FlcHeader, sprite_height) == 0x6a);
static_assert(offsetof(FlcHeader, direction_mask) == 0x70);
static_assert(sizeof(FlcHeader) == 0x80);

// A chunk: its bytes, with the header, and its type. A frame (FlcChunk::frame)
// holds its chunks after a header of 16 bytes; the others' data follow at +6.
#pragma pack(push, 1)
struct FlcChunk {
	uint32_t size;                     // 0x00
	uint16_t type;                     // 0x04
	uint16_t count;                    // 0x06, a frame's chunks, a palette's packets, a delta's lines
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
#pragma pack(pop)
static_assert(offsetof(FlcChunk, type) == 0x04);
static_assert(offsetof(FlcChunk, count) == 0x06);
static_assert(sizeof(FlcChunk) == 0x08);

// A sprite of the engine's, 0x2c bytes, which holds one of jgl's sprites:
// the decoder writes the frames into it.
struct Sprite {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	JglSprite* jgl_sprite; // 0x04, JglSprite's slots below
	int8_t* path;                // 0x08, a deferred PCX file, or null
	struct Palette* palette;     // 0x0c, owned, or null
	int32_t trimmed_width;             // 0x10, without the transparent edges a capture trims (Sprite::capture8)
	int32_t trimmed_height;            // 0x14
	int32_t width;                     // 0x18, the rectangle captured
	int32_t height;                    // 0x1c
	int32_t origin_x;                  // 0x20, added to a draw's destination
	int32_t origin_y;                  // 0x24
	uint32_t flags;                    // 0x28, sprite's creation flags
	virtual void delete_with(uint32_t);
	CIV3_FIELDS(vtable, jgl_sprite, path, palette, trimmed_width, trimmed_height, width, height, origin_x, origin_y, flags)

	// The size of one, as the players' caches have them in an array.
	static const uint32_t size;

	void release();
	void copy(Sprite* source);
	uint32_t draw(Surface* dest, uint32_t x, uint32_t y, Palette* pal);
	void* vector_deleting_destructor(uint32_t flags);
	uint32_t defer_file(const char* path, uint32_t w, uint32_t h);
	uint32_t from_surface(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim);
	uint32_t from_surface_scaled(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);
	void copy_surface(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim);
	void copy_surface_scaled(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);
	uint32_t draw_direct(Surface* dest, uint32_t x, uint32_t y, Palette* pal);
	uint32_t draw_shaded(Surface* dest, uint32_t x, uint32_t y, const uint16_t* shade, Palette* pal);
	uint32_t draw_filtered(Surface* dest, uint32_t x, uint32_t y, const uint8_t* filter, Palette* pal);
	uint32_t draw_keyed(Surface* dest, uint32_t x, uint32_t y, uint32_t key, Palette* pal);
	uint32_t draw_keyed_scaled(Surface* dest, uint32_t x, uint32_t y, uint32_t key, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
	uint32_t draw_shaded_scaled(Surface* dest, uint32_t x, uint32_t y, const uint16_t* shade, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
	uint32_t draw_filtered_scaled(Surface* dest, uint32_t x, uint32_t y, const uint8_t* filter, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
	uint32_t draw_for_hud(Sprite* alpha, Surface* under, Surface* onto, uint32_t x, uint32_t y, Palette* pal);
	uint32_t draw_masked(Sprite* mask, Surface* dest, uint32_t x, uint32_t y, Palette* pal);
	uint32_t draw_blended(Surface* under, Surface* onto, uint32_t x, uint32_t y, const uint8_t* mode, Palette* pal);
	uint32_t draw_tinted(Surface* dest, uint32_t x, uint32_t y, uint32_t amount, Palette* pal, uint32_t tint);
	uint32_t create8(uint32_t w, uint32_t h);
	uint32_t create_screen(uint32_t w, uint32_t h);
	uint32_t draw_scaled(Surface* dest, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
	uint32_t draw_blended_scaled(Surface* under, Surface* onto, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, const uint8_t* mode, Palette* pal);
	uint32_t capture8(Surface* source, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t flags, uint32_t trim);
	uint32_t capture_scaled8(Surface* source, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);
};
inline constexpr uint32_t Sprite::size = sizeof(Sprite);

// The count precedes the first sprite in the MSVC array allocation
// (Sprite::vector_deleting_destructor, 0x00419160).
struct SpriteArray {
	int32_t count;
	civ3::Sprite first;
	CIV3_FIELDS(count, first)

	static const uint32_t header_size;
};
// The original array starts at offset 4.
inline constexpr uint32_t SpriteArray::header_size = offsetof(SpriteArray, first);

// The vtable slots of jgl's sprites that the decoder calls, all thiscall.
namespace jgl_sprite {
inline constexpr uint32_t palette = 0x14;  // (): its jgl palette (Palette::jgl_get and jgl_set)
inline constexpr uint32_t pixels = 0x20;   // (): its pixels, a byte each
inline constexpr uint32_t written = 0x24;  // (1), after the decoder has written them
inline constexpr uint32_t pitch = 0x2c;    // (): the bytes a row of its pixels takes
inline constexpr uint32_t width = 0x30;    // ()
inline constexpr uint32_t height = 0x34;   // ()
} // namespace jgl_sprite

inline JglSprite* drawing_sprite(Sprite* sprite) { return sprite->jgl_sprite; }

struct Flc;

// The player of an FLC, 0x44 bytes: the FLC it
// plays, and the sprite that the direction's frames decode into, one after
// the other; with the cache, the first frame of each direction is a sprite
// of its own, which the frame's chunks are copied from instead.
struct FlcPlayer {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	Flc* flc;                    // 0x04, or null
	Sprite sprite;              // 0x08
	Sprite* cache;               // 0x34, Sprites, one a direction, or null
	uint8_t* chunk;              // 0x38, the next frame's
	int32_t frame;                     // 0x3c, the last frame decoded, in the direction's cycle
	int32_t direction;                 // 0x40, -1 for none yet
	CIV3_FIELDS(vtable, flc, cache, chunk, frame, direction)
	virtual void delete_with(uint32_t);

	void release();
	Sprite* loaded_sprite();
	uint32_t attach(civ3::Flc* flc, uint32_t cache);
	Sprite* decode(uint32_t direction, uint32_t frame, Sprite* target);
};

// The engine's palette (0x005fbfa0), 0x58 bytes, which holds one of
// jgl's once its slot 0 has made it.
struct PaletteEffect {
	int32_t index;
	FlcAttachment* object;
	uint8_t active;
	uint8_t running;
	uint8_t pad[2];
	void* buffer;
	CIV3_FIELDS(index, object, active, running, buffer)
};
// Original PaletteEffect.object = 4.
// Original PaletteEffect.active = 8.
// Original PaletteEffect.running = 9.
// Original PaletteEffect.buffer = 12.
// Original PaletteEffect* size = 16.

struct Palette {
	// Its vtable: slot 0 (): makes `jgl_palette`
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	JglPalette* jgl_palette;     // 0x04, or null
	PaletteEffect effects[5];   // 0x08, palette animations
	CIV3_FIELDS(vtable, jgl_palette, effects)

	static const uint32_t size;
	// Its vtable's slot 0, and jgl's palette's GetRGB and SetRGB
	// (buffer, first, count), with three bytes an entry.
	static constexpr uint32_t make = 0x00;
	static constexpr uint32_t jgl_get = 0x10, jgl_set = 0x14;
	virtual uint32_t make_palette();
	static constexpr uint32_t entries = 0x100;

	void assign(Palette* unused_arg_0);
	void release();
	uint32_t present();
	void destruct();
	uint32_t set_quads(BitmapInfo* info, uint32_t first, uint32_t count);
};
inline constexpr uint32_t Palette::size = sizeof(Palette);

// The FLC (vtable 0x0066a634), 0x84 bytes: the file in memory, which
// plays itself as its player, and the tables of its frames.
struct Flc : FlcPlayer {
	// The player base: 0x00.
	const FlcPlayer& player() const { return *this; }
	Vtable class_vtable() const override;
	void delete_with(uint32_t flags) override;
	uint8_t* data;               // 0x44, the file's bytes, the mapped file's or a copy
	uint8_t** directions;  // 0x48, each direction's first frame
	uint8_t** frames;      // 0x4c, the other frames, direction by direction
	uint32_t load_flags;               // 0x50, which the callers pass to open
	MappedFile* file;            // 0x54, while the data is its view
	FlcHeader* header;           // 0x58, the data's
	// Objects that close deletes, which the decoder never makes: through
	// slot 0 of their vtables (0x5c, 0x60), the palette's destructor (0x64,
	// 0x68) or slot 3 (0x6c, 0x70).
	FlcAttachment* owned_5c; // 0x5c
	FlcAttachment* owned_60; // 0x60
	Palette* owned_64;           // 0x64
	Palette* owned_68;           // 0x68
	FlcAttachment* owned_6c; // 0x6c
	FlcAttachment* owned_70; // 0x70
	Palette* palette;            // 0x74, that the colour chunks load, or null
	Palette* own_palette;        // 0x78, one the FLC made for itself
	uint32_t file_size;                // 0x7c
	uint32_t pad0;                     // 0x80
	CIV3_FIELDS(player, data, directions, frames, load_flags, file, header, owned_5c, owned_60, owned_64, owned_68,
	            owned_6c, owned_70, palette, own_palette, file_size)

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

	uint32_t delta_fli(FlcChunk* unused_arg_0, civ3::FlcPlayer* unused_arg_1, civ3::Sprite* unused_arg_2);
	void close();
	Sprite* next_frame(civ3::FlcPlayer* player, civ3::Sprite* target);
	uint32_t black(FlcChunk* unused_arg_0, civ3::FlcPlayer* unused_arg_1, civ3::Sprite* target);
	uint32_t index(uint32_t direction_count, uint32_t frame_count);
	uint32_t open(const char* source, uint32_t open_flags, Palette* palette, uint32_t palette_mode);
	Sprite* decode_frame(uint32_t direction_index, uint32_t frame_index, civ3::FlcPlayer* player, civ3::Sprite* target);
	uint32_t chunk(FlcChunk* chunk, civ3::FlcPlayer* player, civ3::Sprite* target);
	uint32_t color(FlcChunk* chunk);
	uint32_t delta_flc(FlcChunk* chunk, civ3::FlcPlayer* unused_arg_1, civ3::Sprite* target);
	uint32_t byte_run(FlcChunk* chunk, civ3::FlcPlayer* unused_arg_1, civ3::Sprite* target);
	uint32_t fli_copy(FlcChunk* chunk, civ3::FlcPlayer* unused_arg_1, civ3::Sprite* target);
	uint32_t load(uint32_t flags);
};

// An item of the palette list: the palette its fill made.
struct PaletteListItem : virtual ArenaVirtualBase {
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	Palette* palette;
	CIV3_FIELDS(vtable, palette)
};

using PaletteListNode = ArenaListNode<PaletteListItem>;

// The engine's palette list (0x00caade8), whose add makes a node and an
// item and has the list's slot 0 fill the item, which leaves the palette in
// `made`. The compiler inlined `add` into open.
struct PaletteList : ArenaList<PaletteListItem> {
	Vtable list_class() const override;
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	uint32_t fill_item(PaletteListItem* item) override;
	void free_item(PaletteListItem* item) override;
	Palette* made; // the palette the last add made
	CIV3_FIELDS(vtable, first, cursor, count, index, arena, made)

	uint32_t add(uint32_t id);
	void destruct();
	PaletteList* scalar_deleting_destructor(uint32_t flags);
};

template <> Vtable ArenaList<PaletteListItem>::list_class() const;
template <> Vtable ArenaList<PaletteListItem>::class_vtable() const;
extern template struct ArenaListNode<PaletteListItem>;
extern template struct ArenaList<PaletteListItem>;

} // namespace civ3

namespace civ3::engine {

civ3::Flc* flc_construct(civ3::Flc* flc);
void flc_destruct(civ3::FlcPlayer* player);

} // namespace civ3::engine
