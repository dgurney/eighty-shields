//! The scroll bars' defaults of the large and small art, and the bar's
//! range, position, thumb and button size.

use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;

use crate::dispatch;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

/// The slots of the twelve arrow sprites cut from Art/Scroll.PCX.
const BUTTON_SLOTS: [usize; 12] = [3, 4, 5, 9, 10, 11, 0, 1, 2, 6, 7, 8];

/// The live defaults' arrows, thumb and track from the art's, and the
/// scroll bars' width the thumb's: its width.
fn set_defaults(
	cx: &mut UiCx<'_>,
	buttons: [SpriteRef; 12],
	thumb: SpriteRef,
	track: SpriteRef,
) -> i32 {
	let width = cx.es.sprites[thumb].width;
	let defaults = &mut cx.ui.scroll_bar_live_defaults;
	for k in 0..12 {
		defaults.arrows[BUTTON_SLOTS[k]] = Some(buttons[k]);
	}
	defaults.thumb = Some(thumb);
	defaults.track = Some(track);
	cx.es.scroll_bar_width = width;
	width
}

/// The large art's (0x0054caf0).
pub fn scroll_bar_defaults_large(cx: &mut UiCx<'_>) -> i32 {
	let (buttons, thumb, track) = (
		cx.ui.scroll_arrow_sprites,
		cx.ui.scroll_thumb_sprite,
		cx.ui.scroll_track_sprite,
	);
	set_defaults(cx, buttons, thumb, track)
}

/// The small art's (0x0054cb90).
pub fn scroll_bar_defaults_small(cx: &mut UiCx<'_>) -> i32 {
	let (buttons, thumb, track) = (
		cx.ui.small_scroll_arrow_sprites,
		cx.ui.small_scroll_thumb_sprite,
		cx.ui.small_scroll_track_sprite,
	);
	set_defaults(cx, buttons, thumb, track)
}

impl ScrollBar {
	/// The bounds, sorted (`reversed` where they are given descending), the
	/// position at the least, and the bar drawn again.
	pub fn set_range(cx: &mut UiCx<'_>, id: WindowId, minimum: i32, maximum: i32) {
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		bar.reversed = i32::from(minimum >= maximum);
		let (minimum, maximum) = if minimum >= maximum {
			(maximum, minimum)
		} else {
			(minimum, maximum)
		};
		bar.minimum = minimum;
		bar.maximum = maximum;
		bar.position = minimum;
		dispatch::redraw(cx, id);
	}

	/// The position, within the bounds (its reverse for bounds given
	/// descending), and the bar drawn again.
	pub fn set_position(cx: &mut UiCx<'_>, id: WindowId, position: i32) {
		cx.ui.window_system.event_window = cx.ui.windows.window(id).parent;
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		let (low, high) = (bar.minimum, bar.maximum);
		let mut position = position;
		if position < low {
			position = low;
		} else if position > high {
			position = high;
		}
		if bar.reversed != 0 {
			position = (high as u32 - position as u32 + low as u32) as i32;
		}
		bar.position = position;
		dispatch::redraw(cx, id);
	}

	/// The thumb a button's square, inset by a pixel where the bar has its
	/// border.
	pub fn reset_thumb(cx: &mut UiCx<'_>, id: WindowId) {
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		bar.thumb.left = 0;
		bar.thumb.top = 0;
		bar.thumb.right = bar.button_size;
		bar.thumb.bottom = bar.button_size;
		if bar.border != -1 {
			bar.thumb.left = 1;
			bar.thumb.top += 1;
			bar.thumb.right -= 1;
			bar.thumb.bottom -= 1;
		}
	}

	pub fn set_button_size(cx: &mut UiCx<'_>, id: WindowId, size: i32) {
		cx.ui.windows.part_mut::<ScrollBar>(id).button_size = size;
		ScrollBar::reset_thumb(cx, id);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::state::InterfaceState;
	use civ3_engine::regions::UiRect;
	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	/// A bar in zero-filled storage, never opened, whose refresh draws
	/// nothing.
	fn with_bar(f: impl FnOnce(&mut UiCx<'_>, WindowId)) {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let id = ui.windows.make::<ScrollBar>(&mut es).id;
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		f(&mut cx, id);
	}

	#[test]
	fn range_and_position() {
		with_bar(|cx, id| {
			// Bounds given descending are sorted and the bar reversed.
			ScrollBar::set_range(cx, id, 10, 2);
			let bar = cx.ui.windows.part::<ScrollBar>(id);
			assert_eq!(
				(bar.reversed, bar.minimum, bar.maximum, bar.position),
				(1, 2, 10, 2)
			);
			// A reversed bar keeps the reverse of the position it is given.
			ScrollBar::set_position(cx, id, 3);
			assert_eq!(cx.ui.windows.part::<ScrollBar>(id).position, 9);
			ScrollBar::set_position(cx, id, 100);
			assert_eq!(cx.ui.windows.part::<ScrollBar>(id).position, 2);
			// Equal bounds count as descending.
			ScrollBar::set_range(cx, id, 4, 4);
			assert_eq!(cx.ui.windows.part::<ScrollBar>(id).reversed, 1);
			ScrollBar::set_range(cx, id, 0, 50);
			ScrollBar::set_position(cx, id, -5);
			let bar = cx.ui.windows.part::<ScrollBar>(id);
			assert_eq!((bar.reversed, bar.position), (0, 0));
			ScrollBar::set_position(cx, id, 60);
			assert_eq!(cx.ui.windows.part::<ScrollBar>(id).position, 50);
		});
	}

	#[test]
	fn thumb_from_the_button_size() {
		with_bar(|cx, id| {
			cx.ui.windows.part_mut::<ScrollBar>(id).border = -1;
			ScrollBar::set_button_size(cx, id, 16);
			assert_eq!(
				cx.ui.windows.part::<ScrollBar>(id).thumb,
				UiRect {
					left: 0,
					top: 0,
					right: 16,
					bottom: 16
				}
			);
			// Inset by the border's pixel.
			cx.ui.windows.part_mut::<ScrollBar>(id).border = 7;
			ScrollBar::set_button_size(cx, id, 16);
			assert_eq!(
				cx.ui.windows.part::<ScrollBar>(id).thumb,
				UiRect {
					left: 1,
					top: 1,
					right: 15,
					bottom: 15
				}
			);
		});
	}
}
