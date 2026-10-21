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
// same stack. Of the originals' frames the functions keep only what later
// code reads (tools/recomp/data/kept.json), and they call at the originals'
// depths, as later code reads their callees' frames where the originals'
// calls leave them; the callees save the registers they are called with
// there, so the functions keep in ebx, esi, edi and ebp what the originals
// keep there at their calls. Steam's are compiled without optimisation, each
// in a frame of its own that holds its locals; GOG's compiler kept them in
// registers, inlined the files' and palettes' small methods, memcpy and
// memset, and the palette list's `add` into open: the code keeps each
// release's.

#include "civ3/engine/flc.h"
#include "civ3/override.h"

namespace {

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint16_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr16(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr16(c.mem, a, static_cast<uint16_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

using civ3::Flc;
using civ3::FlcChunk;
using civ3::FlcHeader;
using civ3::FlcPlayer;
using civ3::Palette;
namespace jgl_sprite = civ3::jgl_sprite;

// The thiscall method `fn` of `self`, called from `depth` bytes below the
// entry esp.
uint32_t method_at(rc::Cpu& c, uint32_t depth, rc::HostFn fn, uint32_t self, std::initializer_list<uint32_t> args = {},
                   uint32_t ret = rc::return_to_host) {
	c.ecx = self;
	return civ3::call_at(c, depth, fn, args, ret);
}

// The virtual call `object->slot(args)`, the same way.
uint32_t virtual_at(rc::Cpu& c, uint32_t depth, uint32_t object, uint32_t slot,
                    std::initializer_list<uint32_t> args = {}, uint32_t ret = rc::return_to_host) {
	c.ecx = object;
	return civ3::call_indirect_at(c, depth, rd32(c, rd32(c, object) + slot), args, ret);
}

// A method of the jgl sprite of the sprite that a handler decodes into.
uint32_t sprite_at(rc::Cpu& c, uint32_t depth, uint32_t sprite, uint32_t slot, std::initializer_list<uint32_t> args = {},
                   uint32_t ret = rc::return_to_host) {
	return virtual_at(c, depth, civ3::Sprite(c, sprite).jgl_sprite(), slot, args, ret);
}

// What the constructor sets after the player's constructor: the FLC's
// vtable, and its fields cleared.
void clear(const Flc& flc) {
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
}

// decode_frame's direction and frame: with frame -1, frame 0 of the
// direction as it is; else with a direction mask, false for a direction
// outside it and otherwise the count of the mask's directions below it,
// and without one, the direction wrapped around, which divides by zero
// without directions.
bool direction_of(rc::Cpu& c, const FlcHeader& header, int32_t& direction, int32_t& frame) {
	if (frame == -1) {
		frame = 0;
	} else if (const uint32_t mask = header.direction_mask()) {
		if (!(mask & 1u << (direction & 31))) return false;
		int32_t below = 0;
		for (int32_t i = 0; i < direction; ++i)
			if (mask & 1u << (i & 31)) ++below;
		direction = below;
	} else {
		if (!header.directions()) civ3::divide_error(c, "flc_decode_frame");
		direction %= static_cast<int32_t>(header.directions());
	}
	return true;
}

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

// delta_fli(chunk, player, target): FLI's byte-oriented delta, which the
// decoder ignores. The linker folded it with other classes' methods that
// return 0 and take three arguments, so it is in their vtables too.
CIV3_THISCALL(flc_delta_fli, 3) {
	static_cast<void>(c);
	return 0;
}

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

// Steam's methods are compiled without optimisation: `push ebp; mov ebp,
// esp`, the locals, ebx, esi and edi saved below them, and `this` in the
// first local. Their callees save ebp, so the methods hold the frame
// pointer that the original has, and call from below the locals and the
// saved registers, `depth_of(locals)` bytes below the entry esp.
civ3::Holding frame_pointer(rc::Cpu& c) { return {c, &rc::Cpu::ebp, c.esp - 4}; }
constexpr uint32_t depth_of(uint32_t locals) { return 4 + locals + 12; }

// A palette deleted with its scalar deleting destructor.
void delete_palette(rc::Cpu& c, uint32_t depth, uint32_t palette) {
	method_at(c, depth, civ3_palette_delete, palette, {1});
}

} // namespace

// The constructor: the player's, then the FLC's fields cleared.
CIV3_THISCALL(flc_construct, 0) {
	const Flc flc(c, c.ecx);
	const civ3::Holding ebp = frame_pointer(c);
	method_at(c, depth_of(0x44), civ3_flc_player_construct, flc.addr);
	clear(flc);
	return flc.addr;
}

// close(): the file, its data and tables, and the objects the FLC owns
// deleted, and its fields cleared; the palette it loads is only forgotten.
CIV3_THISCALL(flc_close, 0) {
	constexpr uint32_t depth = depth_of(0xb0);
	const Flc flc(c, c.ecx);
	const civ3::Holding ebp = frame_pointer(c);
	flc.palette() = nullptr;
	if (const uint32_t file = flc.file().get()) {
		virtual_at(c, depth, file, 0, {1});
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if (const uint32_t o = flc.owned_6c()) {
		virtual_at(c, depth, o, 0xc, {1});
		flc.owned_6c() = 0;
	}
	if (const uint32_t o = flc.owned_70()) {
		virtual_at(c, depth, o, 0xc, {1});
		flc.owned_70() = 0;
	}
	if (const uint32_t p = flc.owned_64().get()) {
		delete_palette(c, depth, p);
		flc.owned_64() = nullptr;
	}
	if (const uint32_t p = flc.owned_68().get()) {
		delete_palette(c, depth, p);
		flc.owned_68() = nullptr;
	}
	if (const uint32_t o = flc.owned_5c()) {
		virtual_at(c, depth, o, 0, {1});
		flc.owned_5c() = 0;
	}
	if (const uint32_t o = flc.owned_60()) {
		virtual_at(c, depth, o, 0, {1});
		flc.owned_60() = 0;
	}
	if (const uint32_t p = flc.own_palette().get()) {
		delete_palette(c, depth, p);
		flc.own_palette() = nullptr;
	}
	// The data, unless it is the file's view, and the tables.
	if (const uint32_t data = flc.data().get()) {
		civ3::call_at(c, depth, civ3_operator_delete, {data});
		flc.data() = nullptr;
	}
	if (const uint32_t table = flc.directions().get()) {
		civ3::call_at(c, depth, civ3_operator_delete, {table});
		flc.directions() = nullptr;
	}
	if (const uint32_t table = flc.frames().get()) {
		civ3::call_at(c, depth, civ3_operator_delete, {table});
		flc.frames() = nullptr;
	}
	flc.load_flags() = 0;
	flc.header() = nullptr;
	flc.file_size() = 0;
	return flc.addr;
}

// load(flags): the open file's bytes as the FLC's data, the file's view
// itself or (with Flc::copy) a copy, and the header checked: FLC's magic and
// 8 bits a pixel. A file of another creator than Civ3 is always copied, and
// its copy gets the header fields of one direction of all its frames.
CIV3_THISCALL(flc_load, 1) {
	constexpr uint32_t depth = depth_of(0x64);
	const uint32_t flags = A(0);
	const Flc flc(c, c.ecx);
	const civ3::Holding ebp = frame_pointer(c);
	if (!flc.file()) return Flc::not_loaded;
	flc.file_size() = method_at(c, depth, civ3_mapped_file_size, flc.file().get());
	flc.header().set(method_at(c, depth, civ3_mapped_file_view, flc.file().get()));
	const FlcHeader header = *flc.header();
	if (header.magic() != FlcHeader::flc_magic) return Flc::not_flc;
	if (header.depth() != 8) return Flc::not_8_bits;

	const bool civ3_file = header.creator() == FlcHeader::civ3_creator;
	if (civ3_file && !(flags & Flc::copy)) {
		flc.data().set(method_at(c, depth, civ3_mapped_file_view, flc.file().get()));
	} else {
		// A copy of the file's bytes, after which the file is deleted.
		flc.data().set(civ3::call_at(c, depth, civ3_operator_new, {flc.file_size()}));
		if (!flc.data()) {
			method_at(c, depth, civ3_flc_close, flc.addr);
			return Flc::out_of_memory;
		}
		// memcpy's size is pushed before the view is asked for.
		const uint32_t size = flc.file_size();
		const uint32_t view = method_at(c, depth + 4, civ3_mapped_file_view, flc.file().get());
		civ3::call_at(c, depth, civ3_memcpy, {flc.data().get(), view, size});
		if (const uint32_t file = flc.file().get()) virtual_at(c, depth, file, 0, {1});
		flc.file() = nullptr;
	}
	flc.header().set(flc.data().get());
	if (!civ3_file) {
		const FlcHeader made = *flc.header();
		made.civ3_58() = FlcHeader::made_up_58;
		made.frames_per_direction() = made.frames();
		made.directions() = 1;
		made.civ3_5c() = 0;
		made.left() = 0;
		made.top() = 0;
		made.sprite_width() = made.width();
		made.sprite_height() = made.height();
		made.creator() = FlcHeader::civ3_creator;
	}
	return flc.data() ? Flc::ok : Flc::not_loaded;
}

// index(directions, frames): the tables of the frames, of the counts' low
// words. Each direction has `frames` frames and the ring frame, but for the
// last, whose ring frame is not looked for: `directions` gets each one's
// first, and `frames` the others, the ring frames left out. A frame is the
// next chunk of the frame type, past chunks of others. Only the directions'
// old table is deleted, and the frames table is cleared for a quarter of
// its size only.
CIV3_THISCALL(flc_index, 2) {
	constexpr uint32_t depth = depth_of(0x64);
	const uint32_t directions = A(0) & 0xFFFF, frames = A(1) & 0xFFFF;
	const Flc flc(c, c.ecx);
	const civ3::Holding ebp = frame_pointer(c);
	if (!flc.data()) return Flc::not_loaded;
	if (const uint32_t old = flc.directions().get()) civ3::call_at(c, depth, civ3_operator_delete, {old});
	flc.directions().set(civ3::call_at(c, depth, civ3_operator_new, {directions * 4}));
	flc.frames().set(civ3::call_at(c, depth, civ3_operator_new, {directions * frames * 4}));
	civ3::call_at(c, depth, civ3_memset, {flc.frames().get(), 0, directions * frames});
	if (!flc.directions()) return Flc::out_of_memory;

	uint32_t p = flc.data().get() + flc.header()->oframe1();
	uint32_t k = 0;
	for (uint32_t d = 0; d < directions; ++d) {
		flc.directions()[d].set(p);
		for (uint32_t f = 0; f <= frames; ++f) {
			if (f == frames && d == directions - 1) break;
			do p += rd32(c, p);
			while (FlcChunk(c, p).type() != FlcChunk::frame);
			if (f != frames) flc.frames()[k++].set(p);
		}
	}
	return Flc::ok;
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
	// Below the frame pointer, the exception registration and the locals.
	constexpr uint32_t depth = depth_of(0x78) + 12;
	const uint32_t path = A(0), flags = A(1), mode = A(3);
	const Flc flc(c, c.ecx);
	const civ3::Holding ebp = frame_pointer(c);
	// The exception registration of the constructors' calls, whose handler
	// would delete the block of a constructor that throws, linked into fs:[0]
	// for the callees, which link theirs to it. Nothing unwinds
	// (docs/ARCHITECTURE.md, "Exceptions"), so its try level stays -1.
	const uint32_t previous = rd32(c, c.fs_base);
	civ3::leave(c, -8, 0xFFFFFFFFu);
	civ3::leave(c, -12, civ3::entries::flc_open_unwind);
	civ3::leave(c, -16, previous);
	wr32(c, c.fs_base, c.esp - 16);
	auto done = [&](uint32_t r) {
		wr32(c, c.fs_base, previous);
		return r;
	};
	auto fail = [&](uint32_t r) {
		method_at(c, depth, civ3_flc_close, flc.addr);
		return done(r);
	};

	if (path) {
		method_at(c, depth, civ3_flc_close, flc.addr);
		if (const uint32_t file = flc.file().get()) {
			virtual_at(c, depth, file, 0, {1});
			flc.file() = nullptr;
		}
		const uint32_t block = civ3::call_at(c, depth, civ3_operator_new, {civ3::MappedFile::size});
		flc.file().set(block ? method_at(c, depth, civ3_mapped_file_construct, block) : 0);
		if (!method_at(c, depth, civ3_mapped_file_open, flc.file().get(), {path, civ3::MappedFile::sequential}))
			return fail(Flc::not_found);

		uint32_t palette = A(2);
		if (mode & Flc::own_palette_mode) {
			if (palette) return fail(Flc::has_palette);
			if (!flc.own_palette()) {
				const uint32_t made = civ3::call_at(c, depth, civ3_operator_new, {Palette::size});
				flc.own_palette().set(made ? method_at(c, depth, civ3_palette_construct, made) : 0);
				if (!flc.own_palette()) return fail(Flc::out_of_memory);
			}
			palette = flc.own_palette().get();
			virtual_at(c, depth, palette, Palette::make);
		} else if (mode & Flc::from_list) {
			if (const uint32_t own = flc.own_palette().get()) {
				delete_palette(c, depth, own);
				flc.own_palette() = nullptr;
			}
			palette = method_at(c, depth, civ3_palette_list_add, civ3::globals::palette_list, {0}, self + 0x1d5);
			virtual_at(c, depth, palette, Palette::make);
			wr32(c, civ3::globals::flc_list_palette, palette);
		}
		flc.palette().set(palette);
		if (const uint32_t r = method_at(c, depth, civ3_flc_load, flc.addr, {flags})) return fail(r);
	}
	if (!flc.data()) return fail(Flc::not_loaded);
	const FlcHeader header = *flc.header();
	if (const uint32_t r = method_at(c, depth, civ3_flc_index, flc.addr,
	                                 {header.directions(), header.frames_per_direction()}))
		return fail(r);
	method_at(c, depth, civ3_flc_player_attach, flc.addr, {flc.addr, flags & Flc::cache});
	return done(Flc::ok);
}

// next_frame(player, target): the player's next frame decoded, into
// `target`'s sprite or the player's own; after the ring frame, the cycle
// starts again at the direction's second frame. Returns the player's sprite.
CIV3_THISCALL(flc_next_frame, 2) {
	const FlcPlayer player(c, A(0));
	const uint32_t target = A(1);
	const Flc flc(c, c.ecx);
	const civ3::Holding ebp = frame_pointer(c);
	++player.frame();
	method_at(c, depth_of(0x44), civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target},
	          civ3::entries::flc_next_frame + 0x32);
	const bool ring = static_cast<uint32_t>(player.frame()) == flc.header()->frames_per_direction();
	if (ring) player.chunk().set(flc.directions()[static_cast<uint32_t>(player.direction())].get());
	player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	if (ring) player.frame() = 0;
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
	constexpr uint32_t self = civ3::entries::flc_decode_frame, depth = depth_of(0x4c);
	auto direction = static_cast<int32_t>(A(0));
	auto wanted = static_cast<int32_t>(A(1));
	const FlcPlayer player(c, A(2));
	const uint32_t target = A(3);
	const Flc flc(c, c.ecx);
	// Later code reads `this` in the first local.
	civ3::leave(c, -8, flc.addr);
	const civ3::Holding ebp = frame_pointer(c);
	if (!flc.header()) return 0;
	const FlcHeader header = *flc.header();
	if (!direction_of(c, header, direction, wanted)) return 0;
	if (!header.frames_per_direction()) civ3::divide_error(c, "flc_decode_frame");
	wanted %= static_cast<int32_t>(header.frames_per_direction());
	if (player.direction() != direction) {
		player.direction() = direction;
		player.frame() = 0;
		player.chunk().set(flc.directions()[static_cast<uint32_t>(direction)].get());
		method_at(c, depth, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target}, self + 0x11a);
		player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	}
	while (player.frame() != wanted) method_at(c, depth, civ3_flc_next_frame, flc.addr, {player.addr, 0});
	return player.addr + FlcPlayer::sprite_at;
}

// chunk(chunk, player, target): one chunk decoded into `target`'s sprite, or
// the player's own; a frame's chunks one after the other. While the player
// has a cache and is at the first frame of its direction, each of the
// frame's chunks copies the cached sprite instead, unless there is a target.
// Returns the handler's result, or 0.
CIV3_THISCALL(flc_chunk, 3) {
	constexpr uint32_t self = civ3::entries::flc_chunk, depth = depth_of(0x68);
	const uint32_t chunk = A(0), target = A(2);
	const FlcPlayer player(c, A(1));
	const uint32_t flc = c.ecx;
	// Later code reads the saved ebp, esi and edi and `this`, and below the
	// switch's local, which holds the type, less 4 for those below BLACK's.
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -8, flc);
	civ3::leave(c, -116, c.esi);
	civ3::leave(c, -120, c.edi);
	const civ3::Holding ebp = frame_pointer(c);
	const uint32_t type = FlcChunk(c, chunk).type();
	civ3::leave(c, -24, type < FlcChunk::black ? type - 4 : type);

