//! jgl's surfaces, sprites and palettes, and the engine's drawing, PCX,
//! FLC and font calls that reach them, on the start-up's graphsy.

use std::fmt::Write as _;

use civ3_engine::engine_statics::screen_pixel_format;
use civ3_engine::flc::{ByteAt, FlcChunk, FlcData, FlicAnim, Sprite, drawing_sprite};
use civ3_engine::graphics::drawing::{as_holder, jgl_and_global};
use civ3_engine::graphics::image_size::get_pcx_dimensions;
use civ3_engine::pcx::{Buffer, Clip, PcxHeader};
use civ3_engine::state::EngineState;
use civ3_jgl::palette::PaletteHolder;
use civ3_jgl::rect::Rect;
use civ3_jgl::sprite::{JglSprite, JglSpriteRef};
use civ3_jgl::state::JglState;
use civ3_jgl::surface::{JglBuffer, JglBufferRef};

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

const WIDTH: i32 = 7;
const HEIGHT: i32 = 5;

/// jgl's state with graphsy's global palette holder, which jgl's draws of
/// palette indices read where a surface or sprite has no palette of its
/// own.
fn with_jgl<T>(
	es: &mut EngineState,
	f: impl FnOnce(&mut JglState, Option<&mut dyn PaletteHolder>) -> T,
) -> T {
	let (jgl, mut global) = jgl_and_global(es);
	f(jgl, as_holder(&mut global))
}

/// A jgl surface of no holder, constructed zero-filled, as the case's own
/// was when the expected outputs were recorded.
fn test_surface(es: &mut EngineState) -> JglBufferRef {
	let jgl = &mut *es.jgl_state;
	let surface = jgl.surfaces.insert(JglBuffer::default());
	JglBuffer::construct(jgl, surface, None);
	surface
}

fn end_surface(es: &mut EngineState, surface: JglBufferRef) {
	JglBuffer::delete(&mut es.jgl_state, surface, None);
}

fn test_sprite(es: &mut EngineState) -> JglSpriteRef {
	let jgl = &mut *es.jgl_state;
	let sprite = jgl.sprites.insert(JglSprite::default());
	JglSprite::construct(jgl, sprite, None);
	sprite
}

fn end_sprite(es: &mut EngineState, sprite: JglSpriteRef) {
	JglSprite::delete(&mut es.jgl_state, sprite, None);
}

/// A jgl surface's bytes from the first pixel, `pitch` pixels a row.
fn surface_bytes(es: &EngineState, surface: JglBufferRef) -> Vec<u8> {
	es.jgl_state.surfaces[surface]
		.with_pixels(|bytes, _| bytes.to_vec())
		.expect("the surface has pixels")
}

/// Each palette index of an 8-bit surface's `width` by `height`, two hex
/// digits each, its rows parted by '/'.
fn pixels(es: &EngineState, surface: JglBufferRef) -> String {
	let pitch = es.jgl_state.surfaces[surface].pitch() as usize;
	let indices = surface_bytes(es, surface);
	let mut result = String::new();
	for y in 0..HEIGHT as usize {
		if y != 0 {
			result.push('/');
		}
		for x in 0..WIDTH as usize {
			let _ = write!(result, "{:02x}", indices[y * pitch + x]);
		}
	}
	result
}

/// The pixel `at` of a 16-bit surface, in pixels from the first.
fn pixel16(es: &EngineState, surface: JglBufferRef, at: usize) -> u16 {
	let bytes = surface_bytes(es, surface);
	u16::from_le_bytes([bytes[2 * at], bytes[2 * at + 1]])
}

