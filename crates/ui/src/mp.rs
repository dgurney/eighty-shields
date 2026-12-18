//! Multiplayer lobby and setup screens, along with shared helpers for text
//! styles, fonts, art loading, sprite drawing, and game-type or leader checks.

pub mod gamespy_connecting;
pub mod gamespy_staging;
pub mod mp_classes;
pub mod mp_filters;
pub mod mp_joining;
pub mod mp_lobby;
pub mod mp_lobby_draw;
pub mod mp_setup_checks;
pub mod mp_setup_draw;
pub mod mp_setup_input;
pub mod mp_setup_pickers;
pub mod mp_setup_run;
pub mod mp_setup_session;
pub mod mp_setup_start;
pub mod mp_waiting;

#[cfg(test)]
mod tests;

use civ3_base::Vtable;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::scenario::Scenario;

use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_helpers::surface_bounds;
use crate::state::UiCx;
use crate::windows::Held;

/// A label's text (labels.txt's, by its byte offset in the table), as the
/// text buffer's check gives it; none past the buffer, which no label is.
pub(crate) fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// temp_str emptied and given a label (the originals' inline strcat): what
/// it then holds.
pub(crate) fn set_temp(cx: &mut UiCx<'_>, offset: u32) -> Vec<u8> {
	let text = label(cx, offset);
	cx.es.temp_str.data_mut()[0] = 0;
	cx.es.temp_str.append(&text);
	cx.es.temp_str.view().to_vec()
}

/// strcat onto temp_str.
pub(crate) fn temp_append(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.es.temp_str.append(civ3_base::text::cstr::view(text));
}

/// What temp_str holds.
pub(crate) fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The form's text style 0: `colour` with no shadow.
pub(crate) fn set_style(cx: &mut UiCx<'_>, id: WindowId, colour: u32) {
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_text_color(colour, !0, 2, 2);
}

/// The form's fonts: the interface's of `size`, plain, alone.
pub(crate) fn set_font(cx: &mut UiCx<'_>, id: WindowId, size: i32) {
	let font = font_get(cx, size, 0);
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_font(es, font, None, None, None);
}

/// The text's width in the form's font.
pub(crate) fn text_width(cx: &mut UiCx<'_>, id: WindowId, text: &[u8]) -> i32 {
	Buffer::text_width(cx, SurfaceAt::Form(id), Some(text)) as i32
}

/// The form's font's line height.
pub(crate) fn line_height(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	Buffer::line_height(cx, SurfaceAt::Form(id)) as i32
}

/// A sprite of the engine's drawn on the form at (x, y), without a
/// palette.
pub(crate) fn draw_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef, id: WindowId, x: u32, y: u32) {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			let dest = &ui.windows.part::<GraphicWindow>(id).surface;
			s.draw(calls, Some(dest), x, y, None);
		});
	});
}

/// The frame of the popups (Art\popupborders.pcx's pieces) drawn around the
/// form's jgl surface's rectangle (its slot 0xd4), none without one.
pub(crate) fn draw_popup_frame(cx: &mut UiCx<'_>, id: WindowId) {
	let bounds = surface_bounds(cx, SurfaceAt::Form(id));
	let frame = cx.ui.popup_frame;
	Buffer::draw_sprite_frame(cx, SurfaceAt::Form(id), bounds.as_ref(), Some(frame));
}

/// The window closed and its modal loop left.
pub(crate) fn end(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::hide(cx, id);
	dispatch::release_modal(cx, id);
}

/// Whether (x, y) is in the rectangle, its right and bottom edges too.
pub(crate) fn inside(rect: &UiRect, x: i32, y: i32) -> bool {
	(rect.left..=rect.right).contains(&x) && (rect.top..=rect.bottom).contains(&y)
}

/// The seconds since timeGetTime's `started`.
pub(crate) fn seconds_since(started: u32) -> i32 {
	(civ3_core::timer::milliseconds().wrapping_sub(started) / 1000) as i32
}

