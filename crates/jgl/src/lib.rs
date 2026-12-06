//! jgl.dll rewritten: graphics, windows, fonts, sprites, surfaces and palettes.
#![forbid(unsafe_code)]
// Names keep the original symbols' spelling; slots take the original's arguments.
#![allow(
	non_camel_case_types,
	non_upper_case_globals,
	non_snake_case,
	clippy::module_inception,
	clippy::too_many_arguments
)]

pub mod blit;
pub mod crt;
pub mod font;
pub mod graphsy;
pub mod graphsy_pump;
pub mod graphsy_window;
pub mod jgl_classes;
pub mod keyed;
pub mod object;
pub mod palette;
pub mod rect;
pub mod sprite;
pub mod sprite_blit_effects;
pub mod sprite_blit_more;
pub mod sprite_draw;
pub mod start;
pub mod state;
pub mod surface;
pub mod surface_draw;
pub mod symbols;
pub mod vtable_methods;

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
