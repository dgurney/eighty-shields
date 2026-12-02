#[derive(Clone, Copy)]
pub(crate) struct Coefficients {
	y0: i32,
	ky: i32,
	krv: i32,
	kgu: i32,
	kgv: i32,
	kbu: i32,
}

impl Coefficients {
	pub fn bt601(full_range: bool) -> Self {
		// BT.601 in 16.16 fixed point. Bink revisions before 'k' use
		// video levels (16–235 for luma, 16–240 for chroma).
		if full_range {
			Self {
				y0: 0,
				ky: 65536,
				krv: 91881,
				kgu: 22554,
				kgv: 46802,
				kbu: 116130,
			}
		} else {
			Self {
				y0: 16,
				ky: 76309,
				krv: 104597,
				kgu: 25675,
				kgv: 53279,
				kbu: 132201,
			}
		}
	}

	pub fn convert_row(self, out: &mut [u32], y: &[u8], u: &[u8], v: &[u8]) {
		let clamp = |value: i32| (value >> 16).clamp(0, 255) as u32;
		for (x, pixel) in out.iter_mut().enumerate() {
			let luma = (i32::from(y[x]) - self.y0) * self.ky + 32768;
			let u = i32::from(u[x / 2]) - 128;
			let v = i32::from(v[x / 2]) - 128;
			let red = clamp(luma + self.krv * v);
			let green = clamp(luma - self.kgu * u - self.kgv * v);
			let blue = clamp(luma + self.kbu * u);
			*pixel = (red << 16) | (green << 8) | blue;
		}
	}
}

#[derive(Debug, Eq, PartialEq)]
pub(crate) struct Damage {
	pub x: u32,
	pub y: u32,
	pub width: u32,
	pub height: u32,
}

pub(crate) fn blit(
	source: &[u32],
	(width, height): (u32, u32),
	(x, y): (i64, i64),
	screen: &mut [u32],
	(screen_width, screen_height): (u32, u32),
) -> Option<Damage> {
	let left = 0.max(x);
	let top = 0.max(y);
	let right = i64::from(screen_width).min(x + i64::from(width));
	let bottom = i64::from(screen_height).min(y + i64::from(height));
	if left >= right || top >= bottom {
		return None;
	}

	let count = (right - left) as usize;
	for row in top..bottom {
		let src = (row - y) as usize * width as usize + (left - x) as usize;
		let dst = row as usize * screen_width as usize + left as usize;
		screen[dst..dst + count].copy_from_slice(&source[src..src + count]);
	}
	Some(Damage {
		x: left as u32,
		y: top as u32,
		width: count as u32,
		height: (bottom - top) as u32,
	})
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn video_range_uses_limited_luma_and_chroma() {
		let mut out = [0; 5];
		Coefficients::bt601(false).convert_row(
			&mut out,
			&[16, 235, 81, 145, 128],
			&[128, 90, 240],
			&[128, 240, 16],
		);
		assert_eq!(out, [0x000000, 0xffffff, 0xfe0000, 0xff4a4a, 0x00b2ff]);
	}

	#[test]
	fn full_range_preserves_luma_and_uses_full_range_chroma() {
		let mut out = [0; 5];
		Coefficients::bt601(true).convert_row(
			&mut out,
			&[16, 235, 81, 145, 128],
			&[128, 90, 240],
			&[128, 240, 16],
		);
		assert_eq!(out, [0x101010, 0xebebeb, 0xee0e0e, 0xff4e4e, 0x00a9ff]);
	}

	#[test]
	fn clips_negative_origins_and_leaves_other_pixels_alone() {
		let mut screen = [0; 6];
		let source = [1, 2, 3, 4, 5, 6, 7, 8, 9];
		assert_eq!(
			blit(&source, (3, 3), (-1, -1), &mut screen, (3, 2)),
			Some(Damage {
				x: 0,
				y: 0,
				width: 2,
				height: 2
			}),
		);
		assert_eq!(screen, [5, 6, 0, 8, 9, 0]);
		assert_eq!(blit(&source, (3, 3), (3, 0), &mut screen, (3, 2)), None);
		assert_eq!(screen, [5, 6, 0, 8, 9, 0]);
	}
}
