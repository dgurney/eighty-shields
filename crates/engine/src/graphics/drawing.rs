//! The engine's palettes, and a surface's fonts, styles, clip, palette,
//! fills and lines. jgl's slots are given graphsy's global palette holder,
//! an engine palette, resolved (`jgl_and_global`).

use civ3_jgl::graphsy::{JglSystem, JglSystemRef};
use civ3_jgl::palette::{JglPaletteRef, PaletteHolder};
use civ3_jgl::state::JglState;

use crate::drawing::{BitmapInfo, FontRef};
use crate::flc::{Civ3Palette, Civ3PaletteRef, PaletteEffect};
use crate::pcx::{Buffer, Clip, JglBuffer, JglPalette};
use crate::state::EngineState;

/// An engine palette as jgl holds it (`civ3_jgl::palette::PaletteHolder`):
/// its handle, which jgl keeps as its holder's identity, and the palette.
pub struct HeldPalette<'a> {
	pub palette: Civ3PaletteRef,
	pub fields: &'a mut Civ3Palette,
}

impl PaletteHolder for HeldPalette<'_> {
	fn make_palette(&mut self, jgl: &mut JglState) {
		let graphics = jgl.graphsy;
		make(jgl, graphics, self.palette, self.fields);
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
		let palette = id.cast::<Civ3Palette>();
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

/// release's body, of the palette `palette` and graphsy's object `graphics`
/// (`the_jgl`).
pub(crate) fn release(
	jgl: &mut JglState,
	graphics: Option<JglSystemRef>,
	palette: &mut Civ3Palette,
) {
	if let Some(colours) = palette.jgl_palette
		&& graphics.is_some()
	{
		// graphsy's delete slot (0x90): the palette's scalar deleting
		// destructor. One that graphsy's release deleted is gone, as its
		// destructor cleared the original's pointer to it.
		if jgl.palettes.contains(colours) {
			JglPalette::delete(jgl, colours, None);
		}
		palette.jgl_palette = None;
	}
	for effect in &mut palette.effects {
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

/// make_palette's body, of the palette `palette_data` at `palette`.
fn make(
	jgl: &mut JglState,
	graphics: Option<JglSystemRef>,
	palette: Civ3PaletteRef,
	palette_data: &mut Civ3Palette,
) {
	release(jgl, graphics, palette_data);
	palette_data.jgl_palette = JglSystem::get_palette_data(jgl, Some(palette.cast()));
	let made = palette_data.jgl_palette.expect("graphsy makes the palette");
	jgl.palettes[made].init();
}

impl Civ3Palette {
	/// The constructor: its vtable, no jgl palette, its effects cleared.
	pub fn new() -> Self {
		let effect = || PaletteEffect {
			index: -1,
			..PaletteEffect::default()
		};
		Self {
			vtable: civ3_base::vtable!(CIV3_PALETTE_VTABLE),
			jgl_palette: None,
			effects: std::array::from_fn(|_| effect()),
		}
	}

	/// The destructor calls `close`.
	pub fn destruct(es: &mut EngineState, palette: Civ3PaletteRef) {
		Civ3Palette::close(es, palette);
	}

	/// Assignment, empty in the original, between two live palettes too.
	pub fn assign(&mut self) {}

	/// Its jgl palette destroyed, and its effects' objects and buffers.
	pub fn close(es: &mut EngineState, palette: Civ3PaletteRef) {
		let graphics = es.jgl;
		release(&mut es.jgl_state, graphics, &mut es.palettes[palette]);
	}

	/// Its vtable's slot 0 (`PaletteHolder::make_palette`): released, then
	/// its jgl palette made through graphsy's slot 0x78 and reset.
	pub fn init(es: &mut EngineState, palette: Civ3PaletteRef) {
		let graphics = es.jgl;
		make(
			&mut es.jgl_state,
			graphics,
			palette,
			&mut es.palettes[palette],
		);
	}

	/// Its jgl palette's animation, where it has one.
	pub fn set(es: &mut EngineState, palette: Civ3PaletteRef) {
		if let Some(colours) = es.palettes[palette].jgl_palette {
			JglPalette::set(&mut es.jgl_state, colours);
		}
	}

	/// `count` of `info`'s colours from `first` loaded into the palette's
	/// entries from `first`, its jgl palette made first where it has none:
	/// jgl's set_entries' result. BITMAPINFO's BGR quads become jgl's packed
	/// RGB triples.
	pub fn set_from_dib(
		es: &mut EngineState,
		palette: Civ3PaletteRef,
		info: &BitmapInfo,
		first: u32,
		count: u32,
	) {
		if es.palettes[palette].jgl_palette.is_none() {
			Civ3Palette::init(es, palette);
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
		es.jgl_state.palettes[colours].set_entries(&entries, first, count);
	}
}

/// The style at `index`: its text's colour, its shadow's, and the shadow's
/// offset.
fn style(buffer: &mut Buffer, index: usize, color: u32, shadow: u32, dx: u32, dy: u32) {
	buffer.text_colors[index] = color as i32;
	buffer.shadow_colors[index] = shadow as i32;
	buffer.shadow_dx[index] = dx as i32;
	buffer.shadow_dy[index] = dy as i32;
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

impl Buffer {
	/// The fonts of its styles: the default (kept only where it has its jgl
	/// font), braces', brackets' and links'. 3 without a font, else 0.
	pub fn set_font(
		&mut self,
		es: &EngineState,
		font: Option<FontRef>,
		braces: Option<FontRef>,
		brackets: Option<FontRef>,
		link: Option<FontRef>,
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

	pub fn set_text_color(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 0, colour, shadow, dx, dy);
	}

	/// Text between braces uses the second colour.
	pub fn set_text_color2(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 1, colour, shadow, dx, dy);
	}

	/// Text between square brackets uses the third colour.
	pub fn set_text_color3(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 2, colour, shadow, dx, dy);
	}

	pub fn set_text_color_hyper(&mut self, colour: u32, shadow: u32, dx: u32, dy: u32) {
		style(self, 3, colour, shadow, dx, dy);
	}

	/// Its jgl surface's clip set: jgl's result, or 0x18 without a jgl
	/// surface. jgl answers a null rectangle with 3.
	pub fn set_clip(&mut self, es: &mut EngineState, clip: Option<&Clip>) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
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

	/// `palette_ref`'s jgl palette made its jgl surface's: 0, 7 without a jgl surface,
	/// 3 without a palette.
	pub fn sync_to_palette(
		&mut self,
		es: &mut EngineState,
		palette_ref: Option<Civ3PaletteRef>,
	) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(p) = palette_ref else {
			return 3;
		};
		let colours = es.palettes[p].jgl_palette;
		JglBuffer::set_current_palette(&mut es.jgl_state, graphics, colours);
		0
	}

	/// The two-argument overload uses the full buffer bounds.
	pub fn change_color(&mut self, es: &mut EngineState, from: u32, to: u32) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let bounds = *es.jgl_state.surfaces[graphics].bounds_rect();
		JglBuffer::change_color(&mut es.jgl_state, graphics, Some(&bounds), from, to)
	}

	pub fn fill_rect(&mut self, es: &mut EngineState, rect: Option<&Clip>, colour: u32) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let (jgl, mut global) = jgl_and_global(es);
		JglBuffer::fill(jgl, graphics, rect, colour as i32, as_holder(&mut global));
		0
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
		if let Some(graphics) = self.jgl_buffer {
			let (jgl, mut global) = jgl_and_global(es);
			JglBuffer::fill(jgl, graphics, None, colour as i32, as_holder(&mut global));
		}
	}

	/// `rect` shaded from `pattern`'s pixels by `percent` through the shade
	/// table `lookup` (jgl's shade), of 16-bit entries, which the original
	/// takes as bytes. 7 where either has no jgl surface.
	pub fn fill_shadow_over_underlay(
		&mut self,
		es: &mut EngineState,
		rect: Option<&Clip>,
		pattern: Option<&Buffer>,
		percent: u32,
		lookup: &[u16],
	) -> u32 {
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(from) = pattern.expect("a pattern is given").jgl_buffer else {
			return 7;
		};
		JglBuffer::fill_shadow_over_underlay(
			&mut es.jgl_state,
			graphics,
			rect,
			from,
			percent as i32,
			lookup,
		)
	}

	pub fn line(&mut self, es: &mut EngineState, x1: u32, y1: u32, x2: u32, y2: u32, colour: u32) {
		if let Some(graphics) = self.jgl_buffer {
			let (jgl, mut global) = jgl_and_global(es);
			JglBuffer::line(
				jgl,
				graphics,
				x1 as i32,
				y1 as i32,
				x2 as i32,
				y2 as i32,
				colour as i32,
				as_holder(&mut global),
			);
		}
	}

	pub fn hline(&mut self, es: &mut EngineState, left: u32, right: u32, y: u32, colour: u32) {
		self.line(es, left, y, right, y, colour);
	}

	pub fn vline(&mut self, es: &mut EngineState, x: u32, top: u32, bottom: u32, colour: u32) {
		self.line(es, x, top, x, bottom, colour);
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
			8 => self.dotted_hline_8(es, left, right, y, colour),
			16 => self.dotted_hline_16(es, left, right, y, colour),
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
			8 => self.dotted_vline_8(es, x, top, bottom, colour),
			16 => self.dotted_vline_16(es, x, top, bottom, colour),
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

/// The bits of `buffer`'s jgl surface's pixel format, whose format the original
/// reads through null without one.
fn bits(buffer: &Buffer, es: &EngineState) -> i32 {
	let graphics = buffer
		.jgl_buffer
		.expect("a dotted line's surface has its jgl surface");
	es.jgl_state.surfaces[graphics].format().bits
}
