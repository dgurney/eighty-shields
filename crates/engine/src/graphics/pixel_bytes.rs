//! A pixel's colour bytes, its red's and its green's top five bits, as
//! bytes. The minimap and the interface's styles read them. The originals
//! ask `JGLSys::screen_mask` (slot 0xb4) for the screen's format, which answers
//! 0: RGB555.

/// Its red.
pub fn color_red_byte(pixel: i32) -> u32 {
	((pixel >> 7) as u32) & 0xf8
}

/// Its green.
pub fn color_green_byte(pixel: i32) -> u32 {
	((pixel >> 2) as u32) & 0xf8
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn channels() {
		assert_eq!(
			[
				color_red_byte(0x7fff),
				color_green_byte(0x7fff),
				color_red_byte(-1),
				color_green_byte(0x1234)
			],
			[248, 248, 248, 136]
		);
	}
}
