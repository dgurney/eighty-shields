//! Text entry stays in the game's edit boxes so length limits, selection,
//! masked input, and the encoding of names all match saved games.
use civ3_engine::regions::WindowId;
use civ3_io::cp1252;
use civ3_window::{Rect, input::key};

use crate::labels::text;
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::windows::Part;

use super::paint::{Align, Assets, INK};
use super::pieces::{centered, inset};
use super::{Action, Layout};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Key {
	Char(u8),
	Shift,
	Numbers,
	Accent,
	More,
	Position,
	Select,
	Back,
	Left,
	Right,
	Clear,
	Done,
}

pub(super) struct Keyboard {
	field: WindowId,
	gold: Option<String>,
	shift: bool,
	numbers: bool,
	accent: bool,
	more: bool,
	first: usize,
	stops: Vec<i32>,
}

pub fn value(cx: &UiCx<'_>, id: WindowId) -> String {
	let field = cx.ui.windows.part::<EditBox>(id);
	let s = field.text.as_deref().map(text).unwrap_or_default();
	if field.flags & EditBox::MASKED != 0 {
		"*".repeat(s.chars().count())
	} else {
		s
	}
}

fn at_start(f: &EditBox) -> bool {
	f.caret == 0 || f.selection == 0
}

pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
	let f = cx.ui.windows.part::<EditBox>(id);
	let shift = at_start(f);
	let value = value(cx, id);
	let numbers = !value.is_empty() && value.bytes().all(|b| b.is_ascii_digit());
	let phone = cx.ui.phone.as_ref().unwrap();
	// A numeric city name or save still needs the full keyboard.
	let gold = phone.focus.and_then(|focus| {
		let popup = crate::popup::BasePopup::of(&cx.ui.windows[focus.id].class)?;
		phone.diplomacy.gold_title(popup).map(str::to_owned)
	});
	cx.ui.phone.as_mut().unwrap().keyboard = Some(Keyboard {
		field: id,
		gold,
		shift,
		numbers,
		accent: false,
		more: false,
		first: 0,
		stops: Vec::new(),
	});
}

pub fn press(cx: &mut UiCx<'_>, key: Key, x: i32) {
	let phone = cx.ui.phone.as_mut().unwrap();
	let Some(kb) = phone.keyboard.as_mut() else {
		return;
	};
	let id = kb.field;
	match key {
		Key::Shift => kb.shift = !kb.shift,
		Key::Numbers => {
			kb.numbers = !kb.numbers;
			kb.accent = false;
			kb.more = false;
		}
		Key::Accent => {
			kb.accent = !kb.accent;
			kb.more = false;
		}
		Key::More => kb.more = !kb.more,
		Key::Position | Key::Select => {
			let f = cx.ui.windows.part_mut::<EditBox>(id);
			let n = f.text_len();
			let at = kb.stops.partition_point(|&p| p < x);
			let pos = if at == 0 {
				if kb.stops[0] - x > 5 {
					kb.first.saturating_sub(1)
				} else {
					kb.first
				}
			} else if at == kb.stops.len() {
				kb.first + at
			} else {
				kb.first + at - usize::from(x - kb.stops[at - 1] < kb.stops[at] - x)
			};
			f.caret = pos.min(n) as i32;
			if key == Key::Position {
				f.selection = f.caret;
			}
			kb.shift = at_start(f);
			crate::dispatch::redraw(cx, id);
		}
		Key::Char(ch) => {
			kb.shift = false;
			EditBox::on_char(cx, id, i32::from(ch), 0);
		}
		Key::Back | Key::Left | Key::Right | Key::Clear => {
			let f = cx.ui.windows.part_mut::<EditBox>(id);
			if key == Key::Clear {
				f.selection = 0;
				f.caret = f.text_len() as i32;
			}
			// The desktop Right key appends a space at the end.
			// On the touch keyboard these arrows just position the caret.
			if key == Key::Right && f.caret as usize == f.text_len() {
				f.selection = f.caret;
				kb.shift = f.caret == 0;
				return;
			}
			EditBox::on_key(
				cx,
				id,
				match key {
					Key::Left => 0x25,
					Key::Right => 0x27,
					_ => key::BACK,
				},
			);
			// Returning to the start with Clear, Delete, or an arrow
			// should give the same keys as tapping there.
			let f = cx.ui.windows.part::<EditBox>(id);
			if let Some(kb) = &mut cx.ui.phone.as_mut().unwrap().keyboard {
				kb.shift = at_start(f);
			}
		}
		Key::Done => phone.keyboard = None,
	}
}

impl Keyboard {
	fn input(&mut self, cx: &UiCx<'_>, page: &mut Layout, assets: &mut Assets, input: Rect) {
		let f = cx.ui.windows.part::<EditBox>(self.field);
		let value = value(cx, self.field);
		let positions = assets.caret_positions(&value, 17);
		let n = positions.len() - 1;
		let caret = (f.caret as usize).min(n);
		let anchor = (f.selection as usize).min(n);
		let area = inset(input, 8, 0);
		let window = if positions[n] <= area.width() {
			area.width()
		} else {
			area.width() - 32
		};
		// Open a selected name at the beginning. When extending the
		// selection, keep its moving end visible even past the first page.
		let follow = if anchor == 0 && caret == n && self.first == 0 {
			0
		} else {
			caret
		};
		self.first = self.first.min(follow);
		while positions[follow] - positions[self.first] > window {
			self.first += 1;
		}
		while self.first > 0 && positions[n] - positions[self.first - 1] <= window {
			self.first -= 1;
		}
		let last = positions.partition_point(|&p| p <= positions[self.first] + window) - 1;
		let left = area.left + if self.first == 0 { 0 } else { 16 };
		let pos = |i| left + positions[i] - positions[self.first];
		self.stops = (self.first..=last).map(pos).collect();
		page.hit(input, Action::Type(Key::Position));
		page.fill(input, 0xfffff8dd);
		page.bevel(input, 0xff715639, 0xffffffff);
		if self.first > 0 {
			page.center(
				Rect::sized(area.left, area.top, 16, area.height()),
				"…",
				14,
				INK,
			);
		}
		if last < n {
			page.center(
				Rect::sized(area.right - 16, area.top, 16, area.height()),
				"…",
				14,
				INK,
			);
		}
		let start = pos(caret.min(anchor).max(self.first));
		let end = pos(caret.max(anchor).min(last));
		let middle = (input.top + input.bottom) / 2;
		if caret == anchor {
			page.fill(Rect::sized(start, middle - 12, 2, 24), 0xff724616);
		} else {
			page.fill(Rect::sized(start, middle - 13, end - start, 26), 0xffc7e1d1);
		}
		let shown: String = value
			.chars()
			.skip(self.first)
			.take(last - self.first)
			.collect();
		page.label(
			Rect::sized(left, middle - 13, pos(last) - left + 1, 26),
			shown,
			17,
			false,
			INK,
			Align::Left,
		);
	}