fn test_file_icon_fallback(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// The file browser asks for blank 16-by-16 icons if jackal.pcx
	// cannot be read (0x00629126, 0x0062913e, 0x00629152). The original
	// passes the screen format's zero to JGL (0x005f8c1d).
	let es = &mut *harness.es;
	let mut icon = Sprite::new();
	icon.create_blank(es, 16, 16);
	let drawable = drawing_sprite(&icon);
	let format = *screen_pixel_format(es);
	let r = drawable.map(|d| {
		let d = &es.jgl_state.sprites[d];
		Record::new()
			.add("outer_width", icon.width)
			.add("outer_height", icon.height)
			.add("width", d.width())
			.add("height", d.height())
			.add("pitch", d.pitch())
	});
	icon.destruct(es);
	harness.require(r.is_some(), "The fallback creates a JGL sprite");
	harness.check_in(
		"screen_pixel_format",
		"0x0062f2d0",
		"icon_format",
		Record::new().add("format", format),
	);
	harness.check("blank_file_icon", r.unwrap());
}

fn test_indexed_surface(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let src = test_surface(&mut harness.es);
	let dst = test_surface(&mut harness.es);
	let ok = JglBuffer::do_init(&mut harness.es.jgl_state, src, WIDTH, HEIGHT, 8) == 0;
	harness.require(ok, "JglSystem created the source DIB");
	let ok = JglBuffer::do_init(&mut harness.es.jgl_state, dst, WIDTH, HEIGHT, 8) == 0;
	harness.require(ok, "JglSystem created the destination DIB");
	let snapshot = |h: &mut Harness, function: &str, address: &str, name: &str| {
		let r = Record::new().add("pixels", pixels(&h.es, dst));
		h.check_in(function, address, name, r);
	};
	let fill = |h: &mut Harness, surface: JglBufferRef, colour: i32| {
		with_jgl(&mut h.es, |jgl, global| {
			JglBuffer::fill(jgl, surface, None, colour, global)
		})
	};
	let line = |h: &mut Harness, x0: i32, y0: i32, x1: i32, y1: i32, colour: i32| {
		with_jgl(&mut h.es, |jgl, global| {
			JglBuffer::line(jgl, dst, x0, y0, x1, y1, colour, global)
		})
	};
	let set_clip = |h: &mut Harness, clip: Option<Rect>| {
		let s = &mut h.es.jgl_state.surfaces[dst];
		let clip = clip.unwrap_or(*s.bounds_rect());
		s.set_clip(Some(&clip))
	};

	// The null rectangle reaches the indexed full fill. A nondefault clip
	// sends it back through the rectangular fill (0x10006440).
	fill(harness, dst, 2);
	snapshot(
		harness,
		"jgl_surface_fill_all_8",
		"0x10006440",
		"whole_surface",
	);
	let mut clip = Rect {
		left: 1,
		top: 1,
		right: 6,
		bottom: 4,
	};
	let ok = set_clip(harness, Some(clip)) == 0;
	harness.require(ok, "The interior clip is valid");
	fill(harness, dst, 4);
	snapshot(
		harness,
		"jgl_surface_fill_all_8",
		"0x10006440",
		"clipped_fill",
	);

	// The indexed line dispatch routes straight lines to its horizontal
	// and vertical kernels. Reverse the endpoints and cross the clip.
	line(harness, 6, 2, 0, 2, 7);
	snapshot(
		harness,
		"jgl_surface_hline_8",
		"0x10005650",
		"reversed_clipped",
	);
	line(harness, 5, 4, 5, 0, 8);
	snapshot(
		harness,
		"jgl_surface_vline_8",
		"0x10005740",
		"reversed_clipped",
	);
	line(harness, 0, 0, 6, 4, 9);
	snapshot(
		harness,
		"jgl_surface_line_8",
		"0x10005190",
		"clipped_diagonal",
	);

	// Remap the palette indices within the clip (0x10002110 and
	// 0x100050a0). The rectangle extends across the whole DIB.
	let table: [u8; 256] = std::array::from_fn(|i| (i as u32 + 16) as u8);
	let result = {
		let s = &mut harness.es.jgl_state.surfaces[dst];
		let bounds = *s.bounds_rect();
		s.map_colors(Some(&bounds), Some(&table))
	};
	let r = Record::new()
		.add("status", result)
		.add("pixels", pixels(&harness.es, dst));
	harness.check_in("jgl_surface_remap", "0x10002110", "clipped_indices", r);

	// Indexed draw-behind replaces only the target's key pixels. Try each
	// width remainder to reach all four row entries at 0x10007597.
	fill(harness, src, 5);
	let ok = set_clip(harness, None) == 0;
	harness.require(ok, "The original clip is restored");
	for columns in 4..=WIDTH {
		fill(harness, dst, 20);
		line(harness, 2, 0, 2, HEIGHT - 1, 9);
		let drawn = with_jgl(&mut harness.es, |jgl, global| {
			JglBuffer::draw_behind(jgl, src, dst, 0, 0, 0, 0, columns, HEIGHT, 20, global)
		});
		let record = Record::new()
			.add("status", drawn)
			.add("pixels", pixels(&harness.es, dst));
		harness.check_in(
			"jgl_surface_draw_behind_8_to_8",
			"0x10007340",
			format!("width_{columns}"),
			record,
		);
	}

	// JGLBuffer::draw_mono at slot 0x88 points to the four-argument stub
	// (0x1003be40), which leaves the destination alone.
	let copied = harness.es.jgl_state.surfaces[src].draw_mono(0, 0, 5);
	let record = Record::new()
		.add("status", copied)
		.add("pixels", pixels(&harness.es, dst));
	harness.check_in(
		"jgl_buffer_draw_mono",
		"0x1003be40",
		"unsupported_mono_status",
		record,
	);

	// The rectangular indexed fill (0x10006510) has a byte tail after
	// its four-pixel bulk stores. These clips leave two and three bytes.
	for columns in [6, 7] {
		let ok = set_clip(harness, None) == 0;
		harness.require(ok, "The full destination is writable");
		fill(harness, dst, 3);
		clip.left = 0;
		clip.right = columns;
		let ok = set_clip(harness, Some(clip)) == 0;
		harness.require(ok, "The row-tail clip is valid");
		fill(harness, dst, 5);
		let name = if columns == 6 {
			"two_tail_pixels"
		} else {
			"three_tail_pixels"
		};
		snapshot(harness, "jgl_surface_fill_8", "0x10006510", name);
	}
	end_surface(&mut harness.es, dst);
	end_surface(&mut harness.es, src);
}

