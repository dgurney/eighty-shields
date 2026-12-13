//! The engine's files', timers', fonts' and other objects' classes: each
//! class's identity, its original vtable, and the methods called through
//! it, each the function its vtable's slot holds. A class's identity is
//! the vtable its constructor writes. The window system's classes and its
//! event sink's methods are the interface's.

use civ3_base::Vtable;

use crate::arena::Arena;
use crate::drawing::{Font, FontFamily, GlSystem};
use crate::files::{MappedFile, StringPool, TextIndex, TextReader};
use crate::ini_file::IniReader;
use crate::timer::EngineTimer;

impl TextReader {
	/// text_reader_vtable, 0x00666218
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(TEXT_READER_VTABLE);
}

impl TextIndex {
	/// text_index_vtable, 0x006716e8
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(TEXT_INDEX_VTABLE);
}

impl MappedFile {
	/// mapped_file_vtable, 0x006724ac
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(MAPPED_FILE_VTABLE);
}

impl EngineTimer {
	/// timer_vtable, 0x00671f94
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(TIMER_VTABLE);
}

impl IniReader {
	/// ini_reader_vtable, 0x00666a9c
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(INI_READER_VTABLE);
}

impl GlSystem {
	/// gl_system_vtable, 0x006724b4
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(GL_SYSTEM_VTABLE);
}

impl Font {
	/// font_vtable, 0x0066c3fc
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(FONT_VTABLE);
}

impl FontFamily {
	/// font_family_vtable, 0x0066d520
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(FONT_FAMILY_VTABLE);
}

impl Arena {
	/// arena_vtable, 0x00670994
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(ARENA_VTABLE);
}

impl StringPool {
	/// string_pool_vtable, 0x006716fc
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(STRING_POOL_VTABLE);
}
