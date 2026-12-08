//! The text and drawing helpers that the domestic and the cultural
//! advisors' screens share, on the game's temporary text (`temp_str`) and
//! a surface.

use civ3_engine::drawing::{DrawingFont, DrawingFontRef};
use civ3_game::city::CityRef;

use crate::controls::ui_styles::font_get;
use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::state::UiCx;
use civ3_engine::pcx::Surface;

/// Black, without a shadow.
pub const BLACK: u32 = 0x80000000;

pub fn temp_clear(cx: &mut UiCx<'_>) {
	cx.es.temp_str.data_mut()[0] = 0;
}

pub fn temp_append(cx: &mut UiCx<'_>, s: &[u8]) {
	cx.es.temp_str.append(s);
}

/// The same, of a text that the game keeps (to its NUL).
pub fn temp_append_at(cx: &mut UiCx<'_>, s: &[u8]) {
	cx.es.temp_str.append(s);
}

pub fn temp_append_int(cx: &mut UiCx<'_>, v: i32) {
	cx.es.temp_str.append(v.to_string().as_bytes());
}

/// The temporary text, to its NUL.
pub fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

pub fn font(cx: &UiCx<'_>, size: u32) -> Option<DrawingFontRef> {
	font_get(cx, size as i32, 0)
}

/// A font's width of `text`, 0 without the font.
pub fn font_text_width(cx: &mut UiCx<'_>, font: Option<DrawingFontRef>, text: &[u8]) -> i32 {
	font.map_or(0, |font| DrawingFont::text_width(cx.es, font, text) as i32)
}

/// A font's baseline height, 0 without the font.
pub fn baseline_height(cx: &UiCx<'_>, font: Option<DrawingFontRef>) -> i32 {
	font.map_or(0, |font| cx.es.fonts[font].baseline_height)
}

/// An RGB555 colour without a shadow (jgl's IsRGB565 always answers 0).
pub fn style(cx: &mut UiCx<'_>, surface: SurfaceAt, rgb: u32) {
	surface.get(cx).set_style0(rgb, !0u32, 2, 2);
}

pub fn style_black(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, BLACK);
}

pub fn set_font(cx: &mut UiCx<'_>, surface: SurfaceAt, f: Option<DrawingFontRef>) {
	let es: &civ3_engine::state::EngineState = cx.es;
	match surface {
		SurfaceAt::Form(form) => {
			cx.ui
				.windows
				.part_mut::<crate::engine::form::Form>(form)
				.surface
				.set_font(es, f, None, None, None);
		}
		SurfaceAt::Engine(at) => {
			let mut lent = std::mem::take(&mut cx.es.surfaces[at]);
			lent.set_font(cx.es, f, None, None, None);
			cx.es.surfaces[at] = lent;
		}
	}
}

pub fn draw_temp_at(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	f: Option<DrawingFontRef>,
	x: i32,
	y: i32,
) {
	let text = temp(cx);
	Surface::draw_text_at(cx, surface, f, &text, x as u32, y as u32, text.len() as i32);
}

pub fn draw_temp_centered(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	f: Option<DrawingFontRef>,
	x: i32,
	y: i32,
	width: i32,
) {
	let text = temp(cx);
	Surface::draw_text_centered_in(
		cx,
		surface,
		f,
		&text,
		x as u32,
		y as u32,
		width as u32,
		text.len() as i32,
	);
}

/// The temporary text cut to fit `width` in `f`, by the original's step of
/// four bytes: its fourth byte from the end ended and "..." appended, until
/// it fits.
pub fn fit_by_font(cx: &mut UiCx<'_>, f: Option<DrawingFontRef>, width: i32) {
	while font_text_width(cx, f, &temp(cx)) > width {
		let size = cx.es.temp_str.size();
		cx.es.temp_str.data_mut()[size - 4] = 0;
		temp_append(cx, b"...");
	}
}

/// The temporary text cut a byte at a time to fit `width` on the surface,
/// and "..." appended, where it is wider.
pub fn fit_by_surface(cx: &mut UiCx<'_>, surface: SurfaceAt, width: i32) {
	if Surface::text_width(cx, surface, Some(&temp(cx))) as i32 <= width {
		return;
	}
	for end in (0..=cx.es.temp_str.size()).rev() {
		cx.es.temp_str.data_mut()[end] = 0;
		if Surface::text_width(cx, surface, Some(&temp(cx))) as i32 <= width {
			break;
		}
	}
	temp_append(cx, b"...");
}

/// `text` cut a byte at a time from its end to fit `width` on the surface,
/// and "..." appended, where it is wider.
pub fn fit_cutting(cx: &mut UiCx<'_>, text: &mut [u8], surface: SurfaceAt, width: i32) {
	let wider = |cx: &mut UiCx<'_>, text: &[u8]| {
		Surface::text_width(cx, surface, Some(text)) as i32 > width
	};
	if !wider(cx, text) {
		return;
	}
	// Measured a second time, as the original does: measuring marked-up
	// text resets the surface's markup state, which this measure starts
	// from.
	if wider(cx, text) {
		for end in (0..civ3_base::text::cstr::len(text)).rev() {
			text[end] = 0;
			if !wider(cx, text) {
				break;
			}
		}
	}
	civ3_base::text::cstr::append(text, b"...");
}

/// The temporary text cut to fit `width` on the surface as `fit_cutting`
/// cuts it.
pub fn fit_temp_cutting(cx: &mut UiCx<'_>, surface: SurfaceAt, width: i32) {
	let mut buffer = *cx.es.temp_str.data();
	fit_cutting(cx, &mut buffer, surface, width);
	*cx.es.temp_str.data_mut() = buffer;
}

/// A city of the game's list by id.
pub fn city_at(cx: &UiCx<'_>, id: i32) -> Option<CityRef> {
	cx.gs.city_list.object(id)
}
