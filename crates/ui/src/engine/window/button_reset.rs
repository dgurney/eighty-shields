//! The button's reset (0x0060a030), which its destructors and its
//! re-making run: its hover timer reset, the control's reset, and its
//! pictures and colours back to the buttons' defaults (`button_art`).

use civ3_engine::pcx::SurfaceOwner;
use civ3_engine::regions::WindowId;

use crate::controls::{Button, Control};
use crate::state::UiCx;

impl Button {
	pub fn reset_button(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<Button>(id).unknown_630 = 1000;
		cx.engine(|calls, ui| {
			let graphics = calls.es().jgl;
			ui.windows
				.part_mut::<Control>(id)
				.hover_timer
				.reset(graphics, calls);
		});
		let control = cx.ui.windows.part_mut::<Control>(id);
		control.unknown_578 = 0;
		control.unknown_574 = 0;
		cx.ui.windows.part_mut::<Button>(id).unknown_634 = -1;
		Control::reset(cx, id);
		let defaults = &cx.es.button_art;
		let button = cx.ui.windows.part_mut::<Button>(id);
		for i in 0..3 {
			button.unknown_63c[i] = -1;
			button.state_fills[i] = defaults.state_fills[i];
			for kind in 0..9 {
				button.piece_sprites[kind][i] = defaults.piece_sprites[kind][i];
			}
			button.images[i] = None;
		}
	}
}
