//! The engine's palettes, and a surface's fonts, styles, clip, palette,
//! fills and lines. jgl's slots are given graphsy's global palette holder,
//! an engine palette, resolved (`jgl_and_global`).

use civ3_jgl::graphsy::{Graphsy, GraphsyRef};
use civ3_jgl::palette::{PaletteHolder, PaletteRef as JglPaletteRef};
use civ3_jgl::state::JglState;

use crate::drawing::{BitmapInfo, DrawingFontRef};
use crate::flc::{Palette, PaletteEffect, PaletteRef};
use crate::pcx::{Clip, JglPalette, JglSurface, Surface};
use crate::state::EngineState;

/// An engine palette as jgl holds it (`civ3_jgl::palette::PaletteHolder`):
/// its handle, which jgl keeps as its holder's identity, and the palette.
pub struct HeldPalette<'a> {
	pub palette: PaletteRef,
	pub fields: &'a mut Palette,
}

impl PaletteHolder for HeldPalette<'_> {
	fn make_palette(&mut self, jgl: &mut JglState) -> u32 {
		let graphics = jgl.graphsy;
		make(jgl, graphics, self.palette, self.fields)
	}

	fn jgl_palette(&mut self) -> &mut Option<JglPaletteRef> {
		&mut self.fields.jgl_palette
	}
}

/// jgl's state, and graphsy's global palette holder
/// (`JglState::global_palette_holder`) resolved, which jgl's draws convert
/// palette indices through where a surface or sprite has no palette.
pub fn jgl_and_global(es: &mut EngineState) -> (&mut JglState, Option<HeldPalette<'_>>) {
	let jgl = &mut *es.jgl_state;
	let global = jgl.global_palette_holder.and_then(|id| {
		let palette = id.cast::<Palette>();
		es.palettes
			.get_mut(palette)
			.map(|fields| HeldPalette { palette, fields })
	});
	(jgl, global)
}

/// The global holder as jgl's slots take it.
pub fn as_holder<'a>(global: &'a mut Option<HeldPalette<'_>>) -> Option<&'a mut dyn PaletteHolder> {
	global.as_mut().map(|held| held as &mut dyn PaletteHolder)
}

/// release's body, of the palette `p` and graphsy's object `graphics`
/// (`the_jgl`).
pub(crate) fn release(jgl: &mut JglState, graphics: Option<GraphsyRef>, p: &mut Palette) {
	if let Some(colours) = p.jgl_palette
		&& graphics.is_some()
	{
		// graphsy's delete slot (0x90): the palette's scalar deleting
		// destructor. One that graphsy's release deleted is gone, as its
		// destructor cleared the original's pointer to it.
		if jgl.palettes.contains(colours) {
			JglPalette::delete_object(jgl, colours, 1, None);
		}
		p.jgl_palette = None;
	}
	for effect in &mut p.effects {
		effect.index = -1;
		// Deleted through slot 0 of its vtable, where there were one:
		// nothing makes one.
		if let Some(object) = effect.object {
			match object {}
		}
		if effect.buffer.is_some() {
			effect.buffer = None;
		}
		effect.active = 0;
		effect.running = 0;
	}
}

/// make_palette's body, of the palette `p` at `palette`.
fn make(
	jgl: &mut JglState,
	graphics: Option<GraphsyRef>,
	palette: PaletteRef,
	p: &mut Palette,
) -> u32 {
	release(jgl, graphics, p);
	p.jgl_palette = Graphsy::make_palette(jgl, Some(palette.cast()));
	let made = p.jgl_palette.expect("graphsy makes the palette");
	jgl.palettes[made].reset();
	0
}

impl Palette {
	/// The constructor: its vtable, no jgl palette, its effects cleared.
	pub fn new() -> Self {
		let effect = || PaletteEffect {
			index: -1,
			..PaletteEffect::default()
		};
		Self {
			vtable: civ3_base::vtable!(palette_vtable),
			jgl_palette: None,
			effects: std::array::from_fn(|_| effect()),
		}
	}

	/// The destructor: `release`.
	pub fn destruct(es: &mut EngineState, palette: PaletteRef) {
		Palette::release(es, palette);
	}

	/// Assignment, empty in the original, between two live palettes too.
	pub fn assign(&mut self, unused: Option<PaletteRef>) {}

	/// Its jgl palette destroyed, and its effects' objects and buffers.
	pub fn release(es: &mut EngineState, palette: PaletteRef) {
		let graphics = es.jgl;
		release(&mut es.jgl_state, graphics, &mut es.palettes[palette]);
	}