	const uint32_t sprite = target ? target : player.addr + FlcPlayer::sprite_at;
	auto handle = [&](rc::HostFn handler, uint32_t ret) {
		return method_at(c, depth, handler, flc, {chunk, player.addr, sprite}, self + ret);
	};
	auto color = [&](uint32_t ret) { return method_at(c, depth, civ3_flc_color, flc, {chunk}, self + ret); };
	switch (type) {
	case FlcChunk::color_256:
		return color(0xff);
	case FlcChunk::color_64:
		return color(0x1f7);
	case FlcChunk::delta_flc:
		return handle(civ3_flc_delta_flc, 0x12f);
	case FlcChunk::delta_fli:
		return handle(civ3_flc_delta_fli, 0x15f);
	case FlcChunk::black:
		return handle(civ3_flc_black, 0x18f);
	case FlcChunk::byte_run:
		return handle(civ3_flc_byte_run, 0x1bc);
	case FlcChunk::fli_copy:
		return handle(civ3_flc_fli_copy, 0x1e9);
	case FlcChunk::frame:
		break;
	default:
		return 0;
	}
	uint32_t sub = chunk + FlcChunk::frame_header;
	int32_t i = 0;
	for (; i < static_cast<int32_t>(FlcChunk(c, chunk).count()); ++i) {
		if (player.cache() && player.frame() == 0 && !target) {
			const uint32_t cached = player.cache() + static_cast<uint32_t>(player.direction()) * civ3::Sprite::size;
			method_at(c, depth, civ3_sprite_copy, player.addr + FlcPlayer::sprite_at, {cached}, self + 0xcb);
		} else {
			method_at(c, depth, civ3_flc_chunk, flc, {sub, player.addr, target}, self + 0xe1);
		}
		sub += rd32(c, sub);
	}
	// Later code reads the frame's locals too: the count, the frame and the
	// next chunk.
	civ3::leave(c, -12, static_cast<uint32_t>(i));
	civ3::leave(c, -16, chunk);
	civ3::leave(c, -20, sub);
	return 0;
}

