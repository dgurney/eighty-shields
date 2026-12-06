//! jgl's surfaces, sprites and palettes, and the engine's drawing, PCX,
//! FLC and font calls that reach them, on the start-up's graphsy.

use civ3_engine::engine_statics::screen_pixel_format;
use civ3_engine::flc::{ByteAt, Flc, FlcChunk, FlcData, Sprite, drawing_sprite};
use civ3_engine::graphics::drawing::{as_holder, jgl_and_global};
use civ3_engine::graphics::image_size::pcx_image_size;
use civ3_engine::pcx::{Clip, Surface};
use civ3_engine::state::EngineState;
use civ3_jgl::palette::PaletteHolder;
use civ3_jgl::rect::Rect;
use civ3_jgl::sprite::{Sprite as JglSprite, SpriteRef as JglSpriteRef};
use civ3_jgl::state::JglState;
use civ3_jgl::surface::{Surface as JglSurface, SurfaceRef as JglSurfaceRef};

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

const width: i32 = 7;
const height: i32 = 5;
const digits: &[u8; 16] = b"0123456789abcdef";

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
fn test_surface(es: &mut EngineState) -> JglSurfaceRef {
	let jgl = &mut *es.jgl_state;
	let surface = jgl.surfaces.insert(JglSurface::default());
	JglSurface::construct(jgl, surface, None);
	surface
}

fn end_surface(es: &mut EngineState, surface: JglSurfaceRef) {
	JglSurface::scalar_deleting_destructor(&mut es.jgl_state, surface, 1, None);
}

fn test_sprite(es: &mut EngineState) -> JglSpriteRef {
	let jgl = &mut *es.jgl_state;
	let sprite = jgl.sprites.insert(JglSprite::default());
	JglSprite::construct(jgl, sprite, None);
	sprite
}

fn end_sprite(es: &mut EngineState, sprite: JglSpriteRef) {
	JglSprite::delete_object(&mut es.jgl_state, sprite, 1, None);
}

/// A jgl surface's bytes from the first pixel, `pitch` pixels a row.
fn surface_bytes(es: &EngineState, surface: JglSurfaceRef) -> Vec<u8> {
	es.jgl_state.surfaces[surface]
		.with_pixels(|bytes, _| bytes.to_vec())
		.expect("the surface has pixels")
}

/// Each palette index of an 8-bit surface's `width` by `height`, two hex
/// digits each, its rows parted by '/'.
fn pixels(es: &EngineState, surface: JglSurfaceRef) -> String {
	let pitch = es.jgl_state.surfaces[surface].get_pitch() as usize;
	let indices = surface_bytes(es, surface);
	let mut result = String::new();
	for y in 0..height as usize {
		if y != 0 {
			result.push('/');
		}
		for x in 0..width as usize {
			let index = indices[y * pitch + x];
			result.push(digits[usize::from(index >> 4)] as char);
			result.push(digits[usize::from(index & 15)] as char);
		}
	}
	result
}

/// The pixel `at` of a 16-bit surface, in pixels from the first.
fn pixel16(es: &EngineState, surface: JglSurfaceRef, at: usize) -> u16 {
	let bytes = surface_bytes(es, surface);
	u16::from_le_bytes([bytes[2 * at], bytes[2 * at + 1]])
}

fn test_file_icon_fallback(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	// The file browser asks for blank 16-by-16 icons if jackal.pcx
	// cannot be read (0x00629126, 0x0062913e, 0x00629152). The original
	// passes the screen format's zero to JGL (0x005f8c1d).
	let es = &mut *h.es;
	let mut icon = Sprite::new();
	let status = icon.create_screen(es, 16, 16);
	let drawable = drawing_sprite(&icon);
	let format = *screen_pixel_format(es);
	let r = drawable.map(|d| {
		let d = &es.jgl_state.sprites[d];
		Record::new()
			.add("status", status)
			.add("outer_width", icon.width)
			.add("outer_height", icon.height)
			.add("width", d.get_width())
			.add("height", d.get_height())
			.add("pitch", d.get_pitch())
	});
	icon.destruct(es);
	h.require(r.is_some(), "The fallback creates a JGL sprite");
	h.check_in(
		"screen_pixel_format",
		"0x0062f2d0",
		"icon_format",
		Record::new().add("format", format),
	);
	h.check("blank_file_icon", r.unwrap());
}

