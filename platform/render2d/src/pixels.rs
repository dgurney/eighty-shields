// The game retains the base pointer for the lifetime of a surface. Keep
// ownership in raw form so moving a surface through the handle table never
// retags the pixels. Only platform calls borrow slices, while C++ is outside
// the allocation; both sides use these pixels on the game thread.
use std::ops::{Deref, DerefMut};
use std::ptr::NonNull;

pub(crate) struct Pixels(NonNull<[u8]>);

impl Pixels {
	pub fn new(len: usize) -> Option<Self> {
		let mut bytes = Vec::new();
		bytes.try_reserve_exact(len).ok()?;
		bytes.resize(len, 0);
		Some(Self(
			NonNull::new(Box::into_raw(bytes.into_boxed_slice())).unwrap(),
		))
	}

	pub fn as_ptr(&self) -> *mut u8 {
		self.0.as_ptr().cast()
	}
}

// Ownership may move between Rust threads. The C++ pointer is subject to the
// same game-thread access contract as the C++ display's screen buffer.
unsafe impl Send for Pixels {}

impl Deref for Pixels {
	type Target = [u8];

	fn deref(&self) -> &[u8] {
		// SAFETY: this allocation lives until drop; drawing on it is exclusive
		// to the game thread, and a shared borrow cannot overlap a Rust write.
		unsafe { self.0.as_ref() }
	}
}

impl DerefMut for Pixels {
	fn deref_mut(&mut self) -> &mut [u8] {
		// SAFETY: the unique borrow excludes Rust readers and writers, and the
		// game does not access its retained pointer during this borrow.
		unsafe { self.0.as_mut() }
	}
}

impl Drop for Pixels {
	fn drop(&mut self) {
		// SAFETY: the allocation was leaked from a Box and is reclaimed once.
		// C++ relinquishes its pointer at surface destruction.
		unsafe { drop(Box::from_raw(self.0.as_ptr())) }
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::Handles;

	#[test]
	fn retained_pointer_survives_table_growth_and_platform_writes() {
		let mut handles = Handles::new(0x04010000);
		let pixels = Pixels::new(12).unwrap();
		let pointer = pixels.as_ptr();
		let handle = handles.insert(pixels);
		// SAFETY: simulate jgl's write while no platform call borrows pixels.
		unsafe { pointer.write(17) };
		for _ in 0..64 {
			handles.insert(Pixels::new(12).unwrap());
		}
		let pixels = handles.entries.get_mut(&handle).unwrap();
		assert_eq!(pixels.as_ptr(), pointer);
		assert_eq!(pixels[0], 17);
		pixels[0] = 42;
		// SAFETY: the platform write has ended and the surface is still live.
		assert_eq!(unsafe { pointer.read() }, 42);
	}
}
