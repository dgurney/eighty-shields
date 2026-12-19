//! Keep the palace artwork and its actual upgrade masks. Cycling visits
//! even a part whose remaining visible pixels are too small for a finger.
use super::paint::{Art, GOLD, INK, Paint, Picture, UMBER};
use super::pieces::{centered, inset};
use super::{Action, Layout, Lens, Phone};
use crate::controls::BaseButton;
use crate::dispatch;
use crate::labels::text;
use crate::palace_view::PalaceView;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_window::{Rect, input::key};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	Style(i32),
	Select(i32),
	Preview(i32, i32),
	Build,
}

pub(super) fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let Some(f) = cx.ui.phone.as_ref().and_then(|p| p.focus) else {
		return;
	};
	let id = f.id;
	match cmd {
		Command::Style(k) => PalaceView::command(cx, id, k),
		Command::Select(k) => {
			cx.ui.windows.part_mut::<PalaceView>(id).hover = k;
			dispatch::redraw(cx, id);
		}
		Command::Preview(x, y) => {
			if !PalaceView::choices(cx, id).is_empty() {
				PalaceView::hover_at(cx, id, x, y);
			}
		}
		Command::Build => PalaceView::confirm(cx, id),
	}
}

pub(super) fn draw(cx: &UiCx<'_>, id: WindowId, phone: &Phone, page: &mut Layout) {
	scene(cx, id, Some(&phone.lens), page);
}

pub(super) fn instructions(cx: &UiCx<'_>, page: &mut Layout) -> Rect {
	// Keep both the styles and the build controls visible beside the lesson.
	let area = scene(cx, cx.ui.palace_view.id, None, page);
	page.fill(page.device.bounds(), 0x660e0904);
	area
}

fn scene(cx: &UiCx<'_>, id: WindowId, lens: Option<&Lens>, page: &mut Layout) -> Rect {
	let f = cx.ui.windows.part::<PalaceView>(id);
	let choices = PalaceView::choices(cx, id);
	let safe = page.device.safe;
	let bounds = page.device.bounds();
	// The gardens and path use the bottom of the picture. Keep the
	// whole scene tappable and put the tools in the landscape margins.
	let side = (safe.width() - safe.height() * 4 / 3) / 2;
	let styles = side.clamp(62, 94);
	let controls = side.clamp(100, 118);
	let scene = if choices.is_empty() {
		safe
	} else {
		Rect {
			left: safe.left + styles,
			right: safe.right - controls,
			..safe
		}
	};
	let source = civ3_window::phone::GAME.rect();
	let target = Lens::default().view(source, scene).target;
	page.image(bounds, Art("Art/PalaceView/bkgr.pcx", ""), 0, 0, 1024, 768);
	page.fill(bounds, 0xad1c150b);
	if let Some(lens) = lens {
		page.sheet(lens, source, target);
	} else if let Some(pic) = Picture::window(cx, id, Some(source), false) {
		// The instructions open inside the first redraw, before the
		// palace replaces the preceding invitation on the live screen.
		page.paint(target, Paint::Snapshot(pic.into()));
	}
	page.bevel(target, 0xffdbcb9e, 0xff6d4b28);
	let buttons = Art("Art/city screen/cityMgmtButtons.pcx", "");
	let close = Rect::sized(safe.right - 49, safe.top, 49, 49);
	let down = page.hit(close, Action::Key(key::ESCAPE));
	page.image(
		inset(close, 4, 3),
		buttons,
		154,
		if down { 97 } else { 1 },
		42,
		46,
	);
	if choices.is_empty() {
		return target;
	}
	let rail = Rect {
		right: target.left,
		..safe
	};
	let rack = centered(rail, styles - 6, (safe.height() - 8).min(360));
	page.paper(rack);
	let step = (rack.height() - 8) / 5;
	for k in 0..5 {
		let tile = Rect::sized(
			rack.left + 4,
			rack.top + 4 + k * step,
			rack.width() - 8,
			step,
		);
		let down = page.hit(tile, Action::Palace(Command::Style(k)));
		let active = f.style == k;
		if active {
			page.fill(tile, UMBER);
			page.bevel(inset(tile, 1, 1), GOLD, GOLD);
		}
		let sprite =
			f.style_pictures[(k * 3 + if active { 2 } else { i32::from(down) }) as usize].0;
		let h = (step - 9).min((tile.width() - 6) * 5 / 6);
		page.sprite(cx, centered(tile, h * 6 / 5, h), sprite);
	}
	let right = Rect {
		left: target.right,
		top: safe.top + 49,
		..safe
	};
	let card = centered(right, controls - 6, right.height().min(218));
	page.paper(card);
	let r = inset(card, 3, 5);
	let style = f.style_buttons[f.style as usize].id;
	if let Some(tip) = cx.ui.windows.part::<BaseButton>(style).tooltip.as_deref() {
		let title = text(tip);
		page.center(
			Rect::sized(r.left + 2, r.top, r.width() - 4, 52),
			title.trim_end_matches(" Architecture"),
			15,
			INK,
		);
	}
	page.divider(Rect::sized(r.left, r.top + 52, r.width(), 2));
	let count = choices.len();
	let current = choices.iter().position(|k| *k == f.hover).unwrap_or(0);
	let label = if count == 1 {
		"1 site".into()
	} else {
		format!("Site {} / {}", current + 1, count)
	};
	page.center(
		Rect::sized(r.left, r.top + 54, r.width(), 40),
		label,
		15,
		UMBER,
	);
	if count > 1 {
		for (i, index) in [
			(0, (current + count - 1) % count),
			(1, (current + 1) % count),
		] {
			let arrow = Rect::sized(
				r.left + i * r.width() / 2,
				r.top + 94,
				r.width() / 2,
				r.height() - 148,
			);
			let down = page.hit(arrow, Action::Palace(Command::Select(choices[index])));
			page.city_arrow(arrow, i != 0, down);
		}
	}
	page.button(
		Rect::sized(r.left, r.bottom - 53, r.width(), 53),
		"Build",
		Action::Palace(Command::Build),
	);
	target
}