// color(chunk): a palette chunk loaded into the FLC's palette, if it has
// one: its entries read, then each packet's skip and count (0 for 256) of
// entries replaced, then all of them written back. A COLOR_64 chunk's
// entries are loaded as they are, without scaling them to 8 bits.
CIV3_THISCALL(flc_color, 1) {
	constexpr uint32_t self = civ3::entries::flc_color, depth = depth_of(0x354);
	const uint32_t chunk = A(0);
	const Flc flc(c, c.ecx);
	// Later code reads the saved registers.
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -860, c.ebx);
	civ3::leave(c, -864, c.esi);
	civ3::leave(c, -868, c.edi);
	const civ3::Holding ebp = frame_pointer(c);
	if (!flc.palette()) return 0;
	// The entries, three bytes each, are a local that the palette's methods
	// read and write.
	const uint32_t entries = c.esp - 0x308;
	method_at(c, depth, civ3_palette_get, flc.palette().get(), {entries, 0, Palette::entries}, self + 0x44);
	uint32_t p = chunk + FlcChunk::data;
	const uint32_t packets = rd16(c, p);
	p += 2;
	uint8_t index = 0;
	for (uint32_t n = packets; n; --n) {
		index = static_cast<uint8_t>(index + rd8(c, p));
		const uint32_t count = rd8(c, p + 1) ? rd8(c, p + 1) : 0x100;
		p += 2;
		for (uint32_t k = 0; k < count; ++k, ++index, p += 3)
			for (uint32_t b = 0; b < 3; ++b) wr8(c, entries + index * 3u + b, rd8(c, p + b));
	}
	// And what the loops leave in their locals: the last packet's count run
	// down to -1, the index and where the packets end.
	if (packets) civ3::leave(c, -792, 0xFFFFFFFFu);
	wr8(c, c.esp - 788, index);
	civ3::leave(c, -780, p);
	method_at(c, depth, civ3_palette_set, flc.palette().get(), {entries, 0, Palette::entries}, self + 0x1ba);
	return 0;
}

