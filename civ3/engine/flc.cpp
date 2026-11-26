// The engine's FLC decoder: open reads the file into memory and makes the
// tables of its frames, and decode_frame plays a direction's frames into the
// player's sprite up to the one asked for, through the chunk handlers, which
// write the pixels into jgl's sprite.
//
// The decoder keeps the original's quirks: COLOR_64 palettes are not scaled
// from 6 to 8 bits, DELTA_FLI chunks are ignored, the pixels are written
// without the sprite's pitch, and the frame of a
// direction's cycle after its last is the ring frame, which leads back to its
// first.
//
// The compiler inlined the files' and palettes' small methods, memcpy and
// memset, and the palette list's `add` into open.

#include "civ3/guest/bytes.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/engine_media.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/palette_list.h"
#include "civ3/engine/files.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Flc;
using civ3::FlcChunk;
using civ3::FlcHeader;
using civ3::FlcPlayer;
using civ3::Palette;

// What the constructor sets after the player's constructor: the FLC's
// vtable, and its fields cleared.
void clear(const Flc& flc) {
	flc.player().vtable() = CIV3_VTABLE(flc_vtable);
	flc.load_flags() = 0;
	flc.file() = nullptr;
	flc.owned_6c() = nullptr;
	flc.owned_70() = nullptr;
	flc.owned_5c() = nullptr;
	flc.owned_60() = nullptr;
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


// delta_fli(chunk, player, target): FLI's byte-oriented delta, which the
// decoder ignores. The linker folded it with other classes' methods that
// return 0 and take three arguments, so it is in their vtables too.
uint32_t civ3::engine::flc_delta_fli(rc::Cpu& c, civ3::Flc, FlcChunk, civ3::FlcPlayer, civ3::Sprite) {
	static_cast<void>(c);
	return 0;
}
CIV3_ADAPTER(flc_delta_fli, civ3::engine::flc_delta_fli);



namespace {

using civ3::PaletteList;
using civ3::PaletteListNode;

// A register with its low word replaced, as `mov dx, ...` leaves it.
civ3::Word low16(FlcHeader r, uint32_t v) { return civ3::pointer_bits(r, ~0xFFFFu) | (v & 0xFFFF); }

// `rep stosd` then `rep stosb`: n bytes of `byte`.
void fill(rc::Cpu& c, civ3::gaddr<void> to, uint8_t byte, uint32_t n) {
	civ3::gaddr<uint8_t> dst = to.as<uint8_t>();
	for (uint32_t k = n >> 2; k; --k, dst += 4) civ3::Bytes(c, dst).at<uint32_t>(0).set(static_cast<uint32_t>(byte * 0x01010101u));
	for (uint32_t k = n & 3; k; --k, dst += 1) civ3::Bytes(c, dst).at<uint8_t>(0).set(static_cast<uint8_t>(byte));
}

// The packet loops of byte_run and delta_flc are the largest part of a war
// turn's drawing (#385), and their packets are short, so each one's copy or
// fill is done at once, not a dword or a byte at a time, where that writes
// the same bytes: where neither range wraps past the end of the guest's
// memory, and for a copy, with the direction flag clear, where the
// destination does not start inside the source after its start, which a
// forward copy would read back. Everything else keeps the original's way.
// The direction flag stays fixed through the packet loops.
bool below_end(const civ3::Bytes& a, uint32_t n) { return a.fits(n); }

// Packets of 32 bytes or fewer are copied and filled without a call: as up
// to four accesses of up to eight bytes that may overlap, a copy's loads all
// before its stores, so that it writes what memmove does. The stack audit's
// build copies them with guest_copy all the same, which the heap audit sees
// as a copy, whose record of the bytes goes with them.
constexpr uint32_t short_packet = 32;

void short_copy(civ3::Bytes dst, civ3::Bytes src, uint32_t n) {
	constexpr uint32_t q = sizeof(uint64_t), d = sizeof(uint32_t);
	if (n >= 2 * q) {
		const uint32_t tail = n - 2 * q;
		const uint64_t a = src.at<uint64_t>(0).get(), b = src.at<uint64_t>(q).get();
		const uint64_t y = src.at<uint64_t>(tail).get(), z = src.at<uint64_t>(tail + q).get();
		dst.at<uint64_t>(0).set(a);
		dst.at<uint64_t>(q).set(b);
		dst.at<uint64_t>(tail).set(y);
		dst.at<uint64_t>(tail + q).set(z);
	} else if (n >= q) {
		const uint32_t tail = n - q;
		const uint64_t a = src.at<uint64_t>(0).get(), z = src.at<uint64_t>(tail).get();
		dst.at<uint64_t>(0).set(a);
		dst.at<uint64_t>(tail).set(z);
	} else if (n >= d) {
		const uint32_t tail = n - d;
		const uint32_t a = src.at<uint32_t>(0).get(), z = src.at<uint32_t>(tail).get();
		dst.at<uint32_t>(0).set(a);
		dst.at<uint32_t>(tail).set(z);
	} else if (n) {
		const uint32_t mid = n >> 1, last = n - 1;
		const uint8_t a = src.at<uint8_t>(0).get(), b = src.at<uint8_t>(mid).get(), z = src.at<uint8_t>(last).get();
		dst.at<uint8_t>(0).set(a);
		dst.at<uint8_t>(mid).set(b);
		dst.at<uint8_t>(last).set(z);
	}
}

void short_fill(civ3::Bytes dst, uint8_t byte, uint32_t n) {
	constexpr uint32_t q = sizeof(uint64_t), d = sizeof(uint32_t);
	const uint64_t v = byte * 0x0101010101010101ull;
	if (n >= 2 * q) {
		const uint32_t tail = n - 2 * q;
		dst.at<uint64_t>(0).set(v);
		dst.at<uint64_t>(q).set(v);
		dst.at<uint64_t>(tail).set(v);
		dst.at<uint64_t>(tail + q).set(v);
	} else if (n >= q) {
		const uint32_t tail = n - q;
		dst.at<uint64_t>(0).set(v);
		dst.at<uint64_t>(tail).set(v);
	} else if (n >= d) {
		const uint32_t tail = n - d;
		dst.at<uint32_t>(0).set(static_cast<uint32_t>(v));
		dst.at<uint32_t>(tail).set(static_cast<uint32_t>(v));
	} else if (n) {
		const uint32_t mid = n >> 1, last = n - 1;
		dst.at<uint8_t>(0).set(byte);
		dst.at<uint8_t>(mid).set(byte);
		dst.at<uint8_t>(last).set(byte);
	}
}

void copy_packet(rc::Cpu& c, bool forward, civ3::gaddr<uint8_t> to, civ3::gaddr<const uint8_t> from, uint32_t n) {
	const civ3::Bytes dst(c, to), src(c, from);
	if (forward && below_end(src, n) && below_end(dst, n) && (dst <= src || dst - src >= n)) {
#ifndef RC_STACK_AUDIT
		if (n <= short_packet) return short_copy(dst, src, n);
#endif
		dst.copy(src, n);
	} else {
		dst.copy_forward(c, src, n);
	}
}

void fill_packet(rc::Cpu& c, civ3::gaddr<uint8_t> to, uint8_t byte, uint32_t n) {
	const civ3::Bytes dst(c, to);
	if (n && below_end(dst, n)) {
		if (n <= short_packet) short_fill(dst, byte, n);
		else dst.fill(byte, n);
	} else {
		fill(c, to, byte, n);
	}
}

// The palette's destructor and operator delete, its deleting destructor
// inlined.
void delete_palette(rc::Cpu& c, civ3::Palette palette) {
	civ3::direct<civ3::engine::palette_destruct>(c, palette);
	civ3::direct<civ3::crt::operator_delete>(c, palette.ptr());
}

// The palette list's add, which the list's template makes and open inlines:
// a node and an item, made in the list's arena or else its virtual base's,
// the node appended to the list (or its head), and the item filled by the
// list's slot 0, which leaves the palette in `made`. A node or item that
// cannot be made ends it there.
void add_list_palette(rc::Cpu& c) {
	const PaletteList list = civ3::the_palette_list(c);
	auto arena = [&] { return list.arena() ? *list.arena() : *list.base_arena(); };
	auto allocate = [&](uint32_t size) { return civ3::direct<civ3::engine::arena_new>(c, size, arena()); };
	auto make_node = [&] {
		const civ3::gaddr<void> block = allocate(PaletteListNode::size);
		return block ? civ3::direct<civ3::engine::palette_list_node_construct>(c, PaletteListNode(c, block.as<PaletteListNode>()), 1)
		             : PaletteListNode::none(c);
	};
	auto make_item = [&] {
		const civ3::PaletteListItem block(c, allocate(PaletteListNode::item_size).as<civ3::PaletteListItem>());
		return block ? civ3::direct<civ3::engine::palette_list_item_construct>(c, block, 1) : civ3::PaletteListItem::none(c);
	};
	auto fill_item = [&](civ3::PaletteListItem item) { list.make_item_palette(c, item.ptr()); };
	auto counted = [&] {
		list.last() = list.count();
		list.count() = list.count() + 1;
	};

	list.made() = nullptr;
	if (!list.count()) {
		PaletteListNode head = PaletteListNode::none(c);
		if (list.arena()) {
			// The node's constructor inlined, but for its call with 1.
			head = PaletteListNode(c, civ3::direct<civ3::engine::arena_new>(c, PaletteListNode::size, *list.arena()).as<PaletteListNode>());
			if (head) {
				const PaletteListNode n = head;
				n.vbtable() = CIV3_VTABLE(palette_node_vbtable);
				n.base_vtable() = CIV3_VTABLE(arena_object_vtable);
				n.base_arena() = civ3::flc_object_arena(c).get();
				civ3::flc_object_arena(c) = nullptr;
				n.vbtable().virtual_base<civ3::ArenaVirtualBase>(1).vtable() = CIV3_VTABLE(palette_node_virtual_vtable);
			}
		} else {
			head = make_node();
		}
		list.head() = head;
		if (!head) return;
		head.key() = 0;
		list.head()->next() = list.head().get();
		list.head()->prev() = list.head().get();
		list.head()->item() = make_item();
		if (const civ3::PaletteListItem item = *list.head()->item()) {
			fill_item(item);
			list.current() = list.head().get();
			counted();
		}
		return;
	}
	// The new node after the head's previous one, the tail, and before the
	// head, each link read again as the original does.
	list.head()->prev()->next() = make_node();
	const PaletteListNode tail = *list.head()->prev();
	const PaletteListNode added = *tail.next();
	if (!added) return;
	added.prev() = tail;
	list.head()->prev()->next()->next() = list.head().get();
	list.head()->prev() = list.head()->prev()->next().get();
	list.current() = list.head()->prev().get();
	list.current()->key() = 0;
	list.current()->item() = make_item();
	if (const civ3::PaletteListItem item = *list.current()->item()) {
		fill_item(item);
		counted();
	}
}

} // namespace

// The constructor: the player's, then the FLC's fields cleared.
civ3::Flc civ3::engine::flc_construct(rc::Cpu& c, const civ3::Flc flc) {
	civ3::direct<civ3::engine::flc_player_construct>(c, flc.as<civ3::FlcPlayer>());
	clear(flc);
	return flc;
}
CIV3_ADAPTER(flc_construct, civ3::engine::flc_construct);

// close(): the file, its data and tables, and the objects the FLC owns
// deleted, and its fields cleared; the palette it loads is only forgotten.
// The palettes' deleting destructor is inlined. The callers discard EAX
// (0x004c8cab follows with player destruction, 0x00600e9f returns an
// explicit error, and 0x006014d5 returns the result saved before close).
void civ3::engine::flc_close(rc::Cpu& c, const civ3::Flc flc) {
	flc.palette() = nullptr;
	if (const civ3::MappedFile file = MappedFile(c, flc.file().get())) {
		file.delete_file(c, 1);
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_6c()) {
		o.delete_drawable_attachment(c, 1);
		flc.owned_6c() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_70()) {
		o.delete_drawable_attachment(c, 1);
		flc.owned_70() = nullptr;
	}
	if (const gaddr<civ3::Palette> p = flc.owned_64().get()) {
		delete_palette(c, civ3::Palette(c, p));
		flc.owned_64() = nullptr;
	}
	if (const gaddr<civ3::Palette> p = flc.owned_68().get()) {
		delete_palette(c, civ3::Palette(c, p));
		flc.owned_68() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_5c()) {
		o.delete_owned_object(c, 1);
		flc.owned_5c() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_60()) {
		o.delete_owned_object(c, 1);
		flc.owned_60() = nullptr;
	}
	if (const gaddr<civ3::Palette> p = flc.own_palette().get()) {
		delete_palette(c, civ3::Palette(c, p));
		flc.own_palette() = nullptr;
	}
	if (const gaddr<uint8_t> data = flc.data().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, data);
		flc.data() = nullptr;
	}
	if (const gaddr<gaddr<uint8_t>> table = flc.directions().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, table);
		flc.directions() = nullptr;
	}
	if (const gaddr<gaddr<uint8_t>> table = flc.frames().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, table);
		flc.frames() = nullptr;
	}
	flc.load_flags() = 0;
	flc.header() = nullptr;
	flc.file_size() = 0;
}
CIV3_ADAPTER(flc_close, civ3::engine::flc_close);

