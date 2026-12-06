//! The engine's FLC decoder: open reads the file into memory and makes
//! the tables of its frames, and decode_frame plays a direction's frames
//! into the player's sprite up to the one asked for, through the chunk
//! handlers, which write the pixels into jgl's sprite.
//!
//! The decoder keeps the original's quirks: COLOR_64 palettes are not
//! scaled from 6 to 8 bits, DELTA_FLI chunks are ignored, the pixels are
//! written without the sprite's pitch, and the frame of a direction's cycle
//! after its last is the ring frame, which leads back to its first.
//!
//! A chunk is named by its offset in the FLC's data; a decode's `target` is
//! the player's cache's sprite of that index, which the first frame decoded
//! goes into, or the player's own sprite for none. An FLC that plays itself
//! has its player taken out of it while it plays.

use civ3_base::Arena;
use civ3_base::x86::divide_error;

use crate::files::{MappedFile, MappedFileRef};
use crate::flc::{
	ByteAt, Flc, FlcChunk, FlcData, FlcHeader, FlcPlayer, FlcRef, Palette, PaletteList, PaletteRef,
	Sprite, with_sprite_pixels,
};
use crate::graphics::surface::delete_palette;
use crate::state::EngineState;

/// The bytes of `flc`: its copy, or its mapped file's view.
fn data<'a>(flcs: &'a Arena<Flc>, files: &'a Arena<MappedFile>, flc: FlcRef) -> &'a [u8] {
	let f = &flcs[flc];
	match f.data.as_ref().expect("the FLC has its data") {
		FlcData::Copy(bytes) => bytes,
		FlcData::View => view(files, f.file.expect("an FLC's view is its file's")),
	}
}

fn view(files: &Arena<MappedFile>, file: MappedFileRef) -> &[u8] {
	files[file]
		.view
		.as_ref()
		.expect("a mapped file has its view")
		.0
		.bytes()
}

/// decode_frame's direction and frame: with frame -1, frame 0 of the
/// direction as it is; else with a direction mask, false for a direction
/// outside it and otherwise the count of the mask's directions below it,
/// and without one, the direction wrapped around, which divides by zero
/// without directions.
fn direction_of(header: &FlcHeader, direction: &mut i32, frame: &mut i32) -> bool {
	if *frame == -1 {
		*frame = 0;
	} else if header.direction_mask != 0 {
		let mask = header.direction_mask;
		if mask & 1 << (*direction & 31) == 0 {
			return false;
		}
		let mut below = 0;
		for i in 0..*direction {
			if mask & 1 << (i & 31) != 0 {
				below += 1;
			}
		}
		*direction = below;
	} else {
		if header.directions == 0 {
			divide_error("Flc::decode_frame");
		}
		*direction %= i32::from(header.directions);
	}
	true
}

/// The sprite a decode writes: the player's cache's sprite `target`, or its
/// own.
fn target_sprite(player: &FlcPlayer, target: Option<u32>) -> &Sprite {
	match target {
		Some(i) => &player.cache.as_ref().expect("a target is a cached sprite")[i as usize],
		None => &player.sprite,
	}
}

/// A byte of `bytes` at `at`, or none past their end.
fn byte(bytes: &[u8], at: usize) -> Option<u8> {
	bytes.get(at).copied()
}

/// A little-endian word of `bytes` at `at`, or none past their end.
fn word(bytes: &[u8], at: usize) -> Option<u16> {
	Some(u16::from_le_bytes([byte(bytes, at)?, byte(bytes, at + 1)?]))
}

/// The dword of `bytes` at `at`, a chunk's size: 0 past their end, where a
/// walk of corrupt data stays.
fn size_at(bytes: &[u8], at: u32) -> u32 {
	let at = at as usize;
	bytes
		.get(at..at + 4)
		.map_or(0, |b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]))
}

/// `from` written at `at` of `to`, but its bytes past `to`'s end, where
/// corrupt data's counts run the original's writes on into other memory.
pub(crate) fn put_bytes(to: &mut [u8], at: u32, from: &[u8]) {
	let at = at as usize;
	if at < to.len() {
		let n = from.len().min(to.len() - at);
		to[at..at + n].copy_from_slice(&from[..n]);
	}
}

