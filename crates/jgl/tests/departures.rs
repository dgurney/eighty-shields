//! Bounds-checked departures from the original's out-of-bounds reads and
//! writes: reads past a sprite's pixels yield index 0xff, writes past a
//! surface's pixels are skipped, lookups past a draw's table leave the pixel
//! unchanged, and slot arguments past their buffer stop at the buffer's end.

use civ3_jgl::graphsy::{self, JglSystem};
use civ3_jgl::palette::{JglPalette, JglPaletteRef};
use civ3_jgl::rect::Rect;
use civ3_jgl::sprite::{JglSprite, JglSpriteRef};
use civ3_jgl::state::JglState;
use civ3_jgl::surface::{JglBuffer, JglBufferRef};

struct Objects {
	jgl: Box<JglState>,
}

impl Objects {
	fn new() -> Self {
		let mut jgl = Box::<JglState>::default();
		graphsy::get_graphsy_object_ptr(&mut jgl).unwrap();
		JglSystem::set_sprite_scale(&mut jgl, 1, 1, 1);
		Self { jgl }
	}

	/// A palette whose entry `i` is (i, 255 - i, i / 2).
	fn palette(&mut self) -> JglPaletteRef {
		let p = JglSystem::get_palette_data(&mut self.jgl, None).unwrap();
		let entries: Vec<u8> = (0..=255u8).flat_map(|i| [i, 255 - i, i / 2]).collect();
		self.jgl
			.palettes
			.get_mut(p)
			.unwrap()
			.set_entries(&entries, 0, 256);
		p
	}

	fn surface(&mut self, width: u32, height: u32, bits: u32) -> JglBufferRef {
		let s = JglSystem::get_buffer_data(&mut self.jgl, None, 0).unwrap();
		assert_eq!(JglBuffer::init(&mut self.jgl, s, width, height, bits, 0), 0);
		s
	}

	fn sprite(
		&mut self,
		bits: u32,
		width: u32,
		height: u32,
		pixels: &[u8],
		palette: Option<JglPaletteRef>,
	) -> JglSpriteRef {
		let k = JglSystem::get_sprite_data(&mut self.jgl, None, 0).unwrap();
		assert_eq!(
			JglSprite::init(
				&mut self.jgl,
				k,
				Some(pixels),
				width,
				height,
				bits,
				1,
				palette
			),
			0
		);
		if bits == 16 {
			self.jgl
				.sprites
				.get_mut(k)
				.unwrap()
				.heap_pixels_mut()
				.unwrap()
				.copy_from_slice(pixels);
		}
		k
	}

	fn pixels(&self, surface: JglBufferRef) -> Vec<u8> {
		self.jgl
			.surfaces
			.get(surface)
			.unwrap()
			.with_pixels(|pixels, _| pixels.to_vec())
			.unwrap()
	}

	fn pixel16(&self, surface: JglBufferRef, x: usize, y: usize) -> u16 {
		let s = self.jgl.surfaces.get(surface).unwrap();
		let at = 2 * (s.pitch as usize * y + x);
		s.with_pixels(|pixels, _| u16::from_le_bytes([pixels[at], pixels[at + 1]]))
			.unwrap()
	}

	fn rgb555(&self, palette: JglPaletteRef, index: usize) -> u16 {
		self.jgl.palettes.get(palette).unwrap().rgb555_table()[index]
	}
}

#[test]
fn mirrored_walks_read_index_ff_before_the_sprite() {
	let mut o = Objects::new();
	let p = o.palette();
	let s = o.surface(8, 4, 16);
	let k = o.sprite(8, 4, 2, &[5; 8], Some(p));
	// Mirrored in x, unscaled: each row read backwards from its first
	// pixel, the first row's past its first pixel before the sprite.
	JglSystem::set_sprite_scale(&mut o.jgl, (-1i32) as u32, 1, 1);
	assert_eq!(JglSprite::draw(&mut o.jgl, k, Some(s), 0, 0, None, None), 0);
	let drawn = o.rgb555(p, 5);
	assert_eq!(o.pixel16(s, 0, 0), drawn);
	for x in 1..4 {
		assert_eq!(o.pixel16(s, x, 0), 0);
	}
	for x in 0..4 {
		assert_eq!(o.pixel16(s, x, 1), drawn);
	}
}