// delta_flc(chunk, player, target): FLC's word-oriented delta: for each of
// the chunk's lines, words whose top bits are 11 skip lines (their absolute
// value), one whose top bits are 10 is the line's last byte, and then the
// line's packets: a byte of pixels to skip, then a signed count of words to
// copy, or to fill with one word if negative. The lines are the header's
// width apart, whatever the sprite's pitch.
CIV3_THISCALL(flc_delta_flc, 3) {
	constexpr uint32_t depth = depth_of(0x68);
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	// Later code reads the saved esi and edi.
	civ3::leave(c, -116, c.esi);
	civ3::leave(c, -120, c.edi);
	const civ3::Holding ebp = frame_pointer(c);
	// The header is read again each time, as a corrupt chunk can write over it.
	auto width = [&]() -> uint32_t { return flc.header()->width(); };
	uint32_t p = chunk + FlcChunk::data;
	uint32_t line = sprite_at(c, depth, target, jgl_sprite::pixels);
	uint16_t lines = rd16(c, p);
	p += 2;
	while (lines--) {
		uint16_t op;
		for (;;) {
			op = rd16(c, p);
			p += 2;
			if ((op & 0xC000) != 0xC000) break;
			line += (civ3::call_at(c, depth, civ3_abs, {sx16(op)}) & 0xFFFF) * width();
		}
		if (op & 0x8000) {
			wr8(c, line + width() - 1, op);
			op = rd16(c, p);
			p += 2;
		}
		uint32_t dst = line;
		for (uint16_t packets = op; packets--;) {
			dst += rd8(c, p);
			const auto count = static_cast<int8_t>(rd8(c, p + 1));
			p += 2;
			if (count < 0) {
				const uint16_t fill = rd16(c, p);
				p += 2;
				// -128 stays -128, and fills nothing.
				for (int32_t k = 0; k < static_cast<int8_t>(-count); ++k, dst += 2) wr16(c, dst, fill);
			} else if (count) {
				const auto bytes = static_cast<uint32_t>(count) * 2;
				civ3::call_at(c, depth, civ3_memcpy, {dst, p, bytes});
				dst += bytes;
				p += bytes;
			}
		}
		line += width();
	}
	sprite_at(c, depth, target, jgl_sprite::written, {1});
	return 0;
}

// black(chunk, player, target): the sprite's width times height of pixels
// cleared. The original keeps the width and then the size in esi, which its
// callees save.
CIV3_THISCALL(flc_black, 3) {
	constexpr uint32_t depth = depth_of(0x48);
	const uint32_t target = A(2);
	const civ3::Holding ebp = frame_pointer(c);
	const uint32_t pixels = sprite_at(c, depth, target, jgl_sprite::pixels);
	const uint32_t width = sprite_at(c, depth, target, jgl_sprite::width);
	uint32_t height;
	{
		const civ3::Holding esi(c, &rc::Cpu::esi, width);
		height = sprite_at(c, depth, target, jgl_sprite::height);
	}
	const uint32_t size = width * height;
	const civ3::Holding esi(c, &rc::Cpu::esi, size);
	civ3::call_at(c, depth, civ3_memset, {pixels, 0, size});
	sprite_at(c, depth, target, jgl_sprite::written, {1});
	return 0;
}

// byte_run(chunk, player, target): the header's height of lines, each a
// byte of packet count, which is skipped, then signed counts until the
// header's width of pixels is written: a negative count of bytes to copy, a
// positive one of a byte to repeat. The lines follow each other without the
// sprite's pitch.
CIV3_THISCALL(flc_byte_run, 3) {
	constexpr uint32_t self = civ3::entries::flc_byte_run, depth = depth_of(0x5c);
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	const civ3::Holding ebp = frame_pointer(c);
	uint32_t p = chunk + FlcChunk::data;
	uint32_t dst = sprite_at(c, depth, target, jgl_sprite::pixels);
	for (uint32_t lines = flc.header()->height(); lines; --lines) {
		uint32_t left = flc.header()->width();
		++p;
		while (left) {
			const auto n = static_cast<int8_t>(rd8(c, p++));
			int32_t count;
			if (n < 0) {
				// -128 stays -128: a copy of 0xFFFFFF80 bytes.
				count = static_cast<int8_t>(-n);
				civ3::call_at(c, depth, civ3_memcpy, {dst, p, static_cast<uint32_t>(count)}, self + 0xa2);
				p += static_cast<uint32_t>(count);
			} else {
				count = n;
				const auto value = static_cast<int8_t>(rd8(c, p++));
				civ3::call_at(c, depth, civ3_memset, {dst, static_cast<uint32_t>(int32_t{value}), static_cast<uint32_t>(count)},
				              self + 0xe3);
			}
			dst += static_cast<uint32_t>(count);
			left -= static_cast<uint32_t>(count);
		}
	}
	// Later code reads the high word of the lines' count, run down to -1.
	civ3::leave(c, -24, 0xFFFFFFFFu);
	sprite_at(c, depth, target, jgl_sprite::written, {1});
	return 0;
}