/// `n` bytes of `value` at `at` of `to`, as `put_bytes` keeps them in it.
pub(crate) fn fill_bytes(to: &mut [u8], at: u32, n: u32, value: u8) {
	let at = at as usize;
	if at < to.len() {
		let end = (at + n as usize).min(to.len());
		to[at..end].fill(value);
	}
}

/// A colour chunk's packets at `at` of `bytes` into `entries`, three bytes
/// an entry: each packet's skip and count (0 for 256) of entries replaced
/// at once. A COLOR_64 chunk's entries are loaded as they are, without
/// scaling them to 8 bits. Corrupt data stops at its end, and entries past
/// the 256 are dropped.
pub fn color_entries(bytes: &[u8], at: u32, entries: &mut [u8; 0x300]) {
	let mut p = (at + FlcChunk::data) as usize;
	let Some(packets) = word(bytes, p) else {
		return;
	};
	p += 2;
	let mut index = 0u8;
	for _ in 0..packets {
		let (Some(skip), Some(c)) = (byte(bytes, p), byte(bytes, p + 1)) else {
			return;
		};
		index = index.wrapping_add(skip);
		let count = if c != 0 { u32::from(c) } else { 0x100 };
		p += 2;
		let n = (count * 3) as usize;
		let from = &bytes[p.min(bytes.len())..(p + n).min(bytes.len())];
		put_bytes(entries, u32::from(index) * 3, from);
		if from.len() < n {
			return;
		}
		index = index.wrapping_add(count as u8);
		p += n;
	}
}

/// FLC's word-oriented delta at `at` of `bytes` into `pixels`: for each of
/// the chunk's lines, words whose top bits are 11 skip lines (their
/// absolute value), one whose top bits are 10 is the line's last byte, and
/// then the line's packets: a byte of pixels to skip, then a signed count
/// of words to copy, or to fill with one word if negative. The lines are
/// `width` apart, whatever the sprite's pitch. Corrupt data stops at its
/// end, and writes past the pixels are dropped.
pub fn delta_flc_pixels(bytes: &[u8], at: u32, width: u32, pixels: &mut [u8]) {
	delta_flc_lines(bytes, at, width, pixels);
}

fn delta_flc_lines(bytes: &[u8], at: u32, width: u32, pixels: &mut [u8]) -> Option<()> {
	let mut p = (at + FlcChunk::data) as usize;
	let mut line = 0u32;
	let mut lines = word(bytes, p)?;
	p += 2;
	while lines != 0 {
		lines -= 1;
		let mut op;
		loop {
			op = word(bytes, p)?;
			p += 2;
			if op & 0xc000 != 0xc000 {
				break;
			}
			let skip = i32::from(op as i16);
			let skip = if skip < 0 { -skip } else { skip };
			line += ((skip as u32) & 0xffff) * width;
		}
		if op & 0x8000 != 0 {
			put_bytes(pixels, line + width - 1, &[op as u8]);
			op = word(bytes, p)?;
			p += 2;
		}
		let mut dst = line;
		for _ in 0..op {
			dst += u32::from(byte(bytes, p)?);
			let count = byte(bytes, p + 1)? as i8;
			p += 2;
			if count < 0 {
				let value = [byte(bytes, p)?, byte(bytes, p + 1)?];
				p += 2;
				// -128 stays -128, and fills nothing.
				for _ in 0..i32::from((count as i32).wrapping_neg() as i8) {
					put_bytes(pixels, dst, &value);
					dst += 2;
				}
			} else if count != 0 {
				let n = (count as u32 * 2) as usize;
				let from = bytes.get(p..p + n)?;
				put_bytes(pixels, dst, from);
				dst += n as u32;
				p += n;
			}
		}
		line += width;
	}
	Some(())
}

/// The whole frame, run-length encoded, at `at` of `bytes` into `pixels`:
/// `height` lines, each a byte of packet count, which is skipped, then
/// signed counts until `width` pixels are written: a negative count of
/// bytes to copy, a positive one of a byte to repeat. The lines follow each
/// other without the sprite's pitch. The original negates a count of -128
/// in its byte, which leaves -128, a copy of 0xffffff80 bytes that runs off
/// the pixels until it faults; this copies 128, as the FLIC format means.
/// Corrupt data stops at its end, and writes past the pixels are dropped.
pub fn byte_run_pixels(bytes: &[u8], at: u32, width: u32, height: u32, pixels: &mut [u8]) {
	byte_run_lines(bytes, at, width, height, pixels);
}

