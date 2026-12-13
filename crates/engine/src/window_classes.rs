//! The engine's part of the window classes, whose classes are the
//! interface's: the standalone surface's slot 0, and the surface as jgl
//! reaches it. Its class's identity and owner window
//! (`Buffer::is_graphicwin`) are its `buffer_vtable` field.

use civ3_jgl::surface::{EngineBuffer, JglBufferRef};

use crate::pcx::{Buffer, BufferOwner};

impl Buffer {
	/// Slot 0 (width, height, bits, flags), which graphsy calls on the
	/// screen's surface through the event sink (`EventSink::make_surface`):
	/// `init_buffer`.
	pub fn make(
		&mut self,
		owner: &mut dyn BufferOwner,
		width: i32,
		height: i32,
		bits: i32,
		flags: u32,
	) -> u32 {
		self.init_buffer(owner, width as u32, height as u32, bits as u32, flags)
	}
}

impl EngineBuffer for Buffer {
	fn jgl_buffer(&mut self) -> &mut Option<JglBufferRef> {
		&mut self.jgl_buffer
	}
}