// fli_copy(chunk, player, target): the chunk's bytes copied over the
// sprite's width times height of pixels, with the width and then the size
// in esi, as black's.
CIV3_THISCALL(flc_fli_copy, 3) {
	constexpr uint32_t depth = depth_of(0x4c);
	const uint32_t chunk = A(0), target = A(2);
	const civ3::Holding ebp = frame_pointer(c);
	const uint32_t pixels = sprite_at(c, depth, target, jgl_sprite::pixels);
	const uint32_t width = sprite_at(c, depth, target, jgl_sprite::width);
	uint32_t height;
	{
		const civ3::Holding esi(c, &rc::Cpu::esi, width);
		height = sprite_at(c, depth, target, jgl_sprite::height);
	}
	const uint32_t size = width * height;
	const civ3::Holding esi(c, &rc::Cpu::esi, size);
	civ3::call_at(c, depth, civ3_memcpy, {pixels, chunk + FlcChunk::data, size});
	sprite_at(c, depth, target, jgl_sprite::written, {1});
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

// The registers that GOG's functions keep their variables in, which their
// callees save. The functions call from below what they push.
constexpr auto ebx = &rc::Cpu::ebx;
constexpr auto esi = &rc::Cpu::esi;
constexpr auto edi = &rc::Cpu::edi;
constexpr auto ebp = &rc::Cpu::ebp;

// A register with its low word replaced, as `mov dx, ...` leaves it.
uint32_t low16(uint32_t r, uint32_t v) { return (r & ~0xFFFFu) | (v & 0xFFFF); }

// `rep movsd` then `rep movsb`: n bytes copied forwards, a dword at a time.
void copy_forward(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	for (uint32_t k = n >> 2; k; --k, src += 4, dst += 4) wr32(c, dst, rd32(c, src));
	for (uint32_t k = n & 3; k; --k) wr8(c, dst++, rd8(c, src++));
}

// `rep stosd` then `rep stosb`: n bytes of `byte`.
void fill(rc::Cpu& c, uint32_t dst, uint8_t byte, uint32_t n) {
	for (uint32_t k = n >> 2; k; --k, dst += 4) wr32(c, dst, byte * 0x01010101u);
	for (uint32_t k = n & 3; k; --k) wr8(c, dst++, byte);
}

// The palette's destructor and operator delete, its deleting destructor
// inlined.
void delete_palette(rc::Cpu& c, uint32_t depth, uint32_t palette) {
	method_at(c, depth, civ3_palette_destruct, palette);
	civ3::call_at(c, depth, civ3_operator_delete, {palette});
}

// GOG's inlined add of the palette list (Steam's palette_list_add, which
// the list's template makes), called from `depth` below open's entry: a node
// and an item, made in the list's arena or else its virtual base's, the node
// appended to the list (or its head), and the item filled by the list's slot
// 0, which leaves the palette in `made`. A node or item that cannot be made
// ends it there.
void add_list_palette(rc::Cpu& c, uint32_t depth) {
	const PaletteList list(c, civ3::globals::palette_list);
	auto node = [&](uint32_t a) { return PaletteListNode(c, a); };
	auto arena = [&] { return list.arena() ? list.arena() : list.base_arena(); };
	// A node or an item, its constructor called with 1.
	auto make = [&](uint32_t size, rc::HostFn constructor) -> uint32_t {
		const uint32_t block = civ3::call_at(c, depth, civ3_arena_new, {size, arena()});
		return block ? method_at(c, depth, constructor, block, {1}) : 0;
	};
	auto fill_item = [&](uint32_t item) { virtual_at(c, depth, list.addr, 0, {item}); };
	auto counted = [&] {
		list.last() = list.count();
		list.count() = list.count() + 1;
	};

	list.made() = nullptr;
	if (!list.count()) {
		uint32_t head;
		if (list.arena()) {
			// The node's constructor inlined, but for its call with 1.
			head = civ3::call_at(c, depth, civ3_arena_new, {PaletteListNode::size, list.arena()});
			if (head) {
				const PaletteListNode n = node(head);
				n.vbtable() = civ3::globals::palette_node_vbtable;
				n.base_vtable() = civ3::globals::palette_node_base_vtable;
				n.base_arena() = rd32(c, civ3::globals::object_arena);
				wr32(c, civ3::globals::object_arena, 0);
				wr32(c, n.addr + rd32(c, n.vbtable() + 4), civ3::globals::palette_node_vtable);
			}
		} else {
			head = make(PaletteListNode::size, civ3_palette_list_node_construct);
		}
		list.head() = head;
		if (!head) return;
		node(head).key() = 0;
		node(list.head()).next() = list.head();
		node(list.head()).prev() = list.head();
		node(list.head()).item() = make(PaletteListNode::item_size, civ3_palette_list_item_construct);
		if (const uint32_t item = node(list.head()).item()) {
			fill_item(item);
			list.current() = list.head();
			counted();
		}
		return;
	}
	// The new node after the head's previous one, the tail, and before the
	// head, each link read again as the original does.
	node(node(list.head()).prev()).next() = make(PaletteListNode::size, civ3_palette_list_node_construct);
	const uint32_t tail = node(list.head()).prev();
	const uint32_t added = node(tail).next();
	if (!added) return;
	node(added).prev() = tail;
	node(node(node(list.head()).prev()).next()).next() = list.head();
	node(list.head()).prev() = node(node(list.head()).prev()).next();
	list.current() = node(list.head()).prev();
	node(list.current()).key() = 0;
	node(list.current()).item() = make(PaletteListNode::item_size, civ3_palette_list_item_construct);
	if (const uint32_t item = node(list.current()).item()) {
		fill_item(item);
		counted();
	}
}

} // namespace

// The constructor, as Steam's (above), with `this` in esi.
CIV3_THISCALL(flc_construct, 0) {
	const Flc flc(c, c.ecx);
	const civ3::Holding this_in(c, esi, flc.addr);
	method_at(c, 4, civ3_flc_player_construct, flc.addr);
	clear(flc);
	return flc.addr;
}

