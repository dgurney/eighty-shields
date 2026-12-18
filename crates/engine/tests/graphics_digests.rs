//! Reference digests for the engine's drawing: FNV-1a 64 digests of the
//! pixels and palettes produced by `Buffer::load_pcx`, `FlicAnim::load` with
//! `FlicSprite::seek_anim`, `Sprite::extract_8`, dotted line drawing, and
//! `load_civ3_color_tables` on the GOG Complete install. An FLC digest hashes
//! its frames' digests (each as 8 little-endian bytes) in decode order.
//! PCX files are decoded by the run decoders alone, since full surface
//! reads construct link tables via the engine's file and region code.
//! Install tests skip without `CIV3_DIR`.

use std::path::{Path, PathBuf};

use civ3_base::Handle;
use civ3_core::hash::fnv1a64;
use civ3_engine::drawing::BitmapInfo;
use civ3_engine::flc::{
	ByteAt, Civ3Palette, Civ3PaletteRef, FlcData, FlcHeader, FlicAnim, Sprite, with_sprite_pixels,
};
use civ3_engine::graphics::pcx::decode_runs;
use civ3_engine::graphics::shade_tables::make_tables;
use civ3_engine::pcx::{Buffer, JglBuffer, PcxHeader, with_surface_pixels};
use civ3_engine::state::EngineState;
use civ3_jgl::graphsy::JglSystem;

const FNV_BASIS: u64 = 0xcbf2_9ce4_8422_2325;

/// The install's file at `relative`, its components matched without case,
/// as the game's file system finds them; none without CIV3_DIR.
fn install_file(relative: &str) -> Option<Vec<u8>> {
	let root = PathBuf::from(std::env::var_os("CIV3_DIR")?);
	let mut path = root;
	for part in relative.split('/') {
		let exact = path.join(part);
		path = if exact.exists() {
			exact
		} else {
			let found = std::fs::read_dir(&path)
				.ok()?
				.flatten()
				.find(|e| e.file_name().to_string_lossy().eq_ignore_ascii_case(part))?;
			found.path()
		};
	}
	Some(std::fs::read(Path::new(&path)).expect("an install file reads"))
}

/// An 8-bit PCX decoded as the 8-bit decoder does into a jgl surface of
/// its size, whose rows are its width rounded up to 4 bytes: the pixels.
fn decode_pcx8(file: &[u8], first: u32) -> (u32, u32, Vec<u8>) {
	let h = PcxHeader::read(file);
	let width = u32::from(h.xmax) - u32::from(h.xmin) + 1;
	let height = u32::from(h.ymax) - u32::from(h.ymin) + 1;
	let line =
		u32::from(h.planes) * u32::from(h.bytes_per_line) * (8 / u32::from(h.bits_per_pixel));
	let pitch = (width + 3) & !3;
	let mut pixels = vec![0u8; (pitch * height) as usize];
	decode_runs(
		&file[PcxHeader::SIZE as usize..],
		&mut pixels,
		0,
		line,
		line * height,
		first,
		1,
		pitch,
		|pixels, at, b, n| pixels[at as usize..(at + n) as usize].fill(b as u8),
	);
	(width, height, pixels)
}