fn test_sprite_copy_and_blit(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let src = test_sprite(&mut harness.es);
	let dst = test_sprite(&mut harness.es);
	let indices = b"\x01\xfe\xff\x04\x05\xff\xfe\x08";
	let ok = JglSprite::init(
		&mut harness.es.jgl_state,
		src,
		Some(indices),
		4,
		2,
		8,
		0,
		None,
	) == 0;
	harness.require(ok, "The source sprite has two indexed rows");
	let ok = JglSprite::init(
		&mut harness.es.jgl_state,
		dst,
		Some(indices),
		2,
		1,
		8,
		0,
		None,
	) == 0;
	harness.require(ok, "The destination owns a smaller image before the copy");
	// Slot 0x0c frees the destination's old image and copies the pixels
	// as well as the dimensions (sprite_object_copy, 0x10009eb0).
	let copied = JglSprite::copy_from(&mut harness.es.jgl_state, dst, Some(src));
	let r = {
		let jgl = &harness.es.jgl_state;
		let (d, s) = (&jgl.sprites[dst], &jgl.sprites[src]);
		let contents = d.heap_pixels().expect("the copy has its own pixels");
		// Each sprite's pixels are its own heap block.
		let distinct = !std::ptr::eq(
			contents.as_ptr(),
			s.heap_pixels().expect("the source's pixels").as_ptr(),
		);
		Record::new()
			.add("returned_self", copied == Some(dst))
			.add("distinct_pixels", distinct)
			.add("width", d.width)
			.add("height", d.height)
			.add("pitch", d.pitch)
			.add("bytes", d.bytes)
			.add("first", contents[0])
			.add("last", contents[7])
	};
	harness.check_in("sprite_object_copy", "0x10009eb0", "replace_image", r);

	let surface = test_surface(&mut harness.es);
	let ok = JglBuffer::do_init(&mut harness.es.jgl_state, surface, WIDTH, HEIGHT, 8) == 0;
	harness.require(ok, "JglSystem created the indexed target DIB");
	// The direct blit keeps index 0xfe and leaves 0xff transparent
	// (0x10036210). A negative left edge also clips a column of each row.
	for x in [1, -1] {
		with_jgl(&mut harness.es, |jgl, global| {
			JglBuffer::fill(jgl, surface, None, 3, global)
		});
		let status = with_jgl(&mut harness.es, |jgl, global| {
			JglSprite::do_draw_254(jgl, dst, Some(surface), x, 1, None, global)
		});
		let r = Record::new()
			.add("status", status)
			.add("pixels", pixels(&harness.es, surface));
		let name = if x < 0 { "clip_left" } else { "preserve_fe" };
		harness.check_in("sprite_blit_direct_8_to_8", "0x10036210", name, r);
	}
	end_surface(&mut harness.es, surface);
	end_sprite(&mut harness.es, dst);
	end_sprite(&mut harness.es, src);
}