fn test_indexed_surface(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let src = test_surface(&mut h.es);
	let dst = test_surface(&mut h.es);
	let ok = JglSurface::do_create(&mut h.es.jgl_state, src, width, height, 8, 0) == 0;
	h.require(ok, "Graphsy created the source DIB");
	let ok = JglSurface::do_create(&mut h.es.jgl_state, dst, width, height, 8, 0) == 0;
	h.require(ok, "Graphsy created the destination DIB");
	let snapshot = |h: &mut Harness, function: &str, address: &str, name: &str| {
		let r = Record::new().add("pixels", pixels(&h.es, dst));
		h.check_in(function, address, name, r);
	};
	let fill = |h: &mut Harness, surface: JglSurfaceRef, colour: i32| {
		with_jgl(&mut h.es, |jgl, global| {
			JglSurface::fill(jgl, surface, None, colour, global)
		})
	};
	let line = |h: &mut Harness, x0: i32, y0: i32, x1: i32, y1: i32, colour: i32| {
		with_jgl(&mut h.es, |jgl, global| {
			JglSurface::line(jgl, dst, x0, y0, x1, y1, colour, 1, global)
		})
	};
	let set_clip = |h: &mut Harness, clip: Option<Rect>| {
		let s = &mut h.es.jgl_state.surfaces[dst];
		let clip = clip.unwrap_or(*s.bounds_rect());
		s.set_clip(Some(&clip))
	};

	// The null rectangle reaches the indexed full fill. A nondefault clip
	// sends it back through the rectangular fill (0x10006440).
	fill(h, dst, 2);
	snapshot(h, "jgl_surface_fill_all_8", "0x10006440", "whole_surface");
	let mut clip = Rect {
		left: 1,
		top: 1,
		right: 6,
		bottom: 4,
	};
	let ok = set_clip(h, Some(clip)) == 0;
	h.require(ok, "The interior clip is valid");
	fill(h, dst, 4);
	snapshot(h, "jgl_surface_fill_all_8", "0x10006440", "clipped_fill");

	// The indexed line dispatch routes straight lines to its horizontal
	// and vertical kernels. Reverse the endpoints and cross the clip.
	line(h, 6, 2, 0, 2, 7);
	snapshot(h, "jgl_surface_hline_8", "0x10005650", "reversed_clipped");
	line(h, 5, 4, 5, 0, 8);
	snapshot(h, "jgl_surface_vline_8", "0x10005740", "reversed_clipped");
	line(h, 0, 0, 6, 4, 9);
	snapshot(h, "jgl_surface_line_8", "0x10005190", "clipped_diagonal");

	// Remap the palette indices within the clip (0x10002110 and
	// 0x100050a0). The rectangle extends across the whole DIB.
	let table: [u8; 256] = std::array::from_fn(|i| (i as u32 + 16) as u8);
	let result = {
		let s = &mut h.es.jgl_state.surfaces[dst];
		let bounds = *s.bounds_rect();
		s.remap(Some(&bounds), Some(&table))
	};
	let r = Record::new()
		.add("status", result)
		.add("pixels", pixels(&h.es, dst));
	h.check_in("jgl_surface_remap", "0x10002110", "clipped_indices", r);

	// Indexed draw-behind replaces only the target's key pixels. Try each
	// width remainder to reach all four row entries at 0x10007597.
	fill(h, src, 5);
	let ok = set_clip(h, None) == 0;
	h.require(ok, "The original clip is restored");
	for columns in 4..=width {
		fill(h, dst, 20);
		line(h, 2, 0, 2, height - 1, 9);
		let drawn = with_jgl(&mut h.es, |jgl, global| {
			JglSurface::draw_behind(jgl, src, dst, 0, 0, 0, 0, columns, height, 20, global)
		});
		let r = Record::new()
			.add("status", drawn)
			.add("pixels", pixels(&h.es, dst));
		h.check_in(
			"jgl_surface_draw_behind_8_to_8",
			"0x10007340",
			format!("width_{columns}"),
			r,
		);
	}

	// The exe's copy-keyed slot 0x88 points to the four-argument stub
	// (0x1003be40), which leaves the destination alone.
	let copied = h.es.jgl_state.surfaces[src].copy_keyed(Some(dst), 0, 0, 5);
	let r = Record::new()
		.add("status", copied)
		.add("pixels", pixels(&h.es, dst));
	h.check_in("unimplemented_4", "0x1003be40", "keyed_copy_status", r);

	// The rectangular indexed fill (0x10006510) has a byte tail after
	// its four-pixel bulk stores. These clips leave two and three bytes.
	for columns in [6, 7] {
		let ok = set_clip(h, None) == 0;
		h.require(ok, "The full destination is writable");
		fill(h, dst, 3);
		clip.left = 0;
		clip.right = columns;
		let ok = set_clip(h, Some(clip)) == 0;
		h.require(ok, "The row-tail clip is valid");
		fill(h, dst, 5);
		let name = if columns == 6 {
			"two_tail_pixels"
		} else {
			"three_tail_pixels"
		};
		snapshot(h, "jgl_surface_fill_8", "0x10006510", name);
	}
	end_surface(&mut h.es, dst);
	end_surface(&mut h.es, src);
}

