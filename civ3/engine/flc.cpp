// The engine's FLC decoder (docs/re/engine.md, "FLC animations"): open reads
// the file into memory and makes the tables of its frames, and decode_frame
// plays a direction's frames into the player's sprite up to the one asked
// for, through the chunk handlers, which write the pixels into jgl's sprite.
//
// The decoder keeps the original's quirks: COLOR_64 palettes are not scaled
// from 6 to 8 bits, DELTA_FLI chunks are ignored, the pixels are written
// without the sprite's pitch, and the frame of a
// direction's cycle after its last is the ring frame, which leads back to its
// first.
//
// It calls the sprites', palettes' and files' methods, whose code runs on the
// same stack, so every function keeps the original's frame and the registers
// its callees see (override.h, civ3::push). Steam's are compiled without
// optimisation, each in a frame of its own (civ3::enter_frame) that holds its
// locals; GOG's compiler kept them in registers, inlined the files' and
// palettes' small methods, memcpy and memset, and the palette list's `add`
// into open: the code keeps each release's.

#include "civ3/engine/flc.h"
#include "civ3/override.h"

namespace {

using civ3::pop;
using civ3::push;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint16_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr16(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr16(c.mem, a, static_cast<uint16_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// A register with its low word replaced, as `mov dx, ...` leaves it.
uint32_t low16(uint32_t r, uint32_t v) { return (r & ~0xFFFFu) | (v & 0xFFFF); }
// A byte sign-extended, as movsx does.
uint32_t sx8(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(v))); }

using civ3::Flc;
using civ3::FlcChunk;
using civ3::FlcHeader;
using civ3::FlcPlayer;
using civ3::Palette;
namespace jgl_sprite = civ3::jgl_sprite;

// The jgl sprite of the sprite that a handler decodes into.
uint32_t jgl_sprite_of(const rc::Cpu& c, uint32_t sprite) { return civ3::Sprite(c, sprite).jgl_sprite(); }

} // namespace

CIV3_RECOMPILED(flc_player_construct);
CIV3_RECOMPILED(flc_player_attach);
CIV3_RECOMPILED(sprite_copy);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_RECOMPILED(mapped_file_construct);
CIV3_HAND_WRITTEN(mapped_file_open);
CIV3_RECOMPILED(palette_construct);
CIV3_HAND_WRITTEN(flc_close);
CIV3_HAND_WRITTEN(flc_load);
CIV3_HAND_WRITTEN(flc_index);
CIV3_HAND_WRITTEN(flc_next_frame);
CIV3_HAND_WRITTEN(flc_chunk);
CIV3_HAND_WRITTEN(flc_color);
CIV3_HAND_WRITTEN(flc_delta_flc);
CIV3_HAND_WRITTEN(flc_delta_fli);
CIV3_HAND_WRITTEN(flc_black);
CIV3_HAND_WRITTEN(flc_byte_run);
CIV3_HAND_WRITTEN(flc_fli_copy);

#ifdef CIV3_RELEASE_STEAM

CIV3_RECOMPILED(mapped_file_size);
CIV3_RECOMPILED(mapped_file_view);
CIV3_RECOMPILED(palette_delete);
CIV3_RECOMPILED(palette_get);
CIV3_RECOMPILED(palette_set);
CIV3_RECOMPILED(palette_list_add);
CIV3_HAND_WRITTEN(memcpy);
CIV3_HAND_WRITTEN(memset);
CIV3_HAND_WRITTEN(abs);

namespace {

// A word sign-extended, as movsx does.
uint32_t sx16(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); }

// Steam's methods start alike: the frame, and `this` in its first local.
uint32_t enter_method(rc::Cpu& c, uint32_t locals) {
	const uint32_t self = c.ecx;
	const uint32_t frame = civ3::enter_frame(c, locals);
	wr32(c, frame - 4, self);
	return frame;
}

// The virtual call `object->slot(1)` of an object that the original has in
// two locals first (`if (p) delete p;`, the temporaries at `copy` and
// `copy + 4`), with the result in `result`. eax and edx are the original's at
// the call.
void delete_virtual(rc::Cpu& c, uint32_t object, uint32_t slot, uint32_t copy, uint32_t result, uint32_t eax,
                    uint32_t edx, uint32_t ret) {
	wr32(c, copy, object);
	wr32(c, copy + 4, object);
	c.eax = eax;
	c.edx = edx;
	wr32(c, result, civ3::call_virtual(c, object, slot, {1}, ret));
}

// A palette deleted with its scalar deleting destructor, as delete_virtual.
void delete_palette(rc::Cpu& c, uint32_t palette, uint32_t copy, uint32_t result, uint32_t eax, uint32_t edx,
                    uint32_t ret) {
	wr32(c, copy, palette);
	wr32(c, copy + 4, palette);
	c.eax = eax;
	c.ecx = palette;
	c.edx = edx;
	wr32(c, result, civ3::call(c, civ3_palette_delete, {1}, ret));
}

// The pixels of the sprite a handler decodes into (`target`, its third
// argument), with the call's registers, and its call after the decoder has
// written them.
uint32_t lock_pixels(rc::Cpu& c, uint32_t target, uint32_t ret) {
	const uint32_t sprite = jgl_sprite_of(c, target);
	c.eax = sprite;
	c.edx = rd32(c, sprite);
	return civ3::call_virtual(c, sprite, jgl_sprite::pixels, {}, ret);
}
uint32_t sprite_size(rc::Cpu& c, uint32_t target, uint32_t slot, uint32_t ret) {
	const uint32_t sprite = jgl_sprite_of(c, target);
	c.eax = sprite;
	c.edx = rd32(c, sprite);
	return civ3::call_virtual(c, sprite, slot, {}, ret);
}

} // namespace

// The constructor: the player's, then the FLC's fields cleared.
CIV3_THISCALL(flc_construct, 0) {
	const Flc flc(c, c.ecx);
	enter_method(c, 0x44);
	civ3::call(c, civ3_flc_player_construct, {}, civ3::entries::flc_construct + 0x14);
	flc.player().vtable() = civ3::globals::flc_vtable;
	flc.load_flags() = 0;
	flc.file() = nullptr;
	flc.owned_6c() = 0;
	flc.owned_70() = 0;
	flc.owned_5c() = 0;
	flc.owned_60() = 0;
	flc.owned_64() = nullptr;
	flc.owned_68() = nullptr;
	flc.palette() = nullptr;
	flc.own_palette() = nullptr;
	flc.data() = nullptr;
	flc.header() = nullptr;
	flc.file_size() = 0;
	flc.directions() = nullptr;
	flc.frames() = nullptr;
	c.ecx = c.edx = flc.addr;
	civ3::leave_frame(c);
	return flc.addr;
}