fn byte_run_lines(bytes: &[u8], at: u32, width: u32, height: u32, pixels: &mut [u8]) -> Option<()> {
	let mut p = (at + FlcChunk::data) as usize;
	let mut dst = 0u32;
	for _ in 0..height {
		let mut left = width;
		p += 1;
		while left != 0 {
			let n = byte(bytes, p)? as i8;
			p += 1;
			let count: u32;
			if n < 0 {
				count = (i32::from(n)).unsigned_abs();
				let size = count as usize;
				let from = &bytes[p.min(bytes.len())..(p + size).min(bytes.len())];
				put_bytes(pixels, dst, from);
				if from.len() < size {
					return None;
				}
				p += size;
			} else {
				count = n as u32;
				let value = byte(bytes, p)?;
				p += 1;
				fill_bytes(pixels, dst, count, value);
			}
			dst += count;
			left -= count;
		}
	}
	Some(())
}

impl Flc {
	/// The constructor: the player base's, then the FLC's vtable and its
	/// fields cleared.
	pub fn new() -> Self {
		let mut player = FlcPlayer::new();
		player.vtable = civ3_base::vtable!(flc_vtable);
		Self {
			player,
			load_flags: 0,
			file: None,
			owned_6c: None,
			owned_70: None,
			owned_5c: None,
			owned_60: None,
			owned_64: None,
			owned_68: None,
			palette: None,
			own_palette: None,
			data: None,
			header: None,
			file_size: 0,
			directions: None,
			frames: None,
			..Self::default()
		}
	}

	/// The destructor (0x004c8c80): its close, then its base's, the FLC
	/// player's, inlined: the player's vtable and release, and its sprite's
	/// destructor.
	pub fn destruct(es: &mut EngineState, flc: FlcRef) {
		Flc::close(es, flc);
		let mut player = std::mem::take(&mut es.flcs[flc].player);
		player.vtable = civ3_base::vtable!(flc_player_vtable);
		player.destruct(es);
		es.flcs[flc].player = player;
	}

	/// Its vtable's slot 1, the deleting destructor (0x004c8cf0): the
	/// destructor, then the FLC freed where the flags' bit 0 is set.
	pub fn delete_with(es: &mut EngineState, flc: FlcRef, flags: u32) {
		Flc::destruct(es, flc);
		if flags & 1 != 0 {
			es.flcs.remove(flc);
		}
	}

	/// delta_fli(chunk, player, target): FLI's byte-oriented delta, which
	/// the decoder ignores. The linker folded it with other classes' methods
	/// that return 0 and take three arguments, so it is in their vtables
	/// too.
	pub fn delta_fli(chunk: ByteAt, player: &mut FlcPlayer, target: Option<u32>) -> u32 {
		0
	}

	/// The file, its data and tables, and the objects the FLC owns deleted,
	/// and its fields cleared; the palette it loads is only forgotten. The
	/// callers discard what the original leaves in EAX.
	pub fn close(es: &mut EngineState, flc: FlcRef) {
		es.flcs[flc].palette = None;
		if let Some(file) = es.flcs[flc].file {
			MappedFile::scalar_deleting_destructor(es, file, 1);
			let f = &mut es.flcs[flc];
			f.file = None;
			f.data = None;
		}
		let f = &mut es.flcs[flc];
		// Deleted through slot 3 of their vtables, where there were any:
		// nothing makes one.
		for object in [f.owned_6c, f.owned_70].into_iter().flatten() {
			match object {}
		}
		if let Some(p) = es.flcs[flc].owned_64 {
			delete_palette(es, p);
			es.flcs[flc].owned_64 = None;
		}
		if let Some(p) = es.flcs[flc].owned_68 {
			delete_palette(es, p);
			es.flcs[flc].owned_68 = None;
		}
		let f = &mut es.flcs[flc];
		// Through slot 0 of theirs.
		for object in [f.owned_5c, f.owned_60].into_iter().flatten() {
			match object {}
		}
		if let Some(p) = es.flcs[flc].own_palette {
			delete_palette(es, p);
			es.flcs[flc].own_palette = None;
		}
		let f = &mut es.flcs[flc];
		if f.data.is_some() {
			f.data = None;
		}
		if f.directions.is_some() {
			f.directions = None;
		}
		if f.frames.is_some() {
			f.frames = None;
		}
		f.load_flags = 0;
		f.header = None;
		f.file_size = 0;
	}

