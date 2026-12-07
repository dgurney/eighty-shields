//! The game's line object (`EngineState::opengl_renderer`,
//! 0x0062b110..0x0062b5f0), which drew with OpenGL and draws with the
//! platform's line pens.
//!
//! The original's drawing, colour, width and stipple calls ignore the object
//! and act on the thread's current OpenGL context, which init makes the
//! object's own and close releases (wglMakeCurrent(0, 0)). The game has one
//! line object, drawn with on the thread that inits it, so the current
//! context is always the object's context: init makes it current only where
//! it stores it, close clears both, and an init that fails at the DC returns
//! before either changes, while one that fails at wglCreateContext has
//! closed the old context first and stores 0. Where the context is 0, the
//! calls do nothing, as with none current.

use civ3_base::F32;
use civ3_render2d::lines;

use crate::drawing::LineRenderer;
use crate::pcx::Surface;
use crate::state::EngineState;

/// glColor4f with the object's colour, on the current context.
fn color(line: &LineRenderer) {
	lines::color(
		line.context,
		line.rgba[0].get(),
		line.rgba[1].get(),
		line.rgba[2].get(),
		line.rgba[3].get(),
	);
}

impl LineRenderer {
	/// The constructor (0x0062b110): its vtable, its pen none, mode 3 and
	/// white.
	pub fn new() -> Self {
		Self {
			vtable: civ3_base::vtable!(LINE_RENDERER_VTABLE),
			// The original sets this on Windows 2000 and later
			// (GetVersionExA's major version 5 or more), which the game is
			// taken to run on.
			nt_dib_order: 1,
			context: 0,
			mode: 3,
			rgba: [F32::new(1.0); 4],
			..Self::default()
		}
	}

	/// The scalar deleting destructor (0x0062b170), whose destructor only
	/// restores the class's vtable (the object's place is its owner's).
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		self.vtable = civ3_base::vtable!(LINE_RENDERER_VTABLE);
	}

	/// Made ready to draw on `surface`'s drawing surface (0x0062b1a0): 0, or
	/// 2 where it has no DC or the pen cannot be opened.
	pub fn init(&mut self, es: &mut EngineState, surface: Option<&mut Surface>) -> u32 {
		let surface = surface.expect("the line object draws on a surface");
		let graphics = surface
			.jgl_surface
			.expect("the line object's surface has its jgl surface");
		let dc = es.jgl_state.surfaces[graphics].hold_dc();
		if dc == 0 {
			return 2;
		}
		if self.active != 0 {
			self.close();
		}
		// ChoosePixelFormat and SetPixelFormat, once for each surface.
		if surface.pixel_format_set == 0 {
			lines::prepare(dc);
			surface.pixel_format_set = 1;
		}
		// wglCreateContext, then wglMakeCurrent, which cannot fail on a
		// context just made on the same DC.
		self.context = lines::open(dc);
		if self.context == 0 {
			return 2;
		}
		self.active = 1;
		self.configure();
		// The original then sets the projection to the surface's size: with
		// nt_dib_order set, glOrtho(0, w, 0, h, -1, 1), which with NT's
		// generic OpenGL addressing a DIB's scanlines in memory order puts
		// game row 0 at the top of a top-down DIB; without it (Windows 9x),
		// glOrtho(0, w, h, 0, -1, 1). Pens draw top-down, the first, and
		// nt_dib_order is always set. The size it took from the surface
		// (slots 0xd8 and 0xdc) is the DIB's, which jgl makes at the
		// surface's size, and the pen takes it from there.
		0
	}

	/// 0x0062b3d0
	pub fn close(&mut self) {
		if self.context != 0 {
			lines::close(self.context);
			self.context = 0;
		}
		self.active = 0;
	}

	/// 0x0062b400: the original sets the fastest perspective correction,
	/// line smoothing at its nicest, and blending with (GL_SRC_ALPHA,
	/// GL_ONE_MINUS_SRC_ALPHA). Pens always draw so.
	pub fn configure(&mut self) {}

	/// 0x0062b450: glBegin(GL_LINES), two glVertex2i, glEnd and glFlush.
	pub fn draw_line(&mut self, x1: i32, y1: i32, x2: i32, y2: i32) {
		lines::line(self.context, x1, y1, x2, y2);
	}

	/// Its colour, of an RGB555 pixel (0x0062b490). The original asks jgl's
	/// IsRGB565 (slot 0xb4) for its red and its green, which answers 0.
	pub fn set_color(&mut self, pixel: u32) {
		let scale = 1.0f32 / 255.0f32;
		self.rgba[0] = F32::new(((pixel >> 7) & 0xf8) as f32 * scale);
		self.rgba[1] = F32::new(((pixel >> 2) & 0xf8) as f32 * scale);
		self.rgba[2] = F32::new(f32::from((pixel << 3) as u8) * scale);
		color(self);
	}

	/// 0x0062b570
	pub fn set_opacity(&mut self, opacity: u8) {
		self.rgba[3] = F32::new(f32::from(opacity) * (1.0f32 / 255.0f32));
		color(self);
	}

	/// 0x0062b5b0: glLineWidth.
	pub fn set_line_width(&mut self, width: i32) {
		lines::width(self.context, width as f32);
	}

	/// 0x0062b5d0: glEnable(GL_LINE_STIPPLE), then glLineStipple(5,
	/// 0xAAAA), each bit of the pattern 5 pixels from its low bit up: 5 off,
	/// 5 on, and so on.
	pub fn stipple_on(&mut self) {
		lines::dashed(self.context, true);
	}

	/// 0x0062b5f0: glDisable(GL_LINE_STIPPLE).
	pub fn stipple_off(&mut self) {
		lines::dashed(self.context, false);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn colours_without_a_pen() {
		let mut line = LineRenderer::new();
		assert_eq!(
			(line.nt_dib_order, line.mode, line.rgba[3].get()),
			(1, 3, 1.0)
		);
		// Expected stored float bits for RGB channels of each 16-bit pixel.
		for (pixel, rgb) in [
			(0x7fff, [0x3f78_f8fa, 0x3f78_f8fa, 0x3f78_f8fa]),
			(0x1234, [0x3e00_8081, 0x3f08_8889, 0x3f20_a0a1]),
			(0x8000_d555, [0x3f28_a8a9, 0x3ea0_a0a1, 0x3f28_a8a9]),
			(0, [0, 0, 0]),
		] {
			line.set_color(pixel);
			let channels: Vec<u32> = line.rgba[..3].iter().map(|c| c.stored()).collect();
			assert_eq!(channels, rgb, "{pixel:#x}");
		}
		for (opacity, alpha) in [
			(0, 0),
			(0x80, 0x3f00_8081),
			(0xff, 0x3f80_0000),
			(0x33, 0x3e4c_ccce),
		] {
			line.set_opacity(opacity);
			assert_eq!(line.rgba[3].stored(), alpha, "{opacity:#x}");
		}
	}
}