// close(): the file, its data and tables, and the objects the FLC owns
// deleted, and its fields cleared; the palette it loads is only forgotten.
CIV3_THISCALL(flc_close, 0) {
	constexpr uint32_t self = civ3::entries::flc_close;
	const Flc flc(c, c.ecx);
	const uint32_t frame = enter_method(c, 0xb0);
	flc.palette() = nullptr;
	if (const uint32_t file = flc.file().get()) {
		delete_virtual(c, file, 0, frame - 0xc, frame - 0x54, rd32(c, file), file, self + 0x43);
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if (const uint32_t o = flc.owned_6c()) {
		delete_virtual(c, o, 0xc, frame - 0x14, frame - 0x58, o, rd32(c, o), self + 0x8e);
		flc.owned_6c() = 0;
	}
	if (const uint32_t o = flc.owned_70()) {
		delete_virtual(c, o, 0xc, frame - 0x1c, frame - 0x5c, rd32(c, o), o, self + 0xcf);
		flc.owned_70() = 0;
	}
	if (const uint32_t p = flc.owned_64().get()) {
		delete_palette(c, p, frame - 0x24, frame - 0x60, flc.addr, p, self + 0x10d);
		flc.owned_64() = nullptr;
	}
	if (const uint32_t p = flc.owned_68().get()) {
		delete_palette(c, p, frame - 0x2c, frame - 0x64, p, flc.addr, self + 0x14b);
		flc.owned_68() = nullptr;
	}
	if (const uint32_t o = flc.owned_5c()) {
		delete_virtual(c, o, 0, frame - 0x34, frame - 0x68, o, rd32(c, o), self + 0x18b);
		flc.owned_5c() = 0;
	}
	if (const uint32_t o = flc.owned_60()) {
		delete_virtual(c, o, 0, frame - 0x3c, frame - 0x6c, rd32(c, o), o, self + 0x1cb);
		flc.owned_60() = 0;
	}
	if (const uint32_t p = flc.own_palette().get()) {
		delete_palette(c, p, frame - 0x44, frame - 0x70, flc.addr, p, self + 0x209);
		flc.own_palette() = nullptr;
	}
	// The data, unless it is the file's view, and the tables.
	if (const uint32_t data = flc.data().get()) {
		wr32(c, frame - 0x48, data);
		c.eax = c.ecx = data;
		c.edx = flc.addr;
		civ3::call(c, civ3_operator_delete, {data}, self + 0x23a);
		flc.data() = nullptr;
	}
	if (const uint32_t table = flc.directions().get()) {
		wr32(c, frame - 0x4c, table);
		c.eax = c.edx = table;
		c.ecx = flc.addr;
		civ3::call(c, civ3_operator_delete, {table}, self + 0x262);
		flc.directions() = nullptr;
	}
	if (const uint32_t table = flc.frames().get()) {
		wr32(c, frame - 0x50, table);
		c.eax = flc.addr;
		c.ecx = c.edx = table;
		civ3::call(c, civ3_operator_delete, {table}, self + 0x28a);
		flc.frames() = nullptr;
	}
	flc.load_flags() = 0;
	flc.header() = nullptr;
	flc.file_size() = 0;
	c.ecx = c.edx = flc.addr;
	civ3::leave_frame(c);
	return flc.addr;
}

// load(flags): the open file's bytes as the FLC's data, the file's view
// itself or (with Flc::copy) a copy, and the header checked: FLC's magic and
// 8 bits a pixel. A file of another creator than Civ3 is always copied, and
// its copy gets the header fields of one direction of all its frames.
CIV3_THISCALL(flc_load, 1) {
	constexpr uint32_t self = civ3::entries::flc_load;
	const uint32_t flags = A(0);
	const Flc flc(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x64);
	auto done = [&](uint32_t r) {
		civ3::leave_frame(c);
		return r;
	};
	c.eax = flc.addr;
	if (!flc.file()) return done(Flc::not_loaded);
	c.ecx = flc.file().get();
	flc.file_size() = civ3::call(c, civ3_mapped_file_size, {}, self + 0x2a);
	c.eax = flc.addr;
	c.ecx = flc.file().get();
	c.edx = flc.addr;
	flc.header().set(civ3::call(c, civ3_mapped_file_view, {}, self + 0x3b));
	const FlcHeader header = *flc.header();
	c.edx = flc.addr;
	c.eax = header.addr;
	c.ecx = header.magic();
	if (header.magic() != FlcHeader::flc_magic) return done(Flc::not_flc);
	c.ecx = header.depth();
	if (header.depth() != 8) return done(Flc::not_8_bits);

	// The file deleted once its bytes are copied, through two locals.
	auto delete_file = [&](uint32_t copy, uint32_t result, uint32_t ret) {
		const uint32_t file = flc.file().get();
		delete_virtual(c, file, 0, copy, result, file, rd32(c, file), self + ret);
		flc.file() = nullptr;
	};
	if (header.creator() == FlcHeader::civ3_creator) {
		c.ecx = flags & Flc::copy;
		if (flags & Flc::copy) {
			c.eax = flc.file_size();
			c.edx = flc.addr;
			const uint32_t data = civ3::call(c, civ3_operator_new, {flc.file_size()}, self + 0xa7);
			wr32(c, frame - 8, data);
			flc.data().set(data);
			c.eax = c.ecx = flc.addr;
			if (!data) {
				c.edx = 0;
				civ3::call(c, civ3_flc_close, {}, self + 0xc7);
				return done(Flc::out_of_memory);
			}
			// memcpy's size is pushed before the view is asked for.
			c.edx = flc.file_size();
			push(c, c.edx);
			c.ecx = flc.file().get();
			const uint32_t view = civ3::call(c, civ3_mapped_file_view, {}, self + 0xe3);
			c.eax = view;
			c.ecx = flc.addr;
			c.edx = data;
			civ3::call(c, civ3_memcpy, {data, view}, self + 0xf0);
			c.esp += 4;
			delete_file(frame - 0x10, frame - 0x20, 0x114);
		} else {
			c.ecx = flc.file().get();
			flc.data().set(civ3::call(c, civ3_mapped_file_view, {}, self + 0x137));
		}
		c.eax = flc.addr;
		c.edx = flc.data().get();
		flc.header().set(c.edx);
	} else {
		c.eax = flc.addr;
		c.ecx = flc.file_size();
		const uint32_t data = civ3::call(c, civ3_operator_new, {flc.file_size()}, self + 0x15a);
		wr32(c, frame - 0x14, data);
		flc.data().set(data);
		c.eax = data;
		c.edx = flc.addr;
		if (!data) {
			c.ecx = flc.addr;
			civ3::call(c, civ3_flc_close, {}, self + 0x17a);
			return done(Flc::out_of_memory);
		}
		c.eax = flc.file_size();
		push(c, c.eax);
		c.ecx = flc.file().get();
		const uint32_t view = civ3::call(c, civ3_mapped_file_view, {}, self + 0x196);
		c.eax = data;
		c.edx = flc.addr;
		civ3::call(c, civ3_memcpy, {data, view}, self + 0x1a3);
		c.esp += 4;
		delete_file(frame - 0x1c, frame - 0x24, 0x1c7);
		const FlcHeader made(c, flc.data().get());
		flc.header().set(made.addr);
		made.civ3_58() = FlcHeader::made_up_58;
		made.frames_per_direction() = made.frames();
		made.directions() = 1;
		made.civ3_5c() = 0;
		made.left() = 0;
		made.top() = 0;
		made.sprite_width() = made.width();
		made.sprite_height() = made.height();
		made.creator() = FlcHeader::civ3_creator;
		c.edx = flc.addr;
	}
	c.ecx = flc.addr;
	return done(flc.data() ? Flc::ok : Flc::not_loaded);
}

// index(directions, frames): the tables of the frames, of the counts' low
// words. Each direction has `frames` frames and the ring frame, but for the
// last, whose ring frame is not looked for: `directions` gets each one's
// first, and `frames` the others, the ring frames left out. A frame is the
// next chunk of the frame type, past chunks of others. The frames table is
// cleared for a quarter of its size only.
CIV3_THISCALL(flc_index, 2) {
	constexpr uint32_t self = civ3::entries::flc_index;
	const uint32_t directions = A(0) & 0xFFFF, frames = A(1) & 0xFFFF;
	const Flc flc(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x64);
	auto done = [&](uint32_t r) {
		civ3::leave_frame(c);
		return r;
	};
	c.eax = flc.addr;
	if (!flc.data()) return done(Flc::not_loaded);
	c.ecx = flc.addr;
	if (const uint32_t old = flc.directions().get()) {
		wr32(c, frame - 0x1c, old);
		c.eax = c.ecx = old;
		c.edx = flc.addr;
		civ3::call(c, civ3_operator_delete, {old}, self + 0x3a);
	}
	c.edx = directions * 4;
	const uint32_t firsts = civ3::call(c, civ3_operator_new, {c.edx}, self + 0x4f);
	wr32(c, frame - 0x20, firsts);
	flc.directions().set(firsts);
	c.eax = frames;
	c.ecx = firsts;
	c.edx = directions * frames * 4;
	const uint32_t others = civ3::call(c, civ3_operator_new, {c.edx}, self + 0x7b);
	wr32(c, frame - 0x24, others);
	flc.frames().set(others);
	c.eax = others;
	c.ecx = frames;
	c.edx = flc.addr;
	civ3::call(c, civ3_memset, {others, 0, directions * frames}, self + 0xad);
	c.ecx = flc.addr;
	if (!flc.directions()) return done(Flc::out_of_memory);

	const uint32_t first = flc.data().get() + flc.header()->oframe1();
	uint32_t p = first;
	wr32(c, frame - 8, p);
	uint32_t k = 0;
	wr32(c, frame - 0x18, k);
	c.edx = p;
	for (uint32_t d = 0;; ++d) {
		wr32(c, frame - 0xc, d);
		c.ecx = directions;
		if (static_cast<int32_t>(d) >= static_cast<int32_t>(directions)) break;
		flc.directions()[d].set(p);
		wr32(c, frame - 0x14, p);
		for (uint32_t f = 0;; ++f) {
			wr32(c, frame - 0x10, f);
			c.edx = frames + 1;
			if (static_cast<int32_t>(f) >= static_cast<int32_t>(frames + 1)) break;
			if (f == frames && d == directions - 1) break;
			do {
				p += rd32(c, p);
				wr32(c, frame - 8, p);
				wr32(c, frame - 0x14, p);
			} while (FlcChunk(c, p).type() != FlcChunk::frame);
			if (f != frames) {
				flc.frames()[k].set(p);
				wr32(c, frame - 0x18, ++k);
			}
		}
	}
	return done(Flc::ok);
}

// open(path, flags, palette, mode): the FLC file at `path` loaded (load's
// flags), its frames indexed, and the FLC set up to play itself, with
// Flc::cache the player's cache. Without a path, the FLC loaded before is
// indexed again. The palette that the colour chunks load is `palette`, or
// with Flc::own_palette_mode one of the FLC's own (and `palette` must be
// null), or with Flc::from_list a new one added to the engine's palette
// list. Anything that fails closes the FLC.
CIV3_THISCALL(flc_open, 4) {
	constexpr uint32_t self = civ3::entries::flc_open;
	const uint32_t path = A(0), flags = A(1), mode = A(3);
	const Flc flc(c, c.ecx);
	const uint32_t entry = c.esp;
	push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t frame = c.ebp;
	// The exception registration of the constructors' calls, with the try
	// level -1 outside them.
	const uint32_t try_level = frame - 4;
	push(c, 0xFFFFFFFFu);
	push(c, civ3::entries::flc_open_unwind);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	c.esp -= 0x78;
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	wr32(c, frame - 0x10, flc.addr);
	const uint32_t palette_arg = entry + 0xc;
	auto done = [&](uint32_t r) {
		c.ecx = rd32(c, frame - 0xc);
		wr32(c, c.fs_base, c.ecx);
		c.esp = c.ebp;
		c.ebp = pop(c);
		return r;
	};
	auto fail = [&](uint32_t ret, uint32_t r) {
		c.ecx = flc.addr;
		civ3::call(c, civ3_flc_close, {}, self + ret);
		return done(r);
	};

	if (path) {
		c.ecx = flc.addr;
		civ3::call(c, civ3_flc_close, {}, self + 0x33);
		c.eax = flc.addr;
		if (const uint32_t file = flc.file().get()) {
			delete_virtual(c, file, 0, frame - 0x1c, frame - 0x38, file, rd32(c, file), self + 0x5d);
			c.eax = flc.addr;
			flc.file() = nullptr;
		}
		const uint32_t block = civ3::call(c, civ3_operator_new, {civ3::MappedFile::size}, self + 0x7a);
		wr32(c, frame - 0x24, block);
		wr32(c, try_level, 0);
		uint32_t file = 0;
		if (block) {
			c.eax = c.ecx = block;
			file = civ3::call(c, civ3_mapped_file_construct, {}, self + 0x95);
		}
		wr32(c, frame - 0x3c, file);
		wr32(c, frame - 0x20, file);
		wr32(c, try_level, 0xFFFFFFFFu);
		flc.file().set(file);
		c.eax = c.ecx = file;
		c.edx = flc.addr;
		if (!civ3::call(c, civ3_mapped_file_open, {path, civ3::MappedFile::sequential}, self + 0xc8))
			return fail(0xd4, Flc::not_found);

		uint32_t palette = rd32(c, palette_arg);
		c.eax = mode & Flc::own_palette_mode;
		if (mode & Flc::own_palette_mode) {
			if (palette) return fail(0xfa, Flc::has_palette);
			c.ecx = flc.addr;
			if (!flc.own_palette()) {
				const uint32_t block = civ3::call(c, civ3_operator_new, {Palette::size}, self + 0x114);
				wr32(c, frame - 0x2c, block);
				wr32(c, try_level, 1);
				uint32_t made = 0;
				if (block) {
					c.eax = c.ecx = block;
					made = civ3::call(c, civ3_palette_construct, {}, self + 0x12f);
				}
				wr32(c, frame - 0x40, made);
				wr32(c, frame - 0x28, made);
				wr32(c, try_level, 0xFFFFFFFFu);
				flc.own_palette().set(made);
				c.eax = c.edx = flc.addr;
				if (!made) return fail(0x162, Flc::out_of_memory);
			}
			palette = flc.own_palette().get();
			wr32(c, palette_arg, palette);
			c.eax = rd32(c, palette);
			c.edx = palette;
			civ3::call_virtual(c, palette, Palette::make, {}, self + 0x17f);
		} else if (mode & Flc::from_list) {
			c.ecx = mode & Flc::from_list;
			c.edx = flc.addr;
			if (const uint32_t own = flc.own_palette().get()) {
				delete_palette(c, own, frame - 0x34, frame - 0x44, flc.addr, own, self + 0x1b3);
				c.eax = flc.addr;
				flc.own_palette() = nullptr;
			}
			c.ecx = civ3::globals::palette_list;
			palette = civ3::call(c, civ3_palette_list_add, {0}, self + 0x1d5);
			wr32(c, palette_arg, palette);
			c.eax = palette;
			c.edx = rd32(c, palette);
			civ3::call_virtual(c, palette, Palette::make, {}, self + 0x1e2);
			wr32(c, civ3::globals::flc_list_palette, palette);
		} else {
			c.ecx = mode & 3;
		}
		flc.palette().set(palette);
		c.eax = c.ecx = flc.addr;
		c.edx = flags;
		const uint32_t r = civ3::call(c, civ3_flc_load, {flags}, self + 0x214);
		wr32(c, frame - 0x14, r);
		if (r) return fail(0x225, r);
	}
	c.eax = flc.addr;
	if (!flc.data()) return fail(0x23b, Flc::not_loaded);
	// The counts are pushed as words, with the high word of `this` that the
	// register held.
	const FlcHeader header = *flc.header();
	const uint32_t high = flc.addr & 0xFFFF0000u;
	c.eax = high | header.directions();
	c.edx = header.addr;
	const uint32_t r = civ3::call(c, civ3_flc_index, {c.eax, high | header.frames_per_direction()}, self + 0x260);
	wr32(c, frame - 0x14, r);
	if (r) return fail(0x271, r);
	c.ecx = c.edx = flc.addr;
	civ3::call(c, civ3_flc_player_attach, {flc.addr, flags & Flc::cache}, self + 0x289);
	return done(Flc::ok);
}

// next_frame(player, target): the player's next frame decoded, into
// `target`'s sprite or the player's own; after the ring frame, the cycle
// starts again at the direction's second frame. Returns the player's sprite.
CIV3_THISCALL(flc_next_frame, 2) {
	const uint32_t player_at = A(0), target = A(1);
	const Flc flc(c, c.ecx);
	const FlcPlayer player(c, player_at);
	enter_method(c, 0x44);
	++player.frame();
	c.eax = player.chunk().get();
	c.edx = player.addr;
	civ3::call(c, civ3_flc_chunk, {c.eax, player.addr, target}, civ3::entries::flc_next_frame + 0x32);
	if (static_cast<uint32_t>(player.frame()) == flc.header()->frames_per_direction()) {
		player.chunk().set(flc.directions()[static_cast<uint32_t>(player.direction())].get());
		player.frame() = 0;
	}
	player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	c.ecx = c.edx = player.addr;
	civ3::leave_frame(c);
	return player.addr + FlcPlayer::sprite_at;
}

// decode_frame(direction, frame, player, target): the player at `frame` of
// `direction` (direction 0 when frame is -1), the frames from its last
// decoded, or from the direction's first if the direction changed, decoded
// into the player's sprite (the first of them into `target`'s, if given).
// With a direction mask, a direction outside it gives 0 and the others count
// the mask's directions below them; without one, the direction and the frame
// wrap around. Returns the player's sprite, or 0 without a header.
CIV3_THISCALL(flc_decode_frame, 4) {
	constexpr uint32_t self = civ3::entries::flc_decode_frame;
	const uint32_t player_at = A(2), target = A(3);
	const uint32_t direction_arg = c.esp + 4, frame_arg = c.esp + 8;
	const Flc flc(c, c.ecx);
	const FlcPlayer player(c, player_at);
	const uint32_t frame = enter_method(c, 0x4c);
	auto done = [&](uint32_t r) {
		civ3::leave_frame(c);
		return r;
	};
	c.eax = flc.addr;
	if (!flc.header()) return done(0);
	const FlcHeader header = *flc.header();
	if (rd32(c, frame_arg) == 0xFFFFFFFFu) {
		wr32(c, frame_arg, 0);
	} else if (const uint32_t mask = header.direction_mask()) {
		const uint32_t direction = rd32(c, direction_arg);
		c.edx = header.addr;
		c.ecx = mask & 1u << (direction & 31);
		if (!c.ecx) return done(0);
		uint32_t below = 0;
		wr32(c, frame - 0xc, below);
		for (uint32_t i = 0;; ++i) {
			wr32(c, frame - 8, i);
			if (static_cast<int32_t>(i) >= static_cast<int32_t>(direction)) break;
			if (mask & 1u << (i & 31)) wr32(c, frame - 0xc, ++below);
		}
		wr32(c, direction_arg, below);
	} else {
		const uint32_t directions = header.directions();
		if (!directions) civ3::divide_error(c, "flc_decode_frame");
		wr32(c, direction_arg, static_cast<uint32_t>(static_cast<int32_t>(rd32(c, direction_arg)) %
		                                             static_cast<int32_t>(directions)));
	}
	const uint32_t frames = header.frames_per_direction();
	if (!frames) civ3::divide_error(c, "flc_decode_frame");
	const auto wanted = static_cast<int32_t>(rd32(c, frame_arg)) % static_cast<int32_t>(frames);
	wr32(c, frame_arg, static_cast<uint32_t>(wanted));
	const auto direction = static_cast<int32_t>(rd32(c, direction_arg));
	if (player.direction() != direction) {
		player.direction() = direction;
		player.frame() = 0;
		player.chunk().set(flc.directions()[static_cast<uint32_t>(direction)].get());
		c.eax = player.chunk().get();
		c.ecx = flc.addr;
		c.edx = player.addr;
		civ3::call(c, civ3_flc_chunk, {c.eax, player.addr, target}, self + 0x11a);
		player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	}
	c.edx = player.addr;
	while (player.frame() != wanted) {
		c.eax = c.edx = player.addr;
		c.ecx = flc.addr;
		civ3::call(c, civ3_flc_next_frame, {player.addr, 0}, self + 0x147);
	}
	c.ecx = static_cast<uint32_t>(player.frame().get());
	return done(player.addr + FlcPlayer::sprite_at);
}

// chunk(chunk, player, target): one chunk decoded into `target`'s sprite, or
// the player's own; a frame's chunks one after the other. While the player
// has a cache and is at the first frame of its direction, each of the
// frame's chunks copies the cached sprite instead, unless there is a target.
// Returns the handler's result, or 0.
CIV3_THISCALL(flc_chunk, 3) {
	constexpr uint32_t self = civ3::entries::flc_chunk;
	const uint32_t chunk = A(0), player_at = A(1), target = A(2);
	const FlcPlayer player(c, player_at);
	const uint32_t flc = c.ecx;
	const uint32_t frame = enter_method(c, 0x68);
	auto done = [&](uint32_t r) {
		civ3::leave_frame(c);
		return r;
	};
	const uint32_t type = FlcChunk(c, chunk).type();
	wr32(c, frame - 0x14, type);
	c.ecx = type;
	// A handler's sprite, which the original keeps in a local of its own.
	auto sprite_in = [&](uint32_t local) {
		const uint32_t sprite = target ? target : player.addr + FlcPlayer::sprite_at;
		wr32(c, local, sprite);
		return sprite;
	};
	auto handle = [&](rc::HostFn handler, uint32_t sprite, uint32_t eax, uint32_t edx, uint32_t ret) {
		c.eax = eax;
		c.ecx = flc;
		c.edx = edx;
		return done(civ3::call(c, handler, {chunk, player.addr, sprite}, self + ret));
	};
	auto color = [&](uint32_t edx, uint32_t ret) {
		c.ecx = flc;
		c.edx = edx;
		return done(civ3::call(c, civ3_flc_color, {chunk}, self + ret));
	};
	if (type < FlcChunk::black) {
		// The switch's index, type - 4, is a local and edx.
		c.edx = type - 4;
		wr32(c, frame - 0x14, c.edx);
		c.eax = c.edx;
		switch (type) {
		case FlcChunk::color_256:
			return color(chunk, 0xff);
		case FlcChunk::color_64:
			return color(c.edx, 0x1f7);
		case FlcChunk::delta_flc: {
			const uint32_t sprite = sprite_in(frame - 0x18);
			return handle(civ3_flc_delta_flc, sprite, player.addr, sprite, 0x12f);
		}
		case FlcChunk::delta_fli:
			return handle(civ3_flc_delta_fli, sprite_in(frame - 0x1c), chunk, player.addr, 0x15f);
		default:
			return done(0);
		}
	}
	switch (type) {
	case FlcChunk::black: {
		const uint32_t sprite = sprite_in(frame - 0x20);
		return handle(civ3_flc_black, sprite, sprite, chunk, 0x18f);
	}
	case FlcChunk::byte_run: {
		const uint32_t sprite = sprite_in(frame - 0x24);
		return handle(civ3_flc_byte_run, sprite, player.addr, sprite, 0x1bc);
	}
	case FlcChunk::fli_copy:
		return handle(civ3_flc_fli_copy, sprite_in(frame - 0x28), chunk, player.addr, 0x1e9);
	case FlcChunk::frame:
		break;
	default:
		return done(0);
	}
	wr32(c, frame - 0xc, chunk);
	uint32_t sub = chunk + FlcChunk::frame_header;
	wr32(c, frame - 0x10, sub);
	for (uint32_t i = 0;; ++i) {
		wr32(c, frame - 8, i);
		c.ecx = chunk;
		c.edx = FlcChunk(c, chunk).count();
		if (static_cast<int32_t>(i) >= static_cast<int32_t>(c.edx)) break;
		if (player.cache() && player.frame() == 0 && !target) {
			c.eax = static_cast<uint32_t>(player.direction()) * civ3::Sprite::size;
			c.edx = player.cache() + c.eax;
			c.ecx = player.addr + FlcPlayer::sprite_at;
			civ3::call(c, civ3_sprite_copy, {c.edx}, self + 0xcb);
		} else {
			c.eax = target;
			c.ecx = flc;
			c.edx = sub;
			civ3::call(c, civ3_flc_chunk, {sub, player.addr, target}, self + 0xe1);
		}
		sub += rd32(c, sub);
		wr32(c, frame - 0x10, sub);
	}
	return done(0);
}

// color(chunk): a palette chunk loaded into the FLC's palette, if it has
// one: its entries read, then each packet's skip and count (0 for 256) of
// entries replaced, then all of them written back. A COLOR_64 chunk's
// entries are loaded as they are, without scaling them to 8 bits.
CIV3_THISCALL(flc_color, 1) {
	constexpr uint32_t self = civ3::entries::flc_color;
	const uint32_t chunk = A(0);
	const Flc flc(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x354);
	auto done = [&](uint32_t r) {
		civ3::leave_frame(c);
		return r;
	};
	c.eax = flc.addr;
	if (!flc.palette()) return done(0);
	const uint32_t at_p = frame - 0x308, at_count = frame - 0x30c, at_index = frame - 0x310,
	               at_run = frame - 0x314, entries = frame - 0x304;
	uint32_t p = chunk + FlcChunk::data;
	wr32(c, at_p, p);
	c.ecx = flc.palette().get();
	c.edx = entries;
	civ3::call(c, civ3_palette_get, {entries, 0, Palette::entries}, self + 0x44);
	// The high word of edx at the call that writes the entries back: the
	// address of the last entry's blue, or what the call above left.
	uint32_t edx_high = c.edx;
	const uint32_t packets = rd16(c, p);
	wr16(c, at_count, packets);
	p += 2;
	wr32(c, at_p, p);
	wr8(c, at_index, 0);
	for (uint32_t n = packets; n; --n) {
		wr16(c, at_count, n - 1);
		wr8(c, at_index, rd8(c, at_index) + rd8(c, p));
		const uint32_t run = rd8(c, p + 1);
		p += 2;
		wr32(c, at_p, p);
		for (uint32_t k = run ? run : 0x100; k; --k) {
			const uint32_t index = rd8(c, at_index);
			wr8(c, entries + index * 3, rd8(c, p));
			wr8(c, entries + index * 3 + 1, rd8(c, p + 1));
			wr8(c, entries + index * 3 + 2, rd8(c, p + 2));
			edx_high = p + 2;
			p += 3;
			wr32(c, at_p, p);
			wr8(c, at_index, index + 1);
			wr32(c, at_run, k - 1);
		}
		wr32(c, at_run, 0xFFFFFFFFu);
	}
	wr16(c, at_count, 0xFFFF);
	c.eax = entries;
	c.ecx = flc.palette().get();
	c.edx = low16(edx_high, 0xFFFF);
	civ3::call(c, civ3_palette_set, {entries, 0, Palette::entries}, self + 0x1ba);
	return done(0);
}

// delta_flc(chunk, player, target): FLC's word-oriented delta: for each of
// the chunk's lines, words whose top bits are 11 skip lines (their absolute
// value), one whose top bits are 10 is the line's last byte, and then the
// line's packets: a byte of pixels to skip, then a signed count of words to
// copy, or to fill with one word if negative. The lines are the header's
// width apart, whatever the sprite's pitch.
CIV3_THISCALL(flc_delta_flc, 3) {
	constexpr uint32_t self = civ3::entries::flc_delta_flc;
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x68);
	const uint32_t at_p = frame - 8, at_dst = frame - 0xc, at_fill = frame - 0x10, at_lines = frame - 0x14,
	               at_op = frame - 0x18, at_line = frame - 0x1c, at_skip = frame - 0x20, at_count = frame - 0x24,
	               at_k = frame - 0x28;
	uint32_t p = chunk + FlcChunk::data;
	wr32(c, at_p, p);
	uint32_t line = lock_pixels(c, target, self + 0x26);
	wr32(c, at_line, line);
	// The header is read again each time, as a corrupt chunk can write over it.
	auto width = [&]() -> uint32_t { return flc.header()->width(); };
	wr16(c, at_lines, rd16(c, p));
	p += 2;
	wr32(c, at_p, p);
	for (uint32_t lines = rd16(c, at_lines); wr16(c, at_lines, lines - 1), lines; lines = rd16(c, at_lines)) {
		uint32_t op;
		for (;;) {
			op = rd16(c, p);
			wr16(c, at_op, op);
			p += 2;
			wr32(c, at_p, p);
			if ((op & 0xC000) != 0xC000) break;
			c.eax = 0xC000;
			c.ecx = sx16(op);
			c.edx = p;
			const uint32_t skip = civ3::call(c, civ3_abs, {c.ecx}, self + 0x94) & 0xFFFF;
			wr16(c, at_op, skip);
			line += skip * width();
			wr32(c, at_line, line);
		}
		if ((op & 0xC000) == 0x8000) {
			wr8(c, line + width() - 1, op);
			op = rd16(c, p);
			wr16(c, at_op, op);
			p += 2;
			wr32(c, at_p, p);
		}
		uint32_t dst = line;
		wr32(c, at_dst, dst);
		for (uint32_t packets = op; wr16(c, at_op, packets - 1), packets & 0xFFFF; packets = rd16(c, at_op)) {
			const uint32_t skip = rd8(c, p), count = rd8(c, p + 1);
			wr8(c, at_skip, skip);
			wr8(c, at_count, count);
			p += 2;
			wr32(c, at_p, p);
			dst += skip;
			wr32(c, at_dst, dst);
			if (count & 0x80) {
				const uint32_t fill = rd16(c, p);
				wr16(c, at_fill, fill);
				p += 2;
				wr32(c, at_p, p);
				// -128 stays -128, and fills nothing.
				const auto n = static_cast<int32_t>(sx8(0u - sx8(count)));
				wr8(c, at_count, static_cast<uint32_t>(n));
				int32_t k = 0;
				for (; k < n; ++k) {
					wr16(c, dst, fill);
					dst += 2;
				}
				wr32(c, at_dst, dst);
				wr32(c, at_k, static_cast<uint32_t>(k));
			} else if (count) {
				c.eax = count * 2;
				c.ecx = p;
				c.edx = dst;
				civ3::call(c, civ3_memcpy, {dst, p, count * 2}, self + 0x1c4);
				dst += count * 2;
				p += count * 2;
				wr32(c, at_dst, dst);
				wr32(c, at_p, p);
			}
		}
		line += width();
		wr32(c, at_line, line);
	}
	const uint32_t sprite = jgl_sprite_of(c, target);
	c.eax = sprite;
	c.edx = rd32(c, sprite);
	civ3::call_virtual(c, sprite, jgl_sprite::written, {1}, self + 0x212);
	civ3::leave_frame(c);
	return 0;
}