fn test_sprite_copy_and_blit(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let src = test_sprite(&mut h.es);
	let dst = test_sprite(&mut h.es);
	let indices = b"\x01\xfe\xff\x04\x05\xff\xfe\x08";
	let ok = JglSprite::create(&mut h.es.jgl_state, src, Some(indices), 4, 2, 8, 0, None) == 0;
	h.require(ok, "The source sprite has two indexed rows");
	let ok = JglSprite::create(&mut h.es.jgl_state, dst, Some(indices), 2, 1, 8, 0, None) == 0;
	h.require(ok, "The destination owns a smaller image before the copy");
	// Slot 0x0c frees the destination's old image and copies the pixels
	// as well as the dimensions (sprite_object_copy, 0x10009eb0).
	let copied = JglSprite::copy_from(&mut h.es.jgl_state, dst, Some(src));
	let r = {
		let jgl = &h.es.jgl_state;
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
	h.check_in("sprite_object_copy", "0x10009eb0", "replace_image", r);

	let surface = test_surface(&mut h.es);
	let ok = JglSurface::do_create(&mut h.es.jgl_state, surface, width, height, 8, 0) == 0;
	h.require(ok, "Graphsy created the indexed target DIB");
	// The direct blit keeps index 0xfe and leaves 0xff transparent
	// (0x10036210). A negative left edge also clips a column of each row.
	for x in [1, -1] {
		with_jgl(&mut h.es, |jgl, global| {
			JglSurface::fill(jgl, surface, None, 3, global)
		});
		let status = with_jgl(&mut h.es, |jgl, global| {
			JglSprite::do_draw_direct(jgl, dst, Some(surface), x, 1, None, global)
		});
		let r = Record::new()
			.add("status", status)
			.add("pixels", pixels(&h.es, surface));
		let name = if x < 0 { "clip_left" } else { "preserve_fe" };
		h.check_in("sprite_blit_direct_8_to_8", "0x10036210", name, r);
	}
	end_surface(&mut h.es, surface);
	end_sprite(&mut h.es, dst);
	end_sprite(&mut h.es, src);
}

/// Graphsy's global palette holder's jgl palette.
fn global_jgl_palette(h: &mut Harness) -> Option<civ3_jgl::palette::PaletteRef> {
	let (_, mut global) = jgl_and_global(&mut h.es);
	global.as_mut().and_then(|held| *held.jgl_palette())
}

fn test_indexed_sprite_on_rgb555(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let palette = global_jgl_palette(h);
	h.require(
		palette.is_some(),
		"Graphsy has an initialized global palette",
	);
	let sprite = test_sprite(&mut h.es);
	let mask = test_sprite(&mut h.es);
	let indices = b"\x80\xfe\xff\x40";
	let mask_bytes = b"\x80\xff\x00\x00";
	let ok = JglSprite::create(
		&mut h.es.jgl_state,
		sprite,
		Some(indices),
		4,
		1,
		8,
		0,
		palette,
	) == 0;
	h.require(ok, "The sprite has both high key indices and opaque pixels");
	let ok = JglSprite::create(
		&mut h.es.jgl_state,
		mask,
		Some(mask_bytes),
		4,
		1,
		8,
		0,
		palette,
	) == 0;
	h.require(ok, "The mask has a coefficient per sprite pixel");
	let surface = test_surface(&mut h.es);
	let ok = JglSurface::do_create(&mut h.es.jgl_state, surface, 8, 3, 16, 0) == 0;
	h.require(ok, "Graphsy created the RGB555 target");
	let first = h.es.jgl_state.surfaces[surface].get_pitch() as usize + 1;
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
			JglSurface::fill(jgl, surface, None, colour, global)
		});
	};
	let background = 0x8000_1234u32 as i32;
	fill(h, background);
	// Both normal and solid-colour draws leave 0xfe and 0xff alone
	// (0x1000ada0 and 0x1000d120).
	let status = with_jgl(&mut h.es, |jgl, global| {
		JglSprite::do_draw(jgl, sprite, Some(surface), 1, 1, None, global)
	});
	h.check("both_key_indices", row(h, status));
	fill(h, background);
	let key_colour = 0x8000_4210u32 as i32;
	let status = with_jgl(&mut h.es, |jgl, global| {
		JglSprite::do_draw_keyed(jgl, sprite, Some(surface), 1, 1, key_colour, None, global)
	});
	h.check_in(
		"sprite_blit_keyed_8_to_16",
		"0x1000d120",
		"solid_colour",
		row(h, status),
	);

	// Half opacity selects the eight-sixteenths RGB555 kernel at
	// 0x10015f90. Use a background different from every palette sample.
	fill(h, background);
	let status = with_jgl(&mut h.es, |jgl, global| {
		JglSprite::draw_translucent(
			jgl,
			sprite,
			Some(surface),
			1,
			1,
			0.5f32.to_bits(),
			None,
			0,
			global,
		)
	});
	h.check_in(
		"sprite_blit_translucent_555_8",
		"0x10015f90",
		"half_opacity",
		row(h, status),
	);

	// At mask 128 over black, adding one to the mask changes the first
	// grey pixel after RGB555 quantization (0x10009b20).
	fill(h, 0);
	let status = JglSprite::do_draw_masked(
		&mut h.es.jgl_state,
		sprite,
		Some(mask),
		Some(surface),
		1,
		1,
		None,
	);
	h.check_in(
		"sprite_blit_masked",
		"0x10009b20",
		"mask_rounding",
		row(h, status),
	);
	end_surface(&mut h.es, surface);
	end_sprite(&mut h.es, mask);
	end_sprite(&mut h.es, sprite);
}

