//! A RECT, as jgl.dll and the exe pass rectangles.

use civ3_base::Fields;

#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Rect {
	pub left: i32,
	pub top: i32,
	pub right: i32,
	pub bottom: i32,
}

impl Rect {
	/// Nothing inside it: its right not past its left, or its bottom not
	/// below its top (the platform's `Rect::empty`).
	pub const fn empty(self) -> bool {
		self.right <= self.left || self.bottom <= self.top
	}

	/// The part of it inside `other`, or the empty rectangle (0, 0, 0, 0)
	/// where there is none (the platform's `Rect::intersect`).
	pub fn intersect(self, other: Rect) -> Rect {
		let area = Rect {
			left: self.left.max(other.left),
			top: self.top.max(other.top),
			right: self.right.min(other.right),
			bottom: self.bottom.min(other.bottom),
		};
		if area.empty() { Rect::default() } else { area }
	}

	/// The smallest rectangle around both, an empty one counting for
	/// nothing (the platform's `Rect::united`).
	pub fn united(self, other: Rect) -> Rect {
		if self.empty() {
			return if other.empty() {
				Rect::default()
			} else {
				other
			};
		}
		if other.empty() {
			return self;
		}
		Rect {
			left: self.left.min(other.left),
			top: self.top.min(other.top),
			right: self.right.max(other.right),
			bottom: self.bottom.max(other.bottom),
		}
	}

	/// It grown by `dx` at its left and right and `dy` at its top and
	/// bottom, in 32 bits as the original adds (the platform's
	/// `Rect::inflated`).
	pub fn inflated(self, dx: u32, dy: u32) -> Rect {
		Rect {
			left: (self.left as u32 - dx) as i32,
			top: (self.top as u32 - dy) as i32,
			right: (self.right as u32 + dx) as i32,
			bottom: (self.bottom as u32 + dy) as i32,
		}
	}
}

impl From<Rect> for civ3_window::Rect {
	fn from(r: Rect) -> Self {
		Self {
			left: r.left,
			top: r.top,
			right: r.right,
			bottom: r.bottom,
		}
	}
}

impl From<civ3_window::Rect> for Rect {
	fn from(r: civ3_window::Rect) -> Self {
		Self {
			left: r.left,
			top: r.top,
			right: r.right,
			bottom: r.bottom,
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn intersections() {
		let a = Rect {
			left: 0,
			top: 0,
			right: 10,
			bottom: 10,
		};
		let b = Rect {
			left: 5,
			top: -5,
			right: 20,
			bottom: 5,
		};
		assert_eq!(
			a.intersect(b),
			Rect {
				left: 5,
				top: 0,
				right: 10,
				bottom: 5
			}
		);
		let far = Rect {
			left: 30,
			top: 30,
			right: 40,
			bottom: 40,
		};
		assert_eq!(a.intersect(far), Rect::default());
		assert!(Rect::default().empty());
	}
}