// black(chunk, player, target): the sprite's width times height of pixels
// cleared.
CIV3_THISCALL(flc_black, 3) {
	constexpr uint32_t self = civ3::entries::flc_black;
	const uint32_t target = A(2);
	const uint32_t frame = enter_method(c, 0x48);
	const uint32_t esi = c.esi;
	const uint32_t pixels = lock_pixels(c, target, self + 0x1d);
	wr32(c, frame - 8, pixels);
	c.esi = sprite_size(c, target, jgl_sprite::width, self + 0x31);
	c.esi *= sprite_size(c, target, jgl_sprite::height, self + 0x44);
	c.eax = pixels;
	civ3::call(c, civ3_memset, {pixels, 0, c.esi}, self + 0x53);
	const uint32_t sprite = jgl_sprite_of(c, target);
	c.eax = sprite;
	c.edx = rd32(c, sprite);
	civ3::call_virtual(c, sprite, jgl_sprite::written, {1}, self + 0x69);
	c.esi = esi;
	civ3::leave_frame(c);
	return 0;
}

// byte_run(chunk, player, target): the header's height of lines, each a
// byte of packet count, which is skipped, then signed counts until the
// header's width of pixels is written: a negative count of bytes to copy, a
// positive one of a byte to repeat. The lines follow each other without the
// sprite's pitch.
CIV3_THISCALL(flc_byte_run, 3) {
	constexpr uint32_t self = civ3::entries::flc_byte_run;
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x5c);
	const uint32_t at_p = frame - 8, at_dst = frame - 0xc, at_left = frame - 0x10, at_lines = frame - 0x14,
	               at_count = frame - 0x18, at_value = frame - 0x1c;
	uint32_t p = chunk + FlcChunk::data;
	wr32(c, at_p, p);
	uint32_t dst = lock_pixels(c, target, self + 0x26);
	wr32(c, at_dst, dst);
	for (uint32_t lines = flc.header()->height(); wr32(c, at_lines, lines - 1), lines; --lines) {
		uint32_t left = flc.header()->width();
		wr32(c, at_left, left);
		++p;
		wr32(c, at_p, p);
		while (left) {
			uint32_t count = rd8(c, p);
			wr8(c, at_count, count);
			++p;
			wr32(c, at_p, p);
			if (count & 0x80) {
				count = sx8(0u - sx8(count));
				wr8(c, at_count, count);
				c.eax = p;
				c.ecx = dst;
				c.edx = count;
				civ3::call(c, civ3_memcpy, {dst, p, count}, self + 0xa2);
				p += count;
				wr32(c, at_p, p);
			} else {
				const uint32_t value = sx8(rd8(c, p));
				wr32(c, at_value, value);
				++p;
				wr32(c, at_p, p);
				c.eax = value;
				c.ecx = dst;
				c.edx = p;
				civ3::call(c, civ3_memset, {dst, value, count}, self + 0xe3);
			}
			dst += count;
			wr32(c, at_dst, dst);
			left -= count;
			wr32(c, at_left, left);
		}
	}
	const uint32_t sprite = jgl_sprite_of(c, target);
	c.eax = sprite;
	c.edx = rd32(c, sprite);
	civ3::call_virtual(c, sprite, jgl_sprite::written, {1}, self + 0x11b);
	civ3::leave_frame(c);
	return 0;
}