fn test_rgb555_sprite(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let sprite = test_sprite(&mut h.es);
	let rgb555 = b"\x01\x00\xff\x00\x02\x00\x03\x00";
	let made = JglSprite::create(&mut h.es.jgl_state, sprite, Some(rgb555), 4, 1, 16, 0, None);
	h.require(made == 0, "Graphsy created the RGB555 sprite");
	// 0x10009f50 allocates eight bytes for four RGB555 pixels but copies
	// four bytes from the supplied image. Inspect only those first two pixels.
	let r = {
		let s = &h.es.jgl_state.sprites[sprite];
		let p = s.heap_pixels().expect("the sprite has its pixels");
		Record::new()
			.add("bits", s.bits)
			.add("pitch", s.pitch)
			.add("bytes", s.bytes)
			.add("first", u16::from_le_bytes([p[0], p[1]]))
			.add("second", u16::from_le_bytes([p[2], p[3]]))
	};
	h.check("rgb555_copied_prefix", r);

	let surface = test_surface(&mut h.es);
	let ok = JglSurface::do_create(&mut h.es.jgl_state, surface, 2, 1, 16, 0) == 0;
	h.require(ok, "Graphsy created the RGB555 target DIB");
	with_jgl(&mut h.es, |jgl, global| {
		JglSurface::fill(jgl, surface, None, 0, global)
	});
	// The shade table uses byte offset (source << 16) | target (0x1000a740).
	// The destination clips the sprite to its two initialized source pixels.
	const shade_one_over_zero: usize = (1 << 16) / std::mem::size_of::<u16>();
	let mut shades = vec![0u16; shade_one_over_zero + 1];
	shades[shade_one_over_zero] = 0x1234;
	let shaded = with_jgl(&mut h.es, |jgl, global| {
		JglSprite::do_draw_shaded(jgl, sprite, Some(surface), 0, 0, &shades, None, global)
	});
	let r = Record::new()
		.add("status", shaded)
		.add("first", pixel16(&h.es, surface, 0))
		.add("second", pixel16(&h.es, surface, 1));
	h.check_in(
		"sprite_blit_shaded_16",
		"0x1000a740",
		"table_lookup_and_key",
		r,
	);

	// The 16-bit filter (0x1000aa40) leaves the shaded pixels alone.
	let filtered = with_jgl(&mut h.es, |jgl, global| {
		JglSprite::do_draw_filtered(jgl, sprite, Some(surface), 0, 0, &shades, None, global)
	});
	let r = Record::new()
		.add("status", filtered)
		.add("first", pixel16(&h.es, surface, 0))
		.add("second", pixel16(&h.es, surface, 1));
	h.check_in(
		"sprite_blit_unsupported_16",
		"0x1000aa40",
		"preserve_pixels",
		r,
	);
	end_surface(&mut h.es, surface);
	end_sprite(&mut h.es, sprite);
}

