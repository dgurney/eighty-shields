//! A run of text drawn on the engine's surface: read with the surface's
//! markup (styles, links and drop-downs), and the plain pieces between
//! its marks (`SurfaceTextRun`).

use civ3_base::crt::strings::read_decimal;
use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFont;
use civ3_engine::pcx::Surface;
use civ3_engine::snippets::SnippetPicker;
use civ3_engine::ui::map::regions::region_map_add;
use civ3_jgl::surface::Surface as JglSurface;
use civ3_window::dialog::{Buttons, Icon};

use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::{
	byte, font_line_height, text_scan_draw_boundary, text_scan_dropdown_boundary,
	text_scan_link_boundary,
};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::{SurfaceTextMarkup, tail};
use crate::picker::Picker;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_links_limit = b"Maximum hypertext links exceeded!");
}

/// Tabs move the pen to the next multiple of this many pixels.
const tab_stop: i32 = 30;

/// The colour set as the text's: with bit 31 an RGB555 colour, otherwise a
/// palette index. The original asks jgl's IsRGB565 (slot 0xb4) for each
/// component, which answers 0.
fn set_colour(surface: &mut JglSurface, colour: i32) {
	if colour >= 0 {
		surface.set_text_index(colour as u32);
		return;
	}
	let green = (colour >> 2) as u32 & 0xf8;
	let red = (colour >> 7) as u32 & 0xf8;
	surface.set_text_rgb(red, green, (colour as u32) << 3 & 0xff);
}

/// The picker of the drop-down the surface is drawing, from the texts'
/// lists by its digit. A digit past the lists (a label's `$DROPDOWN` with
/// no digit 0 to 9 after it) has none, where the original reads past the
/// lists.
fn dropdown_list(cx: &mut UiCx<'_>, surface: SurfaceAt) -> Option<SnippetPicker> {
	let dropdown = surface.get(cx).dropdown;
	usize::try_from(dropdown)
		.ok()
		.and_then(|i| cx.es.text_param_lists.get(i))
		.and_then(|list| list.picker)
}

/// What follows a piece drawn from `from` to `to` at `y`: its drop-down
/// spots and arrow, or its link's spot.
fn mark(cx: &mut UiCx<'_>, surface: SurfaceAt, y: i32, from: i32, to: &mut i32) {
	let (draw_dropdown, draw_style) = {
		let s = surface.get(cx);
		(s.draw_dropdown, s.draw_style)
	};
	if draw_dropdown != 0 && *to - from > 0 {
		let font = {
			let fonts = &surface.get(cx).fonts;
			fonts[draw_style as usize].or(fonts[0])
		};
		if let Some(font) = font {
			let height = font_line_height(cx, font);
			let dropdown = surface.get(cx).dropdown;
			Surface::add_dropdown_spot(cx, surface, dropdown, 1, from, y, *to - from, height);
		}
		if draw_dropdown != 2 {
			return;
		}
		surface.get(cx).draw_dropdown = 0;
		let arrow = surface.get(cx).dropdown_arrow;
		let (Some(font), Some(arrow)) = (font, arrow) else {
			return;
		};
		if dropdown_list(cx, surface).is_some() {
			return;
		}
		let x = *to as u32;
		cx.engine(|calls, ui| {
			calls.with_sprite(arrow, |calls, sprite| match surface {
				SurfaceAt::Engine(s) => calls.with_surface(s, |calls, s| {
					sprite.draw(calls, Some(s), x, y as u32, None);
				}),
				SurfaceAt::Form(form) => {
					let s = &mut ui
						.windows
						.part_mut::<crate::engine::form::Form>(form)
						.surface;
					sprite.draw(calls, Some(s), x, y as u32, None);
				}
			})
		});
		let left = *to;
		*to = (*to as u32).wrapping_add(cx.es.sprites[arrow].width as u32) as i32;
		let height = font_line_height(cx, font);
		let dropdown = surface.get(cx).dropdown;
		Surface::add_dropdown_spot(cx, surface, dropdown, 0, left, y, *to - left, height);
	} else if draw_style == 3 && (surface.get(cx).link_count as i32) < 0x28 {
		let font = {
			let fonts = &surface.get(cx).fonts;
			fonts[3].or(fonts[0])
		};
		let Some(font) = font else {
			return;
		};
		let height = font_line_height(cx, font);
		let (es, ui) = (&mut *cx.es, &mut *cx.ui);
		let s = match surface {
			SurfaceAt::Engine(s) => &mut es.surfaces[s],
			SurfaceAt::Form(form) => {
				&mut ui
					.windows
					.part_mut::<crate::engine::form::Form>(form)
					.surface
			}
		};
		let index = s.link_count.wrapping_sub(1) as i32;
		let mut spots = std::mem::take(&mut s.link_spots);
		region_map_add(es, &mut spots, index, 0, from, y, *to - from, height, None);
		let s = match surface {
			SurfaceAt::Engine(s) => &mut es.surfaces[s],
			SurfaceAt::Form(form) => {
				&mut ui
					.windows
					.part_mut::<crate::engine::form::Form>(form)
					.surface
			}
		};
		s.link_spots = spots;
	}
}

