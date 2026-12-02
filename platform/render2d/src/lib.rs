#![deny(unsafe_code)]

mod bridge;
mod fog;
mod fonts;
mod lines;
mod monochrome;
#[allow(unsafe_code)]
mod pixels;
mod present;
mod surfaces;

use std::collections::HashMap;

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