fn test_rgb565_table(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let palette = global_jgl_palette(h);
	h.require(
		palette.is_some(),
		"Graphsy has an initialized global palette",
	);
	// The RGB565 lookup comes through slot 0x1c (0x1003d420). Use the live
	// palette, which has separate RGB555 and RGB565 tables (0x1003d190).
	let p = &h.es.jgl_state.palettes[palette.unwrap()];
	let (rgb565, rgb555) = (p.rgb565_table(), p.rgb555_table());
	let r = Record::new()
		.add("565_42", rgb565[42])
		.add("565_100", rgb565[100])
		.add("565_255", rgb565[255])
		.add("555_42", rgb555[42])
		.add("555_100", rgb555[100])
		.add("555_255", rgb555[255]);
	h.check("live_palette", r);
}

/// An engine surface of the case's own, as a frame's is made.
fn drawing_surface(h: &mut Harness) -> Surface {
	Surface::new(&mut h.ui_cx())
}

fn end_drawing_surface(h: &mut Harness, mut surface: Surface) {
	surface.destruct(&mut h.ui_cx());
}

/// Each pixel of an engine surface's `width` by `height`, `bits` bits of
/// hex digits each, its rows parted by '/'.
fn drawing_pixels(es: &mut EngineState, surface: &mut Surface, bits: u32) -> String {
	let mut result = String::new();
	for y in 0..height as u32 {
		if y != 0 {
			result.push('/');
		}
		for x in 0..width as u32 {
			let pixel = surface.get_pixel(es, x, y);
			let mut shift = bits;
			while shift != 0 {
				result.push(digits[((pixel >> (shift - 4)) & 15) as usize] as char);
				shift -= 4;
			}
		}
	}
	result
}