	/// Its header, at the start of its data.
	pub fn header_of(es: &EngineState, flc: FlcRef) -> FlcHeader {
		let at = es.flcs[flc].header.expect("the FLC has its header").0 as usize;
		FlcHeader::read(&data(&es.flcs, &es.mapped_files, flc)[at..])
	}

	/// The player's next frame decoded from its chunk, into `target`'s
	/// sprite or the player's own; after the ring frame, the cycle starts
	/// again at the direction's second frame. The original returns the
	/// player's sprite.
	pub fn next_frame(
		es: &mut EngineState,
		flc: FlcRef,
		player: &mut FlcPlayer,
		target: Option<u32>,
	) {
		player.frame += 1;
		let chunk = player.chunk.expect("a playing player has its chunk");
		Flc::chunk(es, flc, chunk, player, target);
		if player.frame as u32 == u32::from(Flc::header_of(es, flc).frames_per_direction) {
			player.chunk = Some(
				first_frame(es, flc, player.direction)
					.expect("the player's direction is one of the table's"),
			);
			player.frame = 0;
		}
		let at = player.chunk.expect("its chunk").0;
		let size = size_at(data(&es.flcs, &es.mapped_files, flc), at);
		player.chunk = Some(ByteAt(at + size));
	}

	/// The frame cleared: the sprite's width times height of pixels, which
	/// asks for the height first.
	pub fn black(
		es: &mut EngineState,
		chunk: ByteAt,
		player: &mut FlcPlayer,
		target: Option<u32>,
	) -> u32 {
		let sprite = target_sprite(player, target)
			.jgl_sprite
			.expect("a decoded sprite has its jgl sprite");
		let height = es.jgl_state.sprites[sprite].get_height();
		let n = (height * es.jgl_state.sprites[sprite].get_width()) as usize;
		with_sprite_pixels(&mut es.jgl_state, sprite, |pixels| pixels[..n].fill(0));
		es.jgl_state.sprites[sprite].written(1);
		0
	}

