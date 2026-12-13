#![deny(unsafe_code)]
//! The game's drawing: surfaces of 8 or 16 bits a pixel (jgl's DIB sections
//! and their DCs) that the game draws into and copies between, the fonts and
//! text measures that decide its layout, its antialiased lines, the terrain
//! art read from the install, and the presentation of a surface into the
//! screen buffer.

mod fog;
mod fonts;
pub mod lines;
mod monochrome;
mod present;
mod renderer;
pub mod surface;
mod surfaces;
pub use surfaces::rgb555_to_rgb;
pub mod text;

use std::collections::HashMap;

// The fog of war's palette indices, from the install's FogOfWar.pcx.
pub mod terrain_art {
	pub use crate::fog::fog_indices;
}

// A rectangle of pixels, its right and bottom edges excluded.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Rect {
	pub left: i32,
	pub top: i32,
	pub right: i32,
	pub bottom: i32,
}

impl Rect {
	pub fn sized(width: i32, height: i32) -> Self {
		Self {
			left: 0,
			top: 0,
			right: width,
			bottom: height,
		}
	}

	pub fn width(self) -> i32 {
		self.right - self.left
	}

	pub fn height(self) -> i32 {
		self.bottom - self.top
	}

	pub fn is_empty(self) -> bool {
		self.right <= self.left || self.bottom <= self.top
	}

	pub fn intersect(self, other: Self) -> Self {
		Self {
			left: self.left.max(other.left),
			top: self.top.max(other.top),
			right: self.right.min(other.right),
			bottom: self.bottom.min(other.bottom),
		}
	}
}

struct Handles<T> {
	next: u32,
	entries: HashMap<u32, T>,
}

impl<T> Handles<T> {
	fn new(first: u32) -> Self {
		Self {
			next: first,
			entries: HashMap::new(),
		}
	}

	fn insert(&mut self, value: T) -> u32 {
		let handle = self.next;
		self.next = handle.checked_add(1).expect("rendering handles exhausted");
		self.entries.insert(handle, value);
		handle
	}
}
