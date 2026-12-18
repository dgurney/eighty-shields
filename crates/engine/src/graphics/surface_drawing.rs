//! A surface's copies onto another, its outlines and frames, its pixels,
//! and its links' and drop-downs' resets. The copies only read the
//! surface they copy from.

use civ3_jgl::surface::PixelAt;

use crate::graphics::drawing::{as_holder, jgl_and_global};
use crate::pcx::{Buffer, BufferOwner, Clip, JglBuffer, with_surface_pixels};
use crate::state::EngineState;
use crate::ui::map::regions::spot_init;

fn rect(x: u32, y: u32, w: u32, h: u32) -> Clip {
	Clip {
		left: x as i32,
		top: y as i32,
		right: (x + w) as i32,
		bottom: (y + h) as i32,
	}
}

impl Buffer {
	pub fn draw(&self, es: &mut EngineState, onto: Option<&Buffer>, x: u32, y: u32) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(onto) = onto else {
			return 0x10;
		};
		let (jgl, mut global) = jgl_and_global(es);
		JglBuffer::draw(jgl, graphics, onto.jgl_buffer, x, y, as_holder(&mut global))
	}

	pub fn draw_mono(
		&self,
		es: &mut EngineState,
		onto: Option<&Buffer>,
		x: u32,
		y: u32,
		colour: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(_onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].draw_mono(x, y, colour)
	}

	pub fn draw_dest(
		&self,
		es: &mut EngineState,
		onto: Option<&Buffer>,
		x: u32,
		y: u32,
		table: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(_onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].draw_dest(x, y, table)
	}

	pub fn draw_multi_table_dest_8(
		&self,
		es: &mut EngineState,
		onto: Option<&Buffer>,
		x: u32,
		y: u32,
		table: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(_onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].draw_multi_table_dest_8(x, y, table)
	}

	pub fn draw_multi_table_dest_16(
		&self,
		es: &mut EngineState,
		onto: Option<&Buffer>,
		x: u32,
		y: u32,
		table: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(_onto) = onto else {
			return 0x10;
		};
		es.jgl_state.surfaces[graphics].draw_multi_table_dest_16(x, y, table)
	}

	/// Its area at (x, y), `w` by `h`, onto `onto` at (to_x, to_y).
	#[expect(clippy::too_many_arguments)]
	pub fn copy_area(
		&self,
		es: &mut EngineState,
		onto: Option<&Buffer>,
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
		onto: Option<&Buffer>,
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
		onto: Option<&Buffer>,
		rectangle: Option<&Clip>,
	) -> u32 {
		self.copy_rects(es, onto, rectangle, rectangle)
	}

	/// Its rectangle at (x, y) stretched onto `onto`'s at (to_x, to_y).
	#[expect(clippy::too_many_arguments)]
	pub fn copy_scaled(
		&self,
		es: &mut EngineState,
		onto: Option<&Buffer>,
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
		onto: Option<&Buffer>,
		from: Option<&Clip>,
		to: Option<&Clip>,
	) -> u32 {
		let Some(onto) = onto else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_buffer, onto.jgl_buffer) else {
			return 7;
		};
		JglBuffer::copy_rects(&mut es.jgl_state, graphics, Some(target), from, to)
	}

	/// Buffer::map_colors (0x005fce10) passes the rectangle's top as its
	/// bottom too. JGL checks the table pointer on an 8-bit buffer, but
	/// the empty rectangle leaves no pixels to look up.
	pub fn map_colors(&mut self, es: &mut EngineState, table: u32) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		if es.jgl_state.surfaces[graphics].format().bits != 8 {
			return 0;
		}
		if table == 0 { 0x10 } else { 0 }
	}

	/// The pixels of its area that are `from` made `to` (jgl's slot 0x58,
	/// the replace).
	#[expect(clippy::too_many_arguments)]
	pub fn change_color_area(
		&mut self,
		es: &mut EngineState,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		from: u32,
		to: u32,
	) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let r = rect(x, y, width, height);
		JglBuffer::change_color(&mut es.jgl_state, graphics, Some(&r), from, to)
	}

	/// Its links forgotten: the spots' table reset to 0x50 entries, the
	/// names let go (the original clears the pointers without freeing the
	/// blocks) and no targets.
	pub fn clear_links(&mut self, owner: &mut dyn BufferOwner) {
		let graphics = owner.es().jgl;
		spot_init(&mut self.link_spots, graphics, owner, 0x50);
		self.link_count = 0;
		for i in 0..0x28 {
			self.link_names[i] = None;
			self.link_targets[i] = -2;
		}
	}

	/// Its drop-downs forgotten: their table reset to 10 entries.
	pub fn reset_dropdowns(&mut self, owner: &mut dyn BufferOwner) {
		let graphics = owner.es().jgl;
		spot_init(&mut self.dropdown_spots, graphics, owner, 10);
		self.dropdown_count = 0;
	}

	#[expect(clippy::too_many_arguments)]
	pub fn draw_box(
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

	pub fn draw_box_rect(
		&mut self,
		es: &mut EngineState,
		clip: Option<&Clip>,
		light: u32,
		dark: u32,
	) -> u32 {
		let Some(r) = clip else {
			return 3;
		};
		self.draw_box(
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

	pub fn dotted_box(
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

	pub fn dotted_box_rect(
		&mut self,
		es: &mut EngineState,
		clip: Option<&Clip>,
		colour: u32,
	) -> u32 {
		let Some(r) = clip else {
			return 0x10;
		};
		self.dotted_box(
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
	pub fn get_data(&mut self, es: &mut EngineState, x: u32, y: u32) -> Option<PixelAt> {
		let size = |es: &EngineState| match self.jgl_buffer {
			Some(graphics) => {
				let s = &es.jgl_state.surfaces[graphics];
				(s.width(), s.height())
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
			.jgl_buffer
			.expect("a surface with a size has its jgl surface");
		let s = &mut es.jgl_state.surfaces[graphics];
		let pixels = s.get_data()?;
		let bits = s.format().bits as u32;
		if bits != 8 && bits != 16 && bits != 24 && bits != 32 {
			return None;
		}
		let pitch = s.pitch();
		Some(PixelAt(pixels.0 + (pitch * y + x) * (bits / 8)))
	}

	/// The pixel at (x, y) of 8, 16 or 32 bits, or 0 off the surface.
	pub fn get_pixel(&mut self, es: &mut EngineState, x: u32, y: u32) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 0;
		};
		if (x as i32) < 0 || (y as i32) < 0 {
			return 0;
		}
		if x as i32 >= es.jgl_state.surfaces[graphics].width() as i32 {
			return 0;
		}
		if y as i32 >= es.jgl_state.surfaces[graphics].height() as i32 {
			return 0;
		}
		let p = self.get_data(es, x, y);
		es.jgl_state.surfaces[graphics].release_data(1);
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