#[test]
fn y_mirrored_scaled_walks_read_index_ff_past_the_sprite() {
	let mut o = Objects::new();
	let p = o.palette();
	let s = o.surface(16, 16, 16);
	let k = o.sprite(8, 4, 4, &[7; 16], Some(p));
	// Mirrored in y and scaled by 3/2: from the last row downwards, past
	// the sprite's pixels after it.
	JglSystem::set_sprite_scale(&mut o.jgl, 3, (-3i32) as u32, 2);
	assert_eq!(JglSprite::draw(&mut o.jgl, k, Some(s), 0, 0, None, None), 0);
	let drawn = o.rgb555(p, 7);
	// The first row it draws is the sprite's last; the next ones are past it.
	assert_eq!(o.pixel16(s, 1, 1), drawn);
	assert_eq!(o.pixel16(s, 1, 5), 0);
}

#[test]
fn masked_draws_leave_out_pixels_off_the_surface() {
	let mut o = Objects::new();
	let p = o.palette();
	let s = o.surface(8, 4, 16);
	let k = o.sprite(8, 4, 4, &[9; 16], Some(p));
	let mask = o.sprite(8, 4, 4, &[0; 16], None);
	// Off the top left: the first rows lie before the pixels.
	assert_eq!(
		JglSprite::draw_with_alpha(
			&mut o.jgl,
			k,
			Some(mask),
			Some(s),
			(-2i32) as u32,
			(-2i32) as u32,
			None
		),
		0
	);
	// Past the bounds: no pixel's address at all, until the draw passes the
	// surface's end (0x1b).
	assert_eq!(
		JglSprite::draw_with_alpha(&mut o.jgl, k, Some(mask), Some(s), 9, 0, None),
		0x1b
	);
	// A mask smaller than the sprite, which the sprite's pixels index: alpha
	// 0xff past it, so only the sprite's first row is drawn.
	let small = o.sprite(8, 2, 2, &[0; 4], None);
	let fresh = o.surface(8, 4, 16);
	assert_eq!(
		JglSprite::draw_with_alpha(&mut o.jgl, k, Some(small), Some(fresh), 0, 0, None),
		0
	);
	assert_ne!(o.pixel16(fresh, 3, 0), 0);
	assert_eq!(o.pixel16(fresh, 0, 1), 0);
}

#[test]
fn a_16_bit_sprite_onto_8_bits_writes_only_the_surfaces_pixels() {
	let mut o = Objects::new();
	let s = o.surface(4, 4, 8);
	let pixels: Vec<u8> = (1..=32).collect();
	let k = o.sprite(16, 4, 4, &pixels, None);
	JglSprite::set_seethru(o.jgl.sprites.get_mut(k).unwrap(), 0x8000_0000);
	assert_eq!(JglSprite::draw(&mut o.jgl, k, Some(s), 0, 0, None, None), 0);
	// Its rows of 8 bytes at the surface's pitch of 4 pixels: two of them
	// fill the surface's 16 bytes, the others are past it.
	assert_eq!(o.pixels(s), pixels[..16]);
}

#[test]
fn alpha_and_blended_draws_leave_out_pixels_past_onto() {
	let mut o = Objects::new();
	let p = o.palette();
	let under = o.surface(16, 8, 16);
	let onto = o.surface(4, 2, 16);
	let k = o.sprite(8, 8, 8, &[0xe8; 64], Some(p));
	let alpha = o.sprite(8, 8, 8, &[0x40; 64], None);
	let shades = vec![0x1234u16; 32 * 32768];
	assert_eq!(
		JglSprite::draw_antialiased(
			&mut o.jgl,
			k,
			Some(alpha),
			Some(under),
			Some(onto),
			0,
			0,
			None,
			None
		),
		0
	);
	assert_eq!(
		JglSprite::draw_civ3_units(
			&mut o.jgl,
			k,
			Some(under),
			Some(onto),
			0,
			0,
			&shades,
			None,
			None
		),
		0
	);
	// The first row of `onto` holds 4 of the 8 pixels each draw walks there.
	assert_eq!(o.pixel16(onto, 0, 0), 0x1234);
}

