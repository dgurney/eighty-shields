#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Rect {
	pub left: i32,
	pub top: i32,
	pub right: i32,
	pub bottom: i32,
}

impl Rect {
	pub fn sized(x: i32, y: i32, width: i32, height: i32) -> Self {
		Self {
			left: x,
			top: y,
			right: x + width,
			bottom: y + height,
		}
	}

	pub fn width(self) -> i32 {
		self.right - self.left
	}
	pub fn height(self) -> i32 {
		self.bottom - self.top
	}
	pub fn empty(self) -> bool {
		self.right <= self.left || self.bottom <= self.top
	}

	pub fn intersect(self, other: Self) -> Self {
		let area = Self {
			left: self.left.max(other.left),
			top: self.top.max(other.top),
			right: self.right.min(other.right),
			bottom: self.bottom.min(other.bottom),
		};
		if area.empty() { Self::default() } else { area }
	}

	pub fn union(self, other: Self) -> Self {
		Self {
			left: self.left.min(other.left),
			top: self.top.min(other.top),
			right: self.right.max(other.right),
			bottom: self.bottom.max(other.bottom),
		}
	}
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Size {
	pub width: u32,
	pub height: u32,
}

impl Size {
	pub fn fit(width: u32, height: u32) -> Self {
		// The masked sprite draw (jgl sprite slot 0x58) steps rows by width,
		// but 16-bit surfaces round pitch up to dwords.
		Self {
			width: width.max(1024) & !1,
			height: height.max(768),
		}
	}

	pub fn rect(self) -> Rect {
		Rect::sized(0, 0, self.width as i32, self.height as i32)
	}
}

#[derive(Clone, Copy)]
pub struct Layout {
	pub screen: Size,
	pub keep_aspect: bool,
	pub integer_scale: bool,
}

impl Layout {
	pub fn rect(self, width: i32, height: i32) -> Rect {
		let Size {
			width: sw,
			height: sh,
		} = self.screen;
		if width <= 0 || height <= 0 || sw == 0 || sh == 0 {
			return Rect::default();
		}
		if !self.keep_aspect && !self.integer_scale {
			return Rect::sized(0, 0, width, height);
		}
		let mut x = f64::from(width) / f64::from(sw);
		let mut y = f64::from(height) / f64::from(sh);
		if self.keep_aspect {
			x = x.min(y);
			y = x;
		}
		if self.integer_scale {
			if x >= 1.0 {
				x = x.floor();
			}
			if y >= 1.0 {
				y = y.floor();
			}
		}
		let w = width.min((f64::from(sw) * x).round() as i32);
		let h = height.min((f64::from(sh) * y).round() as i32);
		Rect::sized((width - w) / 2, (height - h) / 2, w, h)
	}
}

pub struct Mapping {
	screen: Size,
	rect: Rect,
	x_ratio: f32,
	y_ratio: f32,
}

impl Mapping {
	pub fn new(layout: Layout, points: (i32, i32), pixels: (i32, i32)) -> Self {
		let ratio = |point, pixel| {
			if point > 0 {
				pixel as f32 / point as f32
			} else {
				1.0
			}
		};
		Self {
			screen: layout.screen,
			rect: layout.rect(pixels.0, pixels.1),
			x_ratio: ratio(points.0, pixels.0),
			y_ratio: ratio(points.1, pixels.1),
		}
	}

	// Clamped to the screen: a point beside the picture maps to its edge.
	pub fn window_to_screen(&self, x: f32, y: f32) -> (i32, i32) {
		let fx = (x * self.x_ratio - self.rect.left as f32) * self.screen.width as f32
			/ self.rect.width().max(1) as f32;
		let fy = (y * self.y_ratio - self.rect.top as f32) * self.screen.height as f32
			/ self.rect.height().max(1) as f32;
		let clamp =
			|value: f32, size: u32| (value.floor() as i32).clamp(0, size.saturating_sub(1) as i32);
		(clamp(fx, self.screen.width), clamp(fy, self.screen.height))
	}

	// `area`, in window points, as the screen pixels it covers, rounded to
	// the nearest and clipped to the screen.
	pub fn window_area_to_screen(&self, area: Rect) -> Rect {
		let axis = |value: i32, ratio: f32, start: i32, span: i32, size: u32| {
			((value as f32 * ratio - start as f32) * size as f32 / span.max(1) as f32)
				.round()
				.clamp(0.0, size as f32) as i32
		};
		let x = |value| {
			axis(
				value,
				self.x_ratio,
				self.rect.left,
				self.rect.width(),
				self.screen.width,
			)
		};
		let y = |value| {
			axis(
				value,
				self.y_ratio,
				self.rect.top,
				self.rect.height(),
				self.screen.height,
			)
		};
		Rect {
			left: x(area.left),
			top: y(area.top),
			right: x(area.right),
			bottom: y(area.bottom),
		}
	}

