//! A sprite captured from an 8-bit surface: the rectangle's pixels,
//! trimmed of the rows and columns at its edges that are all transparent
//! where the trim flag asks, into a new jgl sprite with the surface's
//! palette. The plain capture's transparent pixels are index 0xff; the
//! ranged one's those of a range of indices, which the copy also turns
//! into its transparent index. Each pixel address the capture asks for
//! locks the surface once more, and the capture unlocks it as the original
//! does, leaving it locked on some returns.

use civ3_jgl::graphsy::Graphsy;
use civ3_jgl::surface::{PixelAt, SurfaceRef as JglSurfaceRef};

use crate::flc::{JglSprite, Sprite, sprite_holder};
use crate::pcx::{Surface, with_surface_pixels};
use crate::state::EngineState;

const transparent: u32 = 0xff;

/// What a capture is given: the rectangle, the transparent index and range,
/// the sprite's flags and whether to trim; and whether the range's pixels
/// are replaced in the copy.
struct Capture<'a> {
	source: Option<&'a Surface>,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
	/// the sprite's transparent index; its low byte replaces
	index: u32,
	low: i32,
	high: i32,
	flags: u32,
	trim: bool,
	replace: bool,
}

/// The rows' and columns' scans over the locked pixels.
struct Scan<'a> {
	a: &'a Capture<'a>,
	pitch: u32,
}

impl Scan<'_> {
	fn in_range(&self, value: u8) -> bool {
		let value = i32::from(value);
		value >= self.a.low && value <= self.a.high
	}

	fn clear(&self, value: u8) -> bool {
		self.in_range(value) && self.a.trim
	}

	/// The row of `width` pixels at `row` all clear.
	fn blank(&self, pixels: &[u8], row: u32) -> bool {
		(0..self.a.width as u32).all(|k| self.clear(pixels[(row + k) as usize]))
	}
}