/// JglSystem's global palette holder's jgl palette.
fn global_jgl_palette(h: &mut Harness) -> Option<civ3_jgl::palette::JglPaletteRef> {
	let (_, mut global) = jgl_and_global(&mut h.es);
	global.as_mut().and_then(|held| *held.jgl_palette())
}

fn test_indexed_sprite_on_rgb555(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let palette = global_jgl_palette(harness);
	harness.require(
		palette.is_some(),
		"JglSystem has an initialized global palette",
	);
	let sprite = test_sprite(&mut harness.es);
	let mask = test_sprite(&mut harness.es);
	let indices = b"\x80\xfe\xff\x40";
	let mask_bytes = b"\x80\xff\x00\x00";
	let ok = JglSprite::init(
		&mut harness.es.jgl_state,
		sprite,
		Some(indices),
		4,
		1,
		8,
		0,
		palette,
	) == 0;
	harness.require(ok, "The sprite has both high key indices and opaque pixels");
	let ok = JglSprite::init(
		&mut harness.es.jgl_state,
		mask,
		Some(mask_bytes),
		4,
		1,
		8,
		0,
		palette,
	) == 0;
	harness.require(ok, "The mask has a coefficient per sprite pixel");
	let surface = test_surface(&mut harness.es);
	let ok = JglBuffer::do_init(&mut harness.es.jgl_state, surface, 8, 3, 16) == 0;
	harness.require(ok, "JglSystem created the RGB555 target");
	let first = harness.es.jgl_state.surfaces[surface].pitch() as usize + 1;
	let row = |h: &Harness, status: u32| {
		Record::new()
			.add("status", status)
			.add("grey", pixel16(&h.es, surface, first))
			.add("fe", pixel16(&h.es, surface, first + 1))
			.add("ff", pixel16(&h.es, surface, first + 2))
			.add("dark", pixel16(&h.es, surface, first + 3))
	};
	let fill = |h: &mut Harness, colour: i32| {
		with_jgl(&mut h.es, |jgl, global| {
			JglBuffer::fill(jgl, surface, None, colour, global)
		});
	};
	let background = 0x8000_1234u32 as i32;
	fill(harness, background);
	// Both normal and solid-colour draws leave 0xfe and 0xff alone
	// (0x1000ada0 and 0x1000d120).
	let status = with_jgl(&mut harness.es, |jgl, global| {
		JglSprite::do_draw(jgl, sprite, Some(surface), 1, 1, None, global)
	});
	harness.check("both_key_indices", row(harness, status));
	fill(harness, background);
	let key_colour = 0x8000_4210u32 as i32;
	let status = with_jgl(&mut harness.es, |jgl, global| {
		JglSprite::do_draw_mono(jgl, sprite, Some(surface), 1, 1, key_colour, None, global)
	});
	harness.check_in(
		"sprite_blit_keyed_8_to_16",
		"0x1000d120",
		"solid_colour",
		row(harness, status),
	);

	// Half opacity selects the eight-sixteenths RGB555 kernel at
	// 0x10015f90. Use a background different from every palette sample.
	fill(harness, background);
	let status = with_jgl(&mut harness.es, |jgl, global| {
		JglSprite::do_draw_translucent(
			jgl,
			sprite,
			Some(surface),
			1,
			1,
			0.5f32.to_bits(),
			None,
			false,
			global,
		)
	});
	harness.check_in(
		"sprite_blit_translucent_555_8",
		"0x10015f90",
		"half_opacity",
		row(harness, status),
	);

	// At mask 128 over black, adding one to the mask changes the first
	// grey pixel after RGB555 quantization (0x10009b20).
	fill(harness, 0);
	let status = JglSprite::do_draw_with_alpha(
		&mut harness.es.jgl_state,
		sprite,
		Some(mask),
		Some(surface),
		1,
		1,
		None,
	);
	harness.check_in(
		"sprite_blit_masked",
		"0x10009b20",
		"mask_rounding",
		row(harness, status),
	);
	end_surface(&mut harness.es, surface);
	end_sprite(&mut harness.es, mask);
	end_sprite(&mut harness.es, sprite);
}

