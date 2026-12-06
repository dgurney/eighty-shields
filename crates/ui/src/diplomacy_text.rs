//! Shared drawing helpers for the diplomacy screen: the game's shared text
//! buffer (`temp_str`), surface styles, and the two parties.

use civ3_base::x86::checked_div;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::player::TripleList;

use crate::controls::ui_styles::font_get;
use crate::diplomacy_form::DiplomacyForm;
use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::state::UiCx;

/// The screen's data.
pub(crate) fn form<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a DiplomacyForm {
	cx.ui.windows.part::<DiplomacyForm>(id)
}

pub(crate) fn form_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut DiplomacyForm {
	cx.ui.windows.part_mut::<DiplomacyForm>(id)
}

/// The screen's own surface.
pub(crate) fn surface_of(id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(id)
}

/// The other party.
pub(crate) fn other(cx: &UiCx<'_>, id: WindowId) -> i32 {
	form(cx, id).other
}

/// Whether player `p` is played by a person.
pub(crate) fn is_person(cx: &UiCx<'_>, p: i32) -> bool {
	let player_id = cx.gs.players[p as usize].id;
	cx.gs.game.human_players & (1u32 << (player_id as u32 & 31)) != 0
}

/// Whether the other party is played by a person.
pub(crate) fn with_person(cx: &UiCx<'_>, id: WindowId) -> bool {
	is_person(cx, other(cx, id))
}

/// The offers on the table with the other party: ours or theirs.
pub(crate) fn offers<'a>(cx: &'a UiCx<'_>, id: WindowId, ours: bool) -> &'a TripleList {
	let f = form(cx, id);
	let other = f.other as usize;
	if ours {
		&f.our_offers[other]
	} else {
		&f.their_offers[other]
	}
}

pub(crate) fn offers_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId, ours: bool) -> &'a mut TripleList {
	let f = form_mut(cx, id);
	let other = f.other as usize;
	if ours {
		&mut f.our_offers[other]
	} else {
		&mut f.their_offers[other]
	}
}

/// A list's items in its order, from its head along the nodes' next.
pub(crate) fn items_of(list: &TripleList) -> Vec<[i32; 3]> {
	let mut items = Vec::new();
	let mut node = list.head;
	while let Some(at) = node {
		items.push(list.nodes[at].item);
		node = list.nodes[at].next;
	}
	items
}

/// The deals in force that `p` keeps with `other`: its list's items, from
/// the first node.
pub(crate) fn deals(cx: &UiCx<'_>, p: i32, other: i32) -> Vec<[i32; 3]> {
	items_of(&cx.gs.players[p as usize].lists[other as usize])
}

/// Whether `p` keeps a deal in force with `other`: its list has a first
/// node.
pub(crate) fn has_deals(cx: &UiCx<'_>, p: i32, other: i32) -> bool {
	cx.gs.players[p as usize].lists[other as usize]
		.head
		.is_some()
}

// The text buffer.

/// The text buffer's text, as the drawing calls are given it.
pub(crate) fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

pub(crate) fn temp_clear(cx: &mut UiCx<'_>) {
	cx.es.temp_str.chars[0] = 0;
}

pub(crate) fn temp_append(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.es.temp_str.append(text);
}

/// `text` the text buffer's text.
pub(crate) fn set_text(cx: &mut UiCx<'_>, text: &[u8]) {
	temp_clear(cx);
	temp_append(cx, text);
}

/// The decimal digits of `v` appended (std::to_chars, as `_itoa`).
pub(crate) fn append_number(to: &mut Vec<u8>, v: i32) {
	to.extend_from_slice(v.to_string().as_bytes());
}

// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
// for each, even for those of both formats, which answers 0
// (`civ3_jgl::graphsy::is_rgb565`).

/// An opaque pixel of three bytes' colour.
pub(crate) fn pixel(r: u32, g: u32, b: u32) -> u32 {
	(((r >> 3) | 0xffe0_0000) << 5 | g >> 3) << 5 | b >> 3
}

pub(crate) fn style(cx: &mut UiCx<'_>, surface: SurfaceAt, color: u32) {
	surface.get(cx).set_style0(color, !0u32, 2, 2);
}

pub(crate) fn style_black(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x8000_0000);
}

pub(crate) fn style_blue(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x8000_001f);
}

pub(crate) fn style_red(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x8000_7c00);
}

pub(crate) fn style_grey(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	style(cx, surface, 0x8000_4210);
}

/// The surface's fonts set (Surface::set_font).
pub(crate) fn set_surface_font(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	font: Option<civ3_engine::drawing::DrawingFontRef>,
) {
	cx.with_surface(surface, |calls, s| {
		s.set_font(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			font,
			None,
			None,
			None,
		)
	});
}

/// The screen's font of size 0xe, plain (0) or of the style 2.
pub(crate) fn set_font(cx: &mut UiCx<'_>, surface: SurfaceAt, font_style: i32) {
	let font = font_get(cx, 0xe, font_style);
	set_surface_font(cx, surface, font);
}

pub(crate) fn line_height(cx: &mut UiCx<'_>, surface: SurfaceAt) -> i32 {
	Surface::line_height(cx, surface) as i32
}

// temp_str drawn from x, centred in a width from x, or ending at x.

pub(crate) fn draw_text(cx: &mut UiCx<'_>, surface: SurfaceAt, x: i32, y: i32) {
	let text = temp(cx);
	Surface::draw_text(cx, surface, &text, x as u32, y as u32, text.len() as i32);
}

pub(crate) fn draw_text_centered(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	x: i32,
	y: i32,
	width: i32,
) {
	let text = temp(cx);
	Surface::draw_text_centered(
		cx,
		surface,
		&text,
		x as u32,
		y as u32,
		width as u32,
		text.len() as i32,
	);
}

pub(crate) fn draw_text_right(cx: &mut UiCx<'_>, surface: SurfaceAt, x: i32, y: i32) {
	let text = temp(cx);
	Surface::draw_text_right(cx, surface, &text, x as u32, y as u32, text.len() as i32);
}

/// The room of the screen's wrapped texts, 0x8a lower while it shows the
/// table.
pub(crate) fn table_shift(cx: &UiCx<'_>, id: WindowId) -> i32 {
	let mode = form(cx, id).mode;
	if mode == 2 || mode == 3 { 0x8a } else { 0 }
}

/// The rows that the player's choices have: nine, by four of the surface's
/// line heights, as the original computes it each time.
pub(crate) fn choice_rows(cx: &mut UiCx<'_>, id: WindowId, function: &str) -> i32 {
	let surface = surface_of(id);
	let shift = table_shift(cx, id) as u32;
	let mut room = (line_height(cx, surface) as u32).wrapping_mul(3);
	room = room.wrapping_sub(line_height(cx, surface) as u32);
	room = room.wrapping_add(line_height(cx, surface) as u32);
	room = room.wrapping_mul(3).wrapping_sub(shift).wrapping_add(shift);
	checked_div(room as i32, line_height(cx, surface), function)
}
