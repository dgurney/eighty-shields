use gpui::{
	App, Bounds, CursorStyle, ElementId, HitboxBehavior, MouseButton, MouseDownEvent,
	MouseMoveEvent, MouseUpEvent, Pixels, ScrollHandle, canvas, fill, point, prelude::*, px, rgb,
	size,
};
use std::cell::Cell;

#[derive(Clone, Copy)]
struct Thumb {
	top: Pixels,
	height: Pixels,
	travel: Pixels,
	max: Pixels,
}

impl Thumb {
	fn new(height: Pixels, offset: Pixels, max: Pixels) -> Option<Self> {
		if max <= px(0.5) || height <= px(18.) {
			return None;
		}
		let len = (height * (height / (height + max))).max(px(18.));
		let travel = height - len;
		Some(Self {
			top: travel * (offset / max).clamp(0., 1.),
			height: len,
			travel,
			max,
		})
	}

	fn position(self, top: Pixels) -> Pixels {
		self.max * (top / self.travel).clamp(0., 1.)
	}
}

pub(super) fn scrollbar(id: &'static str, handle: &ScrollHandle) -> impl IntoElement {
	let read = handle.clone();
	let write = handle.clone();
	track(
		id,
		move |_| (-read.offset().y, read.max_offset().y),
		move |offset, _| write.set_offset(point(write.offset().x, -offset)),
	)
}

// Lists use GPUI offsets, while multiline inputs scroll their own shaped text.
// Read the position after the content has been laid out in the current frame.
pub(crate) fn track(
	id: impl Into<ElementId>,
	position: impl FnOnce(&App) -> (Pixels, Pixels) + 'static,
	set: impl Fn(Pixels, &mut App) + Clone + 'static,
) -> impl IntoElement {
	let id = id.into();
	canvas(
		|bounds, window, _| window.insert_hitbox(bounds, HitboxBehavior::Normal),
		move |bounds, hitbox, window, cx| {
			let (offset, max) = position(cx);
			let Some(thumb) = Thumb::new(bounds.size.height, offset, max) else {
				return;
			};
			let drag = window.use_keyed_state(id, cx, |_, _| Cell::new(None::<Pixels>));
			let active = drag.read(cx).get().is_some();
			let hovered = hitbox.is_hovered(window);
			let color = if active {
				super::accent(cx)
			} else if hovered {
				super::MUTED
			} else {
				super::OUTLINE
			};
			let rect = Bounds::new(
				bounds.origin + point(px(2.), thumb.top),
				size(px(6.), thumb.height),
			);
			window.paint_quad(fill(rect, rgb(color)).corner_radii(px(3.)));
			window.set_cursor_style(CursorStyle::Arrow, &hitbox);
			let grab = drag.clone();
			let jump = set.clone();
			let target = hitbox.clone();
			window.on_mouse_event(move |event: &MouseDownEvent, phase, window, cx| {
				if !phase.capture()
					|| event.button != MouseButton::Left
					|| !target.is_hovered(window)
				{
					return;
				}
				let y = event.position.y - bounds.top();
				let mut at = y - thumb.top;
				if at < px(0.) || at > thumb.height {
					at = thumb.height * 0.5;
					jump(thumb.position(y - at), cx);
				}
				grab.read(cx).set(Some(at));
				cx.stop_propagation();
				window.refresh();
			});
			// Capture the drag even outside the track. Releasing it over a
			// menu item or an input must not activate that control.
			let release = drag.clone();
			window.on_mouse_event(move |event: &MouseUpEvent, phase, window, cx| {
				if phase.capture()
					&& event.button == MouseButton::Left
					&& release.read(cx).take().is_some()
				{
					cx.stop_propagation();
					window.refresh();
				}
			});
			window.on_mouse_event(move |event: &MouseMoveEvent, phase, window, cx| {
				if !phase.capture() {
					return;
				}
				if let Some(at) = drag.read(cx).get() {
					if event.dragging() {
						set(thumb.position(event.position.y - bounds.top() - at), cx);
						cx.stop_propagation();
					} else {
						drag.read(cx).set(None);
					}
					window.refresh();
				} else if hovered != hitbox.is_hovered(window) {
					window.refresh();
				}
			});
		},
	)
	.absolute()
	.top_0()
	.right_0()
	.h_full()
	.w(px(10.))
}

#[test]
fn dragging_at_any_scale_reaches_both_ends() {
	assert!(Thumb::new(px(200.), px(0.), px(0.)).is_none());
	for max in [10., 300., 200000.] {
		let half = px(max * 0.5);
		let thumb = Thumb::new(px(200.), half, px(max)).unwrap();
		assert_eq!(thumb.position(thumb.top), half);
		assert_eq!(thumb.position(px(-20.)), px(0.));
		assert_eq!(thumb.position(px(200.)), px(max));
		assert!(thumb.height >= px(18.));
	}
}