// fli_copy(chunk, player, target): the chunk's bytes copied over the
// sprite's width times height of pixels.
CIV3_THISCALL(flc_fli_copy, 3) {
	constexpr uint32_t self = civ3::entries::flc_fli_copy;
	const uint32_t chunk = A(0), target = A(2);
	const uint32_t frame = enter_method(c, 0x4c);
	const uint32_t esi = c.esi;
	const uint32_t pixels = lock_pixels(c, target, self + 0x1d);
	wr32(c, frame - 8, pixels);
	const uint32_t data = chunk + FlcChunk::data;
	wr32(c, frame - 0xc, data);
	c.esi = sprite_size(c, target, jgl_sprite::width, self + 0x3a);
	c.esi *= sprite_size(c, target, jgl_sprite::height, self + 0x4d);
	c.eax = data;
	c.ecx = pixels;
	civ3::call(c, civ3_memcpy, {pixels, data, c.esi}, self + 0x5e);
	const uint32_t sprite = jgl_sprite_of(c, target);
	c.eax = rd32(c, sprite);
	c.edx = sprite;
	civ3::call_virtual(c, sprite, jgl_sprite::written, {1}, self + 0x74);
	c.esi = esi;
	civ3::leave_frame(c);
	return 0;
}

// delta_fli(chunk, player, target): FLI's byte-oriented delta, which the
// decoder ignores. The linker folded it with other classes' methods that
// return 0 and take three arguments, so it is in their vtables too.
CIV3_THISCALL(flc_delta_fli, 3) {
	enter_method(c, 0x44);
	civ3::leave_frame(c);
	return 0;
}

#else

CIV3_HAND_WRITTEN(arena_new);
CIV3_RECOMPILED(palette_destruct);
CIV3_RECOMPILED(palette_list_node_construct);
CIV3_RECOMPILED(palette_list_item_construct);