/// A file of the scenario's art, or the game's, read into a frame's
/// surface.
pub(crate) fn read_art(cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8], flags: u32) {
	let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
	surface.load_pcx(cx, &path, None, 0, 0x100, flags);
}

/// The rectangle of the surface at (x, y), `w` by `h`, captured into a
/// sprite of the engine's (Sprite::extract, of flags 1 and 1).
#[allow(clippy::too_many_arguments)]
pub(crate) fn cut(
	cx: &mut UiCx<'_>,
	surface: &Buffer,
	sprite: Held<Sprite>,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.extract(cx.es, Some(surface), x, y, w, h, 1, 1);
	cx.es.sprites[sprite.0] = lent;
}

/// The same with the surface's own palette made the sprite's
/// (Sprite::extract_private_palette).
#[allow(clippy::too_many_arguments)]
pub(crate) fn copy_cut(
	cx: &mut UiCx<'_>,
	surface: &mut Buffer,
	sprite: Held<Sprite>,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.extract_private_palette(cx.es, Some(surface), x, y, w, h, 1, 1);
	cx.es.sprites[sprite.0] = lent;
}

/// The whole of the surface captured into a sprite: its jgl surface's
/// width and height (slots 0xd8 and 0xdc); none without one.
pub(crate) fn whole(cx: &mut UiCx<'_>, surface: &Buffer, sprite: Held<Sprite>) {
	let (width, height) = surface.jgl_buffer.map_or((0, 0), |jgl| {
		let s = &cx.es.jgl_state.surfaces[jgl];
		(s.width(), s.height())
	});
	cut(cx, surface, sprite, 0, 0, width as i32, height as i32);
}

/// The three images of the Civilopedia's description box (its buttons'
/// pictures, 0x66 by 0x11 from (1 + 0x67 k, 1)) cut into `sprites`, read
/// into a surface of the caller's frame, which is let go after.
pub(crate) fn description_box_sprites(
	cx: &mut UiCx<'_>,
	surface: &mut Buffer,
	sprites: [Held<Sprite>; 3],
) {
	read_art(
		cx,
		surface,
		civ3_base::literals::source::STR_CIVILOPEDIA_DESCRIPTION_BOX,
		1,
	);
	for (k, sprite) in sprites.into_iter().enumerate() {
		copy_cut(cx, surface, sprite, 1 + 0x67 * k as i32, 1, 0x66, 0x11);
	}
	surface.close(cx.es);
}

/// A button's three images.
pub(crate) fn set_images(cx: &mut UiCx<'_>, button: WindowId, sprites: [SpriteRef; 3]) {
	cx.ui.windows.part_mut::<FlatButton>(button).images = sprites.map(Some);
}

/// A sprite of the engine's constructed.
pub(crate) fn construct_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	cx.es.sprites[sprite.0] = Sprite::new();
}

/// A sprite of the engine's destroyed.
pub(crate) fn destruct_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.destruct(cx.es);
	cx.es.sprites[sprite.0] = lent;
}

/// A sprite of the engine's let go (Sprite::close).
pub(crate) fn release_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.close(cx.es);
	cx.es.sprites[sprite.0] = lent;
}

/// Whether the scenario has leaders and a human's (its first human player
/// set), as the setup's files test it.
pub(crate) fn human_leader(cx: &UiCx<'_>) -> bool {
	cx.gs.scenario.leader_count > 0 && cx.gs.scenario.first_human_player > -1
}

/// Whether the setup's game is a hotseat or an e-mail game.
pub(crate) fn offline(cx: &UiCx<'_>) -> bool {
	let kind = cx.ui.net.mp_setup.game_type;
	kind == crate::net::mp_setup::HOTSEAT || kind == crate::net::mp_setup::EMAIL
}

/// This machine's record (1 to 8), as mp_local_player_slot finds it,
/// inlined.
pub(crate) use crate::net::setup::setup_records::local_slot;