#[test]
fn pcx_pixels_and_palettes() {
	// (file, first, the pixels' digest, the palette's where the file's
	// trailer loads all 256 entries)
	let cases = [
		(
			"Art/title.pcx",
			0,
			0x70a7_9c91_7789_5053u64,
			Some(0x08e8_fbf7_79b9_c81bu64),
		),
		(
			"Art/Terrain/xtgc.pcx",
			0,
			0xc5ad_e617_cad3_c694,
			Some(0xc3de_983a_7aab_4ff3),
		),
		(
			"Conquests/Art/cursor.pcx",
			0,
			0x341f_7049_fff1_bf10,
			Some(0x6fc1_d249_1862_a66d),
		),
		(
			"Art/Units/Palettes/ntp00.pcx",
			10,
			0x7033_2dfc_889c_29c7,
			None,
		),
		(
			"Art/ExplosionPalette.pcx",
			0,
			0x2094_3105_4f01_4538,
			Some(0x33f0_06ae_7e53_3f23),
		),
		("Art/palette.pcx", 0, 0xad78_2cb2_cb48_061e, None),
		(
			"Conquests/Art/resources.pcx",
			0,
			0xec90_d64f_aa26_4be1,
			Some(0x6444_2c14_53a8_2ef3),
		),
	];
	for (name, first, pixels_digest, palette_digest) in cases {
		let Some(file) = install_file(name) else {
			return;
		};
		let (_, _, pixels) = decode_pcx8(&file, first);
		assert_eq!(
			fnv1a64(&pixels, FNV_BASIS),
			pixels_digest,
			"{name}'s pixels"
		);
		if let Some(digest) = palette_digest {
			let trailer = &file[file.len() - 0x300..];
			assert_eq!(fnv1a64(trailer, FNV_BASIS), digest, "{name}'s palette");
		}
	}
}

#[test]
fn explosion_shade_tables() {
	let Some(file) = install_file("Art/ExplosionPalette.pcx") else {
		return;
	};
	let rgb: [u8; 0x300] = file[file.len() - 0x300..].try_into().unwrap();
	let tables = make_tables(Some(&rgb));
	assert_eq!(tables.len(), 31 << 15);
	let bytes: Vec<u8> = tables.iter().flat_map(|v| v.to_le_bytes()).collect();
	assert_eq!(fnv1a64(&bytes, FNV_BASIS), 0x8900_2b33_eb1c_7cad);
}

/// An FLC of the file's bytes, set up as `FlicAnim::load` sets it up after its
/// file's load: the bytes copied (with the header that load makes up for
/// another creator's file), a palette of its own made, its frames indexed
/// and its player attached, of a cache where `cache` asks.
fn open_flc(es: &mut EngineState, mut bytes: Vec<u8>, cache: u32) -> civ3_engine::flc::FlicAnimRef {
	let mut header = FlcHeader::read(&bytes);
	if header.creator != FlcHeader::CIV3_CREATOR {
		header.extension_size = FlcHeader::EXTENSION_SIZE;
		header.frames_per_direction = header.frames;
		header.directions = 1;
		header.extension_reserved = 0;
		header.left = 0;
		header.top = 0;
		header.sprite_width = header.width;
		header.sprite_height = header.height;
		header.creator = FlcHeader::CIV3_CREATOR;
		header.write(&mut bytes);
	}
	let flc = es.flcs.insert(FlicAnim::new());
	let palette = es.palettes.insert(Civ3Palette::new());
	es.flcs[flc].own_palette = Some(palette);
	Civ3Palette::init(es, palette);
	let f = &mut es.flcs[flc];
	f.palette = Some(palette);
	f.file_size = bytes.len() as u32;
	f.data = Some(FlcData::Copy(bytes));
	f.header = Some(ByteAt(0));
	assert_eq!(
		FlicAnim::setup_anim_positions(
			es,
			flc,
			u32::from(header.directions),
			u32::from(header.frames_per_direction)
		),
		0
	);
	let mut player = std::mem::take(&mut es.flcs[flc].player);
	player.init(es, Some(flc), cache);
	es.flcs[flc].player = player;
	flc
}

fn sprite_digest(es: &mut EngineState, sprite: &Sprite) -> u64 {
	let graphics = sprite.jgl_sprite.unwrap();
	let n =
		(es.jgl_state.sprites[graphics].width() * es.jgl_state.sprites[graphics].height()) as usize;
	with_sprite_pixels(&mut es.jgl_state, graphics, |p| fnv1a64(&p[..n], FNV_BASIS)).unwrap()
}