fn capture(sprite: &mut Sprite, es: &mut EngineState, a: &Capture<'_>) -> u32 {
	let (x, y, width, height) = (a.x, a.y, a.width, a.height);
	let Some(graphics) = a.source.and_then(|s| s.jgl_surface) else {
		return 3;
	};
	if es.jgl_state.surfaces[graphics].lock_pixels().is_none() {
		return 3;
	}
	sprite.release(es);
	if width == 0 || height == 0 {
		return 3;
	}
	// The surface stays locked on these returns, as the original leaves it.
	if x + width > es.jgl_state.surfaces[graphics].get_width() as i32 {
		return 3;
	}
	if y + height > es.jgl_state.surfaces[graphics].get_height() as i32 {
		return 3;
	}
	sprite.jgl_sprite = Graphsy::make_sprite(&mut es.jgl_state, Some(sprite_holder), a.flags);
	let made = sprite.jgl_sprite.expect("graphsy makes the sprite");
	sprite.flags = a.flags;
	es.jgl_state.sprites[made].set_key(a.index);
	sprite.height = height;
	sprite.width = width;
	let at =
		|es: &mut EngineState, px: i32, py: i32| es.jgl_state.surfaces[graphics].pixel8(px, py);
	let unlock = |es: &mut EngineState, count: u32| es.jgl_state.surfaces[graphics].unlock(count);
	let lend = |es: &mut EngineState, f: &mut dyn FnMut(&[u8])| {
		with_surface_pixels(&mut es.jgl_state, graphics, |pixels| f(pixels))
			.expect("a locked surface has its pixels");
	};
	let Some(first) = at(es, x, y) else {
		unlock(es, 1);
		return 7;
	};
	let scan = Scan {
		a,
		pitch: es.jgl_state.surfaces[graphics].get_pitch(),
	};
	let pitch = scan.pitch;
	// The rows at the top that are all transparent.
	sprite.origin_y = 0;
	lend(es, &mut |pixels| {
		let mut row = first.0;
		for _ in 0..height {
			if !scan.blank(pixels, row) {
				break;
			}
			row += pitch;
			sprite.origin_y += 1;
		}
	});
	if sprite.origin_y == height {
		unlock(es, 2);
		return 9;
	}
	unlock(es, 1);
	// Those at the bottom.
	let last = row_at(es, graphics, x, y + height - 1);
	sprite.trimmed_height = height - sprite.origin_y;
	lend(es, &mut |pixels| {
		let mut row = last.0;
		for _ in 0..height {
			let blank = (1..=width as u32)
				.rev()
				.all(|k| scan.clear(pixels[(row + k - 1) as usize]));
			if !blank {
				break;
			}
			row -= pitch;
			sprite.trimmed_height -= 1;
		}
	});
	if sprite.trimmed_height == 0 {
		unlock(es, 2);
		return 9;
	}
	unlock(es, 1);
	// The columns at the left: the fewest transparent pixels a row starts
	// with.
	let top = row_at(es, graphics, x, y + sprite.origin_y);
	sprite.origin_x = width;
	let rows = sprite.trimmed_height;
	lend(es, &mut |pixels| {
		let mut row = top.0;
		for _ in 0..rows {
			let mut k = 0;
			while k < width && scan.clear(pixels[(row + k as u32) as usize]) {
				k += 1;
			}
			if k < sprite.origin_x {
				sprite.origin_x = k;
			}
			row += pitch;
		}
	});
	unlock(es, 1);
	// And at the right.
	let top = row_at(es, graphics, x, y + sprite.origin_y);
	let mut right = width;
	lend(es, &mut |pixels| {
		let mut row = top.0;
		for _ in 0..rows {
			let mut k = 0;
			for p in (1..=width as u32).rev() {
				if !scan.clear(pixels[(row + p - 1) as usize]) {
					break;
				}
				k += 1;
			}
			if k < right {
				right = k;
			}
			row += pitch;
		}
	});
	unlock(es, 1);
	sprite.trimmed_width = width - right - sprite.origin_x;
	if sprite.trimmed_width == 0 {
		return 9;
	}
	let cut_width = sprite.trimmed_width as u32;
	let cut_height = sprite.trimmed_height as u32;
	let mut buffer = vec![0u8; (cut_height * cut_width) as usize];
	let from = row_at(es, graphics, x + sprite.origin_x, y + sprite.origin_y);
	lend(es, &mut |pixels| {
		let mut row = from.0;
		for r in 0..cut_height {
			let to = (r * cut_width) as usize;
			let line = &mut buffer[to..to + cut_width as usize];
			line.copy_from_slice(&pixels[row as usize..(row + cut_width) as usize]);
			if a.replace {
				for pixel in line.iter_mut() {
					if scan.in_range(*pixel) {
						*pixel = a.index as u8;
					}
				}
			}
			row += pitch;
		}
	});
	let palette = es.jgl_state.surfaces[graphics].get_palette();
	let loaded = JglSprite::create(
		&mut es.jgl_state,
		made,
		Some(&buffer),
		cut_width,
		cut_height,
		8,
		a.flags,
		palette,
	);
	if loaded != 0 {
		// The copy's block stays, as the original leaves it.
		sprite.release(es);
		return loaded;
	}
	unlock(es, 1);
	0
}

/// The address of the pixel at (x, y), which the original reads through
/// without testing it: the rectangle is inside the surface.
fn row_at(es: &mut EngineState, graphics: JglSurfaceRef, x: i32, y: i32) -> PixelAt {
	es.jgl_state.surfaces[graphics]
		.pixel8(x, y)
		.expect("a pixel inside the surface has its address")
}

impl Sprite {
	/// capture8(surface, x, y, width, height, flags, trim): 0, or 3 without a
	/// surface with pixels or a size, or for a rectangle past the surface's
	/// size, 7 where its pixel address is none, 9 where it has no pixel left
	/// after trimming, else what the sprite's load gives. The sprite keeps
	/// the rectangle's size, and the trimmed one and where it starts in it
	/// as its cut size and origin.
	pub fn capture8(
		&mut self,
		es: &mut EngineState,
		source: Option<&Surface>,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
		flags: u32,
		trim: u32,
	) -> u32 {
		let a = Capture {
			source,
			x,
			y,
			width,
			height,
			index: transparent,
			low: transparent as i32,
			high: transparent as i32,
			flags,
			trim: trim as u8 != 0,
			replace: false,
		};
		capture(self, es, &a)
	}

	/// The ranged capture replaces pixels from `low` to `high` with `index`.
	pub fn capture_scaled8(
		&mut self,
		es: &mut EngineState,
		source: Option<&Surface>,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
		index: u32,
		low: i32,
		high: i32,
		flags: u32,
		trim: u32,
	) -> u32 {
		let a = Capture {
			source,
			x,
			y,
			width,
			height,
			index,
			low,
			high,
			flags,
			trim: trim as u8 != 0,
			replace: true,
		};
		capture(self, es, &a)
	}
}
