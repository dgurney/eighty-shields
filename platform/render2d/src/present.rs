use std::ops::Range;
use std::time::Duration;

use civ3_core::clock;

use crate::Rect;
use crate::surface::{Placement, Presentation};
use crate::surfaces::{Surface, rgb555_to_rgb};

pub struct Screen<'a> {
	pub pixels: &'a mut [u32],
	pub width: usize,
	pub height: usize,
}

impl Screen<'_> {
	fn row(&mut self, y: usize) -> &mut [u32] {
		&mut self.pixels[y * self.width..(y + 1) * self.width]
	}
}

fn rgb555_row(input: &[u8], output: &mut [u32]) {
	for (pixel, dest) in input.as_chunks::<2>().0.iter().zip(output) {
		*dest = rgb555_to_rgb(u16::from_le_bytes(*pixel));
	}
}

// Compare after conversion so unused RGB555 bits and equivalent palette
// indices don't dirty the texture. Rows arrive in screen order.
fn update_row(dest: &mut [u32], pixels: &[u32], x: usize, y: usize, damage: &mut Rect) {
	if dest == pixels {
		return;
	}
	let pairs = || dest.iter().zip(pixels);
	let first = pairs().position(|(a, b)| a != b).unwrap();
	let end = pairs().rposition(|(a, b)| a != b).unwrap() + 1;
	dest[first..end].copy_from_slice(&pixels[first..end]);
	let left = (x + first) as i32;
	let right = (x + end) as i32;
	if damage.is_empty() {
		damage.top = y as i32;
		damage.left = left;
		damage.right = right;
	} else {
		damage.left = damage.left.min(left);
		damage.right = damage.right.max(right);
	}
	damage.bottom = y as i32 + 1;
}

// Headless playback often overwrites a frame before anyone reads it. Keep
// one waiting span per row in RGB555. Adjacent spans merge; a disjoint
// write converts the old span first so the gap keeps its screen pixels.
#[derive(Default)]
pub struct Waiting {
	pixels: Vec<u8>,
	rows: Vec<Range<usize>>,
	any: bool,
	converted: Vec<u32>,
}

impl Placement {
	pub fn clip(self, width: usize, height: usize) -> Rect {
		let frame = self.frame;
		let mut clip = Rect::sized(frame.width(), frame.height()).intersect(Rect {
			left: -frame.left,
			top: -frame.top,
			right: width as i32 - frame.left,
			bottom: height as i32 - frame.top,
		});
		if self.painting_active {
			clip = clip.intersect(self.painting);
		}
		clip.intersect(self.area)
	}
}

impl Waiting {
	pub fn forget(&mut self) {
		self.rows.clear();
		self.any = false;
	}

	pub fn convert(&mut self, screen: &mut Screen<'_>) {
		if self.any {
			for y in 0..self.rows.len() {
				self.convert_row(screen, y);
			}
			self.any = false;
		}
	}

	fn convert_row(&mut self, screen: &mut Screen<'_>, y: usize) {
		let span = std::mem::take(&mut self.rows[y]);
		if !span.is_empty() {
			let row = y * screen.width;
			let input = &self.pixels[2 * (row + span.start)..2 * (row + span.end)];
			rgb555_row(input, &mut screen.row(y)[span]);
		}
	}

	fn store_row(&mut self, screen: &mut Screen<'_>, y: usize, x: Range<usize>, input: &[u8]) {
		if self.rows.is_empty() {
			self.rows.resize(screen.height, 0..0);
			self.pixels.resize(screen.width * screen.height * 2, 0);
		}
		let span = &self.rows[y];
		if !span.is_empty() && (x.start > span.end || x.end < span.start) {
			self.convert_row(screen, y);
		}
		let row = y * screen.width;
		self.pixels[2 * (row + x.start)..2 * (row + x.end)].copy_from_slice(input);
		let span = &mut self.rows[y];
		*span = if span.start == span.end {
			x
		} else {
			span.start.min(x.start)..span.end.max(x.end)
		};
		self.any = true;
	}

