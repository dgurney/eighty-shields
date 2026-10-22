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
// GOG's compiler inlined the files' and palettes' small methods, memcpy and
// memset, and the palette list's `add` into open: the code keeps each
// release's calls.

#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/override.h"

#include <cstdlib>
#include <cstring>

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
using civ3::call_method;
using civ3::call_virtual;
using civ3::Palette;
namespace jgl_sprite = civ3::jgl_sprite;

// A method of the jgl sprite of the sprite that a handler decodes into.
uint32_t jgl(rc::Cpu& c, uint32_t sprite, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return call_virtual(c, civ3::Sprite(c, sprite).jgl_sprite(), slot, args);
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

namespace {

// A word sign-extended, as movsx does.
uint32_t sx16(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); }

// A palette deleted with its scalar deleting destructor.
void delete_palette(rc::Cpu& c, uint32_t palette) { call_method(c, civ3_palette_delete, palette, {1}); }

} // namespace

// The constructor: the player's, then the FLC's fields cleared.
CIV3_THISCALL(flc_construct, 0) {
	const Flc flc(c, c.ecx);
	call_method(c, civ3_flc_player_construct, flc.addr);
	clear(flc);
	return flc.addr;
}

// close(): the file, its data and tables, and the objects the FLC owns
// deleted, and its fields cleared; the palette it loads is only forgotten.
CIV3_THISCALL(flc_close, 0) {
	const Flc flc(c, c.ecx);
	flc.palette() = nullptr;
	if (const uint32_t file = flc.file().get()) {
		call_virtual(c, file, 0, {1});
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if (const uint32_t o = flc.owned_6c()) {
		call_virtual(c, o, 0xc, {1});
		flc.owned_6c() = 0;
	}
	if (const uint32_t o = flc.owned_70()) {
		call_virtual(c, o, 0xc, {1});
		flc.owned_70() = 0;
	}
	if (const uint32_t p = flc.owned_64().get()) {
		delete_palette(c, p);
		flc.owned_64() = nullptr;
	}
	if (const uint32_t p = flc.owned_68().get()) {
		delete_palette(c, p);
		flc.owned_68() = nullptr;
	}
	if (const uint32_t o = flc.owned_5c()) {
		call_virtual(c, o, 0, {1});
		flc.owned_5c() = 0;
	}
	if (const uint32_t o = flc.owned_60()) {
		call_virtual(c, o, 0, {1});
		flc.owned_60() = 0;
	}
	if (const uint32_t p = flc.own_palette().get()) {
		delete_palette(c, p);
		flc.own_palette() = nullptr;
	}
	// The data, unless it is the file's view, and the tables.
	if (const uint32_t data = flc.data().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, data);
		flc.data() = nullptr;
	}
	if (const uint32_t table = flc.directions().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, table);
		flc.directions() = nullptr;
	}
	if (const uint32_t table = flc.frames().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, table);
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
	const uint32_t flags = A(0);
	const Flc flc(c, c.ecx);
	if (!flc.file()) return Flc::not_loaded;
	flc.file_size() = call_method(c, civ3_mapped_file_size, flc.file().get());
	flc.header().set(call_method(c, civ3_mapped_file_view, flc.file().get()));
	const FlcHeader header = *flc.header();
	if (header.magic() != FlcHeader::flc_magic) return Flc::not_flc;
	if (header.depth() != 8) return Flc::not_8_bits;

	const bool civ3_file = header.creator() == FlcHeader::civ3_creator;
	if (civ3_file && !(flags & Flc::copy)) {
		flc.data().set(call_method(c, civ3_mapped_file_view, flc.file().get()));
	} else {
		// A copy of the file's bytes, after which the file is deleted.
		flc.data().set(civ3::direct<civ3::crt::operator_new>(c, flc.file_size()).addr);
		if (!flc.data()) {
			call_method(c, civ3_flc_close, flc.addr);
			return Flc::out_of_memory;
		}
		const uint32_t size = flc.file_size();
		const uint32_t view = call_method(c, civ3_mapped_file_view, flc.file().get());
		std::memcpy(civ3::ptr(c, flc.data().get()), civ3::ptr(c, view), size);
		if (const uint32_t file = flc.file().get()) call_virtual(c, file, 0, {1});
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
	const uint32_t directions = A(0) & 0xFFFF, frames = A(1) & 0xFFFF;
	const Flc flc(c, c.ecx);
	if (!flc.data()) return Flc::not_loaded;
	if (const uint32_t old = flc.directions().get()) civ3::direct<civ3::crt::operator_delete>(c, old);
	flc.directions().set(civ3::direct<civ3::crt::operator_new>(c, directions * 4).addr);
	flc.frames().set(civ3::direct<civ3::crt::operator_new>(c, directions * frames * 4).addr);
	std::memset(civ3::ptr(c, flc.frames().get()), 0, directions * frames);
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
	const uint32_t path = A(0), flags = A(1), mode = A(3);
	const Flc flc(c, c.ecx);
	auto fail = [&](uint32_t r) {
		call_method(c, civ3_flc_close, flc.addr);
		return r;
	};

	if (path) {
		call_method(c, civ3_flc_close, flc.addr);
		if (const uint32_t file = flc.file().get()) {
			call_virtual(c, file, 0, {1});
			flc.file() = nullptr;
		}
		const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, civ3::MappedFile::size).addr;
		flc.file().set(block ? call_method(c, civ3_mapped_file_construct, block) : 0);
		if (!call_method(c, civ3_mapped_file_open, flc.file().get(), {path, civ3::MappedFile::sequential}))
			return fail(Flc::not_found);

		uint32_t palette = A(2);
		if (mode & Flc::own_palette_mode) {
			if (palette) return fail(Flc::has_palette);
			if (!flc.own_palette()) {
				const uint32_t made = civ3::direct<civ3::crt::operator_new>(c, Palette::size).addr;
				flc.own_palette().set(made ? call_method(c, civ3_palette_construct, made) : 0);
				if (!flc.own_palette()) return fail(Flc::out_of_memory);
			}
			palette = flc.own_palette().get();
			call_virtual(c, palette, Palette::make);
		} else if (mode & Flc::from_list) {
			if (const uint32_t own = flc.own_palette().get()) {
				delete_palette(c, own);
				flc.own_palette() = nullptr;
			}
			palette = call_method(c, civ3_palette_list_add, civ3::globals::palette_list, {0});
			call_virtual(c, palette, Palette::make);
			wr32(c, civ3::globals::flc_list_palette, palette);
		}
		flc.palette().set(palette);
		if (const uint32_t r = call_method(c, civ3_flc_load, flc.addr, {flags})) return fail(r);
	}
	if (!flc.data()) return fail(Flc::not_loaded);
	const FlcHeader header = *flc.header();
	if (const uint32_t r = call_method(c, civ3_flc_index, flc.addr,
	                                   {header.directions(), header.frames_per_direction()}))
		return fail(r);
	call_method(c, civ3_flc_player_attach, flc.addr, {flc.addr, flags & Flc::cache});
	return Flc::ok;
}