fn entries_digest(es: &EngineState, palette: Option<Civ3PaletteRef>) -> u64 {
	let mut buf = [0u8; 768];
	if let Some(colours) = palette.and_then(|p| es.palettes[p].jgl_palette) {
		es.jgl_state.palettes[colours].get_entries(&mut buf, 0, 256);
	}
	fnv1a64(&buf, FNV_BASIS)
}

#[test]
fn flc_frames() {
	// (file, cache, directions and frames past the header's decoded,
	// decodes that found no direction, the frames' digest, the palette's,
	// and the sprite's origin and size).
	let cases = [
		(
			"Art/Units/warrior/warriorRun.flc",
			0,
			1,
			3,
			13,
			0xae1c_92e4_b638_5afeu64,
			0x8573_1c95_1d77_51f9u64,
			(92, 79, 240, 240),
		),
		(
			"Art/Units/warrior/warriorDefault.flc",
			FlicAnim::CACHE,
			0,
			2,
			0,
			0xb5b2_03a7_9f24_06b2,
			0x8573_1c95_1d77_51f9,
			(93, 82, 240, 240),
		),
		(
			"Art/Units/warrior/warriorDefault.flc",
			0,
			0,
			1,
			0,
			0x911e_e0bb_dee1_7dea,
			0x8573_1c95_1d77_51f9,
			(93, 82, 240, 240),
		),
		(
			"Art/RankView/warrior_scratch.flc",
			0,
			2,
			2,
			0,
			0xf9da_211f_a250_ccbc,
			0xc178_9d17_227f_da6d,
			(38, 76, 246, 285),
		),
		(
			"civ3PTW/Art/Units/Tactical Nuke/tact trail.flc",
			0,
			2,
			1,
			44,
			0xfb61_991b_759f_20b2,
			0x73c1_5dc0_9d58_5f30,
			(158, 8, 340, 340),
		),
		(
			"Art/Units/Tactical Nuke/Tact_AttackA.flc",
			0,
			0,
			1,
			0,
			0xcf02_087d_36f9_4333,
			0x230e_c28f_7367_2c29,
			(115, 72, 240, 240),
		),
		(
			"Art/Flics/dip_f_0.flc",
			0,
			0,
			1,
			0,
			0x7c52_dd4a_3171_daac,
			0x5c4d_1d09_ab7a_4a4e,
			(0, 0, 61, 146),
		),
		(
			"Conquests/Conquests/Napoleonic Europe/Art/Flics/denmark_T.flc",
			0,
			0,
			1,
			0,
			0xce05_2f42_54ca_191f,
			0x3474_84ed_334f_52d6,
			(0, 0, 200, 240),
		),
	];
	let mut es = Box::new(EngineState::new());
	for (
		name,
		cache,
		extra_directions,
		extra_frames,
		nones_expected,
		digest,
		palette_digest,
		placed,
	) in cases
	{
		let Some(file) = install_file(name) else {
			return;
		};
		let flc = open_flc(&mut es, file, cache);
		let header = FlicAnim::header_of(&es, flc);
		let directions = u32::from(header.directions).max(1);
		let mut all = FNV_BASIS;
		let mut nones = 0;
		for d in 0..directions + extra_directions {
			for f in 0..u32::from(header.frames_per_direction) + extra_frames {
				let mut player = std::mem::take(&mut es.flcs[flc].player);
				let found = player.seek_anim(&mut es, d, f, None);
				es.flcs[flc].player = player;
				if !found {
					nones += 1;
					continue;
				}
				let sprite = es.flcs[flc].player.sprite.clone();
				let one = sprite_digest(&mut es, &sprite);
				all = fnv1a64(&one.to_le_bytes(), all);
			}
		}
		let sprite_data = &es.flcs[flc].player.sprite;
		assert_eq!(
			(
				sprite_data.origin_x,
				sprite_data.origin_y,
				sprite_data.width,
				sprite_data.height
			),
			placed,
			"{name}'s sprite"
		);
		assert_eq!(nones, nones_expected, "{name}'s directions not found");
		assert_eq!(all, digest, "{name}'s frames");
		assert_eq!(
			entries_digest(&es, es.flcs[flc].palette),
			palette_digest,
			"{name}'s palette"
		);
		if let Some(cache) = es.flcs[flc].player.cache.clone() {
			let mut cached = FNV_BASIS;
			for sprite in &cache {
				cached = fnv1a64(&sprite_digest(&mut es, sprite).to_le_bytes(), cached);
			}
			assert_eq!(cached, 0xfb81_34b0_276b_7b96, "{name}'s cache");
		}
	}
}