namespace {

using civ3::PaletteList;
using civ3::PaletteListNode;

// A register with its low byte replaced, as `mov cl, ...` leaves it.
uint32_t low8(uint32_t r, uint32_t v) { return (r & ~0xFFu) | (v & 0xFF); }

// `rep movsd` then `rep movsb`: n bytes copied forwards, a dword at a time,
// which leaves esi and edi past them and ecx 0.
void movs(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	for (uint32_t k = n >> 2; k; --k, src += 4, dst += 4) wr32(c, dst, rd32(c, src));
	for (uint32_t k = n & 3; k; --k) wr8(c, dst++, rd8(c, src++));
	c.esi = src;
	c.edi = dst;
	c.ecx = 0;
}

// `rep stosd` then `rep stosb` of the byte in eax, which leaves edi past
// them and ecx 0.
void stos(rc::Cpu& c, uint32_t dst, uint32_t n) {
	for (uint32_t k = n >> 2; k; --k, dst += 4) wr32(c, dst, c.eax);
	for (uint32_t k = n & 3; k; --k) wr8(c, dst++, c.eax);
	c.edi = dst;
	c.ecx = 0;
}

// The jgl sprite's method at `slot` of the sprite in ecx, with the vtable
// in `vtable_in` (eax or edx, as the original loads it).
uint32_t sprite_call(rc::Cpu& c, uint32_t slot, uint32_t& vtable_in, std::initializer_list<uint32_t> args,
                     uint32_t ret) {
	vtable_in = rd32(c, c.ecx);
	return civ3::call_thiscall(c, rd32(c, vtable_in + slot), c.ecx, args, ret);
}

// GOG's inlined add of the palette list (Steam's palette_list_add,
// which the list's template makes): a node and an item, made in the list's
// arena or else its virtual base's, appended to the list (or as its head),
// and the item filled by the list's slot 0, which leaves the palette in
// `made`; esi is that palette. A node or item that cannot be made ends it
// there. `entry` is open's esp at its entry: the constructors' calls keep the
// blocks in open's argument slots and their try levels in its frame.
void add_list_palette(rc::Cpu& c, uint32_t entry) {
	constexpr uint32_t self = civ3::entries::flc_open;
	const uint32_t try_level = entry - 4, slot_a = entry + 4, slot_b = entry + 0xc;
	const PaletteList list(c, civ3::globals::palette_list);
	auto node = [&](uint32_t a) { return PaletteListNode(c, a); };
	// arena_new(size) in the list's virtual base's arena, which the original
	// also keeps in `slot_b`, with the block in `slot_a`.
	auto in_base_arena = [&](uint32_t size, uint32_t ret, uint32_t level) {
		c.edx = list.vbtable();
		c.eax = list.base_arena();
		wr32(c, slot_b, c.eax);
		civ3::call(c, civ3_arena_new, {size, c.eax}, self + ret);
		wr32(c, slot_a, c.eax);
		wr32(c, try_level, level);
	};
	auto in_arena = [&](uint32_t size, uint32_t ret, uint32_t level) {
		civ3::call(c, civ3_arena_new, {size, c.eax}, self + ret);
		wr32(c, slot_b, c.eax);
		wr32(c, try_level, level);
	};
	auto construct = [&](rc::HostFn constructor, uint32_t ret) {
		if (!c.eax) return;
		c.ecx = c.eax;
		civ3::call(c, constructor, {1}, self + ret);
	};
	// The list's slot 0 fills the item in edx.
	auto fill = [&](uint32_t ret) {
		c.eax = list.vtable();
		c.ecx = list.addr;
		civ3::call_indirect(c, rd32(c, c.eax), {c.edx}, self + ret);
	};
	auto counted = [&] {
		c.eax = static_cast<uint32_t>(list.count().get());
		list.last() = static_cast<int32_t>(c.eax);
		list.count() = static_cast<int32_t>(++c.eax);
	};

	c.eax = static_cast<uint32_t>(list.count().get());
	list.made() = nullptr;
	const bool empty = !c.eax;
	c.eax = list.arena();
	if (empty) {
		if (c.eax) {
			// The node's constructor inlined, but for its call with `1`.
			civ3::call(c, civ3_arena_new, {PaletteListNode::size, c.eax}, self + 0x146);
			if (c.eax) {
				const PaletteListNode n = node(c.eax);
				n.vbtable() = civ3::globals::palette_node_vbtable;
				n.base_vtable() = civ3::globals::palette_node_base_vtable;
				c.ecx = rd32(c, civ3::globals::object_arena);
				n.base_arena() = c.ecx;
				wr32(c, civ3::globals::object_arena, 0);
				c.edx = n.vbtable();
				c.ecx = rd32(c, c.edx + 4);
				wr32(c, n.addr + c.ecx, civ3::globals::palette_node_vtable);
			}
		} else {
			in_base_arena(PaletteListNode::size, 0x196, 2);
			construct(civ3_palette_list_node_construct, 0x1b2);
			wr32(c, try_level, c.ebp);
		}
		list.head() = c.eax;
		if (!c.eax) return void(c.esi = list.made().get());
		node(c.eax).key() = 0;
		node(list.head()).next() = list.head();
		node(list.head()).prev() = list.head();
		c.eax = list.arena();
		if (c.eax) in_arena(PaletteListNode::item_size, 0x1eb, 3);
		else in_base_arena(PaletteListNode::item_size, 0x224, 4);
		construct(civ3_palette_list_item_construct, 0x207);
		c.ecx = list.head();
		wr32(c, try_level, c.ebp);
		node(c.ecx).item() = c.eax;
		c.eax = list.head();
		c.ecx = node(c.eax).item();
		if (!c.ecx) return void(c.esi = list.made().get());
		c.edx = c.ecx;
		fill(0x263);
		c.ecx = list.head();
		list.current() = c.ecx;
		counted();
		return void(c.esi = list.made().get());
	}
	if (c.eax) {
		in_arena(PaletteListNode::size, 0x280, 5);
		construct(civ3_palette_list_node_construct, 0x29c);
		c.edx = list.head();
		c.ecx = node(c.edx).prev();
		node(c.ecx).next() = c.eax;
	} else {
		in_base_arena(PaletteListNode::size, 0x2d5, 6);
		construct(civ3_palette_list_node_construct, 0x2f1);
		c.ecx = list.head();
		c.edx = node(c.ecx).prev();
		node(c.edx).next() = c.eax;
	}
	// The new node after the head's previous one, the tail, and before the
	// head.
	c.eax = list.head();
	wr32(c, try_level, c.ebp);
	c.eax = node(c.eax).prev();
	c.ecx = node(c.eax).next();
	if (!c.ecx) return void(c.esi = list.made().get());
	node(c.ecx).prev() = c.eax;
	c.eax = list.head();
	c.ecx = node(c.eax).prev();
	c.edx = node(c.ecx).next();
	node(c.edx).next() = c.eax;
	c.eax = list.head();
	c.ecx = node(c.eax).prev();
	c.edx = node(c.ecx).next();
	node(c.eax).prev() = c.edx;
	c.eax = node(list.head()).prev();
	list.current() = c.eax;
	node(c.eax).key() = 0;
	c.eax = list.arena();
	if (c.eax) in_arena(PaletteListNode::item_size, 0x358, 7);
	else in_base_arena(PaletteListNode::item_size, 0x391, 8);
	construct(civ3_palette_list_item_construct, 0x374);
	c.ecx = list.current();
	wr32(c, try_level, c.ebp);
	node(c.ecx).item() = c.eax;
	c.eax = list.current();
	c.ecx = node(c.eax).item();
	if (!c.ecx) return void(c.esi = list.made().get());
	c.edx = c.ecx;
	fill(0x3cc);
	counted();
	c.esi = list.made().get();
}

} // namespace

// The constructor, as Steam's (above), with `this` in esi.
CIV3_THISCALL(flc_construct, 0) {
	const Flc flc(c, c.ecx);
	push(c, c.esi);
	c.esi = flc.addr;
	civ3::call(c, civ3_flc_player_construct, {}, civ3::entries::flc_construct + 0x8);
	flc.player().vtable() = civ3::globals::flc_vtable;
	flc.load_flags() = 0;
	flc.file() = nullptr;
	flc.owned_6c() = 0;
	flc.owned_70() = 0;
	flc.owned_5c() = 0;
	flc.owned_60() = 0;
	flc.owned_64() = nullptr;
	flc.owned_68() = nullptr;
	flc.palette() = nullptr;
	flc.own_palette() = nullptr;
	flc.data() = nullptr;
	flc.header() = nullptr;
	flc.file_size() = 0;
	flc.directions() = nullptr;
	flc.frames() = nullptr;
	c.esi = pop(c);
	return flc.addr;
}

