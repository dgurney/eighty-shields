//! Shared drawing helpers for the military advisor.

use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::UiRect;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::player;
use civ3_game::unit::unit_screens::icon_index;

use crate::advisor_text::{style, temp};
use crate::city::city_form_methods::{player_palette, recolour_icon};
use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::state::UiCx;

pub fn style_gold(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x800014d2);
}
pub fn style_green(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x80000de5);
}
pub fn style_red(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x80007464);
}
pub fn style_chosen(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x800001d7);
}
pub fn style_lit(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x80005960);
}

/// The game's temporary string drawn in `rect` in `font`.
pub fn draw_text_rect(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	font: Option<DrawingFontRef>,
	rect: &mut UiRect,
) {
	let text = temp(cx);
	Surface::draw_text_rect_with_font(cx, surface, font, &text, rect, text.len() as i32);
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
	for end in (0..=cx.es.temp_str.size()).rev() {
		cx.es.temp_str[end] = 0;
		if end == 0 || width(cx) <= 0x3c {
			break;
		}
	}
	cx.es
		.temp_str
		.append(civ3_base::literals::source::STR_ELLIPSIS);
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