fn test_dotted_frames(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let rectangle = Clip {
		left: 1,
		top: 1,
		right: 6,
		bottom: 4,
	};
	for bits in [8u32, 16] {
		let mut surface = drawing_surface(h);
		let created = surface.create(&mut h.ui_cx(), width as u32, height as u32, bits);
		h.require(created == 0, "Civ3 created the drawing surface");
		let es = &mut *h.es;
		surface.fill(es, 0, 0, width as u32, height as u32, 0);
		// A radio-list row calls the rectangle wrapper at 0x00600b00,
		// whose frame dispatches dotted horizontal and vertical lines.
		let status = surface.draw_dotted_frame_rect(es, Some(&rectangle), 0x2a);
		let r = Record::new()
			.add("status", status)
			.add("pixels", drawing_pixels(es, &mut surface, bits));
		end_drawing_surface(h, surface);
		h.check(format!("bits_{bits}"), r);
	}
}

fn test_engine_clip(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let mut surface = drawing_surface(h);
	let created = surface.create(&mut h.ui_cx(), width as u32, height as u32, 8);
	h.require(created == 0, "Civ3 created the indexed drawing surface");
	let es = &mut *h.es;
	surface.clear(es, 1);
	// The Foreign Advisor sets a clip by origin and size (0x005fcad0).
	// Filling a larger rectangle preserves the pixels immediately outside.
	let clipped = surface.set_clip_size(es, 1, 1, 4, 2);
	let filled = surface.fill(es, 0, 0, width as u32, height as u32, 2);
	let r = Record::new()
		.add("clip_status", clipped)
		.add("fill_status", filled)
		.add("pixels", drawing_pixels(es, &mut surface, 8));
	end_drawing_surface(h, surface);
	h.check("interior_clip", r);
}

fn test_engine_keyed_copy(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let mut src = drawing_surface(h);
	let mut dst = drawing_surface(h);
	let made = src.create(&mut h.ui_cx(), 2, 2, 16) == 0
		&& dst.create(&mut h.ui_cx(), width as u32, height as u32, 16) == 0;
	h.require(
		made,
		"Civ3 created the source and destination RGB555 surfaces",
	);
	let es = &mut *h.es;
	src.fill(es, 0, 0, 2, 2, 0);
	dst.fill(es, 0, 0, width as u32, height as u32, 0x21);
	src.fill(es, 1, 1, 1, 1, 0x3e0);
	// Sprite::draw_keyed forwards its temporary surface through this
	// entry (0x005f8570). Graphsy's keyed slot returns status 24.
	let status = src.copy_keyed(es, Some(&dst), 2, 1, 0);
	let r = Record::new()
		.add("status", status)
		.add("pixels", drawing_pixels(es, &mut dst, 16));
	end_drawing_surface(h, dst);
	end_drawing_surface(h, src);
	h.check("unsupported_copy", r);
}

fn test_popup_picture_size(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	// 0x0061134d reads the popup script's picture path. With no
	// extension the original tries the language's default. A script may
	// also name missing files or files without a PCX header.
	for (name, file) in [
		("explicit_extension", &b"Art\\file.pcx"[..]),
		("default_extension", b"Art\\file"),
		("malformed_picture", b"Text\\labels.txt"),
		("missing_picture", b"Art\\rule-test-missing-picture.pcx"),
	] {
		let (mut w, mut hgt) = (1111u32, 2222u32);
		let status = pcx_image_size(&mut h.es, file, &mut w, &mut hgt);
		let r = Record::new()
			.add("status", status)
			.add("width", w)
			.add("height", hgt);
		h.check(name, r);
	}
}