/// An engine surface with a jgl surface of its own, `width` by `height` of
/// `bits`, its pixels 0, as Buffer::init makes one but for its tables.
fn blank(es: &mut EngineState, width: u32, height: u32, bits: u32) -> Buffer {
	let graphics =
		JglSystem::get_buffer_data(&mut es.jgl_state, Some(Handle::from_parts(0, 0)), 1).unwrap();
	assert_eq!(
		JglBuffer::init(&mut es.jgl_state, graphics, width, height, bits, 1),
		0
	);
	let s = &mut es.jgl_state.surfaces[graphics];
	let at = s.get_data_8().unwrap().0 as usize;
	let n = (s.pitch() * height * bits / 8) as usize;
	s.release_data(1);
	with_surface_pixels(&mut es.jgl_state, graphics, |p| p[at..at + n].fill(0));
	Buffer {
		jgl_buffer: Some(graphics),
		..Buffer::default()
	}
}

fn pixels_digest(es: &mut EngineState, buffer: &Buffer, bits: u32) -> u64 {
	let graphics = buffer.jgl_buffer.unwrap();
	let j = &mut es.jgl_state.surfaces[graphics];
	let at = j.get_data_8().unwrap().0 as usize;
	let n = (j.pitch() * j.height() * bits / 8) as usize;
	j.release_data(1);
	with_surface_pixels(&mut es.jgl_state, graphics, |p| {
		fnv1a64(&p[at..at + n], FNV_BASIS)
	})
	.unwrap()
}

#[test]
fn dotted_lines() {
	let mut es = Box::new(EngineState::new());
	let mut s = blank(&mut es, 64, 40, 8);
	s.set_clip_size(&mut es, 4, 3, 56, 34);
	s.dotted_hline(&mut es, 0, 63, 5, 7);
	s.dotted_hline(&mut es, 50, 6, 9, 9);
	s.dotted_vline(&mut es, 10, 0, 39, 7);
	s.dotted_vline(&mut es, 20, 30, 8, 9);
	s.dotted_hline(&mut es, 0, 63, 2, 7);
	s.dotted_vline(&mut es, 61, 0, 39, 7);
	s.dotted_hline(&mut es, 9, 9, 12, 7);
	s.dotted_box(&mut es, 12, 14, 30, 25, 7);
	assert_eq!(pixels_digest(&mut es, &s, 8), 0x843c_fe32_db2f_7a80);
	// A line whose clipped ends are one pixel sets it.
	let mut one = blank(&mut es, 8, 4, 8);
	one.set_clip_size(&mut es, 0, 0, 4, 4);
	one.dotted_hline(&mut es, 3, 7, 1, 5);
	let graphics = one.jgl_buffer.unwrap();
	let at = es.jgl_state.surfaces[graphics]
		.get_data_8_at(0, 1)
		.unwrap()
		.0 as usize;
	es.jgl_state.surfaces[graphics].release_data(1);
	let row = with_surface_pixels(&mut es.jgl_state, graphics, |p| p[at..at + 8].to_vec()).unwrap();
	assert_eq!(row, [0, 0, 0, 5, 0, 0, 0, 0]);
}