	/// Its vtable's slot 0 (`PaletteHolder::make_palette`): released, then
	/// its jgl palette made through graphsy's slot 0x78 and reset.
	pub fn make_palette(es: &mut EngineState, palette: PaletteRef) -> u32 {
		let graphics = es.jgl;
		make(
			&mut es.jgl_state,
			graphics,
			palette,
			&mut es.palettes[palette],
		)
	}

	/// Its jgl palette's animation, where it has one.
	pub fn present(es: &mut EngineState, palette: PaletteRef) -> u32 {
		if let Some(colours) = es.palettes[palette].jgl_palette {
			JglPalette::animate(&mut es.jgl_state, colours);
		}
		0
	}

	/// `count` of `info`'s colours from `first` loaded into the palette's
	/// entries from `first`, its jgl palette made first where it has none:
	/// jgl's set_entries' result. BITMAPINFO's BGR quads become jgl's packed
	/// RGB triples.
	pub fn set_quads(
		es: &mut EngineState,
		palette: PaletteRef,
		info: &BitmapInfo,
		first: u32,
		count: u32,
	) -> u32 {
		if es.palettes[palette].jgl_palette.is_none() {
			Palette::make_palette(es, palette);
		}
		let mut entries = [0u8; 256 * 3];
		if (first as i32) < (first + count) as i32 {
			for k in 0..count as usize {
				let quad = &info.colors[(first as usize) + k];
				entries[k * 3] = quad.red;
				entries[k * 3 + 1] = quad.green;
				entries[k * 3 + 2] = quad.blue;
			}
		}
		let colours = es.palettes[palette]
			.jgl_palette
			.expect("the palette has its jgl palette");
		es.jgl_state.palettes[colours].set_entries(&entries, first, count)
	}
}

/// The style at `index`: its text's colour, its shadow's, and the shadow's
/// offset.
fn style(s: &mut Surface, index: usize, color: u32, shadow: u32, dx: u32, dy: u32) {
	s.text_colors[index] = color as i32;
	s.shadow_colors[index] = shadow as i32;
	s.shadow_dx[index] = dx as i32;
	s.shadow_dy[index] = dy as i32;
}

/// The rectangle at (x, y) of `width` by `height`.
fn rectangle(x: u32, y: u32, width: u32, height: u32) -> Clip {
	Clip {
		left: x as i32,
		top: y as i32,
		right: (x + width) as i32,
		bottom: (y + height) as i32,
	}
}

impl Surface {
	/// The fonts of its styles: the default (kept only where it has its jgl
	/// font), braces', brackets' and links'. 3 without a font, else 0.
	pub fn set_font(
		&mut self,
		es: &EngineState,
		font: Option<DrawingFontRef>,
		braces: Option<DrawingFontRef>,
		brackets: Option<DrawingFontRef>,
		link: Option<DrawingFontRef>,
	) -> u32 {
		let Some(default) = font else {
			return 3;
		};
		if es.fonts[default].jgl_font.is_some() {
			self.fonts[0] = font;
		}
		self.fonts[1] = braces;
		self.fonts[2] = brackets;
		self.fonts[3] = link;
		0
	}