	/// index(directions, frames): the tables of the frames, of the counts'
	/// low words. Each direction has `frames` frames and the ring frame,
	/// but for the last, whose ring frame is not looked for: `directions`
	/// gets each one's first, and `frames` the others, the ring frames left
	/// out. A frame is the next chunk of the frame type, past chunks of
	/// others. Where corrupt data's walk runs past the data, or stays on a
	/// chunk of no size that is no frame (where the original runs on past
	/// the data, or forever), the walk ends, and the directions it did not
	/// reach start at the data's end, where decoding finds nothing.
	pub fn index(es: &mut EngineState, flc: FlcRef, direction_count: u32, frame_count: u32) -> u32 {
		let directions = direction_count & 0xffff;
		let frames = frame_count & 0xffff;
		if es.flcs[flc].data.is_none() {
			return Flc::not_loaded;
		}
		let bytes = data(&es.flcs, &es.mapped_files, flc);
		let mut firsts = vec![ByteAt::default(); directions as usize];
		let mut others = vec![ByteAt::default(); (directions * frames) as usize];
		let oframe1 = Flc::header_of(es, flc).oframe1;
		let mut p = oframe1;
		let mut k = 0usize;
		'walk: for d in 0..directions {
			firsts[d as usize] = ByteAt(p);
			for f in 0..=frames {
				if f == frames && d == directions - 1 {
					break;
				}
				loop {
					let size = size_at(bytes, p);
					let Some(chunk) = FlcChunk::read(bytes, p + size) else {
						firsts[d as usize + 1..].fill(ByteAt(bytes.len() as u32));
						break 'walk;
					};
					p += size;
					if chunk.r#type == FlcChunk::frame {
						break;
					}
					if size == 0 {
						firsts[d as usize + 1..].fill(ByteAt(bytes.len() as u32));
						break 'walk;
					}
				}
				if f != frames {
					others[k] = ByteAt(p);
					k += 1;
				}
			}
		}
		let f = &mut es.flcs[flc];
		f.directions = Some(firsts);
		f.frames = Some(others);
		Flc::ok
	}

	/// open(path, flags, palette, mode): the FLC file at `source` loaded
	/// (load's flags), its frames indexed, and the FLC set up to play
	/// itself, with Flc::cache the player's cache. The palette that the
	/// colour chunks load is `palette`, or with Flc::own_palette_mode one of
	/// the FLC's own (and `palette` must be none), or with Flc::from_list a
	/// new one added to the engine's palette list. Anything that fails
	/// closes the FLC. Every caller gives a path; without one the original
	/// indexes the FLC loaded before again.
	pub fn open(
		es: &mut EngineState,
		flc: FlcRef,
		source: &[u8],
		open_flags: u32,
		palette: Option<PaletteRef>,
		palette_mode: u32,
	) -> u32 {
		let flags = open_flags;
		let mode = palette_mode & 0xff;
		let fail = |es: &mut EngineState, r: u32| {
			Flc::close(es, flc);
			r
		};
		let mut palette = palette;
		Flc::close(es, flc);
		if let Some(file) = es.flcs[flc].file {
			MappedFile::scalar_deleting_destructor(es, file, 1);
			es.flcs[flc].file = None;
		}
		let file = es.mapped_files.insert(MappedFile::new());
		es.flcs[flc].file = Some(file);
		if es.mapped_files[file]
			.open(&mut es.search_paths, source, MappedFile::sequential)
			.is_none()
		{
			return fail(es, Flc::not_found);
		}
		if mode & Flc::own_palette_mode != 0 {
			if palette.is_some() {
				return fail(es, Flc::has_palette);
			}
			let own = match es.flcs[flc].own_palette {
				Some(own) => own,
				None => {
					let own = es.palettes.insert(Palette::new());
					es.flcs[flc].own_palette = Some(own);
					own
				}
			};
			palette = Some(own);
			Palette::make_palette(es, own);
		} else if mode & Flc::from_list != 0 {
			if let Some(own) = es.flcs[flc].own_palette {
				delete_palette(es, own);
				es.flcs[flc].own_palette = None;
			}
			// The palette list's add, which open inlines.
			es.palette_list.made = None;
			PaletteList::add(es, 0);
			let made = es
				.palette_list
				.made
				.expect("the palette list's add makes a palette");
			palette = Some(made);
			Palette::make_palette(es, made);
			es.flc_list_palette = Some(made);
		}
		es.flcs[flc].palette = palette;
		let r = Flc::load(es, flc, flags);
		if r != 0 {
			return fail(es, r);
		}
		if es.flcs[flc].data.is_none() {
			return fail(es, Flc::not_loaded);
		}
		let header = Flc::header_of(es, flc);
		let r = Flc::index(
			es,
			flc,
			u32::from(header.directions),
			u32::from(header.frames_per_direction),
		);
		if r != 0 {
			return fail(es, r);
		}
		let mut player = std::mem::take(&mut es.flcs[flc].player);
		player.attach(es, Some(flc), flags & Flc::cache);
		es.flcs[flc].player = player;
		Flc::ok
	}

	/// decode_frame(direction, frame, player, target): the player at `frame`
	/// of `direction`, the frames from its last decoded, or from the
	/// direction's first if the direction changed, decoded into the
	/// player's sprite (the first of them into `target`'s, if given). With a
	/// direction mask, a direction outside it gives none and the others
	/// count the mask's directions below them; without one, the direction
	/// wraps around. The frame wraps around too; frame -1 is frame 0 of the
	/// direction as it is given, neither masked nor wrapped. Whether there
	/// was a header (the original returns the player's sprite, or 0).
	pub fn decode_frame(
		es: &mut EngineState,
		flc: FlcRef,
		direction_index: u32,
		frame_index: u32,
		player: &mut FlcPlayer,
		target: Option<u32>,
	) -> bool {
		let mut direction = direction_index as i32;
		let mut frame = frame_index as i32;
		if es.flcs[flc].header.is_none() {
			return false;
		}
		let header = Flc::header_of(es, flc);
		if !direction_of(&header, &mut direction, &mut frame) {
			return false;
		}
		if header.frames_per_direction == 0 {
			divide_error("Flc::decode_frame");
		}
		let wanted = frame % i32::from(header.frames_per_direction);
		if player.direction != direction {
			// A direction past the table, which a corrupt mask counts to, is
			// none (the original reads its first frame past the table).
			let Some(chunk) = first_frame(es, flc, direction) else {
				return false;
			};
			player.direction = direction;
			player.frame = 0;
			player.chunk = Some(chunk);
			Flc::chunk(es, flc, chunk, player, target);
			let size = size_at(data(&es.flcs, &es.mapped_files, flc), chunk.0);
			player.chunk = Some(ByteAt(chunk.0 + size));
		}
		while player.frame != wanted {
			Flc::next_frame(es, flc, player, None);
		}
		true
	}

	/// chunk(chunk, player, target): one chunk decoded into `target`'s
	/// sprite, or the player's own; a frame's chunks one after the other.
	/// While the player has a cache and is at the first frame of its
	/// direction, each of the frame's chunks copies the cached sprite
	/// instead, unless there is a target. The handler's result, or 0.
	pub fn chunk(
		es: &mut EngineState,
		flc: FlcRef,
		chunk: ByteAt,
		player: &mut FlcPlayer,
		target: Option<u32>,
	) -> u32 {
		let Some(header) = FlcChunk::read(data(&es.flcs, &es.mapped_files, flc), chunk.0) else {
			// Past the data of a corrupt file: nothing to decode.
			return 0;
		};
		match header.r#type {
			FlcChunk::color_256 | FlcChunk::color_64 => return Flc::color(es, flc, chunk),
			FlcChunk::delta_flc => return Flc::delta_flc(es, flc, chunk, player, target),
			FlcChunk::delta_fli => return Flc::delta_fli(chunk, player, target),
			FlcChunk::black => return Flc::black(es, chunk, player, target),
			FlcChunk::byte_run => return Flc::byte_run(es, flc, chunk, player, target),
			FlcChunk::fli_copy => return Flc::fli_copy(es, flc, chunk, player, target),
			FlcChunk::frame => {}
			_ => return 0,
		}
		let mut sub = chunk.0 + FlcChunk::frame_header;
		for _ in 0..i32::from(header.count) {
			if player.cache.is_some() && player.frame == 0 && target.is_none() {
				let FlcPlayer {
					sprite,
					cache,
					direction,
					..
				} = player;
				let cached = &cache.as_ref().expect("its cache")[*direction as u32 as usize];
				sprite.copy(es, Some(cached));
			} else {
				Flc::chunk(es, flc, ByteAt(sub), player, target);
			}
			sub += size_at(data(&es.flcs, &es.mapped_files, flc), sub);
		}
		0
	}

	/// color(chunk): a palette chunk loaded into the FLC's palette, if it has
	/// one: its entries read, then the chunk's packets (`color_entries`),
	/// then all of them written back, its jgl palette made first where it
	/// has none. The original copies the entries 16 bytes at a time with
	/// movdqu where the CPU-info library at start-up found SSE2, and by
	/// dwords and bytes otherwise: the same bytes.
	pub fn color(es: &mut EngineState, flc: FlcRef, chunk: ByteAt) -> u32 {
		let Some(palette) = es.flcs[flc].palette else {
			return 0;
		};
		let mut entries = [0u8; Palette::entries as usize * 3];
		if let Some(colours) = es.palettes[palette].jgl_palette {
			es.jgl_state.palettes[colours].get_entries(&mut entries, 0, Palette::entries);
		}
		color_entries(data(&es.flcs, &es.mapped_files, flc), chunk.0, &mut entries);
		if es.palettes[palette].jgl_palette.is_none() {
			Palette::make_palette(es, palette);
		}
		let colours = es.palettes[palette]
			.jgl_palette
			.expect("the palette has its jgl palette");
		es.jgl_state.palettes[colours].set_entries(&entries, 0, Palette::entries);
		0
	}

	/// delta_flc(chunk, player, target): `delta_flc_pixels`, the lines the
	/// header's width apart.
	pub fn delta_flc(
		es: &mut EngineState,
		flc: FlcRef,
		chunk: ByteAt,
		player: &mut FlcPlayer,
		target: Option<u32>,
	) -> u32 {
		let width = u32::from(Flc::header_of(es, flc).width);
		let sprite = target_sprite(player, target)
			.jgl_sprite
			.expect("a decoded sprite has its jgl sprite");
		let bytes = data(&es.flcs, &es.mapped_files, flc);
		with_sprite_pixels(&mut es.jgl_state, sprite, |pixels| {
			delta_flc_pixels(bytes, chunk.0, width, pixels)
		})
		.expect("a decoded sprite has its pixels");
		es.jgl_state.sprites[sprite].written(1);
		0
	}

	/// byte_run(chunk, player, target): `byte_run_pixels`, of the header's
	/// width and height.
	pub fn byte_run(
		es: &mut EngineState,
		flc: FlcRef,
		chunk: ByteAt,
		player: &mut FlcPlayer,
		target: Option<u32>,
	) -> u32 {
		let header = Flc::header_of(es, flc);
		let sprite = target_sprite(player, target)
			.jgl_sprite
			.expect("a decoded sprite has its jgl sprite");
		let bytes = data(&es.flcs, &es.mapped_files, flc);
		with_sprite_pixels(&mut es.jgl_state, sprite, |pixels| {
			byte_run_pixels(
				bytes,
				chunk.0,
				u32::from(header.width),
				u32::from(header.height),
				pixels,
			)
		})
		.expect("a decoded sprite has its pixels");
		es.jgl_state.sprites[sprite].written(1);
		0
	}

	/// fli_copy(chunk, player, target): the chunk's bytes copied over the
	/// sprite's width times height of pixels, which asks for the height
	/// first.
	pub fn fli_copy(
		es: &mut EngineState,
		flc: FlcRef,
		chunk: ByteAt,
		player: &mut FlcPlayer,
		target: Option<u32>,
	) -> u32 {
		let sprite = target_sprite(player, target)
			.jgl_sprite
			.expect("a decoded sprite has its jgl sprite");
		let height = es.jgl_state.sprites[sprite].get_height();
		let n = (height * es.jgl_state.sprites[sprite].get_width()) as usize;
		let bytes = data(&es.flcs, &es.mapped_files, flc);
		// A corrupt chunk shorter than the frame copies what it has.
		let from = ((chunk.0 + FlcChunk::data) as usize).min(bytes.len());
		let from = &bytes[from..(from + n).min(bytes.len())];
		with_sprite_pixels(&mut es.jgl_state, sprite, |pixels| {
			put_bytes(&mut pixels[..n], 0, from)
		})
		.expect("a decoded sprite has its pixels");
		es.jgl_state.sprites[sprite].written(1);
		0
	}

	/// load(flags): the open file's bytes as the FLC's data, the file's view
	/// itself or (with Flc::copy) a copy, and the header checked: FLC's
	/// magic and 8 bits a pixel. A file of another creator than Civ3 is
	/// always copied, and its copy gets the header fields of one direction
	/// of all its frames.
	pub fn load(es: &mut EngineState, flc: FlcRef, flags: u32) -> u32 {
		let Some(file) = es.flcs[flc].file else {
			return Flc::not_loaded;
		};
		// GetFileSize of the file that open measured.
		es.flcs[flc].file_size = es.mapped_files[file].file_size;
		es.flcs[flc].header = Some(ByteAt(0));
		let header = FlcHeader::read(view(&es.mapped_files, file));
		if header.magic != FlcHeader::flc_magic {
			return Flc::not_flc;
		}
		if header.depth != 8 {
			return Flc::not_8_bits;
		}
		let civ3_file = header.creator == FlcHeader::civ3_creator;
		if civ3_file && flags & Flc::copy == 0 {
			let f = &mut es.flcs[flc];
			f.data = Some(FlcData::View);
			f.header = Some(ByteAt(0));
			return Flc::ok;
		}
		let size = es.flcs[flc].file_size as usize;
		let bytes = view(&es.mapped_files, file);
		let mut copy = bytes[..size.min(bytes.len())].to_vec();
		// The file was there on entry, so the original's null check before
		// its deleting destructor always passes.
		MappedFile::scalar_deleting_destructor(es, file, 1);
		es.flcs[flc].file = None;
		es.flcs[flc].header = Some(ByteAt(0));
		if !civ3_file {
			let mut made = FlcHeader::read(&copy);
			made.civ3_58 = FlcHeader::made_up_58;
			made.frames_per_direction = made.frames;
			made.directions = 1;
			made.civ3_5c = 0;
			made.left = 0;
			made.top = 0;
			made.sprite_width = made.width;
			made.sprite_height = made.height;
			made.creator = FlcHeader::civ3_creator;
			made.write(&mut copy);
		}
		es.flcs[flc].data = Some(FlcData::Copy(copy));
		Flc::ok
	}
}