/// The run's end: the piece that started at `from` marked, the drop-down
/// and the tag cleared; the x.
fn ended(cx: &mut UiCx<'_>, surface: SurfaceAt, y: i32, from: Option<i32>, x: &mut i32) -> u32 {
	if let Some(from) = from {
		mark(cx, surface, y, from, x);
	}
	let s = surface.get(cx);
	s.draw_dropdown = 0;
	s.tag = 0;
	*x as u32
}

/// The engine surface's runs of text, as associated functions of its type
/// that take the surface's place.
pub trait SurfaceTextRun {
	/// (0x005fe8e0) `count` bytes of `text` drawn from x with their top at
	/// y, in the style the markup is in; the x after them.
	fn draw_plain_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: i32,
		y: i32,
		count: i32,
	) -> u32;
	/// `count` bytes of `text` drawn from x with their top at y, read with
	/// the surface's markup where it has it; the x after them.
	fn render_text_run(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: i32,
		y: i32,
		remaining: i32,
	) -> u32;
}

impl SurfaceTextRun for Surface {
	// The style's font and colours stand in for those it lacks: a style
	// without a font is drawn with the first's, one with a text colour of -1
	// with the first's colours and shadow. The top is moved down to the
	// baseline (the first font's, or the highest of the first three styles'
	// with markup), the shadow drawn first at its offset, and then the text
	// a piece at a time, each tab moving the pen to the next multiple of 30
	// pixels. The width returned is of the whole text, tabs included.
	//
	// The original copies the text into the heap and draws the copy; it
	// decides its colours with the palette of 0x00caae74, which nothing
	// gives a jgl palette: so a palette index is always set as one, and an
	// index of 0xff is no shadow where the jgl surface has 16 bits. Its
	// pieces go through a local of 0x104 bytes, which a longer piece runs
	// past; this one draws any.
	fn draw_plain_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: i32,
		mut y: i32,
		count: i32,
	) -> u32 {
		if let Some(hook) = surface.get(cx).draw_text_hook {
			match hook {}
		}
		let Some(jgl) = surface.get(cx).jgl_surface else {
			return x as u32;
		};
		if count == 0 {
			return x as u32;
		}
		let sixteen_bits = cx.es.jgl_state.surfaces[jgl].format().bits == 16;
		let mut font_style = 0usize;
		let mut colour_style = 0usize;
		let s = surface.get(cx).clone_text_state();
		if s.markup == 0 {
			let first = s.fonts[0].expect("plain text is drawn only with a first font");
			y = y.wrapping_add(cx.es.fonts[first].baseline_height);
		} else {
			let style = s.draw_style as usize;
			if s.fonts[style].is_some() {
				font_style = style;
			}
			if s.text_colors[style] != -1 {
				colour_style = style;
			}
			let mut baseline = 0;
			for font in s.fonts[..3].iter().flatten() {
				baseline = baseline.max(cx.es.fonts[*font].baseline_height);
			}
			y = y.wrapping_add(baseline);
		}
		let font = s.fonts[font_style].expect("plain text is drawn only with a first font");
		let jgl_font = cx.es.fonts[font].jgl_font;
		JglSurface::select_font(&mut cx.es.jgl_state, jgl, jgl_font);

		let count_bytes = (count as u32 as usize).min(text.len());
		let piece_of = |from: usize, to: usize| &text[from.min(count_bytes)..to.min(count_bytes)];
		let shadow = s.shadow_colors[colour_style];
		if shadow != -1 && !(sixteen_bits && shadow == 0xff) {
			let j = &mut cx.es.jgl_state.surfaces[jgl];
			set_colour(j, shadow);
			j.text_out(
				(x as u32).wrapping_add(s.shadow_dx[colour_style] as u32),
				(y as u32).wrapping_add(s.shadow_dy[colour_style] as u32),
				piece_of(0, count_bytes),
				count as u32,
			);
		}
		set_colour(
			&mut cx.es.jgl_state.surfaces[jgl],
			s.text_colors[colour_style],
		);

		let mut pen = x;
		let mut start = 0usize;
		for i in 0..=count_bytes {
			let end = i == count_bytes;
			if !end && text[i] != b'\t' {
				continue;
			}
			let length = (i - start) as u32;
			let piece = piece_of(start, i);
			cx.es.jgl_state.surfaces[jgl].text_out(pen as u32, y as u32, piece, length);
			pen = (pen as u32).wrapping_add(DrawingFont::text_width_n(
				cx.es,
				font,
				piece,
				length as i32,
			)) as i32;
			if !end {
				pen += tab_stop - pen % tab_stop;
			}
			start = i + 1;
		}
		cx.es.jgl_state.surfaces[jgl].deselect_font();
		(x as u32).wrapping_add(DrawingFont::text_width_n(cx.es, font, text, count))
	}

	// The marks are those that measuring reads, and drawing keeps what they
	// mark besides: each `$LINK<` counts a link (past 0x28, a warning box),
	// whose target after `=` up to `>` is kept as a number where it starts
	// with a digit, else as a name copied, and whose text, while the count
	// is below 0x28, is added to the links' spots. A drop-down's label is
	// not drawn: at its `~`, with a picker of its digit's in the text's lists
	// and a surface that stands for another, the picker is made there, with
	// its field as wide as its choice's name and 30 more (200 at least), the
	// pen moves past its field and the field is added to the drop-down
	// spots. Without one the drop-down stays at its end until a piece of
	// some width is drawn, that piece is added to the spots, and the
	// surface's drop-down arrow, where it has one, is drawn after it and
	// added too. The pieces inside a drop-down are added to its spots as
	// well.
	//
	// A target's index is the link count less one; a `=` read in a
	// `$DROPLINK` with no link counted yet has no link to keep it. A
	// drop-down still at its end when the run ends stays so, and the next
	// run starts in it.
	fn render_text_run(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		mut x: i32,
		y: i32,
		mut remaining: i32,
	) -> u32 {
		if surface.get(cx).markup == 0 {
			return Surface::draw_plain_text(cx, surface, text, x, y, remaining);
		}
		// The scans lower the count in the original's argument slot.
		let mut count: u32;
		// Where the original reads past the text's end (below), the run
		// ends there: what follows is not the game's.
		let end = cstr::len(text);
		let mut start = 0usize;
		loop {
			let scan = |cx: &mut UiCx<'_>, count: &mut u32| {
				let s = surface.get(cx);
				if s.draw_dropdown == 1 {
					text_scan_dropdown_boundary(text, start, count)
				} else if s.draw_style == 3 {
					text_scan_link_boundary(text, start, count)
				} else {
					text_scan_draw_boundary(text, start, count)
				}
			};
			let mut at;
			if remaining >= 0 {
				count = remaining as u32;
				at = scan(cx, &mut count);
				remaining = count as i32;
			} else {
				// A skip past the count leaves it negative, and the
				// original's scan then stops only at a mark: past the
				// text's end where it has none left.
				count = (end - start.min(end)) as u32;
				at = scan(cx, &mut count);
				if at >= end {
					return ended(cx, surface, y, None, &mut x);
				}
				remaining -= (at - start) as i32;
			}
			if remaining < 1 {
				let from = x;
				let mut to = Surface::draw_plain_text(
					cx,
					surface,
					tail(text, start),
					x,
					y,
					at as i32 - start as i32,
				) as i32;
				mark(cx, surface, y, from, &mut to);
				return to as u32;
			}

			// The mark: the style after it, and the tag or drop-down it
			// opens.
			let ch = byte(text, at);
			let mut next = surface.get(cx).draw_style;
			let mut literal = false;
			let rest = tail(text, at);
			match ch {
				b'=' => surface.get(cx).tag = 2,
				b'$' => {
					if rest.starts_with(b"$LINK<") {
						let s = surface.get(cx);
						s.link_count = s.link_count.wrapping_add(1);
						s.tag = 1;
						next = 3;
						if s.link_count as i32 > 0x28 {
							civ3_window::dialog::message(
								source_literals::str_links_limit.get(),
								civ3_engine::source_literals::str_warning.get(),
								Buttons::Ok,
								Icon::Information,
							);
						}
					} else if rest.starts_with(b"$DROPDOWN") {
						surface.get(cx).draw_dropdown = 1;
					} else if rest.starts_with(b"$DROPLINK") {
						surface.get(cx).draw_dropdown = 1;
						next = 3;
					} else {
						literal = true;
					}
				}
				b'~' => {
					if surface.get(cx).draw_dropdown == 1 {
						surface.get(cx).draw_dropdown = 2;
						next = 0;
					} else {
						literal = true;
					}
				}
				b'{' | b'[' => {
					if byte(text, at + 1) == ch {
						literal = true;
					} else {
						next = if ch == b'{' { 1 } else { 2 };
					}
				}
				b'}' | b']' => {
					if byte(text, at + 1) == ch {
						literal = true;
					} else {
						next = 0;
					}
				}
				_ => {}
			}
			// A doubled mark stands for itself: its first is drawn with the
			// piece.
			if literal && byte(text, at + 1) == ch {
				at += 1;
				remaining -= 1;
			}

			let from = x;
			if surface.get(cx).draw_dropdown == 2 {
				let owner = surface_owner(cx, surface);
				if let (Some(picker), Some(owner)) = (dropdown_list(cx, surface), owner) {
					let name = Picker::selected_text(cx, picker);
					let width =
						(Surface::text_width(cx, surface, name.as_deref()) as i32 + 30).max(200);
					Picker::create(cx, picker, x, y, width, 0x138, Some(owner), 7);
					let style = surface.get(cx).draw_style as usize;
					let font = surface.get(cx).fonts[style];
					let field = cx.ui.windows.pickers[picker].picker.field.id;
					let es = &mut *cx.es;
					cx.ui
						.windows
						.part_mut::<crate::engine::form::Form>(field)
						.surface
						.set_font(es, font, None, None, None);
					Picker::reset(cx, picker);
					x = (x as u32).wrapping_add(Picker::field_width(cx, picker)) as i32;
				}
			} else {
				x = Surface::draw_plain_text(
					cx,
					surface,
					tail(text, start),
					x,
					y,
					at as i32 - start as i32,
				) as i32;
			}

			// Past the mark: the rest of `$LINK<` or `$DROPDOWN` and the
			// drop-down's digit (read after each mark while in one), and a
			// link's target, which ends the link.
			let tag = surface.get(cx).tag;
			if tag == 1 {
				at += 5;
				remaining -= 5;
			} else if surface.get(cx).draw_dropdown == 1 {
				at += 9;
				remaining -= 9;
				// A mark inside a drop-down's label skips nine bytes too,
				// which can pass the text's end.
				if at > end {
					return ended(cx, surface, y, Some(from), &mut x);
				}
				surface.get(cx).dropdown = i32::from(byte(text, at) as i8) - i32::from(b'0');
			}
			if at >= end {
				return ended(cx, surface, y, Some(from), &mut x);
			}
			start = at + 1;
			if tag == 2 {
				let target_data = tail(text, start);
				if let Some(found) = cstr::view(target_data).iter().position(|&b| b == b'>') {
					let close = start + found;
					let links = surface.get(cx).link_count;
					if (links as i32) < 0x28 && links != 0 {
						let index = (links - 1) as usize;
						let first = byte(text, start);
						let s = surface.get(cx);
						if first.is_ascii_digit() {
							s.link_targets[index] = read_decimal(target_data);
						} else {
							s.link_targets[index] = -1;
							s.link_names[index] = Some(text[start..close].to_vec());
						}
					}
					remaining += start as i32 - close as i32 - 1;
					start = close + 1;
				}
				next = 0;
				surface.get(cx).tag = 0;
			}

			let mut to = x;
			mark(cx, surface, y, from, &mut to);
			x = to;
			remaining -= 1;
			surface.get(cx).draw_style = next;
		}
	}
}