	pub fn present(
		&mut self,
		src: &Surface,
		placement: Placement,
		mut screen: Screen<'_>,
	) -> Presentation {
		let Placement {
			frame,
			area,
			source_x,
			source_y,
			visible,
			..
		} = placement;
		let window_x = frame.left;
		let window_y = frame.top;
		let clip = placement.clip(screen.width, screen.height);
		if clip.is_empty() {
			return Presentation {
				found: true,
				..Presentation::default()
			};
		}
		// Headless RGB555 rows can still be waiting for conversion. Only a
		// visible screen has current pixels to compare against on every blit.
		let mut damage = Rect::default();
		if !visible {
			damage = Rect {
				left: clip.left + window_x,
				top: clip.top + window_y,
				right: clip.right + window_x,
				bottom: clip.bottom + window_y,
			};
		}
		let off = source_x - area.left;
		let lo = clip.left.max(-off);
		let hi = clip.right.min(src.layout.size.right - off);
		let top = clip.top.max(area.top - source_y);
		let bottom = clip
			.bottom
			.min(area.top - source_y + src.layout.size.bottom);
		if lo < hi && top < bottom {
			let dest_x = (lo + window_x) as usize..(hi + window_x) as usize;
			let source_x = (lo + off) as usize..(hi + off) as usize;
			if visible || src.layout.palette.is_some() {
				self.convert(&mut screen);
			}
			if visible {
				self.converted.resize(dest_x.len(), 0);
			}
			for y in top..bottom {
				let sy = source_y + (y - area.top);
				let ty = (y + window_y) as usize;
				let row = &src.pixels[src.layout.row(sy)];
				let dest = &mut screen.row(ty)[dest_x.clone()];
				if let Some(palette) = &src.layout.palette {
					let output = if visible {
						&mut self.converted[..]
					} else {
						&mut *dest
					};
					for (&index, pixel) in row[source_x.clone()].iter().zip(output) {
						*pixel = palette[index as usize];
					}
				} else {
					let input = &row[2 * source_x.start..2 * source_x.end];
					if !visible {
						self.store_row(&mut screen, ty, dest_x.clone(), input);
						continue;
					}
					rgb555_row(input, &mut self.converted);
				}
				if visible {
					update_row(dest, &self.converted, dest_x.start, ty, &mut damage);
				}
			}
		}
		Presentation {
			found: true,
			damage,
			charged_area: clip.width() as u64 * clip.height() as u64,
		}
	}
}