/// The first frame of `direction`, from the directions' table, or none
/// past it.
fn first_frame(es: &EngineState, flc: FlcRef, direction: i32) -> Option<ByteAt> {
	es.flcs[flc]
		.directions
		.as_ref()
		.expect("an indexed FLC has its tables")
		.get(direction as u32 as usize)
		.copied()
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn byte_runs() {
		// A line of 4: a count of -128 copies 128 bytes, those past the
		// pixels dropped; the next line's data is cut short.
		let mut chunk = vec![0u8; 6];
		chunk.extend([0, 0x80]);
		chunk.extend((0..128).map(|b| b as u8));
		chunk.extend([0, 3, 9]);
		let mut pixels = [0xaau8; 8];
		byte_run_pixels(&chunk, 0, 4, 3, &mut pixels);
		assert_eq!(pixels, [0, 1, 2, 3, 4, 5, 6, 7]);
		let mut pixels = [0xaau8; 4];
		byte_run_pixels(&[0, 0, 0, 0, 0, 0, 0, 2, 7, 0xfe], 0, 4, 1, &mut pixels);
		assert_eq!(pixels, [7, 7, 0xaa, 0xaa]);
	}

	#[test]
	fn deltas_and_colours_stop_at_their_ends() {
		// One line: a packet skipping 3, copying 2 words past the pixels' 6.
		let chunk = [0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 3, 2, 1, 2, 3, 4];
		let mut pixels = [0u8; 6];
		delta_flc_pixels(&chunk, 0, 6, &mut pixels);
		assert_eq!(pixels, [0, 0, 0, 1, 2, 3]);
		let mut pixels = [0u8; 6];
		delta_flc_pixels(&chunk[..13], 0, 6, &mut pixels);
		assert_eq!(pixels, [0; 6]);
		// Two packets: 255 entries from 0, then 2 from 255, past the 256.
		let mut chunk = vec![0, 0, 0, 0, 0, 0, 2, 0, 0, 255];
		chunk.extend((0..255 * 3).map(|b| b as u8));
		chunk.extend([0, 2, 1, 2, 3, 4, 5, 6]);
		let mut entries = [0u8; 0x300];
		color_entries(&chunk, 0, &mut entries);
		assert_eq!(&entries[0x2fd..], &[1, 2, 3]);
		assert_eq!(entries[0x2fc], (0x2fc % 256) as u8);
	}

	#[test]
	fn a_walk_of_no_size_ends() {
		let mut es = Box::new(EngineState::new());
		// Directions of 2 frames each; the first frame chunk is followed by
		// a chunk of size 0 that is no frame.
		let mut bytes = vec![0u8; 0x80];
		let mut header = FlcHeader::read(&bytes);
		header.oframe1 = 0x80;
		header.directions = 2;
		header.frames_per_direction = 2;
		header.write(&mut bytes);
		bytes.extend([16, 0, 0, 0, 0xfa, 0xf1, 0, 0]);
		bytes.extend([0; 8]);
		bytes.extend([0, 0, 0, 0, 4, 0, 0, 0]);
		let flc = es.flcs.insert(Flc::new());
		let end = bytes.len() as u32;
		es.flcs[flc].data = Some(FlcData::Copy(bytes));
		es.flcs[flc].header = Some(ByteAt(0));
		assert_eq!(Flc::index(&mut es, flc, 2, 2), Flc::ok);
		assert_eq!(
			es.flcs[flc].directions.as_deref(),
			Some(&[ByteAt(0x80), ByteAt(end)][..])
		);
		assert!(FlcChunk::read(&[0; 7], 0).is_none());
	}
}