// close(), as Steam's (above), with the palettes' deleting destructor
// inlined.
CIV3_THISCALL(flc_close, 0) {
	constexpr uint32_t self = civ3::entries::flc_close;
	const Flc flc(c, c.ecx);
	push(c, c.esi);
	c.esi = flc.addr;
	push(c, c.edi);
	c.edi = 0;
	c.ecx = flc.file().get();
	flc.palette() = nullptr;
	if (c.ecx) {
		civ3::call_thiscall(c, rd32(c, c.eax = rd32(c, c.ecx)), c.ecx, {1}, self + 0x16);
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if ((c.ecx = flc.owned_6c())) {
		civ3::call_thiscall(c, rd32(c, (c.edx = rd32(c, c.ecx)) + 0xc), c.ecx, {1}, self + 0x2a);
		flc.owned_6c() = 0;
	}
	if ((c.ecx = flc.owned_70())) {
		civ3::call_thiscall(c, rd32(c, (c.eax = rd32(c, c.ecx)) + 0xc), c.ecx, {1}, self + 0x3b);
		flc.owned_70() = 0;
	}
	push(c, c.ebx);
	auto delete_palette = [&](civ3::Ptr<Palette> field, uint32_t at) {
		if (!(c.ebx = field.get())) return;
		c.ecx = c.ebx;
		civ3::call(c, civ3_palette_destruct, {}, self + at);
		civ3::call(c, civ3_operator_delete, {c.ebx}, self + at + 6);
		field = nullptr;
	};
	delete_palette(flc.owned_64(), 0x4d);
	delete_palette(flc.owned_68(), 0x67);
	if ((c.ecx = flc.owned_5c())) {
		civ3::call_thiscall(c, rd32(c, c.edx = rd32(c, c.ecx)), c.ecx, {1}, self + 0x80);
		flc.owned_5c() = 0;
	}
	if ((c.ecx = flc.owned_60())) {
		civ3::call_thiscall(c, rd32(c, c.eax = rd32(c, c.ecx)), c.ecx, {1}, self + 0x90);
		flc.owned_60() = 0;
	}
	delete_palette(flc.own_palette(), 0xa1);
	c.eax = flc.data().get();
	c.ebx = pop(c);
	if (c.eax) {
		civ3::call(c, civ3_operator_delete, {c.eax}, self + 0xbb);
		flc.data() = nullptr;
	}
	if ((c.eax = flc.directions().get())) {
		civ3::call(c, civ3_operator_delete, {c.eax}, self + 0xce);
		flc.directions() = nullptr;
	}
	if ((c.eax = flc.frames().get())) {
		civ3::call(c, civ3_operator_delete, {c.eax}, self + 0xe1);
		flc.frames() = nullptr;
	}
	flc.load_flags() = 0;
	flc.header() = nullptr;
	flc.file_size() = 0;
	c.edi = pop(c);
	c.esi = pop(c);
	return c.eax;
}

// load(flags), as Steam's (above), with the mapped file's methods and memcpy
// inlined: the size from GetFileSize, and the copy a dword at a time.
CIV3_THISCALL(flc_load, 1) {
	constexpr uint32_t self = civ3::entries::flc_load;
	const uint32_t flags = A(0);
	const Flc flc(c, c.ecx);
	push(c, c.ebx);
	c.ebx = flc.addr;
	push(c, c.ebp);
	c.ebp = 0;
	c.eax = flc.file().get();
	push(c, c.esi);
	push(c, c.edi);
	auto done = [&](uint32_t r) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		return r;
	};
	if (!c.eax) return done(Flc::not_loaded);
	c.eax = civ3::MappedFile(c, c.eax).handle();
	flc.file_size() = civ3::call_import(c, civ3::imports::GetFileSize, {c.eax, 0}, self + 0x26);
	c.edx = flc.file().get();
	c.ecx = civ3::MappedFile(c, c.edx).view().get();
	flc.header().set(c.ecx);
	const FlcHeader header(c, c.ecx);
	if (header.magic() != FlcHeader::flc_magic) return done(Flc::not_flc);
	if (header.depth() != 8) return done(Flc::not_8_bits);

	// A copy of the file's bytes in a new block, after which the file is
	// deleted; false if there is no block.
	auto copy = [&](uint32_t new_at, uint32_t close_at, uint32_t delete_at) {
		civ3::call(c, civ3_operator_new, {c.eax}, self + new_at);
		flc.data().set(c.eax);
		if (!c.eax) {
			c.ecx = flc.addr;
			civ3::call(c, civ3_flc_close, {}, self + close_at);
			return false;
		}
		const uint32_t size = flc.file_size();
		c.edx = flc.file().get();
		movs(c, c.eax, civ3::MappedFile(c, c.edx).view().get(), size);
		c.eax = size;
		if ((c.ecx = flc.file().get())) civ3::call_thiscall(c, rd32(c, c.edx = rd32(c, c.ecx)), c.ecx, {1}, self + delete_at);
		return true;
	};
	if (header.creator() == FlcHeader::civ3_creator) {
		if (flags & Flc::copy) {
			if (!copy(0x73, 0x84, 0xb6)) return done(Flc::out_of_memory);
			c.ecx = flc.data().get();
			flc.file() = nullptr;
		} else {
			c.ecx = civ3::MappedFile(c, c.edx).view().get();
			flc.data().set(c.ecx);
		}
		flc.header().set(c.ecx);
		return done(c.ecx ? Flc::ok : Flc::not_loaded);
	}
	if (!copy(0xf2, 0x103, 0x135)) return done(Flc::out_of_memory);
	const FlcHeader made(c, flc.data().get());
	flc.file() = nullptr;
	flc.header().set(made.addr);
	made.civ3_58() = FlcHeader::made_up_58;
	made.frames_per_direction() = made.frames();
	made.directions() = 1;
	made.civ3_5c() = 0;
	made.left() = 0;
	made.top() = 0;
	made.sprite_width() = made.width();
	c.ecx = low16(made.addr, made.width());
	made.sprite_height() = made.height();
	c.edx = low16(made.addr, made.height());
	made.creator() = FlcHeader::civ3_creator;
	return done(flc.data() ? Flc::ok : Flc::not_loaded);
}

// index(directions, frames), as Steam's (above), with the frames table
// cleared inline. The argument slots hold the frames and the count of
// frames indexed.
CIV3_THISCALL(flc_index, 2) {
	constexpr uint32_t self = civ3::entries::flc_index;
	const uint32_t directions_at = c.esp + 4, frames_at = c.esp + 8;
	const Flc flc(c, c.ecx);
	push(c, c.ebx);
	push(c, c.ebp);
	push(c, c.esi);
	c.esi = flc.addr;
	push(c, c.edi);
	auto done = [&](uint32_t r) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		return r;
	};
	if (!(c.eax = flc.data().get())) return done(Flc::not_loaded);
	if ((c.eax = flc.directions().get())) civ3::call(c, civ3_operator_delete, {c.eax}, self + 0x26);
	c.ebp = rd32(c, directions_at) & 0xFFFF;
	// The first block's size stays pushed over the second's call.
	c.eax = c.ebp * 4;
	push(c, c.eax);
	civ3::call(c, civ3_operator_new, {}, self + 0x40);
	c.ebx = rd32(c, frames_at) & 0xFFFF;
	flc.directions().set(c.eax);
	wr32(c, directions_at, c.ebx);
	c.ebx *= c.ebp;
	c.ecx = c.ebx * 4;
	civ3::call(c, civ3_operator_new, {c.ecx}, self + 0x61);
	c.esp += 4;
	flc.frames().set(c.eax);
	const uint32_t table = c.eax;
	c.eax = 0;
	stos(c, table, c.ebx);
	c.edx = 0;
	if (!flc.directions()) return done(Flc::out_of_memory);
	c.edi = flc.data().get();
	wr32(c, frames_at, 0);
	c.eax = flc.header()->oframe1() + c.edi;
	if (static_cast<int32_t>(c.ebp) <= 0) return done(c.eax = Flc::ok);
	c.ebx = rd32(c, directions_at);
	c.edi = c.ebx + 1;
	do {
		flc.directions()[c.edx].set(c.eax);
		for (c.ecx = 0; static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.edi);) {
			if (c.ecx == c.ebx && c.edx == c.ebp - 1) break;
			c.edi = FlcChunk::frame;
			do c.eax += rd32(c, c.eax);
			while (FlcChunk(c, c.eax).type() != FlcChunk::frame);
			if (c.ecx != c.ebx) {
				c.edi = rd32(c, frames_at);
				flc.frames()[c.edi].set(c.eax);
				wr32(c, frames_at, ++c.edi);
			}
			++c.ecx;
			c.edi = c.ebx + 1;
		}
	} while (static_cast<int32_t>(++c.edx) < static_cast<int32_t>(c.ebp));
	return done(c.eax = Flc::ok);
}

// open(path, flags, palette, mode), as Steam's (above), with the palette
// list's add inlined. The blocks that the constructors are called on are
// kept in the argument slots.
CIV3_THISCALL(flc_open, 4) {
	constexpr uint32_t self = civ3::entries::flc_open;
	const uint32_t entry = c.esp, path_at = entry + 4, flags_at = entry + 8, palette_at = entry + 0xc,
	               mode_at = entry + 0x10, try_level = entry - 4;
	const Flc flc(c, c.ecx);
	push(c, 0xFFFFFFFFu);
	push(c, civ3::entries::flc_open_unwind);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	push(c, c.ecx);
	push(c, c.ebx);
	push(c, c.ebp);
	push(c, c.esi);
	c.esi = rd32(c, path_at);
	c.ebx = 0;
	push(c, c.edi);
	c.edi = flc.addr;
	wr32(c, entry - 0x10, 0);
	auto done = [&](uint32_t r) {
		c.ecx = rd32(c, entry - 0xc);
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		wr32(c, c.fs_base, c.ecx);
		c.esp += 0x10;
		return r;
	};
	auto fail = [&](uint32_t ret, uint32_t r) {
		c.ecx = flc.addr;
		civ3::call(c, civ3_flc_close, {}, self + ret);
		return done(r);
	};
	if (c.esi) {
		civ3::call(c, civ3_flc_close, {}, self + 0x33);
		if ((c.ecx = flc.file().get())) {
			civ3::call_thiscall(c, rd32(c, c.eax = rd32(c, c.ecx)), c.ecx, {1}, self + 0x40);
			flc.file() = nullptr;
		}
		civ3::call(c, civ3_operator_new, {civ3::MappedFile::size}, self + 0x4a);
		wr32(c, path_at, c.eax);
		wr32(c, try_level, 0);
		if (c.eax) {
			c.ecx = c.eax;
			civ3::call(c, civ3_mapped_file_construct, {}, self + 0x60);
		}
		c.ebp = 0xFFFFFFFFu;
		c.ecx = c.eax;
		wr32(c, try_level, c.ebp);
		flc.file().set(c.eax);
		if (!civ3::call(c, civ3_mapped_file_open, {c.esi, civ3::MappedFile::sequential}, self + 0x78))
			return fail(0x83, Flc::not_found);
		const uint32_t mode = rd8(c, mode_at);
		c.eax = low8(c.eax, mode);
		if (mode & Flc::own_palette_mode) {
			if (rd32(c, palette_at)) return fail(0xa2, Flc::has_palette);
			if (!flc.own_palette()) {
				civ3::call(c, civ3_operator_new, {Palette::size}, self + 0xb8);
				wr32(c, palette_at, c.eax);
				wr32(c, try_level, 1);
				if (c.eax) {
					c.ecx = c.eax;
					civ3::call(c, civ3_palette_construct, {}, self + 0xd2);
				}
				wr32(c, try_level, c.ebp);
				flc.own_palette().set(c.eax);
				if (!c.eax) return fail(0xe8, Flc::out_of_memory);
			}
			c.esi = c.ecx = flc.own_palette().get();
			civ3::call_thiscall(c, rd32(c, c.edx = rd32(c, c.esi)), c.ecx, {}, self + 0xfb);
		} else if (mode & Flc::from_list) {
			if ((c.esi = flc.own_palette().get())) {
				c.ecx = c.esi;
				civ3::call(c, civ3_palette_destruct, {}, self + 0x116);
				civ3::call(c, civ3_operator_delete, {c.esi}, self + 0x11c);
				flc.own_palette() = nullptr;
			}
			add_list_palette(c, entry);
			c.ecx = c.esi;
			civ3::call_thiscall(c, rd32(c, c.edx = rd32(c, c.esi)), c.ecx, {}, self + 0x3e8);
			wr32(c, civ3::globals::flc_list_palette, c.esi);
		} else {
			c.esi = rd32(c, palette_at);
		}
		c.ebp = rd32(c, flags_at);
		c.ecx = flc.addr;
		flc.palette().set(c.esi);
		c.esi = civ3::call(c, civ3_flc_load, {c.ebp}, self + 0x40d);
		if (c.esi) return fail(0x41a, c.esi);
	} else {
		c.ebp = rd32(c, flags_at);
	}
	if (!flc.data()) return fail(0x42e, Flc::not_loaded);
	const FlcHeader header = *flc.header();
	c.eax = header.addr;
	c.ecx = low16(c.ecx, header.frames_per_direction());
	c.edx = low16(c.edx, header.directions());
	const uint32_t frames = c.ecx;
	c.ecx = flc.addr;
	c.esi = civ3::call(c, civ3_flc_index, {c.edx, frames}, self + 0x449);
	c.ecx = flc.addr;
	if (c.esi) return fail(0x456, c.esi);
	c.ebp &= Flc::cache;
	civ3::call(c, civ3_flc_player_attach, {flc.addr, c.ebp}, self + 0x464);
	return done(Flc::ok);
}

