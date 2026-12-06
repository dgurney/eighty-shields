//! A surface's copies onto another, its outlines and frames, its pixels,
//! and its links' and drop-downs' resets. The copies only read the
//! surface they copy from.

use civ3_jgl::surface::PixelAt;

use crate::graphics::drawing::{as_holder, jgl_and_global};
use crate::pcx::{Clip, JglSurface, Surface, SurfaceOwner, with_surface_pixels};
use crate::state::EngineState;
use crate::ui::map::regions::region_map_reset;

fn rect(x: u32, y: u32, w: u32, h: u32) -> Clip {
	Clip {
		left: x as i32,
		top: y as i32,
		right: (x + w) as i32,
		bottom: (y + h) as i32,
	}
}

impl Surface {
	pub fn copy_at(&self, es: &mut EngineState, onto: Option<&Surface>, x: u32, y: u32) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let Some(onto) = onto else {
			return 0x10;
		};
		let (jgl, mut global) = jgl_and_global(es);
		JglSurface::copy_at(
			jgl,
			graphics,
			onto.jgl_surface,
			x,
			y,
			as_holder(&mut global),
		)
	}

	pub fn copy_keyed(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		key: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let Some(onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].copy_keyed(onto.jgl_surface, x, y, key)
	}

	pub fn copy_blended(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		alpha: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let Some(onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].copy_blended(onto.jgl_surface, x, y, alpha)
	}

	pub fn copy_filtered(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		filter: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let Some(onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].copy_filtered(onto.jgl_surface, x, y, filter)
	}

	pub fn copy_shaded(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		shade: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let Some(onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].copy_shaded(onto.jgl_surface, x, y, shade)
	}

	/// Its area at (x, y), `w` by `h`, onto `onto` at (to_x, to_y).
	pub fn copy_area(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		to_x: u32,
		to_y: u32,
		w: u32,
		h: u32,
	) -> u32 {
		self.copy_scaled(es, onto, x, y, w, h, to_x, to_y, w, h)
	}

	pub fn copy_same_area(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
	) -> u32 {
		let r = rect(x, y, width, height);
		self.copy_rects(es, onto, Some(&r), Some(&r))
	}

	pub fn copy_same_rect(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		rectangle: Option<&Clip>,
	) -> u32 {
		self.copy_rects(es, onto, rectangle, rectangle)
	}

	/// Its rectangle at (x, y) stretched onto `onto`'s at (to_x, to_y).
	pub fn copy_scaled(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		to_x: u32,
		to_y: u32,
		to_width: u32,
		to_height: u32,
	) -> u32 {
		let from = rect(x, y, width, height);
		let to = rect(to_x, to_y, to_width, to_height);
		self.copy_rects(es, onto, Some(&from), Some(&to))
	}

	/// Its rectangle `from` stretched onto `onto`'s `to`: 0x10 without
	/// `onto`, 7 where either has no jgl surface.
	pub fn copy_rects(
		&self,
		es: &mut EngineState,
		onto: Option<&Surface>,
		from: Option<&Clip>,
		to: Option<&Clip>,
	) -> u32 {
		let Some(onto) = onto else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_surface, onto.jgl_surface) else {
			return 7;
		};
		JglSurface::copy_rects(&mut es.jgl_state, graphics, Some(target), from, to)
	}

	/// The original's outline (0x005fce10): the colour passed where jgl's
	/// remap takes its table of palette indices, of a rectangle of `left`,
	/// `top` and `right` whose bottom is its top, though its caller gives a
	/// bottom. The rectangle has no pixel, so jgl's remap reads no table
	/// and answers 0, but 0x10 for a colour of 0 (a null table) on an 8-bit
	/// surface; 7 without a jgl surface. This gives the remap's answer
	/// without the call, as a colour is no table.
	pub fn outline(
		&mut self,
		es: &mut EngineState,
		left: u32,
		top: u32,
		right: u32,
		bottom: u32,
		colour: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		if es.jgl_state.surfaces[graphics].format().bits != 8 {
			return 0;
		}
		if colour == 0 { 0x10 } else { 0 }
	}

	/// The pixels of its area that are `from` made `to` (jgl's slot 0x58,
	/// the replace).
	pub fn replace_colour(
		&mut self,
		es: &mut EngineState,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		from: u32,
		to: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let r = rect(x, y, width, height);
		JglSurface::replace_colour(&mut es.jgl_state, graphics, Some(&r), from, to)
	}

	/// Its links forgotten: the spots' table reset to 0x50 entries, the
	/// names let go (the original clears the pointers without freeing the
	/// blocks) and no targets.
	pub fn reset_links(&mut self, owner: &mut dyn SurfaceOwner) {
		let graphics = owner.es().jgl;
		region_map_reset(&mut self.link_spots, graphics, owner, 0x50);
		self.link_count = 0;
		for i in 0..0x28 {
			self.link_names[i] = None;
			self.link_targets[i] = -2;
		}
	}

	/// Its drop-downs forgotten: their table reset to 10 entries.
	pub fn reset_dropdowns(&mut self, owner: &mut dyn SurfaceOwner) {
		let graphics = owner.es().jgl;
		region_map_reset(&mut self.dropdown_spots, graphics, owner, 10);
		self.dropdown_count = 0;
	}

	pub fn draw_frame_at(
		&mut self,
		es: &mut EngineState,
		x: u32,
		y: u32,
		right: u32,
		bottom: u32,
		light: u32,
		dark: u32,
	) {
		self.hline(es, x + 1, right, y, light);
		self.hline(es, x, right - 1, bottom, dark);
		self.vline(es, x, y, bottom - 1, light);
		self.vline(es, right, y + 1, bottom, dark);
	}

	pub fn draw_frame_rect(
		&mut self,
		es: &mut EngineState,
		r: Option<&Clip>,
		light: u32,
		dark: u32,
	) -> u32 {
		let Some(r) = r else {
			return 3;
		};
		self.draw_frame_at(
			es,
			r.left as u32,
			r.top as u32,
			r.right as u32 - 1,
			r.bottom as u32 - 1,
			light,
			dark,
		);
		0
	}

	pub fn draw_dotted_frame(
		&mut self,
		es: &mut EngineState,
		x: u32,
		y: u32,
		right: u32,
		bottom: u32,
		color: u32,
	) {
		self.dotted_hline(es, x + 1, right, y, color);
		self.dotted_hline(es, x, right - 1, bottom, color);
		self.dotted_vline(es, x, y, bottom, color);
		self.dotted_vline(es, right, y + 1, bottom, color);
	}

	pub fn draw_dotted_frame_rect(
		&mut self,
		es: &mut EngineState,
		r: Option<&Clip>,
		colour: u32,
	) -> u32 {
		let Some(r) = r else {
			return 0x10;
		};
		self.draw_dotted_frame(
			es,
			r.left as u32,
			r.top as u32,
			r.right as u32 - 1,
			r.bottom as u32 - 1,
			colour,
		);
		0
	}

	/// The address of the pixel at (x, y), its jgl surface locked once more:
	/// its byte offset in the pixels, or none past its width or height, or
	/// for pixels of none of 8, 16, 24 and 32 bits.
	pub fn pixel_address(&mut self, es: &mut EngineState, x: u32, y: u32) -> Option<PixelAt> {
		let size = |es: &EngineState| match self.jgl_surface {
			Some(graphics) => {
				let s = &es.jgl_state.surfaces[graphics];
				(s.get_width(), s.get_height())
			}
			None => (0, 0),
		};
		if x as i32 >= size(es).0 as i32 {
			return None;
		}
		if y as i32 >= size(es).1 as i32 {
			return None;
		}
		let graphics = self
			.jgl_surface
			.expect("a surface with a size has its jgl surface");
		let s = &mut es.jgl_state.surfaces[graphics];
		let pixels = s.lock_pixels()?;
		let bits = s.format().bits as u32;
		if bits != 8 && bits != 16 && bits != 24 && bits != 32 {
			return None;
		}
		let pitch = s.get_pitch();
		Some(PixelAt(pixels.0 + (pitch * y + x) * (bits / 8)))
	}

	/// The pixel at (x, y) of 8, 16 or 32 bits, or 0 off the surface.
	pub fn get_pixel(&mut self, es: &mut EngineState, x: u32, y: u32) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 0;
		};
		if (x as i32) < 0 || (y as i32) < 0 {
			return 0;
		}
		if x as i32 >= es.jgl_state.surfaces[graphics].get_width() as i32 {
			return 0;
		}
		if y as i32 >= es.jgl_state.surfaces[graphics].get_height() as i32 {
			return 0;
		}
		let p = self.pixel_address(es, x, y);
		es.jgl_state.surfaces[graphics].unlock(1);
		let Some(p) = p else {
			return 0;
		};
		let bits = es.jgl_state.surfaces[graphics].format().bits;
		let at = p.0 as usize;
		with_surface_pixels(&mut es.jgl_state, graphics, |pixels| match bits {
			8 => u32::from(pixels[at]),
			16 => u32::from(civ3_base::raw::load::<u16>(pixels, at)),
			_ => civ3_base::raw::load::<u32>(pixels, at),
		})
		.expect("a locked surface has its pixels")
	}
}