fn test_rgb555_sprite(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let sprite = test_sprite(&mut harness.es);
	let rgb555 = b"\x01\x00\xff\x00\x02\x00\x03\x00";
	let made = JglSprite::init(
		&mut harness.es.jgl_state,
		sprite,
		Some(rgb555),
		4,
		1,
		16,
		0,
		None,
	);
	harness.require(made == 0, "JglSystem created the RGB555 sprite");
	// 0x10009f50 allocates eight bytes for four RGB555 pixels but copies
	// four bytes from the supplied image. Inspect only those first two pixels.
	let r = {
		let s = &harness.es.jgl_state.sprites[sprite];
		let p = s.heap_pixels().expect("the sprite has its pixels");
		Record::new()
			.add("bits", s.bits)
			.add("pitch", s.pitch)
			.add("bytes", s.bytes)
			.add("first", u16::from_le_bytes([p[0], p[1]]))
			.add("second", u16::from_le_bytes([p[2], p[3]]))
	};
	harness.check("rgb555_copied_prefix", r);

	let surface = test_surface(&mut harness.es);
	let ok = JglBuffer::do_init(&mut harness.es.jgl_state, surface, 2, 1, 16) == 0;
	harness.require(ok, "JglSystem created the RGB555 target DIB");
	with_jgl(&mut harness.es, |jgl, global| {
		JglBuffer::fill(jgl, surface, None, 0, global)
	});
	// The shade table uses byte offset (source << 16) | target (0x1000a740).
	// The destination clips the sprite to its two initialized source pixels.
	const SHADE_ONE_OVER_ZERO: usize = (1 << 16) / std::mem::size_of::<u16>();
	let mut shades = vec![0u16; SHADE_ONE_OVER_ZERO + 1];
	shades[SHADE_ONE_OVER_ZERO] = 0x1234;
	let shaded = with_jgl(&mut harness.es, |jgl, global| {
		JglSprite::do_draw_multi_table_dest(jgl, sprite, Some(surface), 0, 0, &shades, None, global)
	});
	let record = Record::new()
		.add("status", shaded)
		.add("first", pixel16(&harness.es, surface, 0))
		.add("second", pixel16(&harness.es, surface, 1));
	harness.check_in(
		"sprite_blit_shaded_16",
		"0x1000a740",
		"table_lookup_and_key",
		record,
	);

	// The 16-bit filter (0x1000aa40) leaves the shaded pixels alone.
	let filtered = with_jgl(&mut harness.es, |jgl, global| {
		JglSprite::do_draw_16_shadows(jgl, sprite, Some(surface), 0, 0, &shades, None, global)
	});
	let record = Record::new()
		.add("status", filtered)
		.add("first", pixel16(&harness.es, surface, 0))
		.add("second", pixel16(&harness.es, surface, 1));
	harness.check_in(
		"sprite_blit_unsupported_16",
		"0x1000aa40",
		"preserve_pixels",
		record,
	);
	end_surface(&mut harness.es, surface);
	end_sprite(&mut harness.es, sprite);
}

