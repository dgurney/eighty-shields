//! The Civilopedia's sections' heads, the entries that list a section's
//! entries, the three kinds of resources' and the main one, which lists the
//! sections. A head's page is a list box of the entries' names and small
//! pictures, scrolled to the letter chosen on the form's alphabet.

use civ3_base::Fields;

use crate::civilopedia::CivilopediaEntry;
use crate::list_box::TaggedListBox;
use crate::windows::Embedded;

/// A section's head (vtable civilopedia_section_vtable), 0x820 bytes, its
/// `record` the section's number (Civilopedia's sections).
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct CivilopediaSection {
	pub entry: CivilopediaEntry,
	/// 0x12c, a bit for each kind of entry it lists
	pub kinds: u32,
	/// 0x130, the letter its list is at, where `paged`
	pub page: i8,
	/// 0x131
	pub paged: u8,
	/// 0x132, whether its list is made
	pub listed: u8,
	#[hash(skip)]
	pub pad0: u8,
	/// 0x134, the entry chosen in its list, which choosing again opens, or
	/// -1
	pub chosen: i32,
	/// 0x138, a window of its own, made with the head
	#[hash(skip)]
	pub list: Embedded<TaggedListBox>,
}

impl CivilopediaSection {
	pub const size: u32 = 0x820;
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(CivilopediaSection::LAYOUT.size, CivilopediaSection::size);
		for (path, at) in [
			("kinds", 0x12c),
			("page", 0x130),
			("paged", 0x131),
			("listed", 0x132),
			("chosen", 0x134),
			("list", 0x138),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&CivilopediaSection::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