// next_frame(player, target): the player's next frame decoded, into
// `target`'s sprite or the player's own; after the ring frame, the cycle
// starts again at the direction's second frame. Returns the player's sprite.
CIV3_THISCALL(flc_next_frame, 2) {
	const FlcPlayer player(c, A(0));
	const uint32_t target = A(1);
	const Flc flc(c, c.ecx);
	++player.frame();
	call_method(c, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target});
	const bool ring = static_cast<uint32_t>(player.frame()) == flc.header()->frames_per_direction();
	if (ring) player.chunk().set(flc.directions()[static_cast<uint32_t>(player.direction())].get());
	player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	if (ring) player.frame() = 0;
	return player.addr + FlcPlayer::sprite_at;
}

// decode_frame(direction, frame, player, target): the player at `frame` of
// `direction`, the frames from its last decoded, or from the direction's
// first if the direction changed, decoded into the player's sprite (the
// first of them into `target`'s, if given). With a direction mask, a
// direction outside it gives 0 and the others count the mask's directions
// below them; without one, the direction wraps around. The frame wraps
// around too; frame -1 is frame 0 of the direction as it is given, neither
// masked nor wrapped. Returns the player's sprite, or 0 without a header.
CIV3_THISCALL(flc_decode_frame, 4) {
	auto direction = static_cast<int32_t>(A(0));
	auto wanted = static_cast<int32_t>(A(1));
	const FlcPlayer player(c, A(2));
	const uint32_t target = A(3);
	const Flc flc(c, c.ecx);
	if (!flc.header()) return 0;
	const FlcHeader header = *flc.header();
	if (!direction_of(c, header, direction, wanted)) return 0;
	if (!header.frames_per_direction()) civ3::divide_error(c, "flc_decode_frame");
	wanted %= static_cast<int32_t>(header.frames_per_direction());
	if (player.direction() != direction) {
		player.direction() = direction;
		player.frame() = 0;
		player.chunk().set(flc.directions()[static_cast<uint32_t>(direction)].get());
		call_method(c, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target});
		player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	}
	while (player.frame() != wanted) call_method(c, civ3_flc_next_frame, flc.addr, {player.addr, 0});
	return player.addr + FlcPlayer::sprite_at;
}

