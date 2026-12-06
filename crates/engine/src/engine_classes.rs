//! The engine's files', timers', fonts' and other objects' classes: each
//! class's identity, its original vtable, and the methods called through
//! it, each the function its vtable's slot holds. A class's identity is
//! the vtable its constructor writes. The window system's classes and its
//! event sink's methods are the interface's.

use civ3_base::Vtable;

use crate::arena::Arena;
use crate::drawing::{DrawingFont, DrawingFontRef, DrawingFontTable, LineRenderer};
use crate::files::{MappedFile, MappedFileRef, StringPool, TextIndex, TextReader};
use crate::ini_file::IniFile;
use crate::state::EngineState;
use crate::timer::EngineTimer;

impl TextReader {
	/// text_reader_vtable, 0x00666218
	pub const class_vtable: Vtable = civ3_base::vtable!(text_reader_vtable);
}

impl TextIndex {
	/// text_index_vtable, 0x006716e8
	pub const class_vtable: Vtable = civ3_base::vtable!(text_index_vtable);
}

impl MappedFile {
	/// mapped_file_vtable, 0x006724ac
	pub const class_vtable: Vtable = civ3_base::vtable!(mapped_file_vtable);

	/// Its vtable's slot 0: the scalar deleting destructor. The original
	/// returns the file's address, which no caller reads: 0.
	pub fn delete_file(es: &mut EngineState, file: MappedFileRef, flags: u32) -> u32 {
		MappedFile::scalar_deleting_destructor(es, file, flags);
		0
	}
}

impl EngineTimer {
	/// timer_vtable, 0x00671f94
	pub const class_vtable: Vtable = civ3_base::vtable!(timer_vtable);
}

impl IniFile {
	/// ini_file_vtable, 0x00666a9c
	pub const class_vtable: Vtable = civ3_base::vtable!(ini_file_vtable);
}

impl LineRenderer {
	/// line_renderer_vtable, 0x006724b4
	pub const class_vtable: Vtable = civ3_base::vtable!(line_renderer_vtable);
}

impl DrawingFont {
	/// font_vtable, 0x0066c3fc
	pub const class_vtable: Vtable = civ3_base::vtable!(font_vtable);

	/// Its vtable's slot 1: the vector deleting destructor, of the array
	/// `fonts` whose first it is.
	pub fn delete_fonts(es: &mut EngineState, fonts: &[DrawingFontRef], flags: u32) {
		DrawingFont::vector_deleting_destructor(es, fonts, flags);
	}
}

impl DrawingFontTable {
	/// font_table_vtable, 0x0066d520
	pub const class_vtable: Vtable = civ3_base::vtable!(font_table_vtable);
}

impl Arena {
	/// arena_vtable, 0x00670994
	pub const class_vtable: Vtable = civ3_base::vtable!(arena_vtable);
}

impl StringPool {
	/// string_pool_vtable, 0x006716fc
	pub const class_vtable: Vtable = civ3_base::vtable!(string_pool_vtable);
}
