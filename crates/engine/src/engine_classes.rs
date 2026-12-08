//! The engine's files', timers', fonts' and other objects' classes: each
//! class's identity, its original vtable, and the methods called through
//! it, each the function its vtable's slot holds. A class's identity is
//! the vtable its constructor writes. The window system's classes and its
//! event sink's methods are the interface's.

use civ3_base::Vtable;

use crate::arena::Arena;
use crate::drawing::{DrawingFont, DrawingFontTable, LineRenderer};
use crate::files::{MappedFile, StringPool, TextIndex, TextReader};
use crate::ini_file::IniFile;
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

impl IniFile {
	/// ini_file_vtable, 0x00666a9c
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(INI_FILE_VTABLE);
}

impl LineRenderer {
	/// line_renderer_vtable, 0x006724b4
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(LINE_RENDERER_VTABLE);
}

impl DrawingFont {
	/// font_vtable, 0x0066c3fc
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(FONT_VTABLE);
}

impl DrawingFontTable {
	/// font_table_vtable, 0x0066d520
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(FONT_TABLE_VTABLE);
}

impl Arena {
	/// arena_vtable, 0x00670994
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(ARENA_VTABLE);
}

impl StringPool {
	/// string_pool_vtable, 0x006716fc
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(STRING_POOL_VTABLE);
}
