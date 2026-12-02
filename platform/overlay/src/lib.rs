#[cfg(any(feature = "bridge", test))]
mod input;
#[cfg(any(feature = "bridge", test))]
mod inspector;
#[cfg(any(feature = "bridge", test))]
mod model;

#[cfg(feature = "bridge")]
mod bridge;
#[cfg(feature = "bridge")]
mod render;
#[cfg(feature = "bridge")]
mod sdl_input;
#[cfg(feature = "bridge")]
mod ui;

#[cfg(feature = "bridge")]
pub use bridge::ffi::{Damage, Presenter};
#[cfg(feature = "bridge")]
pub use bridge::{
	build, handle_event, init_gpu, init_renderer, note_present, prepare_gpu, render_gpu,
	render_renderer, shutdown, visible, wants_frame,
};