// next_frame(player, target), as Steam's (above).
CIV3_THISCALL(flc_next_frame, 2) {
	const uint32_t target = A(1);
	const FlcPlayer player(c, A(0));
	const Flc flc(c, c.ecx);
	c.eax = target;
	push(c, c.esi);
	c.esi = player.addr;
	push(c, c.edi);
	c.edi = flc.addr;
	c.edx = static_cast<uint32_t>(player.frame()) + 1;
	c.ecx = player.chunk().get();
	player.frame() = static_cast<int32_t>(c.edx);
	const uint32_t chunk = c.ecx;
	c.ecx = flc.addr;
	civ3::call(c, civ3_flc_chunk, {chunk, player.addr, target}, civ3::entries::flc_next_frame + 0x20);
	c.edx = flc.header().get();
	c.ecx = static_cast<uint32_t>(player.frame().get());
	c.eax = flc.header()->frames_per_direction();
	if (c.ecx == c.eax) {
		c.ecx = static_cast<uint32_t>(player.direction().get());
		c.edx = flc.directions().get();
		c.eax = rd32(c, c.edx + c.ecx * 4);
		player.chunk().set(c.eax);
		player.frame() = 0;
		c.ecx = rd32(c, c.eax) + c.eax;
		player.chunk().set(c.ecx);
	} else {
		c.eax = player.chunk().get();
		c.edx = rd32(c, c.eax) + c.eax;
		player.chunk().set(c.edx);
	}
	c.edi = pop(c);
	c.esi = pop(c);
	return player.addr + FlcPlayer::sprite_at;
}

// decode_frame(direction, frame, player, target), as Steam's (above), but
// the argument slots are left alone.
CIV3_THISCALL(flc_decode_frame, 4) {
	constexpr uint32_t self = civ3::entries::flc_decode_frame;
	const uint32_t direction_arg = A(0), frame_arg = A(1), player_arg = A(2), target = A(3);
	const Flc flc(c, c.ecx);
	push(c, c.ebx);
	c.ebx = flc.addr;
	push(c, c.ebp);
	push(c, c.esi);
	c.esi = flc.header().get();
	push(c, c.edi);
	auto done = [&](uint32_t r) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		return r;
	};
	if (!c.esi) return done(c.eax = 0);
	const FlcHeader header(c, c.esi);
	c.ebp = frame_arg;
	if (c.ebp == 0xFFFFFFFFu) {
		c.ecx = direction_arg;
		c.ebp = 0;
	} else if ((c.eax = header.direction_mask())) {
		c.edx = direction_arg;
		c.edi = 1u << (c.edx & 31);
		c.ecx = c.edx;
		if (!(c.eax & c.edi)) return done(c.eax = 0);
		c.edi = c.ecx = 0;
		if (static_cast<int32_t>(c.edx) > 0) {
			do {
				c.ebp = 1u << (c.ecx & 31);
				if (c.eax & c.ebp) ++c.edi;
			} while (static_cast<int32_t>(++c.ecx) < static_cast<int32_t>(c.edx));
			c.ebp = frame_arg;
		}
		c.ecx = c.edi;
	} else {
		c.eax = direction_arg;
		c.ecx = header.directions();
		if (!c.ecx) civ3::divide_error(c, "flc_decode_frame");
		c.edx = static_cast<uint32_t>(static_cast<int32_t>(c.eax) % static_cast<int32_t>(c.ecx));
		c.eax = static_cast<uint32_t>(static_cast<int32_t>(c.eax) / static_cast<int32_t>(c.ecx));
		c.ecx = c.edx;
	}
	c.edi = header.frames_per_direction();
	c.esi = player_arg;
	if (!c.edi) civ3::divide_error(c, "flc_decode_frame");
	c.edx = static_cast<uint32_t>(static_cast<int32_t>(c.ebp) % static_cast<int32_t>(c.edi));
	c.eax = static_cast<uint32_t>(static_cast<int32_t>(c.ebp) / static_cast<int32_t>(c.edi));
	const FlcPlayer player(c, c.esi);
	c.edi = c.edx;
	if (static_cast<uint32_t>(player.direction()) != c.ecx) {
		c.eax = target;
		player.direction() = static_cast<int32_t>(c.ecx);
		player.frame() = 0;
		c.edx = flc.directions().get();
		c.ecx = rd32(c, c.edx + c.ecx * 4);
		player.chunk().set(c.ecx);
		const uint32_t chunk = c.ecx;
		c.ecx = flc.addr;
		civ3::call(c, civ3_flc_chunk, {chunk, player.addr, c.eax}, self + 0xaf);
		c.eax = player.chunk().get();
		c.ecx = rd32(c, c.eax) + c.eax;
		player.chunk().set(c.ecx);
	}
	while (static_cast<uint32_t>(player.frame()) != c.edi) {
		c.ecx = flc.addr;
		civ3::call(c, civ3_flc_next_frame, {player.addr, 0}, self + 0xc8);
	}
	return done(player.addr + FlcPlayer::sprite_at);
}

// chunk(chunk, player, target), as Steam's (above). `push ecx` reserves a
// local, which holds `this` and gives ecx back at the end.
CIV3_THISCALL(flc_chunk, 3) {
	constexpr uint32_t self = civ3::entries::flc_chunk;
	const uint32_t entry = c.esp, chunk = A(0), player_at = A(1), target = A(2);
	const uint32_t flc = c.ecx;
	push(c, c.ecx);
	push(c, c.ebx);
	c.ebx = chunk;
	c.edx = flc;
	c.eax = FlcChunk(c, chunk).type();
	push(c, c.ebp);
	push(c, c.edi);
	wr32(c, entry - 4, c.edx);
	auto done = [&](uint32_t r) {
		c.edi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		c.ecx = pop(c);
		return r;
	};
	// A handler of (chunk, player, sprite): `target`, or the player's sprite.
	auto handle = [&](rc::HostFn handler, uint32_t ret) {
		c.eax = target;
		c.ecx = player_at;
		if (!c.eax) c.eax = c.ecx + FlcPlayer::sprite_at;
		const uint32_t player = c.ecx;
		c.ecx = c.edx;
		return done(civ3::call(c, handler, {c.ebx, player, c.eax}, self + ret));
	};
	const uint32_t type = c.eax;
	switch (type) {
	case FlcChunk::color_256:
	case FlcChunk::color_64:
		c.eax = type - 4;
		c.ecx = c.edx;
		return done(civ3::call(c, civ3_flc_color, {c.ebx}, self + 0x3a));
	case FlcChunk::delta_flc:
		return handle(civ3_flc_delta_flc, 0x5a);
	case FlcChunk::delta_fli:
		return handle(civ3_flc_delta_fli, 0x7a);
	case FlcChunk::black:
		return handle(civ3_flc_black, 0x9a);
	case FlcChunk::byte_run:
		return handle(civ3_flc_byte_run, 0x153);
	case FlcChunk::fli_copy:
		return handle(civ3_flc_fli_copy, 0x133);
	case FlcChunk::frame:
		break;
	default:
		return done(c.eax = 0);
	}
	c.eax = 0;
	c.ebp = 0;
	c.edi = chunk + FlcChunk::frame_header;
	if (!FlcChunk(c, chunk).count()) return done(c.eax = 0);
	push(c, c.esi);
	c.esi = player_at;
	const FlcPlayer player(c, c.esi);
	do {
		bool cached = false;
		if ((c.ecx = player.cache())) {
			if (!(c.eax = static_cast<uint32_t>(player.frame().get()))) cached = !(c.eax = target);
		}
		if (cached) {
			c.eax = static_cast<uint32_t>(player.direction().get());
			c.edx = c.eax * 5;
			c.eax += c.edx * 2;
			c.ecx += c.eax * 4;
			const uint32_t sprite = c.ecx;
			c.ecx = player.addr + FlcPlayer::sprite_at;
			civ3::call(c, civ3_sprite_copy, {sprite}, self + 0xef);
		} else {
			c.edx = target;
			c.ecx = rd32(c, entry - 4);
			civ3::call(c, civ3_flc_chunk, {c.edi, c.esi, c.edx}, self + 0x101);
		}
		c.edi += rd32(c, c.edi);
		c.eax = FlcChunk(c, chunk).count();
	} while (static_cast<int32_t>(++c.ebp) < static_cast<int32_t>(c.eax));
	c.esi = pop(c);
	return done(c.eax = 0);
}

// color(chunk), as Steam's (above), but each packet's entries are copied at
// once, and the palette's methods inlined. The original copies 16 bytes at a
// time with movdqu when the CPU-info code at start-up has found SSE2, which
// it does on every host, and the rest byte by byte; its frame keeps what is
// left of the count after the blocks (docs/re/gog.md, 3.3).
CIV3_THISCALL(flc_color, 1) {
	constexpr uint32_t self = civ3::entries::flc_color;
	const uint32_t chunk = A(0);
	const Flc flc(c, c.ecx);
	push(c, c.ebp);
	c.ebp = c.esp;
	// The frame is aligned to 16 bytes for the entries.
	const uint32_t aligned = c.esp & ~0xFu;
	c.esp = aligned - 0x318;
	push(c, c.esi);
	push(c, c.edi);
	c.edi = flc.addr;
	const uint32_t at_left = aligned - 0x314, at_index = aligned - 0x310, at_p = aligned - 0x30c,
	               at_packets = aligned - 0x308, at_this = aligned - 0x304, entries = aligned - 0x300;
	wr32(c, at_this, c.edi);
	auto done = [&] {
		c.edi = pop(c);
		c.esi = pop(c);
		c.esp = c.ebp;
		c.ebp = pop(c);
		return 0u;
	};
	if (!(c.eax = flc.palette().get())) return done();
	c.esi = chunk + FlcChunk::data;
	if ((c.ecx = Palette(c, c.eax).jgl_palette())) {
		c.eax = entries;
		civ3::call_thiscall(c, rd32(c, (c.edx = rd32(c, c.ecx)) + Palette::jgl_get), c.ecx,
		                    {entries, 0, Palette::entries}, self + 0x3d);
	}
	if (const uint32_t packets = rd16(c, c.esi)) {
		uint32_t p = c.esi + 2;
		uint8_t index = 0;
		wr32(c, at_packets, packets);
		for (uint32_t left = packets; left; wr32(c, at_packets, --left)) {
			index = static_cast<uint8_t>(index + rd8(c, p));
			const uint32_t count = rd8(c, p + 1) ? rd8(c, p + 1) : 0x100;
			p += 2;
			wr8(c, at_index, index);
			const uint32_t bytes = count * 3, from = index;
			index = static_cast<uint8_t>(index + count);
			wr8(c, at_index, index);
			wr32(c, at_p, p + bytes);
			for (uint32_t k = 0; k < bytes; ++k) wr8(c, entries + from * 3 + k, rd8(c, p + k));
			if (bytes >= 16) {
				const uint32_t last = p + (bytes & ~0xFu) - 16;
				c.xmm[0][0] = rc::rd64(c.mem, last);
				c.xmm[0][1] = rc::rd64(c.mem, last + 8);
			}
			wr32(c, at_left, bytes >= 16 ? bytes & 0xF : bytes);
			p += bytes;
		}
		c.edi = rd32(c, at_this);
	}
	c.esi = flc.palette().get();
	const Palette palette(c, c.esi);
	if (!(c.eax = palette.jgl_palette())) {
		c.ecx = c.esi;
		civ3::call_thiscall(c, rd32(c, c.edx = rd32(c, c.esi)), c.ecx, {}, self + 0x113);
	}
	c.ecx = palette.jgl_palette();
	c.edx = entries;
	civ3::call_thiscall(c, rd32(c, (c.eax = rd32(c, c.ecx)) + Palette::jgl_set), c.ecx,
	                    {entries, 0, Palette::entries}, self + 0x127);
	return done();
}

