//! List and dialog layouts are built from the open form and its controls.
//! Row indices refer to the unfiltered list, including any separators.
use civ3_engine::regions::WindowId;
use civ3_window::{Rect, input::key};

use super::paint::{Align, Art, INK, Paint, Picture, UMBER};
use super::pieces::inset;
use super::{Action, Focus, Layout, Panel, Phone, guide, keyboard, title};
use crate::check_box::CheckBoxState;
use crate::classes::ClassId;
use crate::context_menu::{MenuItem, PullDown};
use crate::controls::{BaseButton, check_box_form, choice_lists_draw};
use crate::engine::form::Window;
use crate::file_browser::FileWindow;
use crate::file_window::AlphaSave;
use crate::labels::{plain, rows, text};
use crate::list_box::{ListBox, ListBoxBase};
use crate::picker::{ComboBox, ComboBoxRef};
use crate::popup::{BasePopup, Dialogs, GamePopup};
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::windows::Part;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub(super) enum Picker {
	Inline(usize),
	Control(ComboBoxRef),
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub(super) enum Choice {
	Control(WindowId),
	Link(WindowId, u32),
	Menu(WindowId, i32),
	List(WindowId, i32),
	AcceptList(WindowId),
	Grid(WindowId, i32, i32),
	Radio(WindowId, i32, bool),
	Check(WindowId, i32),
	File(WindowId, i32, bool),
	AcceptFile(WindowId),
	Choose(Option<Picker>),
	Pick(Picker, i32),
}

pub fn handle(cx: &mut UiCx<'_>, choice: Choice) {
	match choice {
		Choice::Control(id) => BaseButton::click(cx, id),
		Choice::Link(id, index) => {
			Window::follow_link(cx, id, index);
		}
		Choice::Choose(index) => {
			if let Some(Picker::Control(picker)) = index {
				super::multiplayer::prepare(cx, picker);
			}
			let start = index.map(|p| {
				let (options, selected) = match p {
					Picker::Inline(k) => alternatives(cx, k),
					Picker::Control(picker) => picker_rows(cx, picker),
				};
				let pos = options
					.iter()
					.position(|o| o.1 == selected)
					.unwrap_or_default();
				let height = cx
					.ui
					.phone
					.as_ref()
					.unwrap()
					.layout
					.as_ref()
					.unwrap()
					.device
					.safe
					.height()
					- 66;
				super::pieces::reveal_row(height, 46, options.len() as i32, pos as i32)
			});
			let phone = cx.ui.phone.as_mut().unwrap();
			let offset = phone.offset;
			phone.offset = start.unwrap_or_else(|| phone.chooser.map_or(0, |(_, n)| n));
			phone.chooser = index.map(|p| (p, offset));
		}
		Choice::Pick(index, k) => {
			let phone = cx.ui.phone.as_mut().unwrap();
			phone.offset = phone.chooser.take().map_or(0, |(_, n)| n);
			match index {
				Picker::Control(picker) => {
					if phone
						.focus
						.is_some_and(|f| f.class == ClassId::HistographView)
					{
						phone.offset = 0;
					}
					ComboBox::set_selected_id(cx, picker, k);
					crate::controls::picker_classes::choice_changed(cx, picker);
				}
				Picker::Inline(index) => {
					if let Some(picker) = cx.es.text_param_lists[index].picker {
						ComboBox::set_selected_id(cx, picker, k);
					} else {
						cx.es.text_param_choices[index].id = k;
					}
				}
			}
		}
		Choice::Menu(id, k) => {
			cx.ui.phone.as_mut().unwrap().offset = 0;
			PullDown::choose_item(cx, id, k);
		}
		Choice::Grid(id, x, y) => {
			crate::controls::choice_grid_input::choice_grid_select_at(cx, id, x, y);
		}
		Choice::List(id, k) => ListBox::set_selected_pos(cx, id, k, 1),
		Choice::AcceptList(id) => {
			crate::dispatch::on_left_double_click(cx, id, 0, 0);
		}
		Choice::Check(id, k) => {
			cx.ui.window_system.event_window = cx.ui.windows.window(id).parent;
			check_box_form::check_box_toggle(cx, id, k);
		}
		Choice::Radio(id, k, accept) => {
			cx.ui.window_system.event_window = cx.ui.windows.window(id).parent;
			let old = cx.ui.windows.part::<ListBoxBase>(id).selected;
			choice_lists_draw::radio_list_press(cx, id, k);
			if accept && old != k {
				crate::controls::radio_list::radio_list_chosen(cx, id);
			}
		}
		Choice::AcceptFile(id) => AlphaSave::ok(cx, id),
		Choice::File(id, k, folder) => {
			let b = &cx.ui.windows.part::<AlphaSave>(id).browser;
			let (list, field) = (b.list.id, b.field.id);
			// A folder tap navigates immediately. Preserve the save name
			// across the browser's replacement of the field with "..".
			let mut filename = (folder && b.state == FileWindow::SAVING)
				.then(|| cx.ui.windows.part::<EditBox>(field).text_bytes().to_vec());
			ListBox::set_selected_pos(cx, list, k, 1);
			AlphaSave::chosen(cx, id);
			if folder {
				let entry = cx.ui.windows.part::<EditBox>(field).text_bytes().to_vec();
				cx.ui.phone.as_mut().unwrap().offset = 0;
				FileWindow::list_folder(cx, id, Some(&entry));
				EditBox::set_text(cx, field, filename.as_mut());
			}
		}
	}
}

pub fn nested(ui: &crate::state::InterfaceState, focus: Focus) -> bool {
	let c = &ui.windows[focus.id].class;
	PullDown::of(c).is_some()
		|| AlphaSave::of(c).is_some()
		|| BasePopup::of(c).is_some()
		|| matches!(
			focus.class,
			ClassId::ConnectionWindow
				| ClassId::GameSpyWindow
				| ClassId::LinkLossWindow
				| ClassId::RemasterSettingsDialog
		)
		|| focus.id == ui.governor.id
}

pub fn draw(cx: &UiCx<'_>, f: Focus, phone: &mut Phone, page: &mut Layout) {
	let object = &cx.ui.windows[f.id];
	if let Some(menu) = PullDown::of(&object.class) {
		backdrop(cx, phone, page);
		pulldown(cx, f.id, menu, page, phone.offset);
	} else if let Some(files) = AlphaSave::of(&object.class) {
		backdrop(cx, phone, page);
		browser(cx, f.id, files, page, phone.offset);
	} else {
		let popup = cx.ui.windows.part::<BasePopup>(f.id);
		let choices = cx.ui.windows.part::<Dialogs>(popup.choices_id());
		prompt(cx, f, popup, choices, phone, page);
	}
}

pub(super) fn backdrop(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout) {
	if let Some(background) = &phone.backdrop {
		super::map::border(page, background.area);
		page.paint(background.area, Paint::Snapshot(background.image.clone()));
		return;
	}
	if cx.gs.no_game_running != 0 {
		if super::visible(cx.ui).any(|id| {
			matches!(
				cx.ui.windows[id].class.id(),
				ClassId::PlayerSetup | ClassId::WorldSetup
			)
		}) {
			super::setup::ground(page, None);
		} else {
			title::draw(cx, page);
		}
		page.clear_hits();
	} else {
		// The composited screen already contains this popup. Take the
		// underlying terrain once, including the player's pan and zoom.
		let view = phone.map.view(page.device.bounds());
		if let Some(image) = Picture::window(cx, cx.ui.console.id, Some(view.source), false) {
			let image = std::sync::Arc::new(image);
			super::map::border(page, view.target);
			page.paint(view.target, Paint::Snapshot(image.clone()));
			phone.backdrop = Some(super::Backdrop {
				area: view.target,
				image,
			});
		}
	}
}

pub fn items(cx: &UiCx<'_>, list: WindowId) -> Vec<(String, i32)> {
	let rows = &cx.ui.windows.part::<ListBoxBase>(list).rows.list;
	let mut node = rows.first;
	(0..rows.count)
		.map_while(|_| {
			let row = cx.es.name_nodes.get(node?)?;
			node = row.next;
			let label = row
				.item
				.and_then(|id| cx.es.name_items.get(id))
				.and_then(|i| i.name.as_deref())
				.map(text)
				.unwrap_or_default();
			Some((label, row.id))
		})
		.collect()
}

fn alternatives(cx: &UiCx<'_>, index: usize) -> (Vec<(String, i32)>, i32) {
	if let Some(picker) = cx.es.text_param_lists[index].picker {
		let list = crate::controls::picker::rows_window(cx, picker);
		return (
			items(cx, list),
			cx.ui.windows.pickers[picker].picker.selected_id,
		);
	}
	let choice = cx.es.text_param_choices[index];
	let options = choice
		.menu
		.and_then(|id| cx.ui.windows.get(id.cast()))
		.and_then(|w| PullDown::of(&w.class))
		.map(|menu| {
			menu.items
				.iter()
				.take(menu.count as usize)
				.filter(|i| i.flags & (MenuItem::USED | MenuItem::SEPARATOR) == MenuItem::USED)
				.filter_map(|i| Some((text(i.text.as_deref()?), i.id)))
				.collect()
		})
		.unwrap_or_default();
	(options, choice.id)
}

fn picker_rows(cx: &UiCx<'_>, picker: ComboBoxRef) -> (Vec<(String, i32)>, i32) {
	let list = crate::controls::picker::rows_window(cx, picker);
	(
		items(cx, list),
		cx.ui.windows.pickers[picker].picker.selected_id,
	)
}

impl Layout {
	pub fn picker(&mut self, cx: &UiCx<'_>, area: Rect, picker: ComboBoxRef) {
		let (options, current) = picker_rows(cx, picker);
		let name = options
			.iter()
			.find(|p| p.1 == current)
			.map(|p| clean(&p.0))
			.unwrap_or_default();
		let enabled = cx.ui.windows.pickers[picker].picker.enabled != 0 && !options.is_empty();
		let pressed = enabled
			&& self.hit(
				area,
				Action::Dialog(Choice::Choose(Some(Picker::Control(picker)))),
			);
		let field = inset(area, 3, 4);
		self.fill(field, if pressed { 0xffe6c27b } else { 0x55af9664 });
		self.bevel(field, 0xff8e6e3f, 0xfffcf4da);
		let w = if enabled { 29 } else { 0 };
		self.center(
			Rect::sized(
				field.left + 3,
				area.top,
				field.width() - w - 6,
				area.height(),
			),
			name,
			15,
			if enabled { INK } else { 0xff766b58 },
		);
		if enabled {
			self.picker_arrow(
				Rect::sized(field.right - 29, field.top, 26, field.height()),
				26,
			);
		}
	}
}

pub fn dropdown(cx: &UiCx<'_>, page: &mut Layout, phone: &Phone) {
	let (index, _) = phone.chooser.unwrap();
	page.clip = page.device.bounds();
	let offset = phone.offset;
	let (options, selected) = match index {
		Picker::Inline(index) => alternatives(cx, index),
		Picker::Control(picker) => picker_rows(cx, picker),
	};
	let h = options.len() as i32 * 46;
	let body = page.overlay("Choose", 486, h + 60, Action::Dialog(Choice::Choose(None)));
	let (r, offset, h) = page.rows(body, offset, options.len() as i32, 46);
	let clip = page.clip;
	page.clip = r;
	for (i, (caption, id)) in options.iter().enumerate() {
		let row = Rect::sized(r.left, r.top + i as i32 * h - offset, r.width(), h);
		if !row.intersect(r).empty() {
			page.row(
				row,
				&clean(caption),
				*id == selected,
				Action::Dialog(Choice::Pick(index, *id)),
			);
		}
	}
	page.clip = clip;
}

pub fn clean(label: &str) -> String {
	let plain = plain(label);
	// A foreign city uses the same brackets for its owner as the
	// menus use for shortcuts. Keep those names in the city list.
	let label = if let Some((caption, key)) = plain.rsplit_once(" [(")
		&& let Some(key) = key.strip_suffix(")]")
		&& (key.len() == 1
			|| key == "ESC"
			|| key.starts_with("Ctrl-")
			|| key.starts_with("Shift-")
			|| key
				.strip_prefix('F')
				.is_some_and(|n| n.parse::<u8>().is_ok()))
	{
		caption
	} else {
		&plain
	};
	let mut name = label
		.replace(['{', '}', '[', ']'], "")
		.split_whitespace()
		.collect::<Vec<_>>()
		.join(" ");
	// Some production pickers join the count directly to its unit.
	if let Some(at) = name.rfind("turn")
		&& name[..at].ends_with(|ch: char| ch.is_ascii_digit())
	{
		name.insert(at, ' ');
	}
	name
}

impl Layout {
	pub fn row(&mut self, area: Rect, label: &str, selected: bool, action: Action) {
		let pressed = self.hit(area, action);
		if selected || (action != Action::None && pressed) {
			self.fill(
				inset(area, 1, 1),
				if pressed { 0xbada9b43 } else { 0x3e428899 },
			);
			self.bevel(inset(area, 1, 1), 0xff8e6e3f, 0xfffcf4da);
		}
		if action != Action::None {
			self.jewel(
				Rect::sized(area.left, area.top, 42, area.height()),
				selected,
				pressed,
			);
		}
		let (title, extra) = label.split_once('|').unwrap_or((label, ""));
		let w = if extra.is_empty() {
			0
		} else {
			(area.width() / 3).min(126)
		};
		self.label(
			Rect::sized(
				area.left + 43,
				area.top,
				area.width() - w - 50,
				area.height(),
			),
			title,
			16,
			true,
			if action == Action::None {
				0xff80765d
			} else {
				INK
			},
			Align::Left,
		);
		if !extra.is_empty() {
			self.label(
				Rect::sized(area.right - w - 5, area.top, w, area.height()),
				extra,
				15,
				false,
				UMBER,
				Align::Right,
			);
		}
	}

	pub fn field(&mut self, cx: &UiCx<'_>, area: Rect, id: WindowId) {
		let pressed = self.hit(area, Action::Edit(id));
		let r = inset(area, 2, 3);
		self.fill(r, if pressed { 0xffffe598 } else { 0xfffff9e5 });
		self.bevel(r, 0xff786443, 0xffffffff);
		let value = keyboard::value(cx, id);
		let label = if value.is_empty() {
			"Tap to type"
		} else {
			&value
		};
		self.label(inset(r, 7, 0), label, 17, false, INK, Align::Left);
	}
}

fn pulldown(cx: &UiCx<'_>, id: WindowId, menu: &PullDown, page: &mut Layout, offset: i32) {
	let mut items = Vec::new();
	let mut divider = false;
	for (k, item) in menu.items.iter().take(menu.count as usize).enumerate() {
		if item.flags & MenuItem::USED == 0 {
			continue;
		}
		if item.flags & MenuItem::SEPARATOR != 0 {
			divider = true;
		} else {
			items.push((k as i32, item, divider));
			divider = false;
		}
	}
	let count = items.len() as i32;
	let body = page.window("Actions", 555, count * 48 + 60, Action::Key(key::ESCAPE));
	let (r, offset, h) = page.rows(body, offset, count, 45);
	let clip = page.clip;
	page.clip = r;
	for (i, (k, item, divider)) in items.into_iter().enumerate() {
		let row = Rect::sized(r.left, r.top + i as i32 * h - offset, r.width(), h);
		if row.intersect(r).empty() {
			continue;
		}
		if divider {
			page.divider(Rect::sized(r.left, row.top, r.width(), 2));
		}
		let mut caption = clean(
			&item
				.text
				.as_deref()
				.map(text)
				.unwrap_or_default()
				.replace('&', ""),
		);
		if let Some(at) = caption.rfind('(')
			&& caption[..at].ends_with(char::is_alphabetic)
		{
			caption.insert(at, ' ');
		}
		let action = if item.flags & MenuItem::DISABLED == 0 {
			Action::Dialog(Choice::Menu(id, k))
		} else {
			Action::None
		};
		let checked = item.flags & MenuItem::CHECKED != 0 || item.marked != 0;
		if let Some(icon) = item.icon.filter(|_| item.flags & MenuItem::HAS_ICON != 0) {
			let pressed = page.hit(row, action);
			if pressed || checked {
				page.fill(
					inset(row, 1, 1),
					if pressed { 0xbada9b43 } else { 0x3e428899 },
				);
			}
			page.sprite(
				cx,
				Rect::sized(row.left + 2, row.top + (row.height() - 42) / 2, 42, 42),
				icon,
			);
			page.label(
				Rect::sized(row.left + 49, row.top, row.width() - 55, h),
				caption,
				16,
				true,
				if action == Action::None {
					0xff80765d
				} else {
					INK
				},
				Align::Left,
			);
		} else {
			page.row(row, &caption, checked, action);
		}
	}
	page.clip = clip;
}

fn browser(cx: &UiCx<'_>, id: WindowId, form: &AlphaSave, page: &mut Layout, offset: i32) {
	let b = &form.browser;
	let list = cx.ui.windows.part::<ListBoxBase>(b.list.id);
	let close = Action::Dialog(Choice::Control(b.cancel_button.id));
	let folder = text(&civ3_io::vfs::current_directory());
	let here = folder
		.trim_end_matches(['/', '\\'])
		.rsplit(['/', '\\'])
		.next()
		.unwrap_or_default();
	let caption = text(form.title.view());
	let title = format!("{caption}  ·  {here}");
	let body = page.window(&title, 599, 398, close);
	let footer = Rect::sized(body.left, body.bottom - 49, body.width(), 49);
	page.field(
		cx,
		Rect::sized(footer.left, footer.top, footer.width() - 120, 49),
		b.field.id,
	);
	let name = cx.ui.windows.part::<EditBox>(b.field.id).text_bytes();
	let submit = if name.is_empty() || name == b".." {
		Action::None
	} else {
		Action::Dialog(Choice::Control(b.ok_button.id))
	};
	page.button(
		Rect::sized(footer.right - 118, footer.top, 118, 49),
		&caption,
		submit,
	);
	let mut bounds = body;
	bounds.bottom = footer.top - 5;
	let (r, offset, h) = page.rows(bounds, offset, list.rows.list.count, 46);
	let clip = page.clip;
	page.clip = r;
	let mut next = list.rows.list.first;
	for k in 0..list.rows.list.count {
		let Some(node) = next.and_then(|n| cx.es.name_nodes.get(n)) else {
			break;
		};
		next = node.next;
		let row = Rect::sized(r.left, r.top + k * h - offset, r.width(), h);
		if row.intersect(r).empty() {
			continue;
		}
		let Some(name) = node
			.item
			.and_then(|i| cx.es.name_items.get(i))
			.and_then(|item| item.name.as_deref())
		else {
			continue;
		};
		let pressed = page.hit(row, Action::Dialog(Choice::File(id, k, node.id != 1)));
		if list.selected == k && node.id == 1 || pressed {
			page.fill(
				inset(row, 1, 1),
				if pressed { 0x90df9a43 } else { 0x442d8fa1 },
			);
			page.bevel(inset(row, 1, 1), 0xffa47850, 0xfffaf1cb);
		}
		page.image(
			Rect::sized(row.left + 7, row.top + (h - 25) / 2, 29, 25),
			Art("Conquests/Art/file.pcx", ""),
			match node.id {
				2 => 1,
				1 => 33,
				_ => 17,
			},
			1,
			15,
			14,
		);
		let caption = if node.id == 2 {
			"Parent folder".to_owned()
		} else {
			text(name)
		};
		page.label(
			Rect::sized(row.left + 46, row.top, row.width() - 51, h),
			caption,
			17,
			node.id != 1,
			INK,
			Align::Left,
		);
	}
	page.clip = clip;
}

pub fn open(cx: &UiCx<'_>, id: WindowId) -> bool {
	cx.ui
		.windows
		.get(id)
		.is_some_and(|o| o.window.style & Window::OPEN_STYLE != 0)
}

// Script lines are fragments of running text. Only a format change or
// a blank row starts a new paragraph, even across a physical line break.
fn paragraphs(cx: &UiCx<'_>, popup: &BasePopup) -> Vec<String> {
	let mut lines: Vec<String> = Vec::new();
	let list = &popup.texts.list;
	let mut node = list.first;
	for _ in 0..list.count {
		let Some(row) = node.and_then(|id| cx.es.name_nodes.get(id)) else {
			break;
		};
		node = row.next;
		let Some(item) = row.item.and_then(|id| cx.es.name_items.get(id)) else {
			continue;
		};
		let fragment = text(item.name.as_deref().unwrap_or_default());
		let fragment = fragment.trim();
		if item.metadata == 0
			&& let Some(previous) = lines.last_mut()
			&& !previous.is_empty()
		{
			previous.push(' ');
			previous.push_str(fragment);
		} else {
			lines.push(fragment.to_owned());
		}
	}
	lines
}

fn prompt(
	cx: &UiCx<'_>,
	f: Focus,
	popup: &BasePopup,
	d: &Dialogs,
	phone: &mut Phone,
	page: &mut Layout,
) {
	if let Panel::Guide(chapter) = phone.panel {
		backdrop(cx, phone, page);
		guide::draw(cx, phone, page, chapter);
		return;
	}
	let controls = popup.choices_id();
	let mut title = popup
		.title
		.as_deref()
		.or(cx.ui.windows.window(f.id).title.as_deref())
		.map(text)
		.unwrap_or_default();
	if title.is_empty() && f.id == cx.ui.telepad_popup.id {
		title = "Choose a telepad".to_owned();
	}
	let choices = rows(cx.es, &d.list_box.part.rows);
	let selected = d.list_box.part.selected;
	let is_menu = f.class == ClassId::MainMenu;
	let immediate = is_menu
		|| (d.kind == Dialogs::RADIO_KIND
			&& !choices.is_empty()
			&& choices
				.iter()
				.any(|(s, _)| s.trim_end_matches('.').trim().eq_ignore_ascii_case("OK")));
	if let Some(g) = GamePopup::of(&cx.ui.windows[f.id].class)
		&& g.with_advisor != 0
		&& open(cx, g.head.id)
		&& let Some(head) = Picture::window(cx, g.head.id, None, true)
	{
		phone.portrait = Some(head.into());
	}
	let advisor = phone.portrait.clone();
	let mut pictures = Vec::new();
	if d.kind == Dialogs::GRID_KIND && !choices.is_empty() {
		let grid = &d.grid_storage;
		let mut at = grid.pictures.list.first;
		for _ in 0..grid.pictures.list.count {
			let Some(node) = at.and_then(|k| cx.es.picture_nodes.get(k)) else {
				break;
			};
			let item = node.item.and_then(|i| cx.es.picture_items.get(i));
			let rect = grid
				.regions
				.entries
				.as_deref()
				.unwrap_or_default()
				.iter()
				.take(grid.regions.count as usize)
				.find(|s| s.id == node.id)
				.map(|s| s.rect);
			pictures.push((item.and_then(|i| i.picture), rect));
			at = node.next;
		}
	}
	let picture = if pictures.is_empty() {
		popup.inline_picture.or(popup.picture)
	} else {
		None
	};
	let dawn = popup
		.script_key
		.as_deref()
		.is_some_and(|s| s.starts_with(b"DAWN_OF_"));
	let palace = popup.script_key.as_deref() == Some(b"PALACE_INSTRUCTIONS");
	let highlight = phone
		.covered
		.last()
		.filter(|_| f.class == ClassId::TutorialPopup)
		.and_then(|parent| super::tutorial::highlight(&parent.hits, popup));
	let safe = if dawn {
		super::splash::dawn(cx, page)
	} else if palace {
		super::palace::instructions(cx, page)
	} else {
		backdrop(cx, phone, page);
		if let Some(r) = highlight {
			super::tutorial::shade(page, r)
		} else {
			page.device.safe
		}
	};
	let portrait = if safe.width() >= 376 && (advisor.is_some() || picture.is_some()) {
		(safe.width() / 5).min(158)
	} else {
		0
	};
	let main_menu = popup.script_key.as_deref() == Some(b"GMENU_MAIN");
	let row_count = choices.len() + usize::from(main_menu);
	let split_menu = is_menu && row_count as i32 * 44 > safe.height() - 66;
	let width = (safe.width() - 10).min(if split_menu {
		564
	} else if is_menu {
		492
	} else {
		594 + portrait
	});
	let mut links = Vec::new();
	let mut lines = Vec::new();
	let mut message = paragraphs(cx, popup);
	super::tutorial::instructions(popup, &mut message);
	for mut line in message {
		if line.is_empty() {
			lines.push(line);
			continue;
		}
		while let Some(start) = line.find("$DROPLINK").or_else(|| line.find("$DROPDOWN")) {
			let Some(end) = line[start..].find('~').map(|v| v + start) else {
				break;
			};
			let Some(index) = line
				.as_bytes()
				.get(start + 9)
				.and_then(|c| c.checked_sub(b'0'))
				.map(usize::from)
				.filter(|&v| v < cx.es.text_param_lists.len())
			else {
				break;
			};
			let (options, selected) = alternatives(cx, index);
			let name = options
				.iter()
				.find(|p| p.1 == selected)
				.map(|p| clean(&p.0))
				.unwrap_or_else(|| line[start + 10..end].to_owned());
			if options.is_empty() {
				line.replace_range(start..=end, &name);
			} else {
				links.push((
					name,
					Action::Dialog(Choice::Choose(Some(Picker::Inline(index)))),
				));
				line.replace_range(start..=end, "");
			}
		}
		let line = line.trim();
		if line.chars().any(|c| c.is_alphanumeric()) {
			lines.push(line.to_owned());
		}
	}
	if title.is_empty()
		&& open(cx, popup.cancel_button.id)
		&& lines.len() == 1
		&& !lines[0].contains('$')
		&& phone.assets.measure(&lines[0], 19, true) <= width - 100
	{
		title = lines.pop().unwrap();
	}
	let mut buttons = Vec::new();
	for &button in popup.choice_buttons.iter().flatten() {
		if open(cx, button) {
			let b = cx.ui.windows.part::<BaseButton>(button);
			let name = b
				.text
				.as_deref()
				.or(b.tooltip.as_deref())
				.map(text)
				.unwrap_or_default();
			buttons.push((clean(&name), Action::Dialog(Choice::Control(button))));
		}
	}
	let ok = popup.ok_button.id;
	let cancel = popup.cancel_button.id;
	let close = if open(cx, cancel) {
		Action::Dialog(Choice::Control(cancel))
	} else {
		Action::None
	};
	if !immediate && open(cx, ok) {
		let name = popup
			.ok_text
			.as_deref()
			.map(text)
			.unwrap_or_else(|| super::label(cx, civ3_game::labels::OK));
		buttons.push((name, Action::Dialog(Choice::Control(ok))));
	}
	if choices.is_empty()
		&& buttons.is_empty()
		&& close == Action::None
		&& popup.flags & BasePopup::NONBLOCKING == 0
	{
		buttons.push((
			super::label(cx, civ3_game::labels::CONTINUE_LABEL),
			Action::Key(key::ENTER),
		));
	}
	let columns = buttons.len().clamp(1, 3) as i32;
	let footer = ((buttons.len() as i32 + columns - 1) / columns) * 48;
	let padding = if title.is_empty() && close == Action::None {
		20
	} else {
		60
	};
	let row_height = if immediate { 44 } else { 46 };
	let per_column = if split_menu {
		row_count.div_ceil(2)
	} else {
		row_count
	} as i32;
	let make_prose = |assets: &mut super::paint::Assets, w: i32| {
		let mut link_index = 0;
		let spots = &popup.form.surface.link_spots;
		super::prose::Paragraphs::layout(assets, lines.iter().cloned(), w, |_| {
			let i = link_index;
			link_index += 1;
			let Some(spot) = spots
				.entries
				.as_deref()
				.unwrap_or_default()
				.iter()
				.take(spots.count as usize)
				.find(|s| s.id == i)
			else {
				return Action::None;
			};
			Action::Dialog(Choice::Link(f.id, spot.id as u32))
		})
	};
	let text_width = width - portrait - 36;
	let mut prose = make_prose(&mut phone.assets, text_width);
	let max_h = safe.height() - 6;
	let mut prose_h = prose.height;
	let intro_height = |h| {
		if h == 0 && links.is_empty() {
			0
		} else {
			h + links.len() as i32 * 46 + 10
		}
	};
	let fits = |h| intro_height(h) + per_column * row_height + footer + padding <= max_h;
	// Keep the proposed advance or build together with the choices.
	// In the shortest landscape windows the speech can scroll beside
	// them without moving the confirmation out of reach.
	let side_by_side = !links.is_empty() && !fits(prose_h) && fits(0);
	if side_by_side {
		prose_h = 0;
	} else if !fits(prose_h) {
		prose = make_prose(&mut phone.assets, text_width - 46);
		prose_h = prose.height;
	}
	let intro = intro_height(prose_h);
	let content = intro + per_column * row_height;
	let h = if side_by_side {
		max_h
	} else {
		(content + footer + padding)
			.max(118)
			.max(10 + padding + portrait * 109 / 148)
	};
	let mut body = if dawn || palace || highlight.is_some() {
		page.window_in(safe, &clean(&title), width, h, close)
	} else {
		page.window(&clean(&title), width, h, close)
	};
	if dawn {
		let p = &cx.gs.players[cx.ui.screen_player() as usize];
		let article = super::book::article(cx, crate::civilopedia::PediaItem::CIVILIZATION, p.race);
		let vista = Rect {
			right: safe.left,
			..page.device.safe
		};
		if page.hit(vista, article) {
			page.fill(vista, 0x33fff4a8);
		}
	}
	let indexed = d.kind == Dialogs::LIST_KIND
		&& choices.len() >= 16
		&& intro == 0
		&& !title.is_empty()
		&& phone.assets.measure(&title, 21, true) < body.width() - 164;
	if indexed {
		page.button(
			Rect::sized(body.left - 4, body.top - 48, 78, 46),
			"A – Z",
			Action::Letters(true),
		);
	}
	let mut speech = body;
	if side_by_side {
		speech.right = body.left + body.width() / 2 - 3;
		body.left = speech.right + 6;
		page.fill(
			Rect::sized(speech.right + 2, speech.top, 1, speech.height()),
			0xffad956d,
		);
	}
	if let Some(head) = advisor.as_ref().filter(|_| portrait == 0) {
		page.paint(
			Rect::sized(body.left - 10, body.top - 39, 46, 34),
			Paint::Snapshot(head.clone()),
		);
	} else if let Some(head) = advisor {
		let w = if side_by_side {
			(body.height() / 3 * 148 / 109).min(portrait)
		} else {
			portrait - 6
		};
		let x = if side_by_side {
			speech.left + (speech.width() - w) / 2
		} else {
			body.left
		};
		let area = Rect::sized(x, body.top + 3, w, w * 109 / 148);
		page.paint(area, Paint::Snapshot(head));
		speech.top = area.bottom + 3;
	} else if let Some(sprite) = picture {
		let size = (portrait - 10).min(if side_by_side {
			body.height() / 3
		} else {
			body.height()
		});
		let x = if side_by_side {
			speech.left + (speech.width() - size) / 2
		} else {
			body.left
		};
		page.sprite(cx, Rect::sized(x, body.top, size, size), sprite);
		speech.top += size + 3;
	}
	if side_by_side {
		let mut message = make_prose(&mut phone.assets, speech.width() - 6);
		if message.height > speech.height() {
			message = make_prose(&mut phone.assets, speech.width() - 52);
		}
		let (r, y) = page.list(speech, phone.offset, message.height);
		let clip = page.clip;
		page.clip = r;
		message.draw(
			page,
			Rect::sized(r.left + 3, r.top - y, r.width() - 6, message.height),
			true,
		);
		page.clip = clip;
	} else {
		body.left += portrait;
	}
	body.bottom -= footer;
	for (i, (name, action)) in buttons.iter().enumerate() {
		let i = i as i32;
		let w = (body.width() / columns).min(226);
		let x = (body.left + body.right - w * columns) / 2 + i % columns * w;
		let r = Rect::sized(x, body.bottom + i / columns * 48, w, 48);
		page.button(r, name, *action);
	}
	let pin_choices = intro > 0
		&& content > body.height()
		&& body.height() - per_column * row_height >= 70
		&& per_column > 0;
	let (r, offset, row_height) = if side_by_side {
		(body, 0, row_height)
	} else if pin_choices {
		let mut reader = body;
		reader.bottom -= per_column * row_height;
		// A short speech above pinned choices can leave less than
		// two full arrow heights. Continue the rail beside the choices.
		let extra = (88 - reader.height()).max(0);
		let step = (reader.height() - 48).max(22);
		reader.bottom += extra;
		let (mut r, y) = page.list_step(reader, phone.offset, intro + extra, step);
		r.bottom -= extra;
		if extra > 0 {
			body.right = r.right;
		}
		(r, y, row_height)
	} else if intro == 0 {
		page.rows(body, phone.offset, per_column, row_height)
	} else {
		let (r, y) = page.list(body, phone.offset, content);
		(r, y, row_height)
	};
	let clip = page.clip;
	page.clip = r;
	let mut y = r.top + 4 - offset;
	if !side_by_side {
		prose.draw(
			page,
			Rect::sized(r.left + 6, y, r.width() - 12, prose_h),
			true,
		);
		y += prose_h;
	}
	for (name, action) in links {
		let area = Rect::sized(r.left + 8, y, r.width() - 16, 46);
		let pressed = page.hit(area, action);
		let field = inset(area, 2, 2);
		page.fill(field, if pressed { 0xffe6c27b } else { 0x77f0cd89 });
		page.bevel(field, 0xff8e6e3f, 0xfffcf4da);
		let w = 42;
		page.center(
			Rect::sized(field.left + 5, y, field.width() - w - 10, 46),
			name,
			16,
			0xff123c84,
		);
		page.picker_arrow(Rect::sized(field.right - 39, field.top + 5, 32, 32), 32);
		y += 46;
	}
	let top = if pin_choices {
		r.bottom
	} else {
		r.top + intro - offset
	};
	let r = if pin_choices { body } else { r };
	page.clip = r;
	let row_at = |i: i32| {
		let w = if split_menu { r.width() / 2 } else { r.width() };
		Rect::sized(
			r.left + i / per_column * w,
			top + i % per_column * row_height,
			w,
			row_height,
		)
	};
	// Insert the guide after Preferences without renumbering the game's commands.
	const AFTER_PREFERENCES: i32 = 4;
	if main_menu {
		page.row(
			row_at(AFTER_PREFERENCES),
			"Touch controls",
			false,
			Action::Panel(Panel::Guide(guide::Chapter::Map)),
		);
	}
	for (i, (choice, _)) in choices.iter().enumerate() {
		let i = i as i32;
		let row = row_at(i + i32::from(main_menu && i >= AFTER_PREFERENCES));
		if row.intersect(r).empty() {
			continue;
		}
		let name = clean(choice);
		match d.kind {
			Dialogs::TEXT_KIND => {
				if let Some(id) = d.text_fields_storage.fields[i as usize] {
					let w = if name.is_empty() {
						0
					} else {
						(phone.assets.measure(&name, 15, true) + 14).min(r.width() / 3)
					};
					page.label(
						Rect::sized(r.left, row.top, w, row_height),
						name,
						15,
						true,
						INK,
						Align::Left,
					);
					page.field(
						cx,
						Rect::sized(r.left + w, row.top, r.width() - w, row_height),
						id,
					);
				}
			}
			Dialogs::GRID_KIND => {
				let mut label = row;
				if let Some(&(sprite, rect)) = pictures.get(i as usize) {
					if let Some(rect) = rect {
						let action = Action::Dialog(Choice::Grid(
							controls,
							(rect.left + rect.right) / 2,
							(rect.top + rect.bottom) / 2,
						));
						if page.hit(row, action) || i == selected {
							page.fill(row, 0x3e428899);
						}
					}
					if let Some(icon) = sprite {
						page.sprite(cx, Rect::sized(row.left + 4, row.top + 4, 38, 38), icon);
						label.left += 47;
					}
				}
				page.label(label, name, 16, true, INK, Align::Left);
			}
			Dialogs::CHECK_KIND => {
				let checked = CheckBoxState::state_pos(cx, controls, i as u32);
				page.check(
					cx,
					row,
					&name,
					checked,
					Action::Dialog(Choice::Check(controls, i)),
				);
			}
			Dialogs::RADIO_KIND => {
				page.row(
					row,
					&name,
					i == selected,
					Action::Dialog(Choice::Radio(controls, i, immediate)),
				);
			}
			_ => page.row(
				row,
				&name,
				i == selected,
				Action::Dialog(Choice::List(controls, i)),
			),
		}
	}
	page.clip = clip;
	if indexed && phone.letters {
		page.alphabet(choices.iter().enumerate().map(|(i, (name, _))| {
			let letter = name
				.trim_start_matches(['{', '[', ' '])
				.as_bytes()
				.first()
				.copied()
				.unwrap_or_default();
			(letter.to_ascii_uppercase(), i as i32 * row_height)
		}));
	}
}