// chunk(chunk, player, target): one chunk decoded into `target`'s sprite, or
// the player's own; a frame's chunks one after the other. While the player
// has a cache and is at the first frame of its direction, each of the
// frame's chunks copies the cached sprite instead, unless there is a target.
// Returns the handler's result, or 0.
CIV3_THISCALL(flc_chunk, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const FlcPlayer player(c, A(1));
	const uint32_t flc = c.ecx;
	const uint32_t type = FlcChunk(c, chunk).type();

	const uint32_t sprite = target ? target : player.addr + FlcPlayer::sprite_at;
	auto handle = [&](rc::HostFn handler) { return call_method(c, handler, flc, {chunk, player.addr, sprite}); };
	switch (type) {
	case FlcChunk::color_256:
	case FlcChunk::color_64:
		return call_method(c, civ3_flc_color, flc, {chunk});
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
	uint32_t sub = chunk + FlcChunk::frame_header;
	int32_t i = 0;
	for (; i < static_cast<int32_t>(FlcChunk(c, chunk).count()); ++i) {
		if (player.cache() && player.frame() == 0 && !target) {
			const uint32_t cached = player.cache() + static_cast<uint32_t>(player.direction()) * civ3::Sprite::size;
			call_method(c, civ3_sprite_copy, player.addr + FlcPlayer::sprite_at, {cached});
		} else {
			call_method(c, civ3_flc_chunk, flc, {sub, player.addr, target});
		}
		sub += rd32(c, sub);
	}
	return 0;
}

// color(chunk): a palette chunk loaded into the FLC's palette, if it has
// one: its entries read, then each packet's skip and count (0 for 256) of
// entries replaced, then all of them written back. A COLOR_64 chunk's
// entries are loaded as they are, without scaling them to 8 bits.
CIV3_THISCALL(flc_color, 1) {
	const uint32_t chunk = A(0);
	const Flc flc(c, c.ecx);
	if (!flc.palette()) return 0;
	// The entries, three bytes each, are a local that the palette's methods
	// read and write, and the calls are below it.
	constexpr uint32_t depth = 0x308;
	const uint32_t entries = c.esp - depth;
	civ3::method_at(c, depth, civ3_palette_get, flc.palette().get(), {entries, 0, Palette::entries});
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
	civ3::method_at(c, depth, civ3_palette_set, flc.palette().get(), {entries, 0, Palette::entries});
	return 0;
}

// delta_flc(chunk, player, target): FLC's word-oriented delta: for each of
// the chunk's lines, words whose top bits are 11 skip lines (their absolute
// value), one whose top bits are 10 is the line's last byte, and then the
// line's packets: a byte of pixels to skip, then a signed count of words to
// copy, or to fill with one word if negative. The lines are the header's
// width apart, whatever the sprite's pitch.
CIV3_THISCALL(flc_delta_flc, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	// The header is read again each time, as a corrupt chunk can write over it.
	auto width = [&]() -> uint32_t { return flc.header()->width(); };
	uint32_t p = chunk + FlcChunk::data;
	uint32_t line = jgl(c, target, jgl_sprite::pixels);
	uint16_t lines = rd16(c, p);
	p += 2;
	while (lines--) {
		uint16_t op;
		for (;;) {
			op = rd16(c, p);
			p += 2;
			if ((op & 0xC000) != 0xC000) break;
			line += (std::abs(static_cast<int32_t>(sx16(op))) & 0xFFFF) * width();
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
				std::memcpy(civ3::ptr(c, dst), civ3::ptr(c, p), bytes);
				dst += bytes;
				p += bytes;
			}
		}
		line += width();
	}
	jgl(c, target, jgl_sprite::written, {1});
	return 0;
}