// delta_flc(chunk, player, target), as Steam's (above), with abs and the
// copies inlined. The chunk's argument slot holds the line.
CIV3_THISCALL(flc_delta_flc, 3) {
	constexpr uint32_t self = civ3::entries::flc_delta_flc;
	const uint32_t entry = c.esp, line_at = entry + 4, chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	c.esp -= 0x10;
	push(c, c.ebx);
	c.eax = chunk;
	push(c, c.esi);
	c.esi = flc.addr;
	wr32(c, entry - 4, c.esi);
	c.ebx = c.eax + FlcChunk::data;
	c.ecx = jgl_sprite_of(c, target);
	c.ecx = sprite_call(c, jgl_sprite::pixels, c.edx, {}, self + 0x1e);
	const uint32_t lines = rd16(c, c.ebx);
	c.eax = low16(c.eax, lines);
	c.ebx += 2;
	wr32(c, line_at, c.ecx);
	if (lines) {
		auto width = [&]() -> uint32_t { return flc.header()->width(); };
		c.eax = lines;
		push(c, c.ebp);
		push(c, c.edi);
		wr32(c, entry - 0xc, c.eax);
		do {
			for (;;) {
				c.eax = low16(c.eax, rd16(c, c.ebx));
				c.ebx += 2;
				if ((c.eax & 0xC000) != 0xC000) break;
				const auto skip = static_cast<int32_t>(static_cast<int16_t>(c.eax));
				c.eax = static_cast<uint32_t>(skip < 0 ? -skip : skip) & 0xFFFF;
				c.edx = flc.header().get();
				c.edi = width();
				c.eax *= c.edi;
				c.ecx += c.eax;
			}
			c.edx = c.eax & 0x8000;
			wr32(c, line_at, c.ecx);
			if (c.edx) {
				c.edx = flc.header().get();
				c.edi = width();
				c.ebx += 2;
				wr8(c, c.edi + c.ecx - 1, c.eax);
				c.eax = low16(c.eax, rd16(c, c.ebx - 2));
			}
			c.edx = c.ecx;
			if (c.eax & 0xFFFF) {
				c.eax &= 0xFFFF;
				wr32(c, entry - 0x10, c.eax);
				do {
					const uint32_t skip = rd8(c, c.ebx), count = rd8(c, c.ebx + 1);
					wr8(c, entry - 8, skip);
					c.ecx = low8(c.ecx, count);
					c.ebx += 2;
					c.eax = skip;
					c.edx += skip;
					if (count & 0x80) {
						c.eax = low16(c.eax, rd16(c, c.ebx));
						c.ebx += 2;
						c.ecx = low8(c.ecx, 0u - count);
						c.esi = sx8(c.ecx);
						// -128 stays -128, and fills nothing.
						if (static_cast<int32_t>(c.esi) > 0) {
							c.ebp = (c.eax & 0xFFFF) * 0x10001u;
							c.eax = c.ebp;
							for (uint32_t k = 0; k < c.esi; ++k) wr16(c, c.edx + k * 2, c.eax);
							c.edi = c.edx + c.esi * 2;
							c.edx = c.edi;
							c.ecx = 0;
						}
					} else if (count) {
						c.eax = count * 2;
						c.ebp = c.eax;
						const uint32_t dst = c.edx;
						c.edx += c.eax;
						movs(c, dst, c.ebx, c.eax);
						c.ebx += c.eax;
					}
					c.eax = rd32(c, entry - 0x10) - 1;
					wr32(c, entry - 0x10, c.eax);
				} while (c.eax);
				c.esi = rd32(c, entry - 4);
				c.ecx = rd32(c, line_at);
			}
			c.edx = flc.header().get();
			c.ecx += width();
			c.eax = rd32(c, entry - 0xc) - 1;
			wr32(c, line_at, c.ecx);
			wr32(c, entry - 0xc, c.eax);
		} while (c.eax);
		c.edi = pop(c);
		c.ebp = pop(c);
	}
	c.ecx = jgl_sprite_of(c, target);
	sprite_call(c, jgl_sprite::written, c.edx, {1}, self + 0x153);
	c.esi = pop(c);
	c.ebx = pop(c);
	c.esp += 0x10;
	return 0;
}

// black(chunk, player, target), as Steam's (above), with memset inlined; it
// asks for the height first.
CIV3_THISCALL(flc_black, 3) {
	constexpr uint32_t self = civ3::entries::flc_black;
	const uint32_t target = A(2);
	push(c, c.ebx);
	c.ebx = target;
	push(c, c.ebp);
	push(c, c.esi);
	c.ecx = jgl_sprite_of(c, c.ebx);
	push(c, c.edi);
	c.eax = sprite_call(c, jgl_sprite::pixels, c.eax, {}, self + 0x10);
	c.esi = c.ecx = jgl_sprite_of(c, c.ebx);
	c.edi = c.eax;
	c.ebp = sprite_call(c, jgl_sprite::height, c.edx, {}, self + 0x1c);
	c.ecx = c.esi;
	c.ebp *= sprite_call(c, jgl_sprite::width, c.eax, {}, self + 0x25);
	c.eax = 0;
	c.edx = c.ebp;
	stos(c, c.edi, c.ebp);
	c.ecx = jgl_sprite_of(c, c.ebx);
	sprite_call(c, jgl_sprite::written, c.eax, {1}, self + 0x44);
	c.edi = pop(c);
	c.esi = pop(c);
	c.ebp = pop(c);
	c.ebx = pop(c);
	return 0;
}

// byte_run(chunk, player, target), as Steam's (above), with the copies and
// fills inlined. The chunk's argument slot holds where the pixels go next.
CIV3_THISCALL(flc_byte_run, 3) {
	constexpr uint32_t self = civ3::entries::flc_byte_run;
	const uint32_t entry = c.esp, dst_at = entry + 4, chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	c.esp -= 0x10;
	push(c, c.ebx);
	c.eax = chunk;
	push(c, c.esi);
	c.esi = flc.addr;
	wr32(c, entry - 4, c.esi);
	c.ebx = c.eax + FlcChunk::data;
	c.ecx = jgl_sprite_of(c, target);
	sprite_call(c, jgl_sprite::pixels, c.edx, {}, self + 0x1e);
	c.ecx = flc.header().get();
	c.edx = c.eax;
	wr32(c, dst_at, c.edx);
	if ((c.eax = flc.header()->height())) {
		push(c, c.ebp);
		push(c, c.edi);
		wr32(c, entry - 0xc, c.eax);
		do {
			c.ecx = flc.header().get();
			++c.ebx;
			c.eax = flc.header()->width();
			wr32(c, entry - 0x10, c.eax);
			if (c.eax) {
				do {
					c.ecx = low8(c.ecx, rd8(c, c.ebx));
					++c.ebx;
					c.edi = c.edx;
					if (c.ecx & 0x80) {
						c.ebp = sx8(0u - c.ecx);
						c.ecx = low8(c.ecx, c.ebp);
						c.edx += c.ebp;
						const uint32_t src = c.ebx;
						c.ebx += c.ebp;
						movs(c, c.edi, src, c.ebp);
						c.eax = c.ebp;
					} else {
						const uint32_t value = rd8(c, c.ebx);
						++c.ebx;
						wr32(c, entry - 8, c.ebx);
						c.ebp = sx8(c.ecx);
						c.eax = value * 0x01010101u;
						stos(c, c.edi, c.ebp);
						c.edx = rd32(c, dst_at) + c.ebp;
					}
					c.eax = rd32(c, entry - 0x10);
					wr32(c, dst_at, c.edx);
					c.eax -= c.ebp;
					wr32(c, entry - 0x10, c.eax);
				} while (c.eax);
				c.esi = rd32(c, entry - 4);
			}
			c.eax = rd32(c, entry - 0xc) - 1;
			wr32(c, entry - 0xc, c.eax);
		} while (c.eax);
		c.edi = pop(c);
		c.ebp = pop(c);
	}
	c.eax = target;
	c.ecx = jgl_sprite_of(c, c.eax);
	sprite_call(c, jgl_sprite::written, c.edx, {1}, self + 0xd7);
	c.esi = pop(c);
	c.ebx = pop(c);
	c.esp += 0x10;
	return 0;
}

// fli_copy(chunk, player, target), as Steam's (above), with memcpy inlined;
// it asks for the height first.
CIV3_THISCALL(flc_fli_copy, 3) {
	constexpr uint32_t self = civ3::entries::flc_fli_copy;
	const uint32_t chunk = A(0), target = A(2);
	push(c, c.ebx);
	c.ebx = target;
	push(c, c.ebp);
	push(c, c.esi);
	c.ecx = jgl_sprite_of(c, c.ebx);
	push(c, c.edi);
	c.eax = sprite_call(c, jgl_sprite::pixels, c.eax, {}, self + 0x10);
	c.esi = c.ecx = jgl_sprite_of(c, c.ebx);
	c.edi = c.eax;
	c.ebp = sprite_call(c, jgl_sprite::height, c.edx, {}, self + 0x1c);
	c.ecx = c.esi;
	c.ebp *= sprite_call(c, jgl_sprite::width, c.eax, {}, self + 0x25);
	c.edx = chunk;
	c.eax = c.ebp;
	movs(c, c.edi, chunk + FlcChunk::data, c.ebp);
	c.ecx = jgl_sprite_of(c, c.ebx);
	sprite_call(c, jgl_sprite::written, c.edx, {1}, self + 0x49);
	c.edi = pop(c);
	c.esi = pop(c);
	c.ebp = pop(c);
	c.ebx = pop(c);
	return 0;
}

// delta_fli(chunk, player, target), as Steam's (above), without a frame.
CIV3_THISCALL(flc_delta_fli, 3) {
	static_cast<void>(c);
	return 0;
}

#endif