fn test_rgb565_table(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let palette = global_jgl_palette(h);
	h.require(
		palette.is_some(),
		"JglSystem has an initialized global palette",
	);
	// The RGB565 lookup comes through slot 0x1c (0x1003d420). Use the live
	// palette, which has separate RGB555 and RGB565 tables (0x1003d190).
	let p = &h.es.jgl_state.palettes[palette.unwrap()];
	let (rgb565, rgb555) = (p.rgb565_table(), p.rgb555_table());
	let record = Record::new()
		.add("565_42", rgb565[42])
		.add("565_100", rgb565[100])
		.add("565_255", rgb565[255])
		.add("555_42", rgb555[42])
		.add("555_100", rgb555[100])
		.add("555_255", rgb555[255]);
	h.check("live_palette", record);
}

/// An engine surface of the case's own, as a frame's is made.
fn drawing_surface(h: &mut Harness) -> Buffer {
	Buffer::new(&mut h.ui_cx())
}

fn end_drawing_surface(h: &mut Harness, mut surface: Buffer) {
	surface.destruct(&mut h.ui_cx());
}

/// Each pixel of an engine surface's `width` by `height`, `bits` bits of
/// hex digits each, its rows parted by '/'.
fn drawing_pixels(es: &mut EngineState, surface: &mut Buffer, bits: u32) -> String {
	let mut result = String::new();
	for y in 0..HEIGHT as u32 {
		if y != 0 {
			result.push('/');
		}
		for x in 0..WIDTH as u32 {
			let pixel = u64::from(surface.get_pixel(es, x, y)) & ((1 << bits) - 1);
			let _ = write!(result, "{pixel:0digits$x}", digits = bits as usize / 4);
		}
	}
	result
}

fn test_dotted_frames(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let rectangle = Clip {
		left: 1,
		top: 1,
		right: 6,
		bottom: 4,
	};
	for bits in [8u32, 16] {
		let mut surface = drawing_surface(harness);
		let created = surface.resize(&mut harness.ui_cx(), WIDTH as u32, HEIGHT as u32, bits);
		harness.require(created == 0, "Civ3 created the drawing surface");
		let es = &mut *harness.es;
		surface.fill(es, 0, 0, WIDTH as u32, HEIGHT as u32, 0);
		// A radio-list row calls the rectangle wrapper at 0x00600b00,
		// whose frame dispatches dotted horizontal and vertical lines.
		let status = surface.dotted_box_rect(es, Some(&rectangle), 0x2a);
		let r = Record::new()
			.add("status", status)
			.add("pixels", drawing_pixels(es, &mut surface, bits));
		end_drawing_surface(harness, surface);
		harness.check(format!("bits_{bits}"), r);
	}
}

fn test_engine_clip(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let mut surface = drawing_surface(h);
	let created = surface.resize(&mut h.ui_cx(), WIDTH as u32, HEIGHT as u32, 8);
	h.require(created == 0, "Civ3 created the indexed drawing surface");
	let es = &mut *h.es;
	surface.clear(es, 1);
	// The Foreign Advisor sets a clip by origin and size (0x005fcad0).
	// Filling a larger rectangle preserves the pixels immediately outside.
	let clipped = surface.set_clip_size(es, 1, 1, 4, 2);
	let filled = surface.fill(es, 0, 0, WIDTH as u32, HEIGHT as u32, 2);
	let r = Record::new()
		.add("clip_status", clipped)
		.add("fill_status", filled)
		.add("pixels", drawing_pixels(es, &mut surface, 8));
	end_drawing_surface(h, surface);
	h.check("interior_clip", r);
}