	pub fn draw(&mut self, cx: &UiCx<'_>, page: &mut Layout, assets: &mut Assets) {
		let safe = page.device.safe;
		page.clear_hits();
		page.dismiss = Action::Type(Key::Done);
		page.scroll_area = Rect::default();
		page.fill(page.device.bounds(), 0xc418130c);
		let width = if self.gold.is_some() { 416 } else { 742 };
		let frame = centered(safe, safe.width().min(width), safe.height().min(322));
		page.paper(frame);
		let mut r = inset(frame, 9, 9);
		if let Some(title) = &self.gold {
			page.center(Rect::sized(r.left, r.top, r.width(), 40), title, 17, INK);
			r.top += 40;
		}
		let w = (r.width() / 11).max(54);
		let h = r.height() / 5;
		let input = Rect::sized(r.left + 2, r.top + 2, r.width() - w * 3 - 6, h - 5);
		self.input(cx, page, assets, input);
		for (i, (label, key)) in [("<", Key::Left), (">", Key::Right), ("Clear", Key::Clear)]
			.into_iter()
			.enumerate()
		{
			page.button(
				Rect::sized(r.right - w * (3 - i as i32), r.top, w, h),
				label,
				Action::Type(key),
			);
		}
		if self.gold.is_some() {
			let w = r.width() / 3;
			for (i, ch) in "123456789".bytes().enumerate() {
				let i = i as i32;
				page.button(
					Rect::sized(r.left + i % 3 * w, r.top + (1 + i / 3) * h, w, h),
					&char::from(ch).to_string(),
					Action::Type(Key::Char(ch)),
				);
			}
			for (i, (name, key)) in [
				("Delete", Key::Back),
				("0", Key::Char(b'0')),
				("Done", Key::Done),
			]
			.into_iter()
			.enumerate()
			{
				page.button(
					Rect::sized(r.left + i as i32 * w, r.top + 4 * h, w, h),
					name,
					Action::Type(key),
				);
			}
			return;
		}
		let rows = if self.numbers && self.accent {
			["[]{}#%^*+=", "~<>€£¥•\\|", ".,?!'\"_"]
		} else if self.numbers {
			["1234567890", "-/:;()$&@", ".,?!'\"_"]
		} else if self.more {
			["ðþßõýÿœšžƒ", "¡¿‘’“”«»…", "°·×÷±–—"]
		} else if self.accent {
			["àáâäåæãçèé", "êëìíîïñòó", "ôöøùúûü"]
		} else {
			["qwertyuiop", "asdfghjkl", "zxcvbnm"]
		};
		let width = r.width() / 10;
		for (i, row) in rows.iter().enumerate() {
			let x = (r.left + r.right - width * row.chars().count() as i32) / 2;
			let y = r.top + (i as i32 + 1) * h;
			for (j, ch) in row.chars().enumerate() {
				let byte = cp1252::from_unicode(ch).unwrap();
				let byte = if self.shift {
					cp1252::upper(byte)
				} else {
					byte
				};
				let caption = cp1252::to_unicode(byte).to_string();
				page.button(
					Rect::sized(x + j as i32 * width, y, width, h),
					&caption,
					Action::Type(Key::Char(byte)),
				);
			}
			if i == 2 {
				let w = x - r.left;
				let area = Rect::sized(r.left, y, w, h);
				if self.numbers {
					page.button(
						area,
						if self.accent { "123" } else { "#+=" },
						Action::Type(Key::Accent),
					);
				} else {
					page.tab(area, "Shift", self.shift, Action::Type(Key::Shift));
				}
				page.button(
					Rect::sized(r.right - w, y, w, h),
					"Delete",
					Action::Type(Key::Back),
				);
			}
		}
		let bottom = |i, n| Rect::sized(r.left + i * width, r.top + 4 * h, n * width, h);
		page.button(
			bottom(0, 2),
			if self.numbers { "ABC" } else { "123" },
			Action::Type(Key::Numbers),
		);
		if !self.numbers {
			page.button(
				bottom(2, 1),
				if self.accent { "abc" } else { "äé" },
				Action::Type(Key::Accent),
			);
		}
		let start = if self.numbers {
			2
		} else if self.accent {
			page.button(
				bottom(3, 1),
				if self.more { "1/2" } else { "2/2" },
				Action::Type(Key::More),
			);
			4
		} else {
			3
		};
		page.button(
			bottom(start, 8 - start),
			"Space",
			Action::Type(Key::Char(b' ')),
		);
		page.button(bottom(8, 2), "Done", Action::Type(Key::Done));
	}
}
