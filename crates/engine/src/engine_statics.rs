//! Small pieces of the engine's start and end: the deferred sprites'
//! scratch surface, the screen's pixel format, the never-made DirectDraw
//! objects' release and the file window's title.

use crate::audio_helpers::debug_trace;
use crate::files::{text_open, text_read_line};
use crate::pcx::Surface;
use crate::state::EngineState;
use crate::timer::Statics;

mod source_literals {
	civ3_base::string!(pub str_filewin = b"FILEWIN");
	civ3_base::string!(pub str_jackal = b"jackal");
}

/// The scratch surface that the deferred sprites' drawing loads their PCX
/// into (0x00caa848): its static constructor, the exit callback it
/// registers and that callback, which destroys it once.
pub fn sprite_temporary_initialize(es: &mut EngineState) -> u32 {
	sprite_temporary_construct(es);
	sprite_temporary_register(es)
}

/// The scratch surface (`EngineState::sprite_temporary_surface`)
/// constructed in its place.
pub fn sprite_temporary_construct(es: &mut EngineState) {
	let surface = Surface::new(&mut Statics(es));
	*es.sprite_temporary_surface = surface;
}

pub fn sprite_temporary_register(es: &mut EngineState) -> u32 {
	es.on_exit(sprite_temporary_destroy)
}

pub fn sprite_temporary_destroy(es: &mut EngineState) {
	let old = es.sprite_temporary_destructed;
	if old & 1 != 0 {
		return;
	}
	es.sprite_temporary_destructed = old | 1;
	let mut surface = std::mem::take(&mut *es.sprite_temporary_surface);
	surface.destruct(&mut Statics(es));
	*es.sprite_temporary_surface = surface;
}

/// A static constructor's: a dword that nothing else writes or reads.
pub fn unread_dword_initialize(es: &mut EngineState) {
	es.unread_dword = 0;
}

/// The screen's pixel format, which Sprite::create_screen passes to jgl.
/// Nothing writes it, and Sprite::create_screen only reads through that
/// pointer (0x005f8c1d), so it keeps the loader's 0.
pub fn screen_pixel_format(es: &EngineState) -> &u32 {
	&es.screen_bits
}

/// Its bits per pixel, 8 where it has none: 8 in every game.
pub fn screen_depth(es: &EngineState) -> u32 {
	let bits = es.screen_bits;
	if bits != 0 { bits } else { 8 }
}

/// The engine's end (0x006204b0) releases DirectDraw objects that nothing
/// makes: no instruction writes their cells but these, which clear them.
/// Each is a COM interface, which no value of the state can hold.
pub fn direct_draw_shutdown(es: &mut EngineState) {
	direct_draw_release_clipper(es);
	if let Some(draw) = es.direct_draw {
		match draw {}
	}
	es.direct_draw_surface = None;
	debug_trace();
}

pub fn direct_draw_release_clipper(es: &mut EngineState) {
	let Some(surface) = es.direct_draw_surface else {
		return;
	};
	match surface {}
}

/// The file window's title: the first line of jackal.txt's #FILEWIN, in a
/// block of its own. Nothing reads it. 0, or 6 where the section is not
/// there and 1 where it has no line. The original's 4 where the block
/// cannot be had has no counterpart: a Rust allocation that fails ends the
/// process.
pub fn file_window_title_load(es: &mut EngineState) -> u32 {
	file_window_title_free(es);
	if text_open(
		es,
		Some(source_literals::str_jackal.get()),
		Some(source_literals::str_filewin.get()),
	) {
		return 6;
	}
	let Some(line) = text_read_line(es).map(<[u8]>::to_vec) else {
		return 1;
	};
	file_window_title_free(es);
	es.file_window_title = Some(line);
	0
}

pub fn file_window_title_free(es: &mut EngineState) {
	if es.file_window_title.is_none() {
		return;
	}
	es.file_window_title = None;
}

/// The game's language (0x00cc3e20), which version.txt and conquests.ini
/// give: the value set, and left in eax.
pub fn language_set(es: &mut EngineState, language: u32) -> u32 {
	es.language = language;
	language
}