fn test_buffer_draw_mono(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let mut src = drawing_surface(harness);
	let mut dst = drawing_surface(harness);
	let made = src.resize(&mut harness.ui_cx(), 2, 2, 16) == 0
		&& dst.resize(&mut harness.ui_cx(), WIDTH as u32, HEIGHT as u32, 16) == 0;
	harness.require(
		made,
		"Civ3 created the source and destination RGB555 surfaces",
	);
	let es = &mut *harness.es;
	src.fill(es, 0, 0, 2, 2, 0);
	dst.fill(es, 0, 0, WIDTH as u32, HEIGHT as u32, 0x21);
	src.fill(es, 1, 1, 1, 1, 0x3e0);
	// Sprite::draw_mono forwards its temporary surface through this
	// entry (0x005fcb50). JGLBuffer::draw_mono returns status 24.
	let status = src.draw_mono(es, Some(&dst), 2, 1, 0);
	let r = Record::new()
		.add("status", status)
		.add("pixels", drawing_pixels(es, &mut dst, 16));
	end_drawing_surface(harness, dst);
	end_drawing_surface(harness, src);
	harness.check("unsupported_draw", r);
}

fn test_popup_picture_size(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// The popup reads only the header. A nonzero origin checks that both
	// bounds are inclusive and that the dimensions are independent.
	let mut header = [0; PcxHeader::SIZE as usize];
	header[..4].copy_from_slice(&[PcxHeader::ZSOFT, 5, PcxHeader::RLE, 8]);
	header[4..12].copy_from_slice(&[3, 0, 7, 0, 39, 0, 25, 0]);
	let picture: &[u8] = br"Saves\RuleTest\popup.pcx";
	std::fs::write(civ3_io::vfs::resolve_write(picture, false).unwrap(), header).unwrap();
	civ3_io::vfs::written(picture);
	for (name, file) in [
		("explicit_extension", picture),
		("default_extension", br"Saves\RuleTest\popup"),
		("malformed_picture", br"Saves\RuleTest\test.SAV"),
		("missing_picture", br"Saves\RuleTest\missing.pcx"),
	] {
		let (status, w, hgt) = match get_pcx_dimensions(&mut harness.es, file) {
			Ok((w, hgt)) => (0, w, hgt),
			Err(status) => (status, 1111, 2222),
		};
		let r = Record::new()
			.add("status", status)
			.add("width", w)
			.add("height", hgt);
		harness.check(name, r);
	}
	assert!(civ3_io::vfs::remove(picture));
}