// black(chunk, player, target): the sprite's width times height of pixels
// cleared.
CIV3_THISCALL(flc_black, 3) {
	const uint32_t target = A(2);
	const uint32_t pixels = jgl(c, target, jgl_sprite::pixels);
	const uint32_t width = jgl(c, target, jgl_sprite::width);
	const uint32_t size = width * jgl(c, target, jgl_sprite::height);
	std::memset(civ3::ptr(c, pixels), 0, size);
	jgl(c, target, jgl_sprite::written, {1});
	return 0;
}

// byte_run(chunk, player, target): the header's height of lines, each a
// byte of packet count, which is skipped, then signed counts until the
// header's width of pixels is written: a negative count of bytes to copy, a
// positive one of a byte to repeat. The lines follow each other without the
// sprite's pitch.
CIV3_THISCALL(flc_byte_run, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	uint32_t p = chunk + FlcChunk::data;
	uint32_t dst = jgl(c, target, jgl_sprite::pixels);
	for (uint32_t lines = flc.header()->height(); lines; --lines) {
		uint32_t left = flc.header()->width();
		++p;
		while (left) {
			const auto n = static_cast<int8_t>(rd8(c, p++));
			int32_t count;
			if (n < 0) {
				// -128 stays -128: a copy of 0xFFFFFF80 bytes.
				count = static_cast<int8_t>(-n);
				std::memcpy(civ3::ptr(c, dst), civ3::ptr(c, p), static_cast<uint32_t>(count));
				p += static_cast<uint32_t>(count);
			} else {
				count = n;
				const auto value = static_cast<int8_t>(rd8(c, p++));
				std::memset(civ3::ptr(c, dst), int32_t{value}, static_cast<uint32_t>(count));
			}
			dst += static_cast<uint32_t>(count);
			left -= static_cast<uint32_t>(count);
		}
	}
	jgl(c, target, jgl_sprite::written, {1});
	return 0;
}