// The animation at 0x004f00f0 counts 400 full-window blits. The modeled
// cost is 1/60 s per screen's worth of pixels, with work since the previous
// blit paying down that deadline. Charge after the frame is presented,
// including when headless, without dispatching host events.
pub fn charge_window_blit(deadline: &mut u64, area: u64, screen_area: u64) -> u64 {
	if area == 0 || screen_area == 0 {
		return 0;
	}
	let cost = area.min(screen_area) * 1_000_000 / (screen_area * clock::WINDOW_BLIT_HZ);
	let now = clock::now_us();
	*deadline = (*deadline + cost).max(now);
	let due = *deadline - now;
	if clock::deterministic() {
		clock::advance_us(due);
		clock::trace(format_args!("blit {area} {due}"));
		due
	} else if due >= 1000 {
		// Sub-millisecond charges accumulate instead of paying a full sleep.
		clock::sleep(Duration::from_micros(due));
		clock::now_us() - now
	} else {
		0
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn rgb555_conversion_and_tail() {
		let values = [
			0x8000_u16, 0x7c00, 0x03e0, 0x001f, 0x7fff, 0x6a53, 0x0421, 0x2108, 0x7c1f,
		];
		let input: Vec<u8> = values.into_iter().flat_map(u16::to_le_bytes).collect();
		let mut pixels = [0; 9];
		rgb555_row(&input, &mut pixels);
		assert_eq!(
			pixels,
			[
				0, 0xff0000, 0x00ff00, 0x0000ff, 0xffffff, 0xd6949c, 0x080808, 0x424242, 0xff00ff
			]
		);
	}

	#[test]
	fn visible_damage_tracks_changed_pixels_but_charges_the_whole_blit() {
		let mut waiting = Waiting::default();
		let mut pixels = [0; 24];
		let mut src = Surface::new(4, 3, 16, &[]).unwrap();
		let mut present = |src: &Surface| {
			waiting.present(
				src,
				Placement {
					frame: Rect {
						left: 1,
						top: 1,
						right: 5,
						bottom: 4,
					},
					area: Rect::sized(4, 3),
					visible: true,
					..Placement::default()
				},
				Screen {
					pixels: &mut pixels,
					width: 6,
					height: 4,
				},
			)
		};
		src.pixels[4] = 31;
		src.pixels[18] = 31;
		let result = present(&src);
		assert_eq!(
			result.damage,
			Rect {
				left: 2,
				top: 1,
				right: 4,
				bottom: 4
			}
		);
		assert_eq!(result.charged_area, 12);
		src.pixels[5] = 0x80;
		let same = present(&src);
		assert!(same.damage.is_empty());
		assert_eq!(same.charged_area, 12);
		let mut indexed = Surface::new(4, 3, 8, &[0, 0xff]).unwrap();
		indexed.pixels[2] = 1;
		indexed.pixels[9] = 1;
		assert!(present(&indexed).damage.is_empty());
		indexed.pixels[9] = 0;
		assert_eq!(
			present(&indexed).damage,
			Rect {
				left: 2,
				top: 3,
				right: 3,
				bottom: 4
			}
		);
		assert_eq!(pixels[6 + 3], 0xff);
	}

	#[test]
	fn headless_spans_merge_and_flush_before_indexed_presents() {
		let mut waiting = Waiting::default();
		let mut output = [0; 12];
		let mut rgb555 = Surface::new(4, 1, 16, &[]).unwrap();
		rgb555
			.pixels
			.copy_from_slice(&[0x1f, 0, 0x00, 0x7c, 0xe0, 3, 0xff, 0x7f]);
		let mut present = |src: &Surface, left, right, visible| {
			let frame = Rect {
				left: -1,
				top: 1,
				right: 5,
				bottom: 3,
			};
			let area = Rect {
				left,
				top: 0,
				right,
				bottom: 1,
			};
			let placement = Placement {
				frame,
				area,
				source_x: 0,
				source_y: 0,
				visible,
				painting: Rect::default(),
				painting_active: false,
			};
			waiting.present(
				src,
				placement,
				Screen {
					pixels: &mut output,
					width: 6,
					height: 2,
				},
			)
		};

		let region = present(&rgb555, 0, 3, false);
		assert_eq!(region.charged_area, 2);
		assert_eq!((region.damage.left, region.damage.top), (0, 1));
		present(&rgb555, 3, 4, false);
		present(&rgb555, 5, 6, false);

		let mut indexed = Surface::new(1, 1, 8, &[0, 0x123456]).unwrap();
		indexed.pixels[0] = 1;
		present(&indexed, 3, 4, false);
		assert_eq!(
			&output[6..],
			&[0xff0000, 0x00ff00, 0x123456, 0, 0x0000ff, 0]
		);
		waiting.convert(&mut Screen {
			pixels: &mut output,
			width: 6,
			height: 2,
		});
		assert_eq!(output[8], 0x123456);

		waiting.store_row(
			&mut Screen {
				pixels: &mut output,
				width: 6,
				height: 2,
			},
			0,
			0..1,
			&[0xff, 0x7f],
		);
		waiting.forget();
		waiting.convert(&mut Screen {
			pixels: &mut output,
			width: 6,
			height: 2,
		});
		assert_eq!(output[0], 0);
	}
}