#[test]
fn lookups_past_a_table_leave_the_pixel() {
	let mut o = Objects::new();
	let p = o.palette();
	let s = o.surface(4, 4, 16);
	let from = o.surface(2, 2, 16);
	JglBuffer::fill(&mut o.jgl, s, None, 0x7c1f | (-1i32 << 16), None);
	// One level of the 16 that a shade at 50 of 100 needs the eighth of.
	let table = vec![1u16; 32768];
	assert_eq!(
		JglBuffer::fill_shadow_over_underlay(
			&mut o.jgl,
			s,
			Some(&Rect {
				left: 0,
				top: 0,
				right: 4,
				bottom: 4
			}),
			from,
			50,
			&table
		),
		0
	);
	assert_eq!(o.pixel16(s, 3, 3), 0x7c1f);
	// At 100, the second level: its entries, and past `from`'s pixels,
	// which it walks with this surface's pitch, magenta's own.
	let two = vec![2u16; 2 * 32768];
	assert_eq!(
		JglBuffer::fill_shadow_over_underlay(
			&mut o.jgl,
			s,
			Some(&Rect {
				left: 0,
				top: 0,
				right: 4,
				bottom: 4
			}),
			from,
			100,
			&two
		),
		0
	);
	assert_eq!(o.pixel16(s, 3, 3), 2);
	// A sprite's shade levels past its table.
	let k = o.sprite(8, 2, 2, &[0x30; 4], Some(p));
	let short = vec![3u16; 32768];
	assert_eq!(
		JglSprite::draw_multi_table_dest(&mut o.jgl, k, Some(s), 0, 0, &short, None, None),
		0
	);
	assert_eq!(
		JglSprite::draw_16_shadows(&mut o.jgl, k, Some(s), 0, 0, &short, None, None),
		0
	);
	assert_eq!(o.pixel16(s, 0, 0), 2);
}

#[test]
fn slots_stop_at_their_buffers_ends() {
	let mut o = Objects::new();
	let p = o.palette();
	let palette = o.jgl.palettes.get_mut(p).unwrap();
	// Entries past the 256: black, and not set.
	let mut out = [0xaa; 30];
	palette.get_entries(&mut out, 250, 10);
	assert_eq!(out[..3], [250, 5, 125]);
	assert_eq!(out[18..], [0; 12]);
	palette.set_entries(&[1; 30], 250, 10);
	assert_eq!(JglPalette::entry_colour(&mut o.jgl, p, 255), [1, 1, 1]);
	assert_eq!(JglPalette::entry_colour(&mut o.jgl, p, 300), [0, 0, 0]);
	// A buffer shorter than its count.
	o.jgl
		.palettes
		.get(p)
		.unwrap()
		.get_entries(&mut [0; 4], 0, 10);
	// Pixels to copy shorter than the sprite's.
	let k = JglSystem::get_sprite_data(&mut o.jgl, None, 0).unwrap();
	assert_eq!(
		JglSprite::init(&mut o.jgl, k, Some(&[1, 2, 3]), 4, 2, 8, 1, None),
		0
	);
	assert_eq!(
		o.jgl.sprites.get(k).unwrap().heap_pixels().unwrap(),
		[1, 2, 3, 0, 0, 0, 0, 0]
	);
	// Text shorter than its length.
	let s = o.surface(4, 4, 8);
	o.jgl
		.surfaces
		.get_mut(s)
		.unwrap()
		.write_text(0, 0, b"ab", 10);
}