// The destructor (0x004c8c80): its vtable, its close, then its base's, the
// FLC player's, inlined (flc_player_destruct, civ3/engine/animation_ends.cpp):
// the player's vtable and release and its sprite.
void civ3::engine::flc_destruct(rc::Cpu& c, const civ3::FlcPlayer player) {
	player.vtable() = CIV3_VTABLE(flc_vtable);
	civ3::direct<civ3::engine::flc_close>(c, player.as<civ3::Flc>());
	player.vtable() = CIV3_VTABLE(flc_player_vtable);
	civ3::direct<civ3::engine::flc_player_release>(c, player);
	player.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, player.sprite());
}
CIV3_ADAPTER(flc_destruct, civ3::engine::flc_destruct);

// The deleting destructor (0x004c8cf0): the destructor, then the FLC freed
// where the flags' bit 0 is set.
FlcPlayer civ3::engine::flc_delete(rc::Cpu& c, civ3::FlcPlayer self, uint32_t flags) {
	civ3::direct<civ3::engine::flc_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.ptr());
	return self;
}
CIV3_ADAPTER(flc_delete, civ3::engine::flc_delete);

// load(flags): the open file's bytes as the FLC's data, the file's view
// itself or (with Flc::copy) a copy, and the header checked: FLC's magic and
// 8 bits a pixel. A file of another creator than Civ3 is always copied, and
// its copy gets the header fields of one direction of all its frames. The
// mapped file's methods and memcpy are inlined: the size from GetFileSize
// (here open's), and the copy a dword at a time. Open
// pushes the high words of what it leaves in ecx and edx, which later code
// reads: the FLC, the file and its view or its data, or what the calls
// leave.
uint32_t civ3::engine::flc_load(rc::Cpu& c, civ3::Flc flc, uint32_t flags) {
	auto leaving = [&](civ3::Word data, civ3::Word file, uint32_t r) {
		civ3::media_abi::flc_load_context(c, data, file);
		return r;
	};
	if (!flc.file()) return Flc::not_loaded;
	// GetFileSize of the file that open measured.
	flc.file_size() = flc.file()->file_size();
	const FlcHeader view = FlcHeader(c, flc.file()->view().get().as<FlcHeader>());
	flc.header().set(view);
	const FlcHeader header = view;
	if (header.magic() != FlcHeader::flc_magic) return leaving(view, flc.file().get(), Flc::not_flc);
	if (header.depth() != 8) return leaving(view, flc.file().get(), Flc::not_8_bits);

	const bool civ3_file = header.creator() == FlcHeader::civ3_creator;
	if (civ3_file && !(flags & Flc::copy)) {
		const civ3::MappedFile file = *flc.file();
		flc.data().set(file.view().get());
		flc.header().set(flc.data().get().as<FlcHeader>());
		return leaving(flc.data().get(), file, flc.data() ? Flc::ok : Flc::not_loaded);
	}
	flc.data().set(civ3::direct<civ3::crt::operator_new>(c, flc.file_size()).as<uint8_t>());
	if (!flc.data()) {
		civ3::direct<civ3::engine::flc_close>(c, flc);
		return Flc::out_of_memory;
	}
	const uint32_t size = flc.file_size();
	const civ3::MappedFile file = *flc.file();
	civ3::Bytes(flc.data()).copy_forward(c, civ3::Bytes(file.view()), size);
	// The file was there on entry, so the original's null check before its
	// deleting destructor always passes. The call goes through the vtable in
	// edx, which the destructor can leave there for open.
	civ3::media_abi::flc_load_dispatch(c, file.vtable().get());
	file.delete_file(c, 1);
	flc.file() = nullptr;
	flc.header().set(flc.data().get().as<FlcHeader>());
	if (civ3_file) {
		civ3::media_abi::flc_load_data(c, flc.data().get());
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
	return leaving(low16(made, made.width()), low16(made, made.height()),
	               flc.data() ? Flc::ok : Flc::not_loaded);
}
CIV3_ADAPTER(flc_load, civ3::engine::flc_load);

// index(directions, frames): the tables of the frames, of the counts' low
// words. Each direction has `frames` frames and the ring frame, but for the
// last, whose ring frame is not looked for: `directions` gets each one's
// first, and `frames` the others, the ring frames left out. A frame is the
// next chunk of the frame type, past chunks of others. Only the directions'
// old table is deleted, and the frames table is cleared (inline) for a
// quarter of its size only.
uint32_t civ3::engine::flc_index(rc::Cpu& c, civ3::Flc flc, uint32_t direction_count, uint32_t frame_count) {
	const uint32_t directions = direction_count & 0xFFFF, frames = frame_count & 0xFFFF;
	if (!flc.data()) return Flc::not_loaded;
	if (const gaddr<gaddr<uint8_t>> old = flc.directions().get()) civ3::direct<civ3::crt::operator_delete>(c, old);
	flc.directions().set(civ3::direct<civ3::crt::operator_new>(c, directions * 4).as<gaddr<uint8_t>>());
	flc.frames().set(civ3::direct<civ3::crt::operator_new>(c, directions * frames * 4).as<gaddr<uint8_t>>());
	fill(c, flc.frames().get(), 0, directions * frames);
	if (!flc.directions()) return Flc::out_of_memory;

	gaddr<uint8_t> p = flc.data().get() + static_cast<int32_t>(flc.header()->oframe1());
	uint32_t k = 0;
	for (uint32_t d = 0; d < directions; ++d) {
		flc.directions()[d].set(p);
		for (uint32_t f = 0; f <= frames; ++f) {
			if (f == frames && d == directions - 1) break;
			do p += static_cast<int32_t>(civ3::Bytes(c, p).at<uint32_t>(0).get());
			while (FlcChunk(c, p.as<FlcChunk>()).type() != FlcChunk::frame);
			if (f != frames) flc.frames()[k++].set(p);
		}
	}
	return Flc::ok;
}
CIV3_ADAPTER(flc_index, civ3::engine::flc_index);

// open(path, flags, palette, mode): the FLC file at `path` loaded (load's
// flags), its frames indexed, and the FLC set up to play itself, with
// Flc::cache the player's cache. Without a path, the FLC loaded before is
// indexed again. The palette that the colour chunks load is `palette`, or
// with Flc::own_palette_mode one of the FLC's own (and `palette` must be
// null), or with Flc::from_list a new one added to the engine's palette
// list, whose add is inlined. Anything that fails closes the FLC.
uint32_t civ3::engine::flc_open(rc::Cpu& c, civ3::Flc flc, gaddr<const char> source, uint32_t open_flags, Palette palette, uint32_t palette_mode) {
	const gaddr<const char> path = source;
	const uint32_t flags = open_flags, mode = palette_mode & 0xFF;
	auto fail = [&](uint32_t r) {
		civ3::direct<civ3::engine::flc_close>(c, flc);
		return r;
	};

	if (path) {
		civ3::direct<civ3::engine::flc_close>(c, flc);
		if (const civ3::MappedFile file = *flc.file()) {
			file.delete_file(c, 1);
			flc.file() = nullptr;
		}
		const civ3::MappedFile block = MappedFile(c, civ3::direct<civ3::crt::operator_new>(c, civ3::MappedFile::size).as<MappedFile>());
		const civ3::MappedFile file = block ? civ3::direct<civ3::engine::mapped_file_construct>(c,
			block) : civ3::MappedFile::none(c);
		flc.file().set(file);
		if (!civ3::direct<civ3::engine::mapped_file_open>(c, file, path,
			civ3::MappedFile::sequential))
			return fail(Flc::not_found);

		if (mode & Flc::own_palette_mode) {
			if (palette) return fail(Flc::has_palette);
			if (!flc.own_palette()) {
				const civ3::Palette made = Palette(c, civ3::direct<civ3::crt::operator_new>(c, Palette::size).as<Palette>());
				flc.own_palette().set(made ? civ3::direct<civ3::engine::palette_construct>(c,
					made) : Palette::none(c));
				if (!flc.own_palette()) return fail(Flc::out_of_memory);
			}
			palette = *flc.own_palette();
			palette.make_palette(c);
		} else if (mode & Flc::from_list) {
			if (const civ3::Palette own = *flc.own_palette()) {
				delete_palette(c, own);
				flc.own_palette() = nullptr;
			}
			add_list_palette(c);
			palette = *civ3::the_palette_list(c).made();
			palette.make_palette(c);
			civ3::flc_list_palette_ptr(c).set(palette);
		}
		flc.palette().set(palette);
		if (const uint32_t r = civ3::direct<civ3::engine::flc_load>(c, flc, flags)) return fail(r);
	}
	if (!flc.data()) return fail(Flc::not_loaded);
	const FlcHeader header = *flc.header();
	if (const uint32_t r = civ3::direct<civ3::engine::flc_index>(c, flc, header.directions(),
		header.frames_per_direction()))
		return fail(r);
	civ3::direct<civ3::engine::flc_player_attach>(c, flc.as<civ3::FlcPlayer>(), flc,
		flags & Flc::cache);
	return Flc::ok;
}
CIV3_ADAPTER(flc_open, civ3::engine::flc_open);

// next_frame(player, target): the player's next frame decoded, into
// `target`'s sprite or the player's own; after the ring frame, the cycle
// starts again at the direction's second frame. Returns the player's sprite.
civ3::Sprite civ3::engine::flc_next_frame(rc::Cpu& c, const civ3::Flc flc, const civ3::FlcPlayer player, const civ3::Sprite target) {
	++player.frame();
	civ3::direct<civ3::engine::flc_chunk>(c, flc, FlcChunk(c, player.chunk().get().as<FlcChunk>()), player, target);
	if (static_cast<uint32_t>(player.frame()) == flc.header()->frames_per_direction()) {
		player.chunk().set(flc.directions()[static_cast<uint32_t>(player.direction())].get());
		player.frame() = 0;
	}
	player.chunk().set(player.chunk().get() + static_cast<int32_t>(civ3::Bytes(c, player.chunk().get()).at<uint32_t>(0).get()));
	return player.sprite();
}
CIV3_ADAPTER(flc_next_frame, civ3::engine::flc_next_frame);

// decode_frame(direction, frame, player, target): the player at `frame` of
// `direction`, the frames from its last decoded, or from the direction's
// first if the direction changed, decoded into the player's sprite (the
// first of them into `target`'s, if given). With a direction mask, a
// direction outside it gives 0 and the others count the mask's directions
// below them; without one, the direction wraps around. The frame wraps
// around too; frame -1 is frame 0 of the direction as it is given, neither
// masked nor wrapped. Returns the player's sprite, or 0 without a header.
// The argument slots are left alone.
civ3::Sprite civ3::engine::flc_decode_frame(rc::Cpu& c, civ3::Flc flc, uint32_t direction_index, uint32_t frame_index, civ3::FlcPlayer player, civ3::Sprite target) {
	auto direction = static_cast<int32_t>(direction_index);
	auto frame = static_cast<int32_t>(frame_index);
	if (!flc.header()) return civ3::Sprite::none(c);
	const FlcHeader header = *flc.header();
	if (!direction_of(c, header, direction, frame)) return civ3::Sprite::none(c);
	if (!header.frames_per_direction()) civ3::divide_error(c, "flc_decode_frame");
	const int32_t wanted = frame % static_cast<int32_t>(header.frames_per_direction());
	if (player.direction() != direction) {
		player.direction() = direction;
		player.frame() = 0;
		player.chunk().set(flc.directions()[static_cast<uint32_t>(direction)].get());
		civ3::direct<civ3::engine::flc_chunk>(c, flc, FlcChunk(c, player.chunk().get().as<FlcChunk>()), player, target);
		player.chunk().set(player.chunk().get() + static_cast<int32_t>(civ3::Bytes(c, player.chunk().get()).at<uint32_t>(0).get()));
	}
	while (player.frame() != wanted) civ3::direct<civ3::engine::flc_next_frame>(c, flc,
		player, civ3::Sprite::none(c));
	return player.sprite();
}
CIV3_ADAPTER(flc_decode_frame, civ3::engine::flc_decode_frame);

// chunk(chunk, player, target): one chunk decoded into `target`'s sprite, or
// the player's own; a frame's chunks one after the other. While the player
// has a cache and is at the first frame of its direction, each of the
// frame's chunks copies the cached sprite instead, unless there is a target.
// Returns the handler's result, or 0.
uint32_t civ3::engine::flc_chunk(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer player, civ3::Sprite target) {
	const civ3::Sprite sprite = target ? target : player.sprite();
	switch (chunk.type()) {
	case FlcChunk::color_256:
	case FlcChunk::color_64:
		return civ3::direct<civ3::engine::flc_color>(c, flc, chunk);
	case FlcChunk::delta_flc:
		return civ3::direct<civ3::engine::flc_delta_flc>(c, flc, chunk, player, sprite);
	case FlcChunk::delta_fli:
		return civ3::direct<civ3::engine::flc_delta_fli>(c, flc, chunk, player, sprite);
	case FlcChunk::black:
		return civ3::direct<civ3::engine::flc_black>(c, flc, chunk, player, sprite);
	case FlcChunk::byte_run:
		return civ3::direct<civ3::engine::flc_byte_run>(c, flc, chunk, player, sprite);
	case FlcChunk::fli_copy:
		return civ3::direct<civ3::engine::flc_fli_copy>(c, flc, chunk, player, sprite);
	case FlcChunk::frame:
		break;
	default:
		return 0;
	}
	gaddr<uint8_t> sub = chunk.ptr().as<uint8_t>() + static_cast<int32_t>(FlcChunk::frame_header);
	for (int32_t i = 0; i < static_cast<int32_t>(chunk.count()); ++i) {
		if (player.cache() && player.frame() == 0 && !target) {
			const civ3::Sprite cached = civ3::Sprite(
				c, (player.cache().get().as<uint8_t>() + static_cast<int32_t>(static_cast<uint32_t>(player.direction()) * civ3::Sprite::size))
				       .as<civ3::Sprite>());
			civ3::direct<civ3::engine::sprite_copy>(c, player.sprite(),
				cached);
		} else {
			civ3::direct<civ3::engine::flc_chunk>(c, flc, FlcChunk(c, sub.as<FlcChunk>()), player, target);
		}
		sub += static_cast<int32_t>(civ3::Bytes(c, sub).at<uint32_t>(0).get());
	}
	return 0;
}
CIV3_ADAPTER(flc_chunk, civ3::engine::flc_chunk);

// color(chunk): a palette chunk loaded into the FLC's palette, if it has
// one: its entries read, then each packet's skip and count (0 for 256) of
// entries replaced at once, then all of them written back. A COLOR_64
// chunk's entries are loaded as they are, without scaling them to 8 bits.
// The palette's methods are inlined. The original copies 16 bytes at
// a time with movdqu when the CPU-info library at start-up has found SSE2,
// and the rest by dwords and bytes. The library is
// dropped (civ3/libs/cpu_info.cpp), so its flag stays 0, and this is the
// copy by dwords and bytes.
uint32_t civ3::engine::flc_color(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk) {
	if (!flc.palette()) return 0;
	// The entries, which the jgl palette's methods read and write, are in the
	// frame, and the calls below them.
	constexpr uint32_t depth = 0x300;
	const gaddr<uint8_t> entries = civ3::Frame(c).local<uint8_t[Palette::entries * 3]>(depth).ptr();
	if (const auto colours = civ3::drawing_palette(c, *flc.palette()))
		colours.get_entries_at(c, depth, entries, 0, Palette::entries);
	gaddr<const uint8_t> p = chunk.ptr().as<const uint8_t>() + static_cast<int32_t>(FlcChunk::data);
	const uint32_t packets = civ3::Bytes(c, p).at<uint16_t>(0).get();
	p += 2;
	uint8_t index = 0;
	for (uint32_t left = packets; left; --left) {
		index = static_cast<uint8_t>(index + civ3::Bytes(c, p).at<uint8_t>(0).get());
		const uint32_t count = civ3::Bytes(c, p + 1).at<uint8_t>(0).get() ? civ3::Bytes(c, p + 1).at<uint8_t>(0).get() : 0x100;
		p += 2;
		const uint32_t bytes = count * 3;
		civ3::Bytes(c, entries + index * 3).copy_forward(c, civ3::Bytes(c, p), bytes);
		index = static_cast<uint8_t>(index + count);
		p += static_cast<int32_t>(bytes);
	}
	const Palette palette = *flc.palette();
	if (!palette.jgl_palette()) palette.make_palette_at(c, depth);
	civ3::drawing_palette(c, palette).set_entries_at(c, depth, entries, 0, Palette::entries);
	return 0;
}
CIV3_ADAPTER(flc_color, civ3::engine::flc_color);

// delta_flc(chunk, player, target): FLC's word-oriented delta: for each of
// the chunk's lines, words whose top bits are 11 skip lines (their absolute
// value), one whose top bits are 10 is the line's last byte, and then the
// line's packets: a byte of pixels to skip, then a signed count of words to
// copy, or to fill with one word if negative. The lines are the header's
// width apart, whatever the sprite's pitch. abs and the copies are inlined.
uint32_t civ3::engine::flc_delta_flc(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer, civ3::Sprite target) {
	auto width = [&]() -> int32_t { return static_cast<int32_t>(flc.header()->width()); };
	gaddr<const uint8_t> p = chunk.ptr().as<const uint8_t>() + static_cast<int32_t>(FlcChunk::data);
	gaddr<uint8_t> line = civ3::drawing_sprite(c, target).pixels(c);

	const bool forward = civ3::media_abi::forward_strings(c);
	uint16_t lines = civ3::Bytes(c, p).at<uint16_t>(0).get();
	p += 2;
	while (lines--) {
		uint16_t op;
		for (;;) {
			op = civ3::Bytes(c, p).at<uint16_t>(0).get();
			p += 2;
			if ((op & 0xC000) != 0xC000) break;
			const auto skip = static_cast<int16_t>(op);
			line += static_cast<int32_t>((static_cast<uint32_t>(skip < 0 ? -skip : skip) & 0xFFFF) * static_cast<uint32_t>(width()));
		}
		if (op & 0x8000) {
			civ3::Bytes(c, line + width() - 1).at<uint8_t>(0).set(static_cast<uint8_t>(op));
			op = civ3::Bytes(c, p).at<uint16_t>(0).get();
			p += 2;
		}
		gaddr<uint8_t> dst = line;
		for (uint16_t packets = op; packets--;) {
			dst += civ3::Bytes(c, p).at<uint8_t>(0).get();
			const auto count = static_cast<int8_t>(civ3::Bytes(c, p + 1).at<uint8_t>(0).get());
			p += 2;
			if (count < 0) {
				const uint16_t word = civ3::Bytes(c, p).at<uint16_t>(0).get();
				p += 2;
				// -128 stays -128, and fills nothing.
				for (int32_t k = 0; k < static_cast<int8_t>(-count); ++k, dst += 2) civ3::Bytes(c, dst).at<uint16_t>(0).set(static_cast<uint16_t>(word));
			} else if (count) {
				const auto bytes = static_cast<uint32_t>(count) * 2;
				copy_packet(c, forward, dst, p, bytes);
				dst += static_cast<int32_t>(bytes);
				p += static_cast<int32_t>(bytes);
			}
		}
		line += width();
	}
	civ3::drawing_sprite(c, target).written(c, 1);
	return 0;
}
CIV3_ADAPTER(flc_delta_flc, civ3::engine::flc_delta_flc);

// black(chunk, player, target): the sprite's width times height of pixels
// cleared, with memset inlined; it asks for the height first.
uint32_t civ3::engine::flc_black(rc::Cpu& c, civ3::Flc, FlcChunk, civ3::FlcPlayer, const civ3::Sprite target) {
	const gaddr<uint8_t> pixels = civ3::drawing_sprite(c, target).pixels(c);
	const civ3::JglSprite sprite = *target.jgl_sprite();
	const uint32_t height = sprite.height(c);
	fill(c, pixels, 0, height * sprite.width(c));
	civ3::drawing_sprite(c, target).written(c, 1);
	return 0;
}
CIV3_ADAPTER(flc_black, civ3::engine::flc_black);

// byte_run(chunk, player, target): the header's height of lines, each a
// byte of packet count, which is skipped, then signed counts until the
// header's width of pixels is written: a negative count of bytes to copy, a
// positive one of a byte to repeat. The lines follow each other without the
// sprite's pitch. The copies and fills are inlined.
uint32_t civ3::engine::flc_byte_run(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer, civ3::Sprite target) {
	gaddr<const uint8_t> p = chunk.ptr().as<const uint8_t>() + static_cast<int32_t>(FlcChunk::data);
	gaddr<uint8_t> dst = civ3::drawing_sprite(c, target).pixels(c);

	const bool forward = civ3::media_abi::forward_strings(c);
	for (uint32_t lines = flc.header()->height(); lines; --lines) {
		uint32_t left = flc.header()->width();
		p += 1;
		while (left) {
			const auto n = static_cast<int8_t>(civ3::Bytes(c, p).at<uint8_t>(0).get());
			p += 1;
			int32_t count;
			if (n < 0) {
				// -128 stays -128: a copy of 0xFFFFFF80 bytes.
				count = static_cast<int8_t>(-n);
				if (count < 0) civ3::Bytes(c, dst).copy_forward(c, civ3::Bytes(c, p), static_cast<uint32_t>(count));
				else copy_packet(c, forward, dst, p, static_cast<uint32_t>(count));
				p += count;
			} else {
				count = n;
				const uint8_t value = civ3::Bytes(c, p).at<uint8_t>(0).get();
				p += 1;
				fill_packet(c, dst, value, static_cast<uint32_t>(count));
			}
			dst += count;
			left -= static_cast<uint32_t>(count);
		}
	}
	civ3::drawing_sprite(c, target).written(c, 1);
	return 0;
}
CIV3_ADAPTER(flc_byte_run, civ3::engine::flc_byte_run);

// fli_copy(chunk, player, target): the chunk's bytes copied over the
// sprite's width times height of pixels, with memcpy inlined; it asks for
// the height first.
uint32_t civ3::engine::flc_fli_copy(rc::Cpu& c, civ3::Flc, FlcChunk chunk, civ3::FlcPlayer, civ3::Sprite target) {
	const gaddr<uint8_t> pixels = civ3::drawing_sprite(c, target).pixels(c);
	const civ3::JglSprite sprite = *target.jgl_sprite();
	const uint32_t height = sprite.height(c);
	civ3::Bytes(c, pixels).copy_forward(c, civ3::bytes_of(chunk) + FlcChunk::data, height * sprite.width(c));
	civ3::drawing_sprite(c, target).written(c, 1);
	return 0;
}
CIV3_ADAPTER(flc_fli_copy, civ3::engine::flc_fli_copy);