// close(), as Steam's (above), with the palettes' deleting destructor
// inlined. It returns what the frames table's delete returns, or 0. The
// original keeps `this` in esi, 0 in edi and each palette it deletes in
// ebx.
CIV3_THISCALL(flc_close, 0) {
	const Flc flc(c, c.ecx);
	const civ3::Holding this_in(c, esi, flc.addr), zero(c, edi, 0);
	flc.palette() = nullptr;
	if (const uint32_t file = flc.file().get()) {
		virtual_at(c, 8, file, 0, {1});
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if (const uint32_t o = flc.owned_6c()) {
		virtual_at(c, 8, o, 0xc, {1});
		flc.owned_6c() = 0;
	}
	if (const uint32_t o = flc.owned_70()) {
		virtual_at(c, 8, o, 0xc, {1});
		flc.owned_70() = 0;
	}
	{
		const civ3::Holding palette(c, ebx, c.ebx);
		auto deleted = [&](uint32_t p) {
			c.ebx = p;
			if (p) delete_palette(c, 12, p);
			return p != 0;
		};
		if (deleted(flc.owned_64().get())) flc.owned_64() = nullptr;
		if (deleted(flc.owned_68().get())) flc.owned_68() = nullptr;
		if (const uint32_t o = flc.owned_5c()) {
			virtual_at(c, 12, o, 0, {1});
			flc.owned_5c() = 0;
		}
		if (const uint32_t o = flc.owned_60()) {
			virtual_at(c, 12, o, 0, {1});
			flc.owned_60() = 0;
		}
		if (deleted(flc.own_palette().get())) flc.own_palette() = nullptr;
	}
	if (const uint32_t data = flc.data().get()) {
		civ3::call_at(c, 8, civ3_operator_delete, {data});
		flc.data() = nullptr;
	}
	if (const uint32_t table = flc.directions().get()) {
		civ3::call_at(c, 8, civ3_operator_delete, {table});
		flc.directions() = nullptr;
	}
	uint32_t r = 0;
	if (const uint32_t table = flc.frames().get()) {
		r = civ3::call_at(c, 8, civ3_operator_delete, {table});
		flc.frames() = nullptr;
	}
	flc.load_flags() = 0;
	flc.header() = nullptr;
	flc.file_size() = 0;
	return r;
}

// load(flags), as Steam's (above), with the mapped file's methods and memcpy
// inlined: the size from GetFileSize, and the copy a dword at a time. Open
// pushes the high words of what it leaves in ecx and edx, which later code
// reads: the FLC, the file and its view or its data, or what the calls
// leave. The original keeps `this` in ebx and 0 in ebp.
CIV3_THISCALL(flc_load, 1) {
	constexpr uint32_t depth = 16;
	const uint32_t flags = A(0);
	const Flc flc(c, c.ecx);
	const civ3::Holding this_in(c, ebx, flc.addr), zero(c, ebp, 0);
	auto leaving = [&](uint32_t ecx, uint32_t edx, uint32_t r) {
		c.ecx = ecx;
		c.edx = edx;
		return r;
	};
	if (!flc.file()) return Flc::not_loaded;
	flc.file_size() = civ3::call_indirect_at(c, depth, rd32(c, civ3::imports::GetFileSize),
	                                         {civ3::MappedFile(c, flc.file().get()).handle(), 0});
	const uint32_t view = civ3::MappedFile(c, flc.file().get()).view().get();
	flc.header().set(view);
	const FlcHeader header(c, view);
	if (header.magic() != FlcHeader::flc_magic) return leaving(view, flc.file().get(), Flc::not_flc);
	if (header.depth() != 8) return leaving(view, flc.file().get(), Flc::not_8_bits);

	const bool civ3_file = header.creator() == FlcHeader::civ3_creator;
	if (civ3_file && !(flags & Flc::copy)) {
		const uint32_t file = flc.file().get();
		flc.data().set(civ3::MappedFile(c, file).view().get());
		flc.header().set(flc.data().get());
		return leaving(flc.data().get(), file, flc.data() ? Flc::ok : Flc::not_loaded);
	}
	flc.data().set(civ3::call_at(c, depth, civ3_operator_new, {flc.file_size()}));
	if (!flc.data()) {
		method_at(c, depth, civ3_flc_close, flc.addr);
		return Flc::out_of_memory;
	}
	const uint32_t size = flc.file_size(), file = flc.file().get(), from = civ3::MappedFile(c, file).view().get();
	copy_forward(c, flc.data().get(), from, size);
	c.edx = file;
	if (const uint32_t f = flc.file().get()) {
		// The copy leaves esi and edi past the bytes.
		const civ3::Holding past_from(c, esi, from + size), past_to(c, edi, flc.data().get() + size);
		virtual_at(c, depth, f, 0, {1});
	}
	flc.file() = nullptr;
	flc.header().set(flc.data().get());
	if (civ3_file) {
		c.ecx = flc.data().get();
		return flc.data() ? Flc::ok : Flc::not_loaded;
	}
	const FlcHeader made = *flc.header();
	made.civ3_58() = FlcHeader::made_up_58;
	made.frames_per_direction() = made.frames();
	made.directions() = 1;
	made.civ3_5c() = 0;
	made.left() = 0;
	made.top() = 0;
	made.sprite_width() = made.width();
	made.sprite_height() = made.height();
	made.creator() = FlcHeader::civ3_creator;
	return leaving(low16(made.addr, made.width()), low16(made.addr, made.height()),
	               flc.data() ? Flc::ok : Flc::not_loaded);
}

// index(directions, frames), as Steam's (above), with the frames table
// cleared inline. The original keeps `this` in esi, the count of directions
// in ebp, and the size of the frames table in entries in ebx.
CIV3_THISCALL(flc_index, 2) {
	const uint32_t directions = A(0) & 0xFFFF, frames = A(1) & 0xFFFF;
	const Flc flc(c, c.ecx);
	const civ3::Holding this_in(c, esi, flc.addr);
	if (!flc.data()) return Flc::not_loaded;
	if (const uint32_t old = flc.directions().get()) civ3::call_at(c, 16, civ3_operator_delete, {old});
	{
		const civ3::Holding count(c, ebp, directions);
		flc.directions().set(civ3::call_at(c, 16, civ3_operator_new, {directions * 4}));
		// The first block's size stays pushed over the second's call.
		const civ3::Holding entries(c, ebx, directions * frames);
		flc.frames().set(civ3::call_at(c, 20, civ3_operator_new, {directions * frames * 4}));
	}
	fill(c, flc.frames().get(), 0, directions * frames);
	if (!flc.directions()) return Flc::out_of_memory;

	uint32_t p = flc.data().get() + flc.header()->oframe1();
	uint32_t k = 0;
	for (uint32_t d = 0; d < directions; ++d) {
		flc.directions()[d].set(p);
		for (uint32_t f = 0; f <= frames; ++f) {
			if (f == frames && d == directions - 1) break;
			do p += rd32(c, p);
			while (FlcChunk(c, p).type() != FlcChunk::frame);
			if (f != frames) flc.frames()[k++].set(p);
		}
	}
	return Flc::ok;
}

// open(path, flags, palette, mode), as Steam's (above), with the palette
// list's add inlined. The original keeps 0 in ebx and `this` in edi, the
// path, then the palette and the results of load and index in esi, and -1
// once the file is made, then the flags in ebp.
CIV3_THISCALL(flc_open, 4) {
	// Below the exception registration, a local and the saved registers.
	constexpr uint32_t depth = 32;
	const uint32_t path = A(0), flags = A(1), mode = A(3) & 0xFF;
	const Flc flc(c, c.ecx);
	// The exception registration of the constructors' calls, as Steam's.
	const uint32_t previous = rd32(c, c.fs_base);
	civ3::leave(c, -4, 0xFFFFFFFFu);
	civ3::leave(c, -8, civ3::entries::flc_open_unwind);
	civ3::leave(c, -12, previous);
	wr32(c, c.fs_base, c.esp - 12);
	const civ3::Holding zero(c, ebx, 0), this_in(c, edi, flc.addr), held_esi(c, esi, path), held_ebp(c, ebp, c.ebp);
	auto done = [&](uint32_t r) {
		wr32(c, c.fs_base, previous);
		return r;
	};
	auto fail = [&](uint32_t r) {
		method_at(c, depth, civ3_flc_close, flc.addr);
		return done(r);
	};

	if (path) {
		method_at(c, depth, civ3_flc_close, flc.addr);
		if (const uint32_t file = flc.file().get()) {
			virtual_at(c, depth, file, 0, {1});
			flc.file() = nullptr;
		}
		const uint32_t block = civ3::call_at(c, depth, civ3_operator_new, {civ3::MappedFile::size});
		const uint32_t file = block ? method_at(c, depth, civ3_mapped_file_construct, block) : 0;
		c.ebp = 0xFFFFFFFFu;
		flc.file().set(file);
		if (!method_at(c, depth, civ3_mapped_file_open, file, {path, civ3::MappedFile::sequential}))
			return fail(Flc::not_found);

		if (mode & Flc::own_palette_mode) {
			if (A(2)) return fail(Flc::has_palette);
			if (!flc.own_palette()) {
				const uint32_t made = civ3::call_at(c, depth, civ3_operator_new, {Palette::size});
				flc.own_palette().set(made ? method_at(c, depth, civ3_palette_construct, made) : 0);
				if (!flc.own_palette()) return fail(Flc::out_of_memory);
			}
			c.esi = flc.own_palette().get();
			virtual_at(c, depth, c.esi, Palette::make);
		} else if (mode & Flc::from_list) {
			c.esi = flc.own_palette().get();
			if (c.esi) {
				delete_palette(c, depth, c.esi);
				flc.own_palette() = nullptr;
			}
			add_list_palette(c, depth);
			c.esi = PaletteList(c, civ3::globals::palette_list).made().get();
			virtual_at(c, depth, c.esi, Palette::make);
			wr32(c, civ3::globals::flc_list_palette, c.esi);
		} else {
			c.esi = A(2);
		}
		c.ebp = flags;
		flc.palette().set(c.esi);
		c.esi = method_at(c, depth, civ3_flc_load, flc.addr, {flags});
		if (c.esi) return fail(c.esi);
	} else {
		c.ebp = flags;
	}
	if (!flc.data()) return fail(Flc::not_loaded);
	// The counts are pushed as words, with the high words that load, or
	// open's caller, left in edx and ecx.
	const FlcHeader header = *flc.header();
	const uint32_t directions = low16(c.edx, header.directions()), frames = low16(c.ecx, header.frames_per_direction());
	c.esi = method_at(c, depth, civ3_flc_index, flc.addr, {directions, frames});
	if (c.esi) return fail(c.esi);
	c.ebp = flags & Flc::cache;
	method_at(c, depth, civ3_flc_player_attach, flc.addr, {flc.addr, c.ebp});
	return done(Flc::ok);
}

// next_frame(player, target), as Steam's (above). The original keeps the
// player in esi and `this` in edi.
CIV3_THISCALL(flc_next_frame, 2) {
	const FlcPlayer player(c, A(0));
	const uint32_t target = A(1);
	const Flc flc(c, c.ecx);
	const civ3::Holding held_player(c, esi, player.addr), this_in(c, edi, flc.addr);
	++player.frame();
	method_at(c, 8, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target});
	if (static_cast<uint32_t>(player.frame()) == flc.header()->frames_per_direction()) {
		player.chunk().set(flc.directions()[static_cast<uint32_t>(player.direction())].get());
		player.frame() = 0;
	}
	player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	return player.addr + FlcPlayer::sprite_at;
}

