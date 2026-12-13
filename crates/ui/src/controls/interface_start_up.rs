//! The interface's start-up: the popups' OK and Cancel, the start-up's art,
//! and the fonts: the popups' script file, the stale LSANS.fot removed, the
//! font table made from LSANS.TTF, the fonts of each size and style that the
//! interface uses, and the controls' default fonts and colours.
//!
//! The stale font file goes through the C runtime's _chmod and remove,
//! which are the platform's, and leave errno as the originals' do. The
//! original jgl.dll makes the font file again from LSANS.TTF when the font
//! table is made; the platform loads LSANS.TTF itself and writes none.

use civ3_engine::drawing::FontRef;
use civ3_engine::graphics::drawing_helpers::font_set_default;
use civ3_engine::snippets::text_param_int;
use civ3_game::labels;
use civ3_game::scenario::Scenario;

use crate::art::interface_art::load_necessary_sprites;
use crate::controls::button_input::button_set_default_fonts;
use crate::controls::list_box::control_set_default_fonts;
use crate::controls::ui_styles::ui_styles_init;
use crate::engine::window::window_skin::window_frame_set_defaults;
use crate::popup::error_message::error_message;
use crate::popup::popup_setters::{
	popup_set_cancel_text, popup_set_default_fonts, popup_set_heading_fonts, popup_set_ok_text,
	script_set_path,
};
use crate::state::UiCx;

const STR_FONT_ERROR: &[u8] = b"FONT_ERROR";
const STR_LSANS_FOT: &[u8] = b"LSANS.fot";
const STR_LSANS_TTF: &[u8] = b"LSANS.TTF";
const STR_LUCIDA_SANS: &[u8] = b"Lucida Sans";

/// The language (text\version.txt's, or the preferences') whose Cancel
/// keeps its case; OK is always in upper case.
const LANGUAGE_MIXED_CASE: u32 = 2;

/// A label of the labels' table in the game's temporary string, in upper
/// case where `upper`.
fn label_to_temp(cx: &mut UiCx<'_>, at: u32, upper: bool) {
	cx.es.temp_str.data_mut()[0] = 0;
	let label = civ3_game::state::labels::get(cx.gs, cx.es, at)
		.unwrap_or_default()
		.to_vec();
	cx.es.temp_str.assign(&label);
	if upper {
		civ3_io::cp1252::uppercase(cx.es.temp_str.data_mut());
	}
}

/// A font of the font table, of a size and a style (bits: 1 bold, 2
/// italic, 4 underlined).
fn font(cx: &UiCx<'_>, size: u32, style: u32) -> Option<FontRef> {
	cx.ui.font_table.get(size as i32, style as i32)
}

/// The fonts' slots (the interface's `fonts`), by their index.
fn set_font(cx: &mut UiCx<'_>, slot: usize, size: u32, style: u32) {
	cx.ui.fonts[slot] = font(cx, size, style);
}

fn slot_font(cx: &UiCx<'_>, slot: usize) -> Option<FontRef> {
	cx.ui.fonts[slot]
}

/// The fonts the start-up makes, in its order: the slots of four sizes,
/// each plain, italic, bold and underlined, and of the 12-pixel fonts.
const SIXTEEN: [(usize, u32, u32); 16] = [
	(24, 16, 0),
	(20, 16, 2),
	(19, 16, 1),
	(12, 16, 4),
	(23, 16, 0),
	(18, 16, 2),
	(17, 16, 1),
	(11, 16, 4),
	(22, 16, 0),
	(16, 16, 2),
	(15, 16, 1),
	(10, 16, 4),
	(21, 16, 0),
	(14, 16, 2),
	(13, 16, 1),
	(9, 16, 4),
];
const TWELVE: [(usize, u32, u32); 4] = [(3, 12, 0), (2, 12, 2), (1, 12, 1), (0, 12, 4)];

