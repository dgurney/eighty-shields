use super::*;
use crate::input::{EDITS, Edit, EditMenu};

impl Editor {
	pub(super) fn text_menu(&self, menu: EditMenu, cx: &mut Context<Self>) -> Div {
		let mut items = col()
			.occlude()
			.w(px(208.))
			.p(px(5.))
			.rounded(px(6.))
			.bg(rgb(BG))
			.shadow_lg()
			.border_1()
			.border_color(rgb(LINE));
		for (i, (edit, label, key)) in EDITS.into_iter().enumerate() {
			if matches!(edit, Edit::Cut | Edit::SelectAll) {
				items = items.child(rule().my(px(3.)));
			}
			let enabled = self.inputs.edit_enabled(edit);
			let highlighted = enabled && menu.selected == Some(i);
			items = items.child(
				row()
					.h(px(29.))
					.px(px(9.))
					.rounded(px(4.))
					.when(!enabled, |b| b.text_color(rgb(DISABLED)))
					.when(highlighted, |b| b.bg(rgb(accent(cx))).text_color(rgb(BAR)))
					.on_mouse_move(cx.listener(move |v, _, _, cx| {
						if let Some(m) = &mut v.inputs.menu
							&& m.selected != enabled.then_some(i)
						{
							m.selected = enabled.then_some(i);
							cx.notify();
						}
					}))
					.on_mouse_up(
						MouseButton::Left,
						cx.listener(move |v, _, w, cx| v.edit_text(edit, w, cx)),
					)
					.child(label)
					.child(div().flex_1())
					.child(
						muted(shortcut_label(key))
							.when(!enabled, |b| b.text_color(rgb(DISABLED)))
							.when(highlighted, |b| b.text_color(rgb(BAR))),
					),
			);
		}
		div()
			.absolute()
			.inset_0()
			.child(
				div()
					.absolute()
					.inset_0()
					.occlude()
					.on_any_mouse_down(cx.listener(|v, _, _, cx| {
						v.inputs.menu = None;
						cx.notify();
					})),
			)
			.child(
				gpui::anchored()
					.position(menu.at)
					.snap_to_window_with_margin(px(5.))
					.child(items),
			)
	}
}
