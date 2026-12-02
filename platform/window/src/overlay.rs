use crate::geometry::Rect;

#[cfg(feature = "debug-overlay")]
pub use civ3_overlay::{note_present, shutdown, visible, wants_frame};

#[cfg(not(feature = "debug-overlay"))]
pub fn note_present(_: bool, _: f64) {}
#[cfg(not(feature = "debug-overlay"))]
pub fn shutdown() {}
#[cfg(not(feature = "debug-overlay"))]
pub fn visible() -> bool {
	false
}
#[cfg(not(feature = "debug-overlay"))]
pub fn wants_frame() -> bool {
	false
}

#[cfg(feature = "debug-overlay")]
pub fn build(damage: Option<Rect>) -> bool {
	civ3_overlay::build(damage.map(|rect| civ3_overlay::Damage {
		x: rect.left,
		y: rect.top,
		w: rect.width(),
		h: rect.height(),
	}))
}

#[cfg(not(feature = "debug-overlay"))]
pub fn build(_: Option<Rect>) -> bool {
	false
}
