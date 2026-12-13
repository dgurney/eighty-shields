//! The button's reset (0x0060a030), which its destructors and its
//! re-making run: its hover timer reset, the control's reset, and its
//! pictures and colours back to the buttons' defaults (`button_art`).

use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::WindowId;

use crate::controls::{BaseButton, FlatButton};
use crate::state::UiCx;

impl FlatButton {
	pub fn reset_button(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<FlatButton>(id).tooltip_delay_ms = 1000;
		cx.engine(|calls, ui| {
			let graphics = calls.es().jgl;
			ui.windows
				.part_mut::<BaseButton>(id)
				.hover_timer
				.reset(graphics, calls);
		});
		let control = cx.ui.windows.part_mut::<BaseButton>(id);
		control.latched = 0;
		control.reserved = 0;
		cx.ui.windows.part_mut::<FlatButton>(id).draw_state_override = -1;
		BaseButton::close(cx, id);
		let defaults = &cx.es.button_art;
		let button = cx.ui.windows.part_mut::<FlatButton>(id);
		button.text_colors = [-1; 3];
		button.state_fills = defaults.state_fills;
		button.piece_sprites = defaults.piece_sprites;
		button.images = [None; 3];
	}
}