// fli_copy(chunk, player, target): the chunk's bytes copied over the
// sprite's width times height of pixels.
CIV3_THISCALL(flc_fli_copy, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const uint32_t pixels = jgl(c, target, jgl_sprite::pixels);
	const uint32_t width = jgl(c, target, jgl_sprite::width);
	const uint32_t size = width * jgl(c, target, jgl_sprite::height);
	std::memcpy(civ3::ptr(c, pixels), civ3::ptr(c, chunk + FlcChunk::data), size);
	jgl(c, target, jgl_sprite::written, {1});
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

// A register with its low word replaced, as `mov dx, ...` leaves it.
uint32_t low16(uint32_t r, uint32_t v) { return (r & ~0xFFFFu) | (v & 0xFFFF); }

// `rep stosd` then `rep stosb`: n bytes of `byte`.
void fill(rc::Cpu& c, uint32_t dst, uint8_t byte, uint32_t n) {
	for (uint32_t k = n >> 2; k; --k, dst += 4) wr32(c, dst, byte * 0x01010101u);
	for (uint32_t k = n & 3; k; --k) wr8(c, dst++, byte);
}

// The palette's destructor and operator delete, its deleting destructor
// inlined.
void delete_palette(rc::Cpu& c, uint32_t palette) {
	call_method(c, civ3_palette_destruct, palette);
	civ3::direct<civ3::crt::operator_delete>(c, palette);
}

// GOG's inlined add of the palette list (Steam's palette_list_add, which
// the list's template makes): a node and an item, made in the list's arena or else its virtual base's, the node
// appended to the list (or its head), and the item filled by the list's slot
// 0, which leaves the palette in `made`. A node or item that cannot be made
// ends it there.
void add_list_palette(rc::Cpu& c) {
	const PaletteList list(c, civ3::globals::palette_list);
	auto node = [&](uint32_t a) { return PaletteListNode(c, a); };
	auto arena = [&] { return list.arena() ? list.arena() : list.base_arena(); };
	// A node or an item, its constructor called with 1.
	auto make = [&](uint32_t size, rc::HostFn constructor) -> uint32_t {
		const uint32_t block = civ3::call(c, civ3_arena_new, {size, arena()});
		return block ? call_method(c, constructor, block, {1}) : 0;
	};
	auto fill_item = [&](uint32_t item) { call_virtual(c, list.addr, 0, {item}); };
	auto counted = [&] {
		list.last() = list.count();
		list.count() = list.count() + 1;
	};

	list.made() = nullptr;
	if (!list.count()) {
		uint32_t head;
		if (list.arena()) {
			// The node's constructor inlined, but for its call with 1.
			head = civ3::call(c, civ3_arena_new, {PaletteListNode::size, list.arena()});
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

// The constructor, as Steam's (above).
CIV3_THISCALL(flc_construct, 0) {
	const Flc flc(c, c.ecx);
	call_method(c, civ3_flc_player_construct, flc.addr);
	clear(flc);
	return flc.addr;
}

// close(), as Steam's (above), with the palettes' deleting destructor
// inlined. It returns what the frames table's delete returns, or 0.
CIV3_THISCALL(flc_close, 0) {
	const Flc flc(c, c.ecx);
	flc.palette() = nullptr;
	if (const uint32_t file = flc.file().get()) {
		call_virtual(c, file, 0, {1});
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if (const uint32_t o = flc.owned_6c()) {
		call_virtual(c, o, 0xc, {1});
		flc.owned_6c() = 0;
	}
	if (const uint32_t o = flc.owned_70()) {
		call_virtual(c, o, 0xc, {1});
		flc.owned_70() = 0;
	}
	if (const uint32_t p = flc.owned_64().get()) {
		delete_palette(c, p);
		flc.owned_64() = nullptr;
	}
	if (const uint32_t p = flc.owned_68().get()) {
		delete_palette(c, p);
		flc.owned_68() = nullptr;
	}
	if (const uint32_t o = flc.owned_5c()) {
		call_virtual(c, o, 0, {1});
		flc.owned_5c() = 0;
	}
	if (const uint32_t o = flc.owned_60()) {
		call_virtual(c, o, 0, {1});
		flc.owned_60() = 0;
	}
	if (const uint32_t p = flc.own_palette().get()) {
		delete_palette(c, p);
		flc.own_palette() = nullptr;
	}
	if (const uint32_t data = flc.data().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, data);
		flc.data() = nullptr;
	}
	if (const uint32_t table = flc.directions().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, table);
		flc.directions() = nullptr;
	}
	uint32_t r = 0;
	if (const uint32_t table = flc.frames().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, table);
		r = c.eax;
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
// leave.
CIV3_THISCALL(flc_load, 1) {
	const uint32_t flags = A(0);
	const Flc flc(c, c.ecx);
	auto leaving = [&](uint32_t ecx, uint32_t edx, uint32_t r) {
		c.ecx = ecx;
		c.edx = edx;
		return r;
	};
	if (!flc.file()) return Flc::not_loaded;
	flc.file_size() =
		civ3::call_import(c, civ3::imports::GetFileSize, {civ3::MappedFile(c, flc.file().get()).handle(), 0});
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
	flc.data().set(civ3::direct<civ3::crt::operator_new>(c, flc.file_size()).addr);
	if (!flc.data()) {
		call_method(c, civ3_flc_close, flc.addr);
		return Flc::out_of_memory;
	}
	const uint32_t size = flc.file_size(), file = flc.file().get();
	civ3::copy_forward(c, flc.data().get(), civ3::MappedFile(c, file).view().get(), size);
	// The file was there on entry, so the original's null check before its
	// deleting destructor always passes. The call goes through the vtable in
	// edx, which the destructor can leave there for open.
	c.edx = rd32(c, file);
	call_virtual(c, file, 0, {1});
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
// cleared inline.
CIV3_THISCALL(flc_index, 2) {
	const uint32_t directions = A(0) & 0xFFFF, frames = A(1) & 0xFFFF;
	const Flc flc(c, c.ecx);
	if (!flc.data()) return Flc::not_loaded;
	if (const uint32_t old = flc.directions().get()) civ3::direct<civ3::crt::operator_delete>(c, old);
	flc.directions().set(civ3::direct<civ3::crt::operator_new>(c, directions * 4).addr);
	flc.frames().set(civ3::direct<civ3::crt::operator_new>(c, directions * frames * 4).addr);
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
// list's add inlined.
CIV3_THISCALL(flc_open, 4) {
	const uint32_t path = A(0), flags = A(1), mode = A(3) & 0xFF;
	const Flc flc(c, c.ecx);
	auto fail = [&](uint32_t r) {
		call_method(c, civ3_flc_close, flc.addr);
		return r;
	};

	if (path) {
		call_method(c, civ3_flc_close, flc.addr);
		if (const uint32_t file = flc.file().get()) {
			call_virtual(c, file, 0, {1});
			flc.file() = nullptr;
		}
		const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, civ3::MappedFile::size).addr;
		const uint32_t file = block ? call_method(c, civ3_mapped_file_construct, block) : 0;
		flc.file().set(file);
		if (!call_method(c, civ3_mapped_file_open, file, {path, civ3::MappedFile::sequential}))
			return fail(Flc::not_found);

		uint32_t palette = A(2);
		if (mode & Flc::own_palette_mode) {
			if (palette) return fail(Flc::has_palette);
			if (!flc.own_palette()) {
				const uint32_t made = civ3::direct<civ3::crt::operator_new>(c, Palette::size).addr;
				flc.own_palette().set(made ? call_method(c, civ3_palette_construct, made) : 0);
				if (!flc.own_palette()) return fail(Flc::out_of_memory);
			}
			palette = flc.own_palette().get();
			call_virtual(c, palette, Palette::make);
		} else if (mode & Flc::from_list) {
			if (const uint32_t own = flc.own_palette().get()) {
				delete_palette(c, own);
				flc.own_palette() = nullptr;
			}
			add_list_palette(c);
			palette = PaletteList(c, civ3::globals::palette_list).made().get();
			call_virtual(c, palette, Palette::make);
			wr32(c, civ3::globals::flc_list_palette, palette);
		}
		flc.palette().set(palette);
		if (const uint32_t r = call_method(c, civ3_flc_load, flc.addr, {flags})) return fail(r);
	}
	if (!flc.data()) return fail(Flc::not_loaded);
	const FlcHeader header = *flc.header();
	if (const uint32_t r = call_method(c, civ3_flc_index, flc.addr,
	                                   {header.directions(), header.frames_per_direction()}))
		return fail(r);
	call_method(c, civ3_flc_player_attach, flc.addr, {flc.addr, flags & Flc::cache});
	return Flc::ok;
}

// next_frame(player, target), as Steam's (above).
CIV3_THISCALL(flc_next_frame, 2) {
	const FlcPlayer player(c, A(0));
	const uint32_t target = A(1);
	const Flc flc(c, c.ecx);
	++player.frame();
	call_method(c, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target});
	if (static_cast<uint32_t>(player.frame()) == flc.header()->frames_per_direction()) {
		player.chunk().set(flc.directions()[static_cast<uint32_t>(player.direction())].get());
		player.frame() = 0;
	}
	player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	return player.addr + FlcPlayer::sprite_at;
}

// decode_frame(direction, frame, player, target), as Steam's (above), but
// the argument slots are left alone.
CIV3_THISCALL(flc_decode_frame, 4) {
	auto direction = static_cast<int32_t>(A(0));
	auto frame = static_cast<int32_t>(A(1));
	const FlcPlayer player(c, A(2));
	const uint32_t target = A(3);
	const Flc flc(c, c.ecx);
	if (!flc.header()) return 0;
	const FlcHeader header = *flc.header();
	if (!direction_of(c, header, direction, frame)) return 0;
	if (!header.frames_per_direction()) civ3::divide_error(c, "flc_decode_frame");
	const int32_t wanted = frame % static_cast<int32_t>(header.frames_per_direction());
	if (player.direction() != direction) {
		player.direction() = direction;
		player.frame() = 0;
		player.chunk().set(flc.directions()[static_cast<uint32_t>(direction)].get());
		call_method(c, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target});
		player.chunk().set(player.chunk().get() + rd32(c, player.chunk().get()));
	}
	while (player.frame() != wanted) call_method(c, civ3_flc_next_frame, flc.addr, {player.addr, 0});
	return player.addr + FlcPlayer::sprite_at;
}

// chunk(chunk, player, target), as Steam's (above).
CIV3_THISCALL(flc_chunk, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const FlcPlayer player(c, A(1));
	const uint32_t flc = c.ecx;
	const uint32_t sprite = target ? target : player.addr + FlcPlayer::sprite_at;
	auto handle = [&](rc::HostFn handler) { return call_method(c, handler, flc, {chunk, player.addr, sprite}); };
	switch (FlcChunk(c, chunk).type()) {
	case FlcChunk::color_256:
	case FlcChunk::color_64:
		return call_method(c, civ3_flc_color, flc, {chunk});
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
	uint32_t sub = chunk + FlcChunk::frame_header;
	for (int32_t i = 0; i < static_cast<int32_t>(FlcChunk(c, chunk).count()); ++i) {
		if (player.cache() && player.frame() == 0 && !target) {
			const uint32_t cached = player.cache() + static_cast<uint32_t>(player.direction()) * civ3::Sprite::size;
			call_method(c, civ3_sprite_copy, player.addr + FlcPlayer::sprite_at, {cached});
		} else {
			call_method(c, civ3_flc_chunk, flc, {sub, player.addr, target});
		}
		sub += rd32(c, sub);
	}
	return 0;
}

// color(chunk), as Steam's (above), but each packet's entries are copied at
// once, and the palette's methods inlined. The original copies 16 bytes at
// a time with movdqu when the CPU-info library at start-up has found SSE2,
// and the rest by dwords and bytes (docs/re/gog.md, 3.3). The library is
// dropped (civ3/libs/cpu_info.cpp), so its flag stays 0, and this is the
// copy by dwords and bytes.
CIV3_THISCALL(flc_color, 1) {
	const uint32_t chunk = A(0);
	const Flc flc(c, c.ecx);
	if (!flc.palette()) return 0;
	// The entries, which the jgl palette's methods read and write, are in the
	// frame, and the calls below them.
	constexpr uint32_t depth = 0x300;
	const uint32_t entries = c.esp - depth;
	if (const uint32_t jgl_palette = flc.palette()->jgl_palette())
		civ3::virtual_at(c, depth, jgl_palette, Palette::jgl_get, {entries, 0, Palette::entries});
	uint32_t p = chunk + FlcChunk::data;
	const uint32_t packets = rd16(c, p);
	p += 2;
	uint8_t index = 0;
	for (uint32_t left = packets; left; --left) {
		index = static_cast<uint8_t>(index + rd8(c, p));
		const uint32_t count = rd8(c, p + 1) ? rd8(c, p + 1) : 0x100;
		p += 2;
		const uint32_t bytes = count * 3;
		civ3::copy_forward(c, entries + index * 3u, p, bytes);
		index = static_cast<uint8_t>(index + count);
		p += bytes;
	}
	const Palette palette = *flc.palette();
	if (!palette.jgl_palette()) civ3::virtual_at(c, depth, palette.addr, Palette::make);
	civ3::virtual_at(c, depth, palette.jgl_palette(), Palette::jgl_set, {entries, 0, Palette::entries});
	return 0;
}

// delta_flc(chunk, player, target), as Steam's (above), with abs and the
// copies inlined.
CIV3_THISCALL(flc_delta_flc, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	auto width = [&]() -> uint32_t { return flc.header()->width(); };
	uint32_t p = chunk + FlcChunk::data;
	uint32_t line = jgl(c, target, jgl_sprite::pixels);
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
				civ3::copy_forward(c, dst, p, bytes);
				dst += bytes;
				p += bytes;
			}
		}
		line += width();
	}
	jgl(c, target, jgl_sprite::written, {1});
	return 0;
}

// black(chunk, player, target), as Steam's (above), with memset inlined; it
// asks for the height first.
CIV3_THISCALL(flc_black, 3) {
	const uint32_t target = A(2);
	const uint32_t pixels = jgl(c, target, jgl_sprite::pixels);
	const uint32_t sprite = civ3::Sprite(c, target).jgl_sprite();
	const uint32_t height = call_virtual(c, sprite, jgl_sprite::height);
	fill(c, pixels, 0, height * call_virtual(c, sprite, jgl_sprite::width));
	jgl(c, target, jgl_sprite::written, {1});
	return 0;
}

// byte_run(chunk, player, target), as Steam's (above), with the copies and
// fills inlined.
CIV3_THISCALL(flc_byte_run, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const Flc flc(c, c.ecx);
	uint32_t p = chunk + FlcChunk::data;
	uint32_t dst = jgl(c, target, jgl_sprite::pixels);
	for (uint32_t lines = flc.header()->height(); lines; --lines) {
		uint32_t left = flc.header()->width();
		++p;
		while (left) {
			const auto n = static_cast<int8_t>(rd8(c, p++));
			int32_t count;
			if (n < 0) {
				// -128 stays -128: a copy of 0xFFFFFF80 bytes.
				count = static_cast<int8_t>(-n);
				civ3::copy_forward(c, dst, p, static_cast<uint32_t>(count));
				p += static_cast<uint32_t>(count);
			} else {
				count = n;
				const uint8_t value = rd8(c, p++);
				fill(c, dst, value, static_cast<uint32_t>(count));
			}
			dst += static_cast<uint32_t>(count);
			left -= static_cast<uint32_t>(count);
		}
	}
	jgl(c, target, jgl_sprite::written, {1});
	return 0;
}

// fli_copy(chunk, player, target), as Steam's (above), with memcpy inlined;
// it asks for the height first.
CIV3_THISCALL(flc_fli_copy, 3) {
	const uint32_t chunk = A(0), target = A(2);
	const uint32_t pixels = jgl(c, target, jgl_sprite::pixels);
	const uint32_t sprite = civ3::Sprite(c, target).jgl_sprite();
	const uint32_t height = call_virtual(c, sprite, jgl_sprite::height);
	civ3::copy_forward(c, pixels, chunk + FlcChunk::data, height * call_virtual(c, sprite, jgl_sprite::width));
	jgl(c, target, jgl_sprite::written, {1});
	return 0;
}

#endif