fn test_fli_and_black_chunks(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	const W: u32 = 4;
	const HGT: u32 = 2;
	let es = &mut *harness.es;
	let flc = es.flcs.insert(FlicAnim::new());
	// The FLC's player base, whose sprite the chunks decode into, lent to
	// the decoder as the original passes the FLC as its own player.
	let mut player = std::mem::take(&mut es.flcs[flc].player);
	let made = player.sprite.create_blank_8(es, W, HGT);
	let drawable = drawing_sprite(&player.sprite).filter(|&d| {
		let d = &es.jgl_state.sprites[d];
		d.width() == W && d.height() == HGT && d.pitch() == W
	});
	if let Some(d) = drawable {
		let pixels = es.jgl_state.sprites[d]
			.heap_pixels_mut()
			.expect("the sprite has its pixels");
		for (i, p) in pixels.iter_mut().take((W * HGT) as usize).enumerate() {
			*p = i as u8 + 1;
		}
	}
	let indices = |es: &EngineState| {
		let d = drawable.expect("the animation's sprite");
		let pixels = es.jgl_state.sprites[d]
			.heap_pixels()
			.expect("the sprite has its pixels");
		pixels[..(W * HGT) as usize]
			.iter()
			.map(|p| format!("{p:02x}"))
			.collect::<String>()
	};
	// The LC chunk's packet describes four copies of one palette index:
	// its header (size, type, count), one line, one packet that skips no
	// pixel and repeats colour 9 four times.
	let mut line = Vec::new();
	line.extend_from_slice(&14u32.to_le_bytes());
	line.extend_from_slice(&FlcChunk::DELTA_FLI.to_le_bytes());
	line.extend_from_slice(&0u16.to_le_bytes());
	line.extend_from_slice(&1u16.to_le_bytes());
	line.extend_from_slice(&[1, 0, (-4i8) as u8, 9]);
	es.flcs[flc].data = Some(FlcData::Copy(line.clone()));
	// The original animation dispatcher (0x00601690) calls the
	// FLI delta entry at 0x00601705 for this line packet.
	if drawable.is_some() {
		FlicAnim::decode_chunk(es, flc, ByteAt(0), &mut player, None);
	}
	let fli = drawable.map(|_| indices(es));

	// A black chunk has only its header. The original BLACK handler
	// clears the sprite that the animation would otherwise keep.
	line[..4].copy_from_slice(&FlcChunk::DATA.to_le_bytes());
	line[4..6].copy_from_slice(&FlcChunk::BLACK.to_le_bytes());
	es.flcs[flc].data = Some(FlcData::Copy(line));
	if drawable.is_some() {
		FlicAnim::decode_chunk(es, flc, ByteAt(0), &mut player, None);
	}
	let cleared = drawable.map(|_| indices(es));
	es.flcs[flc].player = player;
	FlicAnim::destruct(es, flc);
	es.flcs.remove(flc);
	harness.require(made == 0, "The animation has an indexed sprite");
	harness.require(drawable.is_some(), "The four-pixel rows are contiguous");
	let r = Record::new().add("pixels", fli.unwrap());
	harness.check("fli_delta_keeps_frame", r);
	let r = Record::new().add("pixels", cleared.unwrap());
	harness.check_in("flc_black", "0x00601b10", "black_chunk_clears_frame", r);
}

/// The default font's metrics (font_object_create, 0x1003c270, writes them
/// into the exe's font when the start-up makes its fonts): the baseline is
/// the ascent less the internal leading.
fn test_font_metrics(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let font = h.es.default_font;
	h.require(font.is_some(), "The start-up made the default font");
	let f = &h.es.fonts[font.unwrap()];
	let record = Record::new()
		.add("line", f.line_height)
		.add("baseline", f.baseline_height)
		.add("internal", f.internal_leading)
		.add("ascent", f.ascent)
		.add("descent", f.descent);
	h.check("default_font", record);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"jgl",
		"sprite_create_screen",
		"0x005f8be0",
		test_file_icon_fallback
	),
	rule_test!(
		"jgl",
		"jgl_surface_line_8",
		"0x10005190",
		test_indexed_surface
	),
	rule_test!(
		"jgl",
		"sprite_object_copy",
		"0x10009eb0",
		test_sprite_copy_and_blit
	),
	rule_test!(
		"jgl",
		"sprite_blit_8_to_16",
		"0x1000ada0",
		test_indexed_sprite_on_rgb555
	),
	rule_test!(
		"jgl",
		"sprite_object_make_16",
		"0x10009f50",
		test_rgb555_sprite
	),
	rule_test!(
		"jgl",
		"palette_rgb565_table",
		"0x1003d420",
		test_rgb565_table
	),
	rule_test!(
		"jgl",
		"buffer_dotted_box_rect",
		"0x00600b00",
		test_dotted_frames
	),
	rule_test!(
		"jgl",
		"surface_set_clip_size",
		"0x005fcad0",
		test_engine_clip
	),
	rule_test!(
		"jgl",
		"buffer_draw_mono",
		"0x005fcb50",
		test_buffer_draw_mono
	),
	rule_test!(
		"jgl",
		"get_pcx_dimensions",
		"0x006003f0",
		test_popup_picture_size
	),
	rule_test!(
		"jgl",
		"flc_delta_fli",
		"0x005f9870",
		test_fli_and_black_chunks
	),
	rule_test!("jgl", "font_object_create", "0x1003c270", test_font_metrics),
];
