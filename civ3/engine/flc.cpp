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
bool direction_of(const FlcHeader& header, int32_t& direction, int32_t& frame) {
	if (frame == -1) {
		frame = 0;
	} else if (const uint32_t mask = header.direction_mask()) {
		if (!(mask & 1u << (direction & 31))) return false;
		int32_t below = 0;
		for (int32_t i = 0; i < direction; ++i)
			if (mask & 1u << (i & 31)) ++below;
		direction = below;
	} else {
		if (!header.directions()) civ3::divide_error("flc_decode_frame");
		direction %= static_cast<int32_t>(header.directions());
	}
	return true;
}

} // namespace

// delta_fli(chunk, player, target): FLI's byte-oriented delta, which the
// decoder ignores. The linker folded it with other classes' methods that
// return 0 and take three arguments, so it is in their vtables too.
uint32_t civ3::engine::flc_delta_fli(civ3::Flc, FlcChunk, civ3::FlcPlayer, civ3::Sprite) {
	return 0;
}
namespace {

using civ3::PaletteList;
using civ3::PaletteListNode;

// `rep stosd` then `rep stosb`: n bytes of `byte`.
void fill(civ3::gaddr<void> to, uint8_t byte, uint32_t n) {
	civ3::gaddr<uint8_t> dst = to.as<uint8_t>();
	for (uint32_t k = n >> 2; k; --k, dst += 4) civ3::Bytes(dst).at<uint32_t>(0).set(static_cast<uint32_t>(byte * 0x01010101u));
	for (uint32_t k = n & 3; k; --k, dst += 1) civ3::Bytes(dst).at<uint8_t>(0).set(static_cast<uint8_t>(byte));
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

void copy_packet(civ3::gaddr<uint8_t> to, civ3::gaddr<const uint8_t> from, uint32_t n) {
	const civ3::Bytes dst(to), src(from);
	if (below_end(src, n) && below_end(dst, n) && (dst <= src || dst - src >= n)) {
#ifndef RC_STACK_AUDIT
		if (n <= short_packet) return short_copy(dst, src, n);
#endif
		dst.copy(src, n);
	} else {
		dst.copy_forward(src, n);
	}
}

void fill_packet(civ3::gaddr<uint8_t> to, uint8_t byte, uint32_t n) {
	const civ3::Bytes dst(to);
	if (n && below_end(dst, n)) {
		if (n <= short_packet) short_fill(dst, byte, n);
		else dst.fill(byte, n);
	} else {
		fill(to, byte, n);
	}
}

// The palette's destructor and operator delete, its deleting destructor
// inlined.
void delete_palette(civ3::Palette palette) {
	civ3::engine::palette_destruct(palette);
	civ3::crt::operator_delete(palette.ptr());
}

// The palette list's add, which the list's template makes and open inlines:
// a node and an item, made in the list's arena or else its virtual base's,
// the node appended to the list (or its head), and the item filled by the
// list's slot 0, which leaves the palette in `made`. A node or item that
// cannot be made ends it there.
void add_list_palette() {
	const PaletteList list = civ3::the_palette_list();
	auto arena = [&] { return list.arena() ? *list.arena() : *list.base_arena(); };
	auto allocate = [&](uint32_t size) { return civ3::engine::arena_new(size, arena()); };
	auto make_node = [&] {
		const civ3::gaddr<void> block = allocate(PaletteListNode::size);
		return block ? civ3::engine::palette_list_node_construct(PaletteListNode(block.as<PaletteListNode>()), 1)
		             : PaletteListNode::none();
	};
	auto make_item = [&] {
		const civ3::PaletteListItem block(allocate(sizeof(civ3::PaletteListItemLayout)).as<civ3::PaletteListItem>());
		return block ? civ3::engine::palette_list_item_construct(block, 1) : civ3::PaletteListItem::none();
	};
	auto fill_item = [&](civ3::PaletteListItem item) { list.make_item_palette(item.ptr()); };
	auto counted = [&] {
		list.last() = list.count();
		list.count() = list.count() + 1;
	};

	list.made() = nullptr;
	if (!list.count()) {
		PaletteListNode head = PaletteListNode::none();
		if (list.arena()) {
			// The node's constructor inlined, but for its call with 1.
			head = PaletteListNode(civ3::engine::arena_new(PaletteListNode::size, *list.arena()).as<PaletteListNode>());
			if (head) {
				const PaletteListNode n = head;
				n.vbtable() = CIV3_VTABLE(palette_node_vbtable);
				n.base_vtable() = CIV3_VTABLE(arena_object_vtable);
				n.base_arena() = civ3::flc_object_arena().get();
				civ3::flc_object_arena() = nullptr;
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
civ3::Flc civ3::engine::flc_construct(const civ3::Flc flc) {
	civ3::engine::flc_player_construct(flc.as<civ3::FlcPlayer>());
	clear(flc);
	return flc;
}
// close(): the file, its data and tables, and the objects the FLC owns
// deleted, and its fields cleared; the palette it loads is only forgotten.
// The palettes' deleting destructor is inlined. The callers discard EAX
// (0x004c8cab follows with player destruction, 0x00600e9f returns an
// explicit error, and 0x006014d5 returns the result saved before close).
void civ3::engine::flc_close(const civ3::Flc flc) {
	flc.palette() = nullptr;
	if (const civ3::MappedFile file = MappedFile(flc.file().get())) {
		file.delete_file(1);
		flc.file() = nullptr;
		flc.data() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_6c()) {
		o.delete_drawable_attachment(1);
		flc.owned_6c() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_70()) {
		o.delete_drawable_attachment(1);
		flc.owned_70() = nullptr;
	}
	if (const gaddr<civ3::Palette> p = flc.owned_64().get()) {
		delete_palette(civ3::Palette(p));
		flc.owned_64() = nullptr;
	}
	if (const gaddr<civ3::Palette> p = flc.owned_68().get()) {
		delete_palette(civ3::Palette(p));
		flc.owned_68() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_5c()) {
		o.delete_owned_object(1);
		flc.owned_5c() = nullptr;
	}
	if (const civ3::FlcAttachment o = *flc.owned_60()) {
		o.delete_owned_object(1);
		flc.owned_60() = nullptr;
	}
	if (const gaddr<civ3::Palette> p = flc.own_palette().get()) {
		delete_palette(civ3::Palette(p));
		flc.own_palette() = nullptr;
	}
	if (const gaddr<uint8_t> data = flc.data().get()) {
		civ3::crt::operator_delete(data);
		flc.data() = nullptr;
	}
	if (const gaddr<gaddr<uint8_t>> table = flc.directions().get()) {
		civ3::crt::operator_delete(table);
		flc.directions() = nullptr;
	}
	if (const gaddr<gaddr<uint8_t>> table = flc.frames().get()) {
		civ3::crt::operator_delete(table);
		flc.frames() = nullptr;
	}
	flc.load_flags() = 0;
	flc.header() = nullptr;
	flc.file_size() = 0;
}
// The destructor (0x004c8c80): its vtable, its close, then its base's, the
// FLC player's, inlined (flc_player_destruct, civ3/engine/animation_ends.cpp):
// the player's vtable and release and its sprite.
void civ3::engine::flc_destruct(const civ3::FlcPlayer player) {
	player.vtable() = CIV3_VTABLE(flc_vtable);
	civ3::engine::flc_close(player.as<civ3::Flc>());
	player.vtable() = CIV3_VTABLE(flc_player_vtable);
	civ3::engine::flc_player_release(player);
	player.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(player.sprite());
}
// The deleting destructor (0x004c8cf0): the destructor, then the FLC freed
// where the flags' bit 0 is set.
FlcPlayer civ3::engine::flc_delete(civ3::FlcPlayer self, uint32_t flags) {
	civ3::engine::flc_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// load(flags): the open file's bytes as the FLC's data, the file's view
// itself or (with Flc::copy) a copy, and the header checked: FLC's magic and
// 8 bits a pixel. A file of another creator than Civ3 is always copied, and
// its copy gets the header fields of one direction of all its frames. The
// mapped file's methods and memcpy are inlined: the size from GetFileSize
// (here open's), and the copy a dword at a time. Open
// pushes the high words of what it leaves in ecx and edx, which later code
// reads: the FLC, the file and its view or its data, or what the calls
// leave.
uint32_t civ3::engine::flc_load(civ3::Flc flc, uint32_t flags) {
	if (!flc.file()) return Flc::not_loaded;
	// GetFileSize of the file that open measured.
	flc.file_size() = flc.file()->file_size();
	const FlcHeader view = FlcHeader(flc.file()->view().get().as<FlcHeader>());
	flc.header().set(view);
	const FlcHeader header = view;
	if (header.magic() != FlcHeader::flc_magic) return Flc::not_flc;
	if (header.depth() != 8) return Flc::not_8_bits;

	const bool civ3_file = header.creator() == FlcHeader::civ3_creator;
	if (civ3_file && !(flags & Flc::copy)) {
		const civ3::MappedFile file = *flc.file();
		flc.data().set(file.view().get());
		flc.header().set(flc.data().get().as<FlcHeader>());
		return flc.data() ? Flc::ok : Flc::not_loaded;
	}
	flc.data().set(civ3::crt::operator_new(flc.file_size()).as<uint8_t>());
	if (!flc.data()) {
		civ3::engine::flc_close(flc);
		return Flc::out_of_memory;
	}
	const uint32_t size = flc.file_size();
	const civ3::MappedFile file = *flc.file();
	civ3::Bytes(flc.data()).copy_forward(civ3::Bytes(file.view()), size);
	// The file was there on entry, so the original's null check before its
	// deleting destructor always passes. The call goes through the vtable in
	// edx, which the destructor can leave there for open.

	file.delete_file(1);
	flc.file() = nullptr;
	flc.header().set(flc.data().get().as<FlcHeader>());
	if (civ3_file) {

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
	return flc.data() ? Flc::ok : Flc::not_loaded;
}
// index(directions, frames): the tables of the frames, of the counts' low
// words. Each direction has `frames` frames and the ring frame, but for the
// last, whose ring frame is not looked for: `directions` gets each one's
// first, and `frames` the others, the ring frames left out. A frame is the
// next chunk of the frame type, past chunks of others. Only the directions'
// old table is deleted, and the frames table is cleared (inline) for a
// quarter of its size only.
uint32_t civ3::engine::flc_index(civ3::Flc flc, uint32_t direction_count, uint32_t frame_count) {
	const uint32_t directions = direction_count & 0xFFFF, frames = frame_count & 0xFFFF;
	if (!flc.data()) return Flc::not_loaded;
	if (const gaddr<gaddr<uint8_t>> old = flc.directions().get()) civ3::crt::operator_delete(old);
	flc.directions().set(civ3::crt::operator_new(directions * sizeof(gaddr<uint8_t>)).as<gaddr<uint8_t>>());
	flc.frames().set(civ3::crt::operator_new(directions * frames * sizeof(gaddr<uint8_t>)).as<gaddr<uint8_t>>());
	fill(flc.frames().get(), 0, directions * frames);
	if (!flc.directions()) return Flc::out_of_memory;

	gaddr<uint8_t> p = flc.data().get() + static_cast<int32_t>(flc.header()->oframe1());
	uint32_t k = 0;
	for (uint32_t d = 0; d < directions; ++d) {
		flc.directions()[d].set(p);
		for (uint32_t f = 0; f <= frames; ++f) {
			if (f == frames && d == directions - 1) break;
			do p += static_cast<int32_t>(civ3::Bytes(p).at<uint32_t>(0).get());
			while (FlcChunk(p.as<FlcChunk>()).type() != FlcChunk::frame);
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
// list, whose add is inlined. Anything that fails closes the FLC.
uint32_t civ3::engine::flc_open(civ3::Flc flc, gaddr<const char> source, uint32_t open_flags, Palette palette, uint32_t palette_mode) {
	const gaddr<const char> path = source;
	const uint32_t flags = open_flags, mode = palette_mode & 0xFF;
	auto fail = [&](uint32_t r) {
		civ3::engine::flc_close(flc);
		return r;
	};

	if (path) {
		civ3::engine::flc_close(flc);
		if (const civ3::MappedFile file = *flc.file()) {
			file.delete_file(1);
			flc.file() = nullptr;
		}
		const civ3::MappedFile block = MappedFile(civ3::crt::operator_new(civ3::MappedFile::size).as<MappedFile>());
		const civ3::MappedFile file = block ? civ3::engine::mapped_file_construct(block) : civ3::MappedFile::none();
		flc.file().set(file);
		if (!civ3::engine::mapped_file_open(file, path, civ3::MappedFile::sequential))
			return fail(Flc::not_found);

		if (mode & Flc::own_palette_mode) {
			if (palette) return fail(Flc::has_palette);
			if (!flc.own_palette()) {
				const civ3::Palette made = Palette(civ3::crt::operator_new(Palette::size).as<Palette>());
				flc.own_palette().set(made ? civ3::engine::palette_construct(made) : Palette::none());
				if (!flc.own_palette()) return fail(Flc::out_of_memory);
			}
			palette = *flc.own_palette();
			palette.make_palette();
		} else if (mode & Flc::from_list) {
			if (const civ3::Palette own = *flc.own_palette()) {
				delete_palette(own);
				flc.own_palette() = nullptr;
			}
			add_list_palette();
			palette = *civ3::the_palette_list().made();
			palette.make_palette();
			civ3::flc_list_palette_ptr().set(palette);
		}
		flc.palette().set(palette);
		if (const uint32_t r = civ3::engine::flc_load(flc, flags)) return fail(r);
	}
	if (!flc.data()) return fail(Flc::not_loaded);
	const FlcHeader header = *flc.header();
	if (const uint32_t r = civ3::engine::flc_index(flc, header.directions(), header.frames_per_direction()))
		return fail(r);
	civ3::engine::flc_player_attach(flc.as<civ3::FlcPlayer>(), flc, flags & Flc::cache);
	return Flc::ok;
}
// next_frame(player, target): the player's next frame decoded, into
// `target`'s sprite or the player's own; after the ring frame, the cycle
// starts again at the direction's second frame. Returns the player's sprite.
civ3::Sprite civ3::engine::flc_next_frame(const civ3::Flc flc, const civ3::FlcPlayer player, const civ3::Sprite target) {
	++player.frame();
	civ3::engine::flc_chunk(flc, FlcChunk(player.chunk().get().as<FlcChunk>()), player, target);
	if (static_cast<uint32_t>(player.frame()) == flc.header()->frames_per_direction()) {
		player.chunk().set(flc.directions()[static_cast<uint32_t>(player.direction())].get());
		player.frame() = 0;
	}
	player.chunk().set(player.chunk().get() + static_cast<int32_t>(civ3::Bytes(player.chunk().get()).at<uint32_t>(0).get()));
	return player.sprite();
}
// decode_frame(direction, frame, player, target): the player at `frame` of
// `direction`, the frames from its last decoded, or from the direction's
// first if the direction changed, decoded into the player's sprite (the
// first of them into `target`'s, if given). With a direction mask, a
// direction outside it gives 0 and the others count the mask's directions
// below them; without one, the direction wraps around. The frame wraps
// around too; frame -1 is frame 0 of the direction as it is given, neither
// masked nor wrapped. Returns the player's sprite, or 0 without a header.
// The argument slots are left alone.
civ3::Sprite civ3::engine::flc_decode_frame(civ3::Flc flc, uint32_t direction_index, uint32_t frame_index, civ3::FlcPlayer player, civ3::Sprite target) {
	auto direction = static_cast<int32_t>(direction_index);
	auto frame = static_cast<int32_t>(frame_index);
	if (!flc.header()) return civ3::Sprite::none();
	const FlcHeader header = *flc.header();
	if (!direction_of(header, direction, frame)) return civ3::Sprite::none();
	if (!header.frames_per_direction()) civ3::divide_error("flc_decode_frame");
	const int32_t wanted = frame % static_cast<int32_t>(header.frames_per_direction());
	if (player.direction() != direction) {
		player.direction() = direction;
		player.frame() = 0;
		player.chunk().set(flc.directions()[static_cast<uint32_t>(direction)].get());
		civ3::engine::flc_chunk(flc, FlcChunk(player.chunk().get().as<FlcChunk>()), player, target);
		player.chunk().set(player.chunk().get() + static_cast<int32_t>(civ3::Bytes(player.chunk().get()).at<uint32_t>(0).get()));
	}
	while (player.frame() != wanted) civ3::engine::flc_next_frame(flc, player, civ3::Sprite::none());
	return player.sprite();
}
// chunk(chunk, player, target): one chunk decoded into `target`'s sprite, or
// the player's own; a frame's chunks one after the other. While the player
// has a cache and is at the first frame of its direction, each of the
// frame's chunks copies the cached sprite instead, unless there is a target.
// Returns the handler's result, or 0.
uint32_t civ3::engine::flc_chunk(civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer player, civ3::Sprite target) {
	const civ3::Sprite sprite = target ? target : player.sprite();
	switch (chunk.type()) {
	case FlcChunk::color_256:
	case FlcChunk::color_64:
		return civ3::engine::flc_color(flc, chunk);
	case FlcChunk::delta_flc:
		return civ3::engine::flc_delta_flc(flc, chunk, player, sprite);
	case FlcChunk::delta_fli:
		return civ3::engine::flc_delta_fli(flc, chunk, player, sprite);
	case FlcChunk::black:
		return civ3::engine::flc_black(flc, chunk, player, sprite);
	case FlcChunk::byte_run:
		return civ3::engine::flc_byte_run(flc, chunk, player, sprite);
	case FlcChunk::fli_copy:
		return civ3::engine::flc_fli_copy(flc, chunk, player, sprite);
	case FlcChunk::frame:
		break;
	default:
		return 0;
	}
	gaddr<uint8_t> sub = chunk.ptr().as<uint8_t>() + static_cast<int32_t>(FlcChunk::frame_header);
	for (int32_t i = 0; i < static_cast<int32_t>(chunk.count()); ++i) {
		if (player.cache() && player.frame() == 0 && !target) {
			const civ3::Sprite cached = civ3::Sprite((player.cache().get().as<uint8_t>() + static_cast<int32_t>(static_cast<uint32_t>(player.direction()) * civ3::Sprite::size))
				       .as<civ3::Sprite>());
			civ3::engine::sprite_copy(player.sprite(), cached);
		} else {
			civ3::engine::flc_chunk(flc, FlcChunk(sub.as<FlcChunk>()), player, target);
		}
		sub += static_cast<int32_t>(civ3::Bytes(sub).at<uint32_t>(0).get());
	}
	return 0;
}
// color(chunk): a palette chunk loaded into the FLC's palette, if it has
// one: its entries read, then each packet's skip and count (0 for 256) of
// entries replaced at once, then all of them written back. A COLOR_64
// chunk's entries are loaded as they are, without scaling them to 8 bits.
// The palette's methods are inlined. The original copies 16 bytes at
// a time with movdqu when the CPU-info library at start-up has found SSE2
// (its flag at 0x00b429ac), and the rest by dwords and bytes. Both copy the
// same bytes. The library is left out (civ3/game/win_main.cpp), and this is
// the copy by dwords and bytes.
uint32_t civ3::engine::flc_color(civ3::Flc flc, FlcChunk chunk) {
	if (!flc.palette()) return 0;
	// The entries, which the jgl palette's methods read and write, are in the
	// frame, and the calls below them.
	civ3::storage_t<uint8_t[Palette::entries * 3]> entries_storage{};
	const gaddr<uint8_t> entries = civ3::local_view<uint8_t[Palette::entries * 3]>(entries_storage).ptr();
	if (const auto colours = civ3::drawing_palette(*flc.palette()))
		colours.get_entries(entries, 0, Palette::entries);
	gaddr<const uint8_t> p = chunk.ptr().as<const uint8_t>() + static_cast<int32_t>(FlcChunk::data);
	const uint32_t packets = civ3::Bytes(p).at<uint16_t>(0).get();
	p += 2;
	uint8_t index = 0;
	for (uint32_t left = packets; left; --left) {
		index = static_cast<uint8_t>(index + civ3::Bytes(p).at<uint8_t>(0).get());
		const uint32_t count = civ3::Bytes(p + 1).at<uint8_t>(0).get() ? civ3::Bytes(p + 1).at<uint8_t>(0).get() : 0x100;
		p += 2;
		const uint32_t bytes = count * 3;
		civ3::Bytes(entries + index * 3).copy_forward(civ3::Bytes(p), bytes);
		index = static_cast<uint8_t>(index + count);
		p += static_cast<int32_t>(bytes);
	}
	const Palette palette = *flc.palette();
	if (!palette.jgl_palette()) palette.make_palette();
	civ3::drawing_palette(palette).set_entries(entries, 0, Palette::entries);
	return 0;
}
// delta_flc(chunk, player, target): FLC's word-oriented delta: for each of
// the chunk's lines, words whose top bits are 11 skip lines (their absolute
// value), one whose top bits are 10 is the line's last byte, and then the
// line's packets: a byte of pixels to skip, then a signed count of words to
// copy, or to fill with one word if negative. The lines are the header's
// width apart, whatever the sprite's pitch. abs and the copies are inlined.
uint32_t civ3::engine::flc_delta_flc(civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer, civ3::Sprite target) {
	auto width = [&]() -> int32_t { return static_cast<int32_t>(flc.header()->width()); };
	gaddr<const uint8_t> p = chunk.ptr().as<const uint8_t>() + static_cast<int32_t>(FlcChunk::data);
	gaddr<uint8_t> line = civ3::drawing_sprite(target).pixels();

	uint16_t lines = civ3::Bytes(p).at<uint16_t>(0).get();
	p += 2;
	while (lines--) {
		uint16_t op;
		for (;;) {
			op = civ3::Bytes(p).at<uint16_t>(0).get();
			p += 2;
			if ((op & 0xC000) != 0xC000) break;
			const auto skip = static_cast<int16_t>(op);
			line += static_cast<int32_t>((static_cast<uint32_t>(skip < 0 ? -skip : skip) & 0xFFFF) * static_cast<uint32_t>(width()));
		}
		if (op & 0x8000) {
			civ3::Bytes(line + width() - 1).at<uint8_t>(0).set(static_cast<uint8_t>(op));
			op = civ3::Bytes(p).at<uint16_t>(0).get();
			p += 2;
		}
		gaddr<uint8_t> dst = line;
		for (uint16_t packets = op; packets--;) {
			dst += civ3::Bytes(p).at<uint8_t>(0).get();
			const auto count = static_cast<int8_t>(civ3::Bytes(p + 1).at<uint8_t>(0).get());
			p += 2;
			if (count < 0) {
				const uint16_t word = civ3::Bytes(p).at<uint16_t>(0).get();
				p += 2;
				// -128 stays -128, and fills nothing.
				for (int32_t k = 0; k < static_cast<int8_t>(-count); ++k, dst += 2) civ3::Bytes(dst).at<uint16_t>(0).set(static_cast<uint16_t>(word));
			} else if (count) {
				const auto bytes = static_cast<uint32_t>(count) * 2;
				copy_packet(dst, p, bytes);
				dst += static_cast<int32_t>(bytes);
				p += static_cast<int32_t>(bytes);
			}
		}
		line += width();
	}
	civ3::drawing_sprite(target).written(1);
	return 0;
}
// black(chunk, player, target): the sprite's width times height of pixels
// cleared, with memset inlined; it asks for the height first.
uint32_t civ3::engine::flc_black(civ3::Flc, FlcChunk, civ3::FlcPlayer, const civ3::Sprite target) {
	const gaddr<uint8_t> pixels = civ3::drawing_sprite(target).pixels();
	const civ3::JglSprite sprite = *target.jgl_sprite();
	const uint32_t height = sprite.height();
	fill(pixels, 0, height * sprite.width());
	civ3::drawing_sprite(target).written(1);
	return 0;
}
// byte_run(chunk, player, target): the header's height of lines, each a
// byte of packet count, which is skipped, then signed counts until the
// header's width of pixels is written: a negative count of bytes to copy, a
// positive one of a byte to repeat. The lines follow each other without the
// sprite's pitch. The copies and fills are inlined.
uint32_t civ3::engine::flc_byte_run(civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer, civ3::Sprite target) {
	gaddr<const uint8_t> p = chunk.ptr().as<const uint8_t>() + static_cast<int32_t>(FlcChunk::data);
	gaddr<uint8_t> dst = civ3::drawing_sprite(target).pixels();

	for (uint32_t lines = flc.header()->height(); lines; --lines) {
		uint32_t left = flc.header()->width();
		p += 1;
		while (left) {
			const auto n = static_cast<int8_t>(civ3::Bytes(p).at<uint8_t>(0).get());
			p += 1;
			int32_t count;
			if (n < 0) {
				// -128 stays -128: a copy of 0xFFFFFF80 bytes.
				count = static_cast<int8_t>(-n);
				if (count < 0) civ3::Bytes(dst).copy_forward(civ3::Bytes(p), static_cast<uint32_t>(count));
				else copy_packet(dst, p, static_cast<uint32_t>(count));
				p += count;
			} else {
				count = n;
				const uint8_t value = civ3::Bytes(p).at<uint8_t>(0).get();
				p += 1;
				fill_packet(dst, value, static_cast<uint32_t>(count));
			}
			dst += count;
			left -= static_cast<uint32_t>(count);
		}
	}
	civ3::drawing_sprite(target).written(1);
	return 0;
}
// fli_copy(chunk, player, target): the chunk's bytes copied over the
// sprite's width times height of pixels, with memcpy inlined; it asks for
// the height first.
uint32_t civ3::engine::flc_fli_copy(civ3::Flc, FlcChunk chunk, civ3::FlcPlayer, civ3::Sprite target) {
	const gaddr<uint8_t> pixels = civ3::drawing_sprite(target).pixels();
	const civ3::JglSprite sprite = *target.jgl_sprite();
	const uint32_t height = sprite.height();
	civ3::Bytes(pixels).copy_forward(civ3::bytes_of(chunk) + FlcChunk::data, height * sprite.width());
	civ3::drawing_sprite(target).written(1);
	return 0;
}