fn test_fli_and_black_chunks(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	const w: u32 = 4;
	const hgt: u32 = 2;
	let es = &mut *h.es;
	let flc = es.flcs.insert(Flc::new());
	// The FLC's player base, whose sprite the chunks decode into, lent to
	// the decoder as the original passes the FLC as its own player.
	let mut player = std::mem::take(&mut es.flcs[flc].player);
	let made = player.sprite.create8(es, w, hgt);
	let drawable = drawing_sprite(&player.sprite).filter(|&d| {
		let d = &es.jgl_state.sprites[d];
		d.get_width() == w && d.get_height() == hgt && d.get_pitch() == w
	});
	if let Some(d) = drawable {
		let pixels = es.jgl_state.sprites[d]
			.heap_pixels_mut()
			.expect("the sprite has its pixels");
		for (i, p) in pixels.iter_mut().take((w * hgt) as usize).enumerate() {
			*p = i as u8 + 1;
		}
	}
	let indices = |es: &EngineState| {
		let d = drawable.expect("the animation's sprite");
		let pixels = es.jgl_state.sprites[d]
			.heap_pixels()
			.expect("the sprite has its pixels");
		let mut result = String::new();
		for &p in &pixels[..(w * hgt) as usize] {
			result.push(digits[usize::from(p >> 4)] as char);
			result.push(digits[usize::from(p & 15)] as char);
		}
		result
	};
	// The LC chunk's packet describes four copies of one palette index:
	// its header (size, type, count), one line, one packet that skips no
	// pixel and repeats colour 9 four times.
	let mut line = Vec::new();
	line.extend_from_slice(&14u32.to_le_bytes());
	line.extend_from_slice(&FlcChunk::delta_fli.to_le_bytes());
	line.extend_from_slice(&0u16.to_le_bytes());
	line.extend_from_slice(&1u16.to_le_bytes());
	line.extend_from_slice(&[1, 0, (-4i8) as u8, 9]);
	es.flcs[flc].data = Some(FlcData::Copy(line.clone()));
	// The original animation dispatcher (0x00601690) calls the
	// FLI delta entry at 0x00601705 for this line packet.
	let delta = drawable.map(|_| Flc::chunk(es, flc, ByteAt(0), &mut player, None));
	let fli = drawable.map(|_| indices(es));

	// A black chunk has only its header. The original BLACK handler
	// clears the sprite that the animation would otherwise keep.
	line[..4].copy_from_slice(&FlcChunk::data.to_le_bytes());
	line[4..6].copy_from_slice(&FlcChunk::black.to_le_bytes());
	es.flcs[flc].data = Some(FlcData::Copy(line));
	let black = drawable.map(|_| Flc::chunk(es, flc, ByteAt(0), &mut player, None));
	let cleared = drawable.map(|_| indices(es));
	es.flcs[flc].player = player;
	Flc::destruct(es, flc);
	es.flcs.remove(flc);
	h.require(made == 0, "The animation has an indexed sprite");
	h.require(drawable.is_some(), "The four-pixel rows are contiguous");
	let r = Record::new()
		.add("status", delta.unwrap())
		.add("pixels", fli.unwrap());
	h.check("fli_delta_keeps_frame", r);
	let r = Record::new()
		.add("status", black.unwrap())
		.add("pixels", cleared.unwrap());
	h.check_in("flc_black", "0x00601b10", "black_chunk_clears_frame", r);
}

/// The default font's metrics (font_object_create, 0x1003c270, writes them
/// into the exe's font when the start-up makes its fonts): the baseline is
/// the ascent less the internal leading.
fn test_font_metrics(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let font = h.es.default_font;
	h.require(font.is_some(), "The start-up made the default font");
	let f = &h.es.fonts[font.unwrap()];
	let r = Record::new()
		.add("line", f.line_height)
		.add("baseline", f.baseline_height)
		.add("internal", f.internal_leading)
		.add("ascent", f.ascent)
		.add("descent", f.descent);
	h.check("default_font", r);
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
		"surface_draw_dotted_frame_rect",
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
		"surface_copy_keyed",
		"0x005fcb50",
		test_engine_keyed_copy
	),
	rule_test!(
		"jgl",
		"pcx_image_size",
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