// decode_frame(direction, frame, player, target), as Steam's (above), but
// the argument slots are left alone. The original keeps `this` in ebx, the
// frame (0 for -1) in ebp, the player in esi and the frame in the
// direction's cycle in edi.
CIV3_THISCALL(flc_decode_frame, 4) {
	constexpr uint32_t self = civ3::entries::flc_decode_frame;
	auto direction = static_cast<int32_t>(A(0));
	auto frame = static_cast<int32_t>(A(1));
	const FlcPlayer player(c, A(2));
	const uint32_t target = A(3);
	const Flc flc(c, c.ecx);
	// Later code reads the saved ebp.
	civ3::leave(c, -8, c.ebp);
	if (!flc.header()) return 0;
	const FlcHeader header = *flc.header();
	if (!direction_of(c, header, direction, frame)) return 0;
	if (!header.frames_per_direction()) civ3::divide_error(c, "flc_decode_frame");
	const int32_t wanted = frame % static_cast<int32_t>(header.frames_per_direction());
	const civ3::Holding this_in(c, ebx, flc.addr), held_frame(c, ebp, static_cast<uint32_t>(frame)),
		held_player(c, esi, player.addr), held_wanted(c, edi, static_cast<uint32_t>(wanted));
	if (player.direction() != direction) {
		player.direction() = direction;
		player.frame() = 0;
		player.chunk().set(flc.directions()[static_cast<uint32_t>(direction)].get());
		method_at(c, 16, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target});
		player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	}
	while (player.frame() != wanted) method_at(c, 16, civ3_flc_next_frame, flc.addr, {player.addr, 0}, self + 0xc8);
	return player.addr + FlcPlayer::sprite_at;
}

// chunk(chunk, player, target), as Steam's (above). The original keeps the
// chunk in ebx, and in a frame the player in esi, the count in ebp and the
// next chunk in edi.
CIV3_THISCALL(flc_chunk, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const FlcPlayer player(c, A(1));
	const uint32_t flc = c.ecx;
	// Later code reads `this` in the local that `push ecx` reserves, and the
	// saved ebp.
	civ3::leave(c, -4, flc);
	civ3::leave(c, -12, c.ebp);
	const civ3::Holding held_chunk(c, ebx, chunk);
	const uint32_t sprite = target ? target : player.addr + FlcPlayer::sprite_at;
	auto handle = [&](rc::HostFn handler) { return method_at(c, 16, handler, flc, {chunk, player.addr, sprite}); };
	switch (FlcChunk(c, chunk).type()) {
	case FlcChunk::color_256:
	case FlcChunk::color_64:
		return method_at(c, 16, civ3_flc_color, flc, {chunk});
	case FlcChunk::delta_flc:
		return handle(civ3_flc_delta_flc);
	case FlcChunk::delta_fli:
		return handle(civ3_flc_delta_fli);
	case FlcChunk::black:
		return handle(civ3_flc_black);
	case FlcChunk::byte_run:
		return handle(civ3_flc_byte_run);
	case FlcChunk::fli_copy:
		return handle(civ3_flc_fli_copy);
	case FlcChunk::frame:
		break;
	default:
		return 0;
	}
	if (!FlcChunk(c, chunk).count()) return 0;
	// And the saved esi, which a frame's chunks are decoded with.
	civ3::leave(c, -20, c.esi);
	const civ3::Holding held_player(c, esi, player.addr);
	uint32_t sub = chunk + FlcChunk::frame_header;
	for (int32_t i = 0; i < static_cast<int32_t>(FlcChunk(c, chunk).count()); ++i) {
		const civ3::Holding count(c, ebp, static_cast<uint32_t>(i)), next(c, edi, sub);
		if (player.cache() && player.frame() == 0 && !target) {
			const uint32_t cached = player.cache() + static_cast<uint32_t>(player.direction()) * civ3::Sprite::size;
			method_at(c, 20, civ3_sprite_copy, player.addr + FlcPlayer::sprite_at, {cached});
		} else {
			method_at(c, 20, civ3_flc_chunk, flc, {sub, player.addr, target});
		}
		sub += rd32(c, sub);
	}
	return 0;
}

