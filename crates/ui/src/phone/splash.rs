//! Use the live, fading picture from the splash and put its question
//! alongside it, outside the picture and within reach of the thumb.
use super::dialog::{self, Choice};
use super::paint::{Art, INK, Paint, UMBER};
use super::pieces::{centered, inset};
use super::prose::Paragraphs;
use super::{Action, Focus, Layout, Lens, Phone};
use crate::classes::ClassId;
use crate::engine::window::ProgressBar;
use crate::era_splash::EraSplash;
use crate::labels::text;
use crate::state::UiCx;
use crate::wonder_splash::WonderSplash;
use civ3_game::state::scenario;
use civ3_window::{Rect, phone::View};

#[derive(Clone, Copy, PartialEq, Eq)]
pub(super) enum GameStart {
	World,
	Players,
}

// Creating a game opens two progress windows in succession. Give each
// stage half the meter so finishing the map doesn't announce 100% and
// then empty the bar as the players are initialized.
pub(crate) fn creating_game<R>(cx: &mut UiCx<'_>, run: impl FnOnce(&mut UiCx<'_>) -> R) -> R {
	if let Some(phone) = &mut cx.ui.phone {
		phone.game_start = Some(GameStart::World);
	}
	let result = run(cx);
	if let Some(phone) = &mut cx.ui.phone {
		phone.game_start = None;
	}
	result
}

// At the dawn of a game the map is still black. Frame the
// introduction with this leader and the vista for their starting era.
pub(super) fn dawn(cx: &UiCx<'_>, page: &mut Layout) -> Rect {
	let who = cx.ui.screen_player();
	let p = &cx.gs.players[who as usize];
	let art = match p.era {
		1 => Art("Art/EraSplash/MEDIVAL.PCX", ""),
		2 => Art("Art/EraSplash/INDUST.PCX", ""),
		3 => Art("Art/EraSplash/modern.pcx", ""),
		_ => Art("Art/EraSplash/ancient.pcx", ""),
	};
	let bounds = page.device.bounds();
	let h = (640 * bounds.height() / bounds.width()).min(480);
	page.image(bounds, art, 0, 480 - h, 640, h);
	let safe = page.device.safe;
	let width = (safe.width() * 26 / 100).max(safe.width() - 600);
	let left = Rect::sized(safe.left, safe.top, width, safe.height());
	let side = (left.height() / 3).min(left.width() - 28).min(134);
	if let Some(&head) = cx
		.ui
		.leader_pictures
		.get((3 * (p.era + 4 * p.race)) as usize)
	{
		let picture = Rect::sized(
			(left.left + left.right - side) / 2,
			left.top + left.height() / 12,
			side,
			side,
		);
		page.image(inset(picture, -7, -7), super::map::ORDER, 224, 224, 32, 32);
		page.sprite(cx, picture, head);
	}
	let w = left.width().min(224);
	let ribbon = Rect::sized((left.left + left.right - w) / 2, left.bottom - 69, w, 57);
	page.scroll(ribbon);
	page.center(inset(ribbon, 17, 5), super::trade::nation(cx, who), 19, INK);
	Rect {
		left: left.right,
		..safe
	}
}