	pub fn set_style0(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 0, colour, shadow, dx, dy);
	}

	pub fn set_style_braces(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 1, colour, shadow, dx, dy);
	}

	pub fn set_style_brackets(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 2, colour, shadow, dx, dy);
	}

	pub fn set_style1(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 3, colour, shadow, dx, dy);
	}

	/// Its jgl surface's clip set: jgl's result, or 0x18 without a jgl
	/// surface. jgl answers a null rectangle with 3.
	pub fn set_clip(&mut self, es: &mut EngineState, clip: Option<&Clip>) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 0x18;
		};
		es.jgl_state.surfaces[graphics].set_clip(clip)
	}

	pub fn set_clip_size(
		&mut self,
		es: &mut EngineState,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
	) -> u32 {
		let clip = rectangle(x, y, width, height);
		self.set_clip(es, Some(&clip))
	}

	/// `p`'s jgl palette made its jgl surface's: 0, 7 without a jgl surface,
	/// 3 without a palette.
	pub fn set_palette(&mut self, es: &mut EngineState, p: Option<PaletteRef>) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let Some(p) = p else {
			return 3;
		};
		let colours = es.palettes[p].jgl_palette;
		JglSurface::set_palette(&mut es.jgl_state, graphics, colours);
		0
	}

	/// Its pixels of `colour` made `mode` over its bounds (jgl's replace).
	pub fn set_transparent(&mut self, es: &mut EngineState, colour: u32, mode: u32) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let bounds = *es.jgl_state.surfaces[graphics].bounds_rect();
		JglSurface::replace_colour(&mut es.jgl_state, graphics, Some(&bounds), colour, mode)
	}

	pub fn fill_rect(&mut self, es: &mut EngineState, rect: Option<&Clip>, colour: u32) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let (jgl, mut global) = jgl_and_global(es);
		JglSurface::fill(jgl, graphics, rect, colour as i32, as_holder(&mut global))
	}

	pub fn fill(
		&mut self,
		es: &mut EngineState,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		colour: u32,
	) -> u32 {
		let rect = rectangle(x, y, width, height);
		self.fill_rect(es, Some(&rect), colour)
	}

	pub fn clear(&mut self, es: &mut EngineState, colour: u32) {
		if let Some(graphics) = self.jgl_surface {
			let (jgl, mut global) = jgl_and_global(es);
			JglSurface::fill(jgl, graphics, None, colour as i32, as_holder(&mut global));
		}
	}

	/// `rect` shaded from `pattern`'s pixels by `percent` through the shade
	/// table `lookup` (jgl's shade), of 16-bit entries, which the original
	/// takes as bytes. 7 where either has no jgl surface.
	pub fn fill_pattern(
		&mut self,
		es: &mut EngineState,
		rect: Option<&Clip>,
		pattern: Option<&Surface>,
		percent: u32,
		lookup: &[u16],
	) -> u32 {
		let Some(graphics) = self.jgl_surface else {
			return 7;
		};
		let Some(from) = pattern.expect("a pattern is given").jgl_surface else {
			return 7;
		};
		JglSurface::shade(
			&mut es.jgl_state,
			graphics,
			rect,
			Some(from),
			percent as i32,
			lookup,
		)
	}

	pub fn draw_line(
		&mut self,
		es: &mut EngineState,
		x1: u32,
		y1: u32,
		x2: u32,
		y2: u32,
		colour: u32,
	) {
		if let Some(graphics) = self.jgl_surface {
			let (jgl, mut global) = jgl_and_global(es);
			JglSurface::line(
				jgl,
				graphics,
				x1 as i32,
				y1 as i32,
				x2 as i32,
				y2 as i32,
				colour as i32,
				1,
				as_holder(&mut global),
			);
		}
	}

	pub fn hline(&mut self, es: &mut EngineState, left: u32, right: u32, y: u32, colour: u32) {
		self.draw_line(es, left, y, right, y, colour);
	}

	pub fn vline(&mut self, es: &mut EngineState, x: u32, top: u32, bottom: u32, colour: u32) {
		self.draw_line(es, x, top, x, bottom, colour);
	}

	/// The dotted line of its jgl surface's bits, which it must have.
	pub fn dotted_hline(
		&mut self,
		es: &mut EngineState,
		left: u32,
		right: u32,
		y: u32,
		colour: u32,
	) {
		match bits(self, es) {
			8 => self.dotted_hline8(es, left, right, y, colour),
			16 => self.dotted_hline16(es, left, right, y, colour),
			_ => {}
		}
	}

	pub fn dotted_vline(
		&mut self,
		es: &mut EngineState,
		x: u32,
		top: u32,
		bottom: u32,
		colour: u32,
	) {
		match bits(self, es) {
			8 => self.dotted_vline8(es, x, top, bottom, colour),
			16 => self.dotted_vline16(es, x, top, bottom, colour),
			_ => {}
		}
	}

	/// Whether the OpenGL renderer has set its pixel format; the accessors
	/// write AL only (0x00600cb0 and 0x00600cc0).
	pub fn format_set(&self) -> u8 {
		self.pixel_format_set
	}

	pub fn set_pixel_format_set(&mut self, format_set: u8) -> u8 {
		self.pixel_format_set = format_set;
		format_set
	}
}

/// The bits of `s`'s jgl surface's pixel format, whose format the original
/// reads through null without one.
fn bits(s: &Surface, es: &EngineState) -> i32 {
	let graphics = s
		.jgl_surface
		.expect("a dotted line's surface has its jgl surface");
	es.jgl_state.surfaces[graphics].format().bits
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn constructed() {
		let p = Palette::new();
		assert_eq!(p.vtable, civ3_base::vtable!(palette_vtable));
		assert!(
			p.effects
				.iter()
				.all(|e| e.index == -1 && e.buffer.is_none())
		);
		let mut s = Surface::default();
		s.set_style_brackets(5, 6, 7, 8);
		assert_eq!(
			(
				s.text_colors[2],
				s.shadow_colors[2],
				s.shadow_dx[2],
				s.shadow_dy[2]
			),
			(5, 6, 7, 8)
		);
		assert_eq!(s.set_pixel_format_set(1), 1);
		assert_eq!(s.format_set(), 1);
	}
}
