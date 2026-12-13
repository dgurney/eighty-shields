//! Growth of the animation engine's `CArray<T>`.

use crate::animation::ArtArray;

impl<T> ArtArray<T> {
	/// The original keeps its own capacity, starting at 20 and doubling
	/// each time the array fills.
	pub fn push(&mut self, value: T) {
		let room = self.capacity;
		let count = self.count;
		if room <= count {
			let capacity = if room != 0 { room * 2 } else { 20 };
			let mut block = Vec::with_capacity(capacity as usize);
			if let Some(old) = self.array.take() {
				block.extend(old.into_iter().take(count as usize));
			}
			self.array = Some(block);
			self.capacity = capacity;
		}
		let array = self.array.as_mut().expect("a list with room has its array");
		array.truncate(count as usize);
		array.push(value);
		self.count = count + 1;
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn grows_from_20_by_doubling() {
		let mut list = ArtArray::<i32>::default();
		for i in 0..41 {
			list.push(i);
		}
		assert_eq!((list.count, list.capacity), (41, 80));
		assert_eq!(list.items()[40], 40);
	}
}
