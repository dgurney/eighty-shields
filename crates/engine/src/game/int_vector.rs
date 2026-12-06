//! The engine's part of MSVC 6's std::vector<int>: a list of dwords' push,
//! which unit art fills.

use crate::animation::DwordList;

impl<T> DwordList<T> {
	/// The unit art's lists' push (unit_art_sheets' and the others): a
	/// dword at the end of the array, of `capacity`'s room and `count`'s
	/// count, grown first where it is full (to 20, else twice its room), the
	/// old array's elements moved into the new one. 0.
	pub fn push_dword(&mut self, value: T) -> u32 {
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
		0
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn grows_from_20_by_doubling() {
		let mut list = DwordList::<i32>::default();
		for i in 0..41 {
			assert_eq!(list.push_dword(i), 0);
		}
		assert_eq!((list.count, list.capacity), (41, 80));
		assert_eq!(list.items()[40], 40);
	}
}
