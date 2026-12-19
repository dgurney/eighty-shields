//! The Civilopedia's original index, illustrated figures and history.
//! Paragraphs flow separately so the player can read at one size even
//! when the original page has a great deal of space reserved for icons.
mod instructions;
mod reference;

use super::dialog;
use super::paint::{Align, Assets, INK, Paint, Picture};
use super::pieces::{centered, inset};
use super::{Action, Layout, Phone};
use crate::civilopedia::{
	Civilopedia as Library, PediaItem as Item, civilopedia_entry::civilopedia_first_letter,
	civilopedia_section::small_icon,
};
use crate::labels::text;
use crate::state::UiCx;
use civ3_engine::regions::WindowId;
use civ3_game::labels as l;
use civ3_io::cp1252;
use civ3_window::Rect;
use std::collections::HashMap;
use std::sync::Arc;

#[derive(Default)]
pub(super) struct Book {
	icons: HashMap<i32, Option<Arc<Picture>>>,
	history: HashMap<i32, i32>,
	requires: Vec<Vec<i32>>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Command {
	View(i32),
	Button(i32),
}

fn action(cmd: Command) -> Action {
	Action::Book(cmd)
}
pub(super) fn article(cx: &UiCx<'_>, kind: i32, index: i32) -> Action {
	let entry = Library::entry_index(cx.ui, cx.ui.civilopedia.id, index, kind);
	if entry < 0 {
		Action::None
	} else {
		action(Command::View(entry))
	}
}

pub(super) fn topic(cx: &UiCx<'_>, key: &[u8]) -> Action {
	let entry = Library::find_key(cx, cx.ui.civilopedia.id, key);
	if entry < 0 {
		Action::None
	} else {
		action(Command::View(entry))
	}
}

pub(super) fn building(cx: &UiCx<'_>, index: i32) -> Action {
	article(
		cx,
		civ3_game::biq::building::civilopedia_kind(cx.gs, index as u32) as i32,
		index,
	)
}

fn button(id: i32) -> Action {
	action(Command::Button(id))
}

pub(super) fn handle(cx: &mut UiCx<'_>, cmd: Command) {
	let id = cx.ui.civilopedia.id;
	if let Command::View(entry) = cmd
		&& cx
			.ui
			.phone
			.as_ref()
			.and_then(|p| p.focus)
			.is_none_or(|f| f.id != id)
	{
		Library::view_entry(cx, id, entry, true);
		return;
	}
	let lib = cx.ui.windows.part::<Library>(id);
	let phone = cx.ui.phone.as_mut().unwrap();
	phone.book.history.insert(lib.current, phone.offset);
	phone.offset = 0;
	match cmd {
		Command::View(entry) => Library::view_entry(cx, id, entry, true),
		Command::Button(id_button) => {
			Library::button(cx, id, id_button);
			if matches!(
				id_button,
				Library::BACKWARD_ID | Library::FORWARD_ID | Library::UP_ID
			) {
				let entry = cx.ui.windows.part::<Library>(id).current;
				let phone = cx.ui.phone.as_mut().unwrap();
				phone.offset = phone.book.history.get(&entry).copied().unwrap_or(0);
			}
		}
	}
}

pub fn draw(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout) {
	let id = cx.ui.civilopedia.id;
	let lib = cx.ui.windows.part::<Library>(id);
	let current = lib.current;
	let entry = (0..lib.count)
		.contains(&current)
		.then(|| lib.entry(current));
	let e = entry.map(|e| e.entry());
	let safe = page.device.safe;
	let main = lib.section(Library::MAIN);
	let heading = e.map_or_else(|| super::label(cx, 0x5d8), |e| text(e.name.view()));
	let kind = e.map_or(Item::INVALID, |e| e.kind);
	let header = Rect::sized(safe.left + 2, safe.top + 1, safe.width() - 4, 48);
	let side = (safe.width() * 19 / 100).clamp(114, 152);
	let area = Rect::sized(
		header.left,
		header.bottom + 1,
		header.width() - side - 5,
		safe.bottom - header.bottom - 4,
	);
	super::setup::ground(page, None);
	let logo = Rect::sized(header.left, header.top, side + 8, 48);
	page.button(
		logo,
		&super::label(cx, l::CIVILOPEDIA),
		action(Command::View(main)),
	);
	let step = lib.step.map(|k| &lib.steps[k]);
	for (i, (arrows, enabled, command)) in [
		(
			&lib.backward_arrows,
			step.is_some_and(|s| s.previous.is_some()),
			Library::BACKWARD_ID,
		),
		(
			&lib.forward_arrows,
			step.is_some_and(|s| s.next.is_some()),
			Library::FORWARD_ID,
		),
	]
	.into_iter()
	.enumerate()
	{
		let area = Rect::sized(logo.right + i as i32 * 46, header.top, 46, 48);
		let pressed = enabled && page.hit(area, button(command));
		page.sprite(
			cx,
			centered(area, 24, 31),
			arrows[if !enabled { 2 } else { pressed as usize }].0,
		);
	}
	let bar = Rect::sized(
		logo.right + 94,
		header.top + 4,
		header.right - logo.right - 144,
		40,
	);
	// Every bar leaves the last 152 pixels transparent for the large portrait.
	let clip = page.clip;
	page.clip = bar;
	page.sprite(
		cx,
		Rect::sized(bar.left, bar.top, bar.width() * 648 / 496, bar.height()),
		lib.bars[kind as usize].0,
	);
	page.clip = clip;
	page.bevel(bar, 0xff79633d, 0xfffff5db);
	page.label(inset(bar, 10, 0), heading, 20, true, INK, Align::Left);
	page.confirm(
		Rect::sized(header.right - 48, header.top, 48, 48),
		false,
		button(Library::CLOSE_ID),
	);
	page.paper(area);
	let Some(e) = e else {
		return;
	};
	let aside = Rect::sized(area.right + 5, area.top, side, area.height());
	let h = (aside.height() - 147).clamp(72, side);
	let art = centered(Rect::sized(aside.left, area.top, side, h), h, h);
	if let Some(pic) = Picture::window(cx, id, Some(Rect::sized(522, 48, 130, 130)), false) {
		page.paint(art, Paint::Snapshot(pic.into()));
		page.bevel(inset(art, -1, -1), 0xff59411f, 0xfffff5db);
	}
	let section = entry.and_then(|e| e.section());
	if current != main {
		let mut top = art.bottom + 5;
		if e.more_count > 0 {
			let caption = match (
				matches!(kind, Item::CONCEPT_KIND | Item::CIVILIZATION),
				e.shown_more != 0,
			) {
				(true, true) => 0x5e8,
				(true, false) => l::MORE,
				(false, true) => 0x5e4,
				(false, false) => l::DESCRIPTION,
			};
			page.button(
				Rect::sized(aside.left, top, side, 46),
				&super::label(cx, caption),
				button(Library::MORE_ID),
			);
			top += 47;
		} else if section.is_some() {
			page.button(
				Rect::sized(aside.left, top, side, 46),
				"A – Z",
				Action::Letters(true),
			);
			top += 47;
		}
		page.paper(Rect::sized(aside.left, top, side, aside.bottom - top));
		let middle = aside.left + side / 2;
		let h = (aside.bottom - top - 5) / 2;
		let mid = top + 3 + h;
		for (rect, arrows, cmd) in [
			(
				Rect::sized(aside.left, top + 3, side, h),
				&lib.up_arrows,
				Library::UP_ID,
			),
			(
				Rect::sized(aside.left, mid, side / 2, h),
				&lib.back_arrows,
				Library::BACK_ID,
			),
			(
				Rect::sized(middle, mid, side / 2, h),
				&lib.next_arrows,
				Library::NEXT_ID,
			),
		] {
			let pressed = page.hit(rect, button(cmd));
			let (w, h) = if cmd == Library::UP_ID {
				(38, 25)
			} else {
				(25, 36)
			};
			page.sprite(
				cx,
				centered(rect, w, h),
				arrows[if pressed { 2 } else { 0 }].0,
			);
		}
	} else {
		page.button(
			Rect::sized(aside.left, art.bottom + 6, side, 48),
			&super::label(cx, l::CIVILOPEDIA_INDEX),
			action(Command::View(lib.section(Library::EVERYTHING))),
		);
	}
	let body = inset(area, 7, 6);
	if let Some(s) = section {
		directory(cx, lib, phone, page, body, s.list.id);
	} else {
		draw_article(cx, lib, phone, page, body, e);
	}
}

fn icon(cx: &UiCx<'_>, item: &Item) -> Option<Picture> {
	use crate::civilopedia::{civilopedia_techs::tech_icon, civilopedia_units::unit_icon};
	use civ3_game::state::scenario;
	let mut path = item.small_picture.view();
	let building;
	match item.kind {
		Item::SECTION | Item::RESOURCE_SECTION | Item::MAIN_SECTION => {
			path = small_icon(item.record)
		}
		Item::TECH => {
			if let Some(sprite) = tech_icon(cx, item.record) {
				return Picture::sprite(cx.es, sprite);
			}
		}
		Item::UNIT if path.is_empty() => {
			return Picture::sprite(cx.es, unit_icon(cx, item.place)?);
		}
		Item::IMPROVEMENT | Item::GREAT_WONDER | Item::SMALL_WONDER => {
			building = crate::interface_art::BuildingIcon::file_name(
				cx,
				item.record,
				cx.ui.screen_player(),
				false,
			);
			path = &building;
		}
		Item::BONUS_RESOURCE | Item::LUXURY_RESOURCE | Item::STRATEGIC_RESOURCE
			if path.is_empty() =>
		{
			let index = scenario::resource(cx.gs, item.record).icon;
			return Picture::from_sprite(
				cx.es,
				cx.gs
					.scenario
					.map
					.renderer
					.resource_sprites
					.as_ref()?
					.get(index as usize)?,
			);
		}
		Item::GOVERNMENT if path.is_empty() => {
			return Picture::sprite(
				cx.es,
				tech_icon(cx, scenario::government(cx.gs, item.record).required_tech)?,
			);
		}
		_ => {}
	}
	if path.is_empty() {
		path = crate::source_literals::STR_CONCEPTS_SMALL.get();
	}
	let path = text(path);
	Picture::pcx(&format!("Conquests/{path}"))
		.or_else(|_| Picture::pcx(&format!("civ3PTW/{path}")))
		.or_else(|_| Picture::pcx(&path))
		.ok()
}

impl Book {
	fn picture(&mut self, cx: &UiCx<'_>, page: &mut Layout, pos: Rect, item: &Item) {
		let picture = self
			.icons
			.entry(item.place)
			.or_insert_with(|| icon(cx, item).map(Arc::new));
		if let Some(pic) = picture {
			page.fill(pos, 0xfffff5db);
			page.paint(inset(pos, 2, 2), Paint::Snapshot(pic.clone()));
			page.bevel(pos, 0xff694426, 0xfff6dfbe);
		}
	}
	fn link(
		&mut self,
		cx: &UiCx<'_>,
		page: &mut Layout,
		row: Rect,
		entry: &Item,
		label: &str,
		color: u32,
	) {
		if row.intersect(page.clip).height() < row.height().min(44) {
			return;
		}
		if page.hit(row, action(Command::View(entry.place))) {
			page.fill(inset(row, 1, 1), 0x66cc8921);
		}
		let pos = Rect::sized(row.left + 4, (row.top + row.bottom) / 2 - 20, 40, 40);
		self.picture(cx, page, pos, entry);
		page.label(
			Rect::sized(
				row.left + 49,
				row.top + 4,
				row.width() - 55,
				row.height() - 8,
			),
			label,
			16,
			true,
			color,
			Align::Left,
		);
		page.divider(Rect::sized(
			row.left + 4,
			row.bottom - 2,
			row.width() - 9,
			2,
		));
	}
}

fn directory(
	cx: &UiCx<'_>,
	lib: &Library,
	phone: &mut Phone,
	page: &mut Layout,
	area: Rect,
	list: WindowId,
) {
	let rows = dialog::items(cx, list);
	let cols = if area.width() >= 434 { 2 } else { 1 };
	let count = (rows.len() as i32 + cols - 1) / cols;
	let (r, y, h) = page.rows(area, phone.offset, count, 48);
	let clip = page.clip;
	page.clip = r;
	let w = r.width() / cols;
	for (i, (label, place)) in rows.iter().enumerate() {
		let i = i as i32;
		let row = Rect::sized(r.left + i % cols * w, r.top + i / cols * h - y, w, h);
		if row.intersect(r).empty() || !(0..lib.count).contains(place) {
			continue;
		}
		phone
			.book
			.link(cx, page, row, lib.entry(*place).entry(), label, INK);
	}
	page.clip = clip;
	if phone.letters {
		page.alphabet(rows.iter().enumerate().map(|(i, (_, place))| {
			let letter = civilopedia_first_letter(lib.entry(*place).entry().name.view()) as u8;
			(letter, i as i32 / cols * h)
		}));
	}
}

fn draw_article(
	cx: &UiCx<'_>,
	lib: &Library,
	phone: &mut Phone,
	page: &mut Layout,
	area: Rect,
	item: &Item,
) {
	let lines = if item.shown_more != 0 {
		&item.more_lines
	} else {
		&item.lines
	};
	let lines = lines.as_deref().unwrap_or_default();
	let refsheet = reference::Sheet::new(cx, lib, &mut phone.book, item);
	let flow = |assets: &mut Assets, w: i32| {
		let runs = super::prose::Paragraphs::layout(
			assets,
			instructions::paragraphs(item.key.view(), item.shown_more != 0, lines),
			w - 22,
			|key| {
				let entry = key
					.parse::<i32>()
					.ok()
					.filter(|k| (0..lib.count).contains(k))
					.or_else(|| lib.place_of_key(&cp1252::from_utf8(key.as_bytes())));
				entry.map_or(Action::None, |k| action(Command::View(k)))
			},
		);
		let body = runs.height;
		let h = refsheet.height(w);
		(runs, body, h)
	};
	let mut content = flow(&mut phone.assets, area.width());
	let scroll = content.1 + content.2 + 10 > area.height();
	if scroll {
		content = flow(&mut phone.assets, area.width() - 46);
	}
	let (runs, body, h) = content;
	let (r, y) = page.list(area, phone.offset, body + h + 10);
	let clip = page.clip;
	page.clip = r;
	let top = r.top - y + 4;
	runs.draw(
		page,
		Rect::sized(r.left + 11, top, r.width() - 22, body),
		false,
	);
	let target = Rect::sized(r.left, top + body + 6, r.width(), h);
	refsheet.draw(cx, lib, &mut phone.book, page, target);
	page.clip = clip;
}