#[test]
fn dotted_lines_16() {
	// Of the default palette title.pcx's.
	let Some(file) = install_file("Art/title.pcx") else {
		return;
	};
	let mut es = Box::new(EngineState::new());
	let palette = es.palettes.insert(Civ3Palette::new());
	let mut info = BitmapInfo::default();
	let rgb = &file[file.len() - 0x300..];
	for (i, quad) in info.colors.iter_mut().enumerate() {
		(quad.red, quad.green, quad.blue) = (rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]);
	}
	Civ3Palette::set_from_dib(&mut es, palette, &info, 0, 256);
	es.default_palette = Some(palette);
	let mut s = blank(&mut es, 64, 40, 16);
	s.set_clip_size(&mut es, 4, 3, 56, 34);
	s.dotted_hline(&mut es, 0, 63, 5, 0x8000_1234);
	s.dotted_hline(&mut es, 50, 6, 9, 5);
	s.dotted_vline(&mut es, 10, 0, 39, 200);
	s.dotted_vline(&mut es, 20, 30, 8, 0x8000_7fff);
	s.dotted_box(&mut es, 12, 14, 30, 25, 77);
	assert_eq!(pixels_digest(&mut es, &s, 16), 0x8022_b0bd_f860_c447);
}

#[test]
fn captures() {
	let mut es = Box::new(EngineState::new());
	let s = blank(&mut es, 32, 24, 8);
	let graphics = s.jgl_buffer.unwrap();
	let at = es.jgl_state.surfaces[graphics].get_data_8().unwrap().0 as usize;
	let pitch = es.jgl_state.surfaces[graphics].pitch() as usize;
	es.jgl_state.surfaces[graphics].release_data(1);
	with_surface_pixels(&mut es.jgl_state, graphics, |p| {
		for y in 0..24 {
			for x in 0..32 {
				let mut v = 0xffu8;
				if (5..21).contains(&x) && (4..16).contains(&y) {
					v = ((x * 7 + y * 13) & 0xff) as u8;
				}
				if y == 10 && x == 25 {
					v = 0xfa;
				}
				p[at + y * pitch + x] = v;
			}
		}
	});
	// (x, y, width, height, ranged, trim; the result, origin, trimmed size,
	// size, pixels' digest and the surface's locks after it)
	let cases = [
		(
			(2, 1, 27, 20, false, 1),
			(0, (3, 3), (21, 12), (27, 20), 0xfcab_4b34_0729_02e4u64, 1),
		),
		(
			(2, 1, 27, 20, false, 0),
			(0, (0, 0), (27, 20), (27, 20), 0xea53_6ec4_21b1_7a24, 2),
		),
		(
			(2, 1, 27, 20, true, 1),
			(0, (3, 3), (16, 12), (27, 20), 0xa3f3_703e_7a8d_77d3, 3),
		),
		((0, 0, 32, 3, false, 1), (9, (0, 3), (0, 0), (32, 3), 0, 3)),
		(
			(6, 5, 4, 3, false, 1),
			(0, (0, 0), (4, 3), (4, 3), 0x51d6_d132_0a15_48f9, 4),
		),
		((30, 0, 4, 4, false, 1), (3, (0, 0), (0, 0), (0, 0), 0, 5)),
	];
	for ((x, y, w, h, ranged, trim), expected) in cases {
		let mut sprite = Sprite::new();
		let r = if ranged {
			sprite.extract_8_range(&mut es, Some(&s), x, y, w, h, 0xfe, 0xf8, 0xff, 1, trim)
		} else {
			sprite.extract_8(&mut es, Some(&s), x, y, w, h, 1, trim)
		};
		let pixels = if r == 0 {
			sprite_digest(&mut es, &sprite)
		} else {
			0
		};
		let got = (
			r,
			(sprite.origin_x, sprite.origin_y),
			(sprite.trimmed_width, sprite.trimmed_height),
			(sprite.width, sprite.height),
			pixels,
			es.jgl_state.surfaces[graphics].locks,
		);
		assert_eq!(got, expected, "the capture of {x},{y},{w},{h}");
	}
}
