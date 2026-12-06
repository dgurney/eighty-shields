//! Shared drawing helpers for the military advisor.

use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::UiRect;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::player;
use civ3_game::unit::unit_screens::icon_index;

use crate::city::city_form_methods::{player_palette, recolour_icon};
use crate::controls::ui_styles::font_get;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::state::UiCx;

/// The strlen of the text, to its NUL.
pub fn text_length(text: &[u8]) -> u32 {
	cstr::len(text) as u32
}

/// The game's temporary string emptied.
pub fn text_clear(cx: &mut UiCx<'_>) {
	cx.es.temp_str[0] = 0;
}

/// `s` (to its NUL) appended to the game's temporary string.
pub fn text_add(cx: &mut UiCx<'_>, s: &[u8]) {
	cx.es.temp_str.append(cstr::view(s));
}

/// The decimal digits of `v` appended to the game's temporary string.
pub fn text_add_number(cx: &mut UiCx<'_>, v: i32) {
	cx.es.temp_str.append(v.to_string().as_bytes());
}

/// The game's temporary string, to its NUL.
pub fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The surface's first text style a solid colour, its shadow none. The
/// colours are RGB555's (IsRGB565 always returns 0).
pub fn set_style(cx: &mut UiCx<'_>, surface: SurfaceAt, color: u32) {
	surface.get(cx).set_style0(color, !0u32, 2, 2);
}

pub fn style_black(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	set_style(cx, surface, 0x80000000);
}
pub fn style_gold(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	set_style(cx, surface, 0x800014d2);
}
pub fn style_green(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	set_style(cx, surface, 0x80000de5);
}
pub fn style_red(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	set_style(cx, surface, 0x80007464);
}
pub fn style_chosen(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	set_style(cx, surface, 0x800001d7);
}
pub fn style_lit(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	set_style(cx, surface, 0x80005960);
}

/// The plain font of a size.
pub fn get_font(cx: &UiCx<'_>, size: u32) -> Option<DrawingFontRef> {
	font_get(cx, size as i32, 0)
}

/// The surface's fonts (`Surface::set_font`): the default, braces',
/// brackets' and links'.
pub fn set_fonts(cx: &mut UiCx<'_>, surface: SurfaceAt, fonts: [Option<DrawingFontRef>; 4]) {
	let [font, braces, brackets, link] = fonts;
	match surface {
		SurfaceAt::Form(form) => {
			let s = &mut cx.ui.windows.part_mut::<Form>(form).surface;
			s.set_font(cx.es, font, braces, brackets, link);
		}
		SurfaceAt::Engine(at) => {
			let mut s = std::mem::take(&mut cx.es.surfaces[at]);
			s.set_font(cx.es, font, braces, brackets, link);
			cx.es.surfaces[at] = s;
		}
	}
}

/// The surface's fonts: `font` alone.
pub fn set_font(cx: &mut UiCx<'_>, surface: SurfaceAt, font: Option<DrawingFontRef>) {
	set_fonts(cx, surface, [font, None, None, None]);
}

/// The game's temporary string drawn at (x, y) in `font`.
pub fn draw_text_at(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	font: Option<DrawingFontRef>,
	x: u32,
	y: u32,
) {
	let text = temp(cx);
	Surface::draw_text_at(cx, surface, font, &text, x, y, text_length(&text) as i32);
}

/// The game's temporary string drawn in `rect` in `font`.
pub fn draw_text_rect(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	font: Option<DrawingFontRef>,
	rect: &mut UiRect,
) {
	let text = temp(cx);
	Surface::draw_text_rect_with_font(cx, surface, font, &text, rect, text_length(&text) as i32);
}

/// The game's temporary string cut to fit within 60 pixels, with "...".
pub fn fit_text(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	let width = |cx: &mut UiCx<'_>| {
		let text = temp(cx);
		Surface::text_width(cx, surface, Some(&text)) as i32
	};
	if width(cx) <= 0x3c {
		return;
	}
	// The original's pointer starts at the text's NUL and steps back a
	// byte at a time, each step writing a NUL where it stands.
	let mut end = text_length(cx.es.temp_str.view()) as usize;
	loop {
		cx.es.temp_str[end] = 0;
		if end == 0 {
			break;
		}
		end -= 1;
		if width(cx) <= 0x3c {
			break;
		}
	}
	cx.es
		.temp_str
		.append(civ3_base::literals::source::str_ellipsis.get());
}

/// Whether the game's debug bits hold `bit`; a network game clears bits 2
/// and 3 before checking.
pub fn debug_bit(cx: &mut UiCx<'_>, bit: u32) -> bool {
	if is_multiplayer(cx.gs) {
		cx.gs.game.debug_bits &= !0x0c;
	}
	cx.gs.game.debug_bits & bit == bit
}

/// A unit type's icon in the colours of `owner` (`&the_unit_icons()[index]`):
/// none past the icons that Art\units\units_32.pcx holds (or without them),
/// where an edited PediaIcons.txt's number has the original read past its
/// array.
pub fn unit_icon(cx: &mut UiCx<'_>, r#type: i32, owner: i32) -> Option<SpriteRef> {
	let index = icon_index(&mut cx.rules(), r#type, owner, 0);
	cx.ui
		.unit_icons
		.as_ref()
		.and_then(|icons| icons.get(index as u32 as usize))
		.copied()
}

/// The icon given the palette of `owner`'s colour scheme, through the
/// caller's `palette`.
pub fn give_owner_palette(
	cx: &mut UiCx<'_>,
	owner: i32,
	sprite: Option<SpriteRef>,
	palette: &mut [u8; 0x300],
) {
	let colour = player(cx.gs, owner as u32).colour;
	let source = player_palette(cx, colour);
	recolour_icon(cx, source, sprite, palette);
}