/// Whether this machine has a record above 0: by the screen player where
/// the network object does not match machines, else a record of its id.
pub(crate) fn has_local_slot(cx: &UiCx<'_>) -> bool {
	if cx.gs.mp_peer.use_network_player_id == 0 {
		return cx.ui.screen_player() > 0;
	}
	let local = crate::net::layer_state::layer_local_id(cx);
	(1..=civ3_game::net::mp_player::MACHINES).any(|k| cx.ui.net.record(k).id == local)
}

/// A form's vtables: its own and its surface's.
pub(crate) fn set_vtables(cx: &mut UiCx<'_>, id: WindowId, own: Vtable, surface: Vtable) {
	cx.ui.windows.window_mut(id).vtable = own;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: surface,
		owner_window: Some(id),
	};
}

/// The scenario's leader `k` (a LEAD record).
pub(crate) fn leader<'a>(cx: &'a UiCx<'_>, k: i32) -> &'a civ3_game::biq::leader::LeaderInfo {
	civ3_game::state::scenario::record(cx.gs.scenario.leaders.as_deref(), k)
}

/// The setup screen's data.
pub(crate) fn session<'a>(
	cx: &'a mut UiCx<'_>,
	id: WindowId,
) -> &'a mut crate::mp_setup_screen::NetSetupWindow {
	cx.ui
		.windows
		.part_mut::<crate::mp_setup_screen::NetSetupWindow>(id)
}

/// The setup screen's text set to `text`: its first byte cleared, then the
/// text appended, as the originals' inlined strcpy and strcat; what it
/// then holds.
pub(crate) fn set_screen_text(cx: &mut UiCx<'_>, id: WindowId, text: &[u8]) -> Vec<u8> {
	let session_data = session(cx, id);
	session_data.text.data_mut()[0] = 0;
	session_data.text.assign(civ3_base::text::cstr::view(text));
	session_data.text.view().to_vec()
}

/// A picker's drop list's choices cleared, as the screens' fills inline
/// it: the rows emptied, no row selected, and the list's top and lines
/// back to 0.
pub(crate) fn clear_choices(cx: &mut UiCx<'_>, picker: crate::picker::ComboBoxRef) {
	let drop = cx.ui.windows.pickers[picker].picker.list_box.id;
	let base = cx.ui.windows.part_mut::<crate::list_box::ListBoxBase>(drop);
	base.rows.clear_names(cx.es);
	base.selected = 0;
	let list = cx.ui.windows.part_mut::<crate::list_box::ListBox>(drop);
	list.top = 0;
	list.lines = 0;
}

/// A picker's field's fonts: the interface's of `size`, plain, alone.
pub(crate) fn picker_field_font(cx: &mut UiCx<'_>, picker: crate::picker::ComboBoxRef, size: i32) {
	let field = cx.ui.windows.pickers[picker].picker.top_bar.id;
	set_font(cx, field, size);
}

/// The cursor of a picker's drop list's rows put on the first row of `id`,
/// or past the last, as the setup screen's fills inline it.
pub(crate) fn seek_rows(cx: &mut UiCx<'_>, picker: crate::picker::ComboBoxRef, id: i32) {
	let drop = cx.ui.windows.pickers[picker].picker.list_box.id;
	let es = &*cx.es;
	let rows = &mut cx
		.ui
		.windows
		.part_mut::<crate::list_box::ListBoxBase>(drop)
		.rows;
	let Some(first) = rows.list.first else {
		return;
	};
	rows.list.index = 0;
	rows.list.cursor = Some(first);
	let count = rows.list.count;
	for _ in 0..count {
		let node = rows
			.list
			.cursor
			.expect("a list with nodes has its cursor on one");
		if es.name_nodes[node].id == id {
			break;
		}
		rows.list.index += 1;
		rows.list.cursor = es.name_nodes[node].next;
	}
}
