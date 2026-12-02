#![deny(unsafe_code)]
#![cfg_attr(not(feature = "bridge"), allow(dead_code))]

mod geometry;
mod gesture;
mod keys;
mod queue;
mod round_logic;

#[cfg(feature = "bridge")]
mod bridge;
#[cfg(feature = "bridge")]
mod dialog;
#[cfg(feature = "bridge")]
mod display;
#[cfg(feature = "bridge")]
mod events;
#[cfg(feature = "bridge")]
mod overlay;
#[cfg(feature = "bridge")]
mod presenter;
#[cfg(feature = "bridge")]
mod rounds;
#[cfg(feature = "bridge")]
#[allow(unsafe_code)]
mod sdl;
#[cfg(feature = "bridge")]
mod window;

#[cfg(feature = "bridge")]
pub use sdl::automation;
