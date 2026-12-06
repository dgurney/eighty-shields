//! The engine's part of the window classes, whose classes are the
//! interface's: the standalone surface's slot 0, and the surface as jgl
//! reaches it. Its class's identity and owner window
//! (`Surface::delegate_window`) are its `surface_vtable` field.

use civ3_jgl::surface::{EngineSurface, SurfaceRef as JglSurfaceRef};

use crate::pcx::{Surface, SurfaceOwner};

impl Surface {
	/// Slot 0 (width, height, bits, flags), which graphsy calls on the
	/// screen's surface through the event sink (`EventSink::make_surface`):
	/// `slot_init`.
	pub fn make(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		width: i32,
		height: i32,
		bits: i32,
		flags: u32,
	) -> u32 {
		self.slot_init(owner, width as u32, height as u32, bits as u32, flags)
	}
}

impl EngineSurface for Surface {
	fn jgl_surface(&mut self) -> &mut Option<JglSurfaceRef> {
		&mut self.jgl_surface
	}
}