	pub fn window_delta_to_screen(&self, dx: f32, dy: f32) -> (f32, f32) {
		(
			dx * self.x_ratio * self.screen.width as f32 / self.rect.width().max(1) as f32,
			dy * self.y_ratio * self.screen.height as f32 / self.rect.height().max(1) as f32,
		)
	}

	// SDL positions the pointer in window coordinates, including on a
	// high-density display. Letterboxing doesn't enlarge the cursor.
	pub fn cursor_size(&self) -> (i32, i32) {
		let (dx, dy) = self.window_delta_to_screen(1.0, 1.0);
		let extent = |step: f32| (crate::input::CURSOR_SIZE as f32 / step).round().max(1.0) as i32;
		(extent(dx), extent(dy))
	}

	pub fn screen_to_window(&self, x: i32, y: i32) -> (f32, f32) {
		(
			(self.rect.left as f32
				+ (x as f32 + 0.5) * self.rect.width() as f32 / self.screen.width as f32)
				/ self.x_ratio,
			(self.rect.top as f32
				+ (y as f32 + 0.5) * self.rect.height() as f32 / self.screen.height as f32)
				/ self.y_ratio,
		)
	}
}

pub fn requested_size(width: i32, height: i32, scale: f32, fixed: (i32, i32)) -> Size {
	let axis = |pixels, setting| {
		if setting > 0 {
			setting as u32
		} else {
			(pixels as f32 / scale).round() as u32
		}
	};
	Size {
		width: axis(width, fixed.0),
		height: axis(height, fixed.1),
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn fitted_dimensions_clamp_and_round_width_down() {
		assert_eq!(
			Size::fit(601, 700),
			Size {
				width: 1024,
				height: 768
			}
		);
		let wanted = requested_size(2562, 1700, 2.0, (0, 900));
		assert_eq!(
			wanted,
			Size {
				width: 1281,
				height: 900
			}
		);
		assert_eq!(
			Size::fit(wanted.width, wanted.height),
			Size {
				width: 1280,
				height: 900
			}
		);
	}

	#[test]
	fn cursor_follows_the_image_in_window_points() {
		let layout = Layout {
			screen: Size::fit(1024, 768),
			keep_aspect: true,
			integer_scale: false,
		};
		let mapping = |layout, points| Mapping::new(layout, points, (3072, 1536));
		assert_eq!(mapping(layout, (1536, 768)).cursor_size(), (32, 32));
		assert_eq!(mapping(layout, (3072, 1536)).cursor_size(), (64, 64));
		assert_eq!(
			mapping(
				Layout {
					keep_aspect: false,
					..layout
				},
				(1536, 768)
			)
			.cursor_size(),
			(48, 32)
		);
	}

	#[test]
	fn shared_layout_and_hidpi_mapping() {
		let screen = Size::fit(1024, 768);
		let layout = Layout {
			screen,
			keep_aspect: true,
			integer_scale: false,
		};
		assert_eq!(layout.rect(1800, 1200), Rect::sized(100, 0, 1600, 1200));
		let mapping = Mapping::new(layout, (900, 800), (1800, 1200));
		for (x, y) in [(0, 0), (612, 325), (1023, 767)] {
			let (wx, wy) = mapping.screen_to_window(x, y);
			assert_eq!(mapping.window_to_screen(wx, wy), (x, y));
		}
		assert_eq!(mapping.window_to_screen(49.0, 0.0), (0, 0));
		assert_eq!(mapping.window_to_screen(850.0, 0.0), (1023, 0));
		assert_eq!(
			mapping.window_area_to_screen(Rect::sized(0, 0, 900, 800)),
			Rect::sized(0, 0, 1024, 768)
		);
		assert_eq!(
			mapping.window_area_to_screen(Rect::sized(100, 0, 700, 780)),
			Rect::sized(64, 0, 896, 749)
		);
		let (dx, dy) = mapping.window_delta_to_screen(100.0, 50.0);
		assert!((dx - 128.0).abs() < 1e-4 && (dy - 48.0).abs() < 1e-4);
		assert_eq!(
			Layout {
				integer_scale: true,
				..layout
			}
			.rect(1800, 1200),
			Rect::sized(388, 216, 1024, 768)
		);
		assert_eq!(
			Layout {
				integer_scale: true,
				..layout
			}
			.rect(512, 384),
			Rect::sized(0, 0, 512, 384)
		);
		assert_eq!(
			Layout {
				keep_aspect: false,
				..layout
			}
			.rect(1800, 1200),
			Rect::sized(0, 0, 1800, 1200)
		);
	}
}