/// Once the text labels are read: the popups' Cancel (in upper case but in
/// the mixed-case language) and OK, the start-up's art, and `fonts_init`.
pub fn interface_start_up(cx: &mut UiCx<'_>) {
	let mixed = cx.es.language != LANGUAGE_MIXED_CASE;
	label_to_temp(cx, labels::CANCEL, mixed);
	let cancel = cx.es.temp_str.view().to_vec();
	popup_set_cancel_text(cx, Some(&cancel));
	label_to_temp(cx, labels::OK, true);
	let ok = cx.es.temp_str.view().to_vec();
	popup_set_ok_text(cx, Some(&ok));
	load_necessary_sprites(cx);
	fonts_init(cx);
}

/// The popups' script file, the stale LSANS.fot removed, the font table made
/// from LSANS.TTF (FONT_ERROR where it cannot be), the fonts of each size
/// and style that the interface uses, and the controls' default fonts and
/// colours.
pub fn fonts_init(cx: &mut UiCx<'_>) {
	cx.es.temp_str.data_mut()[0] = 0;
	let script_file = cx.es.script_file.get();
	cx.es.temp_str.assign(script_file);
	let name = cx.es.temp_str.view().to_vec();
	let script = Scenario::resolve(&mut cx.rules(), &name, true).to_vec();
	script_set_path(cx, Some(&script));
	cx.ui.popup_margin_padding = 0xb;
	let main = cx.es.default_font;
	control_set_default_fonts(cx, main, None, None);
	popup_set_heading_fonts(cx, main, None, None);
	popup_set_default_fonts(cx, main, None, None, None);
	let _ = civ3_io::file::remove(STR_LSANS_FOT);
	const SMALLEST: i32 = 6;
	const LARGEST: i32 = 42;
	const FLAGS: i32 = 1;
	let error = cx.ui.font_table.create(
		cx.es,
		Some(STR_LSANS_TTF),
		STR_LUCIDA_SANS,
		SMALLEST,
		LARGEST,
		FLAGS,
	);
	if error != 0 {
		text_param_int(cx.es, 0, error as i32);
		error_message(cx, STR_FONT_ERROR, error as i32);
	}
	cx.es.default_font = font(cx, 16, 0);
	for (slot, size, style) in SIXTEEN {
		set_font(cx, slot, size, style);
	}
	// Three of them are smaller on an 800-pixel screen.
	let size = if cx.gs.scenario.screen_width as u32 == 800 {
		12
	} else {
		16
	};
	set_font(cx, 8, size, 0);
	set_font(cx, 7, size, 2);
	set_font(cx, 6, size, 1);
	for (slot, size, style) in TWELVE {
		set_font(cx, slot, size, style);
	}
	let (first, second, third) = (font(cx, 16, 0), font(cx, 16, 0), font(cx, 16, 0));
	button_set_default_fonts(cx, second, first, third);
	cx.ui.window_system.tooltip_font = slot_font(cx, 3);
	// White, with the colour key's flag. The colours are RGB555's: the
	// original asks `JGLSys::screen_mask` (slot 0xb4) for each, which answers 0
	// (jgl's BufferFormat).
	cx.ui.window_system.tooltip_background = 0x80007fff;
	cx.es.text_back_color = 0x80000000;
	set_font(cx, 5, 24, 0);
	set_font(cx, 4, 20, 1);
	cx.ui.popup_margin_padding = 0xf;
	font_set_default(cx.es, slot_font(cx, 8));
	cx.ui.font_14 = font(cx, 14, 0);
	let initial = cx.ui.window_frame_initial;
	window_frame_set_defaults(cx, Some(&initial));
	cx.ui.window_resource_defaults.title_font = slot_font(cx, 5);
	let style = &mut cx.ui.ui_colors_a;
	let frame = &mut cx.ui.ui_colors_b;
	style.background = 0xff;
	frame.frame_light = 0xff;
	frame.frame_dark = 0xff;
	style.frame_width = 0;
	style.padding = 0;
	frame.text = 0;
	style.text_shadow = 0xffffffff_u32 as i32;
	style.shadow_dx = 1;
	style.shadow_dy = 1;
	style.selected_text = 0xff;
	// Grey.
	style.selected_background = 0x80004210_u32 as i32;
	ui_styles_init(cx);
}