/// The window the surface stands for (its slot 4, `delegate_window`): a
/// form's surface its form, an engine surface its class's owner window.
fn surface_owner(cx: &mut UiCx<'_>, surface: SurfaceAt) -> Option<civ3_engine::regions::WindowId> {
	match surface {
		SurfaceAt::Form(form) => Some(form),
		SurfaceAt::Engine(s) => cx.es.surfaces[s].surface_vtable.owner_window,
	}
}

/// The fields of a surface that the plain run reads, copied out so that
/// its calls can take the context.
struct TextState {
	markup: u32,
	draw_style: u32,
	fonts: [Option<civ3_engine::drawing::DrawingFontRef>; 4],
	text_colors: [i32; 4],
	shadow_colors: [i32; 4],
	shadow_dx: [i32; 4],
	shadow_dy: [i32; 4],
}

trait CloneTextState {
	fn clone_text_state(&self) -> TextState;
}

impl CloneTextState for Surface {
	fn clone_text_state(&self) -> TextState {
		TextState {
			markup: self.markup,
			draw_style: self.draw_style,
			fonts: self.fonts,
			text_colors: self.text_colors,
			shadow_colors: self.shadow_colors,
			shadow_dx: self.shadow_dx,
			shadow_dy: self.shadow_dy,
		}
	}
}
