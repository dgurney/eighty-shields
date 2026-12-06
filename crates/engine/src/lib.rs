//! The engine below the rules: surfaces, sprites, PCX, FLC, palettes, lines, unit art,
//! animation data, text buffers and parameters, fonts, audio, files, INI, timers and arenas.
#![forbid(unsafe_code)]
// Functions keep the original's parameters, read or not.
#![allow(unused_variables)]
// Names keep the original symbols' spelling.
#![allow(
	non_camel_case_types,
	non_upper_case_globals,
	non_snake_case,
	clippy::module_inception
)]

pub mod animation;
pub mod arena;
pub mod arena_lifecycle;
pub mod arena_list;
pub mod arena_list_classes;
pub mod audio;
pub mod audio_boot;
pub mod audio_classes;
pub mod audio_helpers;
pub mod biq_record_destruct;
pub mod debug_trace;
pub mod drawing;
pub mod engine_classes;
pub mod engine_statics;
pub mod feedback;
pub mod files;
pub mod flc;
pub mod frame;
pub mod game;
pub mod graphics;
pub mod image_strings;
pub mod ini_file;
pub mod list_template;
pub mod memory;
pub mod pcx;
pub mod regions;
pub mod snippets;
pub mod source_literals;
pub mod sprites;
pub mod startup;
pub mod state;
pub mod text;
pub mod timer;
pub mod ui;
pub mod unit_art;
pub mod window;
pub mod window_classes;
pub mod window_graphics;

#[cfg(test)]
mod testing;

#[cfg(test)]
mod tests {
	#[test]
	fn integers_wrap() {
		// The workspace's profiles turn overflow checks off, as the original's
		// arithmetic wraps.
		let max = std::hint::black_box(i32::MAX);
		assert_eq!(max + 1, i32::MIN);
	}
}