pub fn draw(cx: &UiCx<'_>, focus: Focus, phone: &mut Phone, page: &mut Layout) -> bool {
	let id = focus.id;
	if focus.class == ClassId::ProgressBar {
		let p = cx.ui.windows.part::<ProgressBar>(id);
		dialog::backdrop(cx, phone, page);
		let safe = page.device.safe;
		let frame = centered(safe, safe.width().min(414), 78);
		page.clear_hits();
		page.paper(frame);
		let bar = inset(frame, 12, 13);
		let total = p.steps.max(1);
		let done = p.steps_done.clamp(0, total);
		let (done, total) = match phone.game_start {
			Some(GameStart::World) => (done, 2 * total),
			Some(GameStart::Players) => (total + done, 2 * total),
			None => (done, total),
		};
		page.fill(bar, 0xfffcf4da);
		let fill = Rect::sized(bar.left, bar.top, bar.width() * done / total, bar.height());
		page.fill(fill, 0xffccaf6a);
		page.bevel(bar, 0xff866335, 0xfffff8ec);
		let label = if p.label.is_empty() {
			format!("{}%", done * 100 / total)
		} else {
			text(p.label.view())
		};
		page.center(inset(bar, 8, 2), label, 18, INK);
		return true;
	}
	let mut actions = Vec::new();
	let (mut x, mut y) = (0, 0);
	crate::engine::form::Window::to_screen(cx, id, &mut x, &mut y);
	let (name, description, source, link) = match focus.class {
		ClassId::EraSplash => {
			let f = cx.ui.windows.part::<EraSplash>(id);
			for (label, index) in dialog::items(cx, f.choices.id) {
				actions.push((dialog::clean(&label), Action::Era(index)));
			}
			let current = cx.gs.players[cx.ui.screen_player() as usize].era;
			let era = cx
				.gs
				.scenario
				.eras
				.as_deref()
				.and_then(|v| v.get(current as usize));
			let label = era.map_or_else(|| "New era".into(), |e| text(e.name.view()));
			(
				label,
				text(f.text.view()),
				Rect::sized(x + 15, y + 15, 640, 480),
				Action::None,
			)
		}
		ClassId::WonderSplash => {
			let f = cx.ui.windows.part::<WonderSplash>(id);
			let name = text(scenario::building(cx.gs, f.building).name.view());
			let link = super::book::building(cx, f.building);
			if link != Action::None {
				actions.push((super::label(cx, civ3_game::labels::CIVILOPEDIA), link));
			}
			if dialog::open(cx, f.eye_button.id) {
				actions.push((
					super::label(cx, civ3_game::labels::CITY_VIEW),
					Action::Dialog(Choice::Control(f.eye_button.id)),
				));
			}
			actions.push((
				super::label(cx, civ3_game::labels::CONTINUE_LABEL),
				Action::Dialog(Choice::Control(f.close_button.id)),
			));
			let r = f.movie;
			(
				name,
				text(f.text.view()),
				Rect::sized(x + r.left, y + r.top, r.right - r.left, r.bottom - r.top),
				link,
			)
		}
		_ => return false,
	};
	dialog::backdrop(cx, phone, page);
	page.fill(page.device.bounds(), 0x800e0904);
	let safe = page.device.safe;
	let choice_w = (safe.width() * 42 / 100).max(204);
	let size = Rect::sized(0, 0, safe.width() - choice_w - 20, safe.height() - 28);
	let image = Lens::default().view(source, size).target;
	let width = image.width() + choice_w + 12;
	let mut prose = Paragraphs::layout(
		&mut phone.assets,
		[dialog::clean(&description)],
		choice_w - 24,
		|_| link,
	);
	let pair = actions.len() == 3 && 68 + 147 + prose.height > safe.height() - 6;
	let footer = (actions.len() as i32 - i32::from(pair)) * 49;
	let h = (image.height() + 16).max(68 + footer + prose.height);
	let area = centered(safe, width, h.min(safe.height() - 6));
	let art = Rect::sized(area.left, area.top, image.width() + 12, area.height());
	let frame = Rect::sized(art.right, area.top, choice_w, area.height());
	page.paper(area);
	let picture = centered(art, image.width(), image.height());
	page.paint(picture, Paint::Cutout);
	page.views.push(View {
		source,
		target: picture,
	});
	page.bevel(picture, 0xff71522b, 0xfffffaff);
	if link != Action::None {
		page.hit(picture, link);
	}
	let r = inset(frame, 8, 8);
	page.center(Rect::sized(r.left, r.top, r.width(), 37), name, 19, UMBER);
	page.divider(Rect::sized(r.left, r.top + 37, r.width(), 2));
	let content = Rect::sized(r.left, r.top + 41, r.width(), r.height() - 41 - footer);
	if prose.height > content.height() {
		prose = Paragraphs::layout(
			&mut phone.assets,
			[dialog::clean(&description)],
			content.width() - 54,
			|_| link,
		);
	}
	let (body, offset) = page.list(content, phone.offset, prose.height);
	page.clip = body;
	let y = body.top + (body.height() - prose.height).max(0) / 2 - offset;
	prose.draw(
		page,
		Rect::sized(body.left, y, body.width(), prose.height),
		true,
	);
	page.clip = page.device.bounds();
	for (i, (label, action)) in actions.into_iter().enumerate() {
		let (x, y, w) = if pair && i < 2 {
			(
				r.left + i as i32 * r.width() / 2,
				content.bottom,
				r.width() / 2,
			)
		} else {
			(
				r.left,
				content.bottom + 49 * (i as i32 - i32::from(pair)),
				r.width(),
			)
		};
		page.button(Rect::sized(x, y, w, 49), &label, action);
	}
	true
}