// color(chunk), as Steam's (above), but each packet's entries are copied at
// once, and the palette's methods inlined. The frame is aligned to 16 bytes
// below the saved ebp, for the copy's blocks: it copies 16 bytes at a time
// with movdqu when the CPU-info code at start-up has found SSE2, which it
// does on every host, and the rest by dwords and bytes (docs/re/gog.md,
// 3.3). Later code reads the frame's locals, which hold the original's
// values here: the bytes left after the blocks, the index, where the
// packets end, the packets left and `this`. The original keeps the frame
// pointer in ebp, `this` in edi and in esi where the packets start, then
// the palette.
CIV3_THISCALL(flc_color, 1) {
	constexpr uint32_t self = civ3::entries::flc_color;
	const uint32_t chunk = A(0);
	const Flc flc(c, c.ecx);
	const uint32_t entry = c.esp, top = (entry - 4) & ~0xFu, depth = entry - (top - 0x320);
	const uint32_t at_left = top - 0x314, at_index = top - 0x310, at_p = top - 0x30c, at_packets = top - 0x308,
	               at_this = top - 0x304, entries = top - 0x300;
	civ3::leave(c, -4, c.ebp);
	wr32(c, top - 0x31c, c.esi);
	wr32(c, top - 0x320, c.edi);
	wr32(c, at_this, flc.addr);
	if (!flc.palette()) return 0;
	const civ3::Holding frame(c, ebp, entry - 4), this_in(c, edi, flc.addr),
		held_esi(c, esi, chunk + FlcChunk::data);
	if (const uint32_t jgl = flc.palette()->jgl_palette())
		virtual_at(c, depth, jgl, Palette::jgl_get, {entries, 0, Palette::entries}, self + 0x3d);
	uint32_t p = chunk + FlcChunk::data;
	const uint32_t packets = rd16(c, p);
	p += 2;
	if (packets) {
		uint8_t index = 0;
		for (uint32_t left = packets; left; --left) {
			index = static_cast<uint8_t>(index + rd8(c, p));
			const uint32_t count = rd8(c, p + 1) ? rd8(c, p + 1) : 0x100;
			p += 2;
			const uint32_t bytes = count * 3;
			copy_forward(c, entries + index * 3u, p, bytes);
			index = static_cast<uint8_t>(index + count);
			p += bytes;
			wr8(c, at_index, index);
			wr32(c, at_p, p);
			wr32(c, at_left, bytes >= 16 ? bytes & 0xF : bytes);
		}
		wr32(c, at_packets, 0);
	}
	c.esi = flc.palette().get();
	const Palette palette(c, c.esi);
	if (!palette.jgl_palette()) virtual_at(c, depth, palette.addr, Palette::make, {}, self + 0x113);
	virtual_at(c, depth, palette.jgl_palette(), Palette::jgl_set, {entries, 0, Palette::entries}, self + 0x127);
	return 0;
}

// delta_flc(chunk, player, target), as Steam's (above), with abs and the
// copies inlined. The original keeps `this` in esi and the chunk's bytes
// that it reads next in ebx.
CIV3_THISCALL(flc_delta_flc, 3) {
	constexpr uint32_t depth = 0x18;
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	auto width = [&]() -> uint32_t { return flc.header()->width(); };
	uint32_t p = chunk + FlcChunk::data;
	const civ3::Holding this_in(c, esi, flc.addr), next(c, ebx, p);
	uint32_t line = sprite_at(c, depth, target, jgl_sprite::pixels);
	uint16_t lines = rd16(c, p);
	p += 2;
	while (lines--) {
		uint16_t op;
		for (;;) {
			op = rd16(c, p);
			p += 2;
			if ((op & 0xC000) != 0xC000) break;
			const auto skip = static_cast<int16_t>(op);
			line += (static_cast<uint32_t>(skip < 0 ? -skip : skip) & 0xFFFF) * width();
		}
		if (op & 0x8000) {
			wr8(c, line + width() - 1, op);
			op = rd16(c, p);
			p += 2;
		}
		uint32_t dst = line;
		for (uint16_t packets = op; packets--;) {
			dst += rd8(c, p);
			const auto count = static_cast<int8_t>(rd8(c, p + 1));
			p += 2;
			if (count < 0) {
				const uint16_t word = rd16(c, p);
				p += 2;
				// -128 stays -128, and fills nothing.
				for (int32_t k = 0; k < static_cast<int8_t>(-count); ++k, dst += 2) wr16(c, dst, word);
			} else if (count) {
				const auto bytes = static_cast<uint32_t>(count) * 2;
				copy_forward(c, dst, p, bytes);
				dst += bytes;
				p += bytes;
			}
		}
		line += width();
	}
	c.ebx = p;
	sprite_at(c, depth, target, jgl_sprite::written, {1});
	return 0;
}

// black(chunk, player, target), as Steam's (above), with memset inlined; it
// asks for the height first. The original keeps the target in ebx, the jgl
// sprite in esi, the pixels and then where the clearing ends in edi, and
// the height and then the size in ebp.
CIV3_THISCALL(flc_black, 3) {
	const uint32_t target = A(2);
	const civ3::Holding held_target(c, ebx, target);
	const uint32_t pixels = sprite_at(c, 16, target, jgl_sprite::pixels);
	const uint32_t jgl = civ3::Sprite(c, target).jgl_sprite();
	const civ3::Holding held_jgl(c, esi, jgl), held_pixels(c, edi, pixels), held_size(c, ebp, c.ebp);
	c.ebp = virtual_at(c, 16, jgl, jgl_sprite::height);
	c.ebp *= virtual_at(c, 16, jgl, jgl_sprite::width);
	const uint32_t size = c.ebp;
	fill(c, pixels, 0, size);
	c.edi = pixels + size;
	sprite_at(c, 16, target, jgl_sprite::written, {1});
	return 0;
}

// byte_run(chunk, player, target), as Steam's (above), with the copies and
// fills inlined. The original keeps `this` in esi and the chunk's bytes that
// it reads next in ebx.
CIV3_THISCALL(flc_byte_run, 3) {
	constexpr uint32_t self = civ3::entries::flc_byte_run, depth = 0x18;
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	uint32_t p = chunk + FlcChunk::data;
	const civ3::Holding this_in(c, esi, flc.addr), next(c, ebx, p);
	uint32_t dst = sprite_at(c, depth, target, jgl_sprite::pixels);
	for (uint32_t lines = flc.header()->height(); lines; --lines) {
		uint32_t left = flc.header()->width();
		++p;
		while (left) {
			const auto n = static_cast<int8_t>(rd8(c, p++));
			int32_t count;
			if (n < 0) {
				// -128 stays -128: a copy of 0xFFFFFF80 bytes.
				count = static_cast<int8_t>(-n);
				copy_forward(c, dst, p, static_cast<uint32_t>(count));
				p += static_cast<uint32_t>(count);
			} else {
				count = n;
				const uint8_t value = rd8(c, p++);
				// Later code reads where the last repeat's byte ends.
				civ3::leave(c, -8, p);
				fill(c, dst, value, static_cast<uint32_t>(count));
			}
			dst += static_cast<uint32_t>(count);
			left -= static_cast<uint32_t>(count);
		}
	}
	// Later code reads this call's argument and return address.
	c.ebx = p;
	sprite_at(c, depth, target, jgl_sprite::written, {1}, self + 0xd7);
	return 0;
}

// fli_copy(chunk, player, target), as Steam's (above), with memcpy inlined;
// it asks for the height first. The original keeps the registers as black's,
// and in esi where the copy reads.
CIV3_THISCALL(flc_fli_copy, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const civ3::Holding held_target(c, ebx, target);
	const uint32_t pixels = sprite_at(c, 16, target, jgl_sprite::pixels);
	const uint32_t jgl = civ3::Sprite(c, target).jgl_sprite();
	const civ3::Holding held_jgl(c, esi, jgl), held_pixels(c, edi, pixels), held_size(c, ebp, c.ebp);
	c.ebp = virtual_at(c, 16, jgl, jgl_sprite::height);
	c.ebp *= virtual_at(c, 16, jgl, jgl_sprite::width);
	const uint32_t size = c.ebp;
	copy_forward(c, pixels, chunk + FlcChunk::data, size);
	c.esi = chunk + FlcChunk::data + size;
	c.edi = pixels + size;
	sprite_at(c, 16, target, jgl_sprite::written, {1});
	return 0;
}

#endif
