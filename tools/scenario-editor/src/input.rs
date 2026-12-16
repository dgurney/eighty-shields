//! Text fields for the property editor. GPUI's platform input ranges
//! count UTF-16 code units, while shaped text and Rust strings use byte offsets.
use super::{Editor, accent};
use crate::forms::TextMode;
use gpui::ScrollEvent;
use gpui::{
	Bounds, ClipboardItem, Context, CursorStyle, Div, ElementInputHandler, EntityInputHandler,
	KeyDownEvent, MouseButton, MouseDownEvent, MouseMoveEvent, Pixels, Point, SharedString,
	TextAlign, UTF16Selection, Window, WrappedLine, canvas, div, fill, point, prelude::*, px, rgb,
	size,
};
use std::ops::Range;
use unicode_segmentation::UnicodeSegmentation;

#[derive(Default)]
pub struct TextField {
	pub text: String,
	anchor: usize,
	cursor: usize,
	marked: Option<Range<usize>>,
	layout: Option<Layout>,
	pub mode: TextMode,
	undo: Vec<(String, usize, usize)>,
	redo: Vec<(String, usize, usize)>,
	scroll: Pixels,
	manual_scroll: bool,
}
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Edit {
	Undo,
	Redo,
	Cut,
	Copy,
	Paste,
	Delete,
	SelectAll,
}
pub const EDITS: [(Edit, &str, &str); 7] = [
	(Edit::Undo, "Undo", "Ctrl+Z"),
	(Edit::Redo, "Redo", "Ctrl+Y"),
	(Edit::Cut, "Cut", "Ctrl+X"),
	(Edit::Copy, "Copy", "Ctrl+C"),
	(Edit::Paste, "Paste", "Ctrl+V"),
	(Edit::Delete, "Delete", "Del"),
	(Edit::SelectAll, "Select all", "Ctrl+A"),
];

impl Edit {
	fn shortcut(e: &KeyDownEvent, cx: &Context<Editor>) -> Option<Self> {
		let mods = e.keystroke.modifiers;
		match (e.keystroke.key.as_str(), mods.secondary(cx), mods.shift) {
			("z", true, false) => Some(Self::Undo),
			("y", true, _) | ("z", true, true) => Some(Self::Redo),
			("a", true, _) => Some(Self::SelectAll),
			("x", true, _) | ("delete", false, true) => Some(Self::Cut),
			("c" | "insert", true, _) => Some(Self::Copy),
			("v", true, _) | ("insert", false, true) => Some(Self::Paste),
			_ => None,
		}
	}
}

#[derive(Clone, Copy)]
pub struct EditMenu {
	pub at: Point<Pixels>,
	pub selected: Option<usize>,
}

struct Layout {
	lines: Vec<WrappedLine>,
	origin: Point<Pixels>,
	max_scroll: Pixels,
	bounds: Bounds<Pixels>,
}
const LINE_HEIGHT: f32 = 21.;
impl Layout {
	fn line_edge(&self, cursor: usize, end: bool) -> usize {
		let mut p = self.position(cursor);
		p.x = if end {
			self.bounds.right()
		} else {
			self.bounds.left()
		};
		self.index(p)
	}
	fn position(&self, mut offset: usize) -> Point<Pixels> {
		let mut p = self.origin;
		for line in &self.lines {
			if offset <= line.len() {
				return p + line
					.position_for_index(offset, px(LINE_HEIGHT))
					.unwrap_or_default();
			}
			offset -= line.len() + 1;
			p.y += line.size(px(LINE_HEIGHT)).height;
		}
		p
	}
	fn index(&self, position: Point<Pixels>) -> usize {
		let mut p = position - self.origin;
		let mut at = 0;
		for line in &self.lines {
			let height = line.size(px(LINE_HEIGHT)).height;
			if p.y < height {
				p.y = p.y.max(px(0.));
				return at
					+ line
						.closest_index_for_position(p, px(LINE_HEIGHT))
						.unwrap_or_else(|i| i);
			}
			p.y -= height;
			at += line.len() + 1;
		}
		at.saturating_sub(1)
	}
}

impl TextField {
	pub fn new(text: String) -> Self {
		Self {
			cursor: text.len(),
			text,
			..Default::default()
		}
	}
	fn step(&self, forward: bool, word: bool) -> usize {
		if forward {
			let tail = &self.text[self.cursor..];
			if word {
				tail.split_word_bound_indices()
					.skip(1)
					.find(|(_, part)| !part.trim().is_empty())
					.map_or(self.text.len(), |(i, _)| self.cursor + i)
			} else {
				self.cursor + tail.graphemes(true).next().map_or(0, str::len)
			}
		} else {
			let head = &self.text[..self.cursor];
			if word {
				head.split_word_bound_indices()
					.rev()
					.find(|(_, part)| !part.trim().is_empty())
					.map_or(0, |(i, _)| i)
			} else {
				head.grapheme_indices(true)
					.next_back()
					.map_or(0, |(i, _)| i)
			}
		}
	}
	fn word_at(&self, offset: usize) -> Range<usize> {
		self.text
			.split_word_bound_indices()
			.find(|(i, s)| i + s.len() > offset || i + s.len() == self.text.len())
			.map_or(0..0, |(i, s)| i..i + s.len())
	}
	fn line_at(&self, offset: usize) -> Range<usize> {
		let start = self.text[..offset].rfind('\n').map_or(0, |i| i + 1);
		let end = self.text[offset..]
			.find('\n')
			.map_or(self.text.len(), |i| offset + i);
		start..end
	}
	fn normalize(&self, text: &str) -> String {
		let text = text.replace("\r\n", "\n").replace('\r', "\n");
		if self.mode == TextMode::Lines {
			text
		} else {
			text.replace(['\n', '\t'], " ")
		}
	}
	fn selection(&self) -> Range<usize> {
		self.anchor.min(self.cursor)..self.anchor.max(self.cursor)
	}
	fn select(&mut self, r: Range<usize>) {
		self.manual_scroll = false;
		self.anchor = r.start;
		self.cursor = r.end;
	}
	fn index(&self, p: Point<Pixels>) -> Option<usize> {
		let offset = self.layout.as_ref()?.index(p);
		self.text.is_char_boundary(offset).then_some(offset)
	}
	fn history(&mut self, redo: bool) {
		let (from, to) = if redo {
			(&mut self.redo, &mut self.undo)
		} else {
			(&mut self.undo, &mut self.redo)
		};
		if let Some((text, anchor, cursor)) = from.pop() {
			to.push((
				std::mem::replace(&mut self.text, text),
				self.anchor,
				self.cursor,
			));
			self.anchor = anchor;
			self.cursor = cursor;
			self.marked = None;
		}
	}
	fn utf16(&self, i: usize) -> usize {
		self.text[..i].encode_utf16().count()
	}
	fn to_utf16(&self, r: Range<usize>) -> Range<usize> {
		self.utf16(r.start)..self.utf16(r.end)
	}
	fn byte_range(&self, r: Range<usize>) -> Range<usize> {
		let byte = |n| {
			let mut i = 0;
			for (offset, c) in self.text.char_indices() {
				if i >= n {
					return offset;
				}
				i += c.len_utf16();
			}
			self.text.len()
		};
		byte(r.start)..byte(r.end)
	}
	fn replace(&mut self, range: Option<Range<usize>>, s: &str) -> Range<usize> {
		let range = range
			.map(|r| self.byte_range(r))
			.or(self.marked.take())
			.unwrap_or_else(|| self.selection());
		if range.is_empty() && s.is_empty() {
			return range;
		}
		self.undo
			.push((self.text.clone(), self.anchor, self.cursor));
		self.redo.clear();
		let end = range.start + s.len();
		let inserted = range.start..end;
		self.text.replace_range(range, s);
		self.select(end..end);
		inserted
	}
}

#[derive(Clone, Copy, PartialEq, Default)]
pub enum Field {
	#[default]
	Name,
	Population,
	Culture,
	Search,
	Property(usize),
	Button(crate::city::Button),
	Book(crate::Command),
	Section(usize),
	List,
	Article,
	Recheck,
	Cancel,
	Accept,
}
impl Field {
	fn has_buffer(self) -> bool {
		matches!(
			self,
			Self::Name | Self::Search | Self::Population | Self::Culture | Self::Property(_)
		)
	}
	pub fn index(self) -> usize {
		match self {
			Self::Name => 0,
			Self::Population => 1,
			Self::Culture => 2,
			Self::Search => 3,
			Self::Property(i) => 4 + i,
			_ => unreachable!("Only text inputs have a buffer"),
		}
	}
}

pub struct Inputs {
	pub fields: Vec<TextField>,
	pub active: Field,
	pub menu: Option<EditMenu>,
}
impl Default for Inputs {
	fn default() -> Self {
		Self {
			fields: (0..4).map(|_| TextField::default()).collect(),
			active: Field::Name,
			menu: None,
		}
	}
}
impl Inputs {
	pub fn field(&self, which: Field) -> &TextField {
		&self.fields[which.index()]
	}
	pub fn edit_enabled(&self, edit: Edit) -> bool {
		let f = self.current();
		match edit {
			Edit::Undo => !f.undo.is_empty(),
			Edit::Redo => !f.redo.is_empty(),
			Edit::Cut | Edit::Copy | Edit::Delete => !f.selection().is_empty(),
			Edit::SelectAll => !f.text.is_empty(),
			Edit::Paste => true,
		}
	}
	pub fn set_number(&mut self, n: i32) {
		self.set_value(self.active, &n.to_string());
	}
	// A choice made in a list or with a spinner is a single undoable edit.
	pub fn set_value(&mut self, which: Field, text: &str) {
		let field = &mut self.fields[which.index()];
		if field.text != text {
			field.replace(Some(0..field.text.encode_utf16().count()), text);
			field.select(0..text.len());
		}
	}
	fn current(&self) -> &TextField {
		self.field(self.active)
	}
	fn current_mut(&mut self) -> &mut TextField {
		&mut self.fields[self.active.index()]
	}
	pub fn focus(&mut self, which: Field) {
		self.active = which;
		if !which.has_buffer() {
			return;
		}
		let field = self.current_mut();
		field.select(0..field.text.len());
	}
}

impl Editor {
	pub fn type_filter(
		&mut self,
		e: &KeyDownEvent,
		w: &mut Window,
		cx: &mut Context<Self>,
	) -> bool {
		use super::Popup;
		let mods = e.keystroke.modifiers;
		let Some(text) = e.keystroke.key_char.as_deref() else {
			return false;
		};
		if mods.control
			|| mods.alt
			|| mods.platform
			|| text.trim().is_empty()
			|| text.chars().any(char::is_control)
		{
			return false;
		}
		match (self.popup, self.inputs.active) {
			(Some(Popup::Find | Popup::Assets | Popup::Help), Field::List) => {
				self.inputs.focus(Field::Name)
			}
			(Some(Popup::Properties(_)), Field::Button(crate::city::Button::Item)) => {
				self.inputs.focus(Field::Search)
			}
			(Some(Popup::Book), _)
				if self.book.as_mut().unwrap().focus_filter(&mut self.inputs) => {}
			_ => return false,
		}
		// The platform only installed a text input handler for the previous focus.
		w.prevent_default();
		cx.stop_propagation();
		self.replace_text_in_range(None, text, w, cx);
		true
	}
	// Platform input callbacks can arrive after focus has moved, before the next paint.
	pub(crate) fn text_focused(&self) -> bool {
		self.inputs.active.has_buffer()
			&& match self.popup {
				Some(super::Popup::Book) => {
					self.book.as_ref().unwrap().text_focused(self.inputs.active)
				}
				Some(
					super::Popup::Help
					| super::Popup::Find
					| super::Popup::Assets
					| super::Popup::Properties(_),
				) => true,
				_ => false,
			}
	}
	pub fn show_text_menu(
		&mut self,
		position: Option<Point<Pixels>>,
		cx: &mut Context<Self>,
	) -> bool {
		if !self.text_focused() {
			return false;
		}
		let f = self.inputs.current();
		let Some(layout) = f.layout.as_ref() else {
			return false;
		};
		let at = position.unwrap_or_else(|| {
			let caret = layout.position(f.cursor);
			point(
				caret.x.clamp(layout.bounds.left(), layout.bounds.right()),
				(caret.y + px(LINE_HEIGHT)).clamp(layout.bounds.top(), layout.bounds.bottom()),
			)
		});
		self.inputs.menu = Some(EditMenu {
			at,
			selected: position.is_none().then(|| {
				EDITS
					.iter()
					.position(|&(e, _, _)| self.inputs.edit_enabled(e))
					.unwrap()
			}),
		});
		cx.notify();
		true
	}
	pub fn text_menu_key(&mut self, e: &KeyDownEvent, w: &mut Window, cx: &mut Context<Self>) {
		w.prevent_default();
		cx.stop_propagation();
		let key = e.keystroke.key.as_str();
		if let Some(edit) =
			Edit::shortcut(e, cx).or_else(|| (key == "delete").then_some(Edit::Delete))
		{
			self.edit_text(edit, w, cx);
			return;
		}
		let Some(mut menu) = self.inputs.menu else {
			return;
		};
		let n = EDITS.len();
		match key {
			"enter" | "space" => {
				if let Some(i) = menu.selected {
					self.edit_text(EDITS[i].0, w, cx);
				}
				return;
			}
			"up" | "down" | "home" | "end" => {
				let forward = matches!(key, "down" | "home");
				let start = menu
					.selected
					.filter(|_| !matches!(key, "home" | "end"))
					.unwrap_or(if forward { n - 1 } else { 0 });
				menu.selected = super::next_enabled(
					n,
					(start + if forward { 1 } else { n - 1 }) % n,
					!forward,
					|i| self.inputs.edit_enabled(EDITS[i].0),
				);
				self.inputs.menu = Some(menu);
			}
			"escape" | "tab" => self.inputs.menu = None,
			_ if key.chars().count() == 1 => {
				let start = menu.selected.map_or(0, |i| (i + 1) % n);
				if let Some(i) = super::next_enabled(n, start, false, |i| {
					let (edit, label, _) = EDITS[i];
					self.inputs.edit_enabled(edit) && label.to_lowercase().starts_with(key)
				}) {
					menu.selected = Some(i);
					self.inputs.menu = Some(menu);
				}
			}
			_ => return,
		}
		cx.notify();
	}
	fn text_changed(&mut self) {
		// Clipboard commands and input methods can bypass a dialog’s key handler.
		match (self.popup, self.inputs.active) {
			(Some(super::Popup::Find), Field::Name) => self.filter_map_results(),
			(Some(super::Popup::Assets), Field::Name) => self.assets.as_mut().unwrap().select(0),
			(Some(super::Popup::Help), Field::Name) => self
				.guide
				.as_mut()
				.unwrap()
				.filter_changed(&self.inputs.field(Field::Name).text),
			(Some(super::Popup::Book), Field::Property(i)) => self
				.book
				.as_mut()
				.unwrap()
				.text_changed(&mut self.inputs, i),
			(Some(super::Popup::Book), Field::Name | Field::Search) => self
				.book
				.as_mut()
				.unwrap()
				.filter_changed(self.inputs.active),
			(Some(super::Popup::Properties(_)), Field::Search) => {
				let form = self.form.as_mut().unwrap();
				form.index = 0;
				form.scroll.scroll_to_item(0);
			}
			_ => {}
		}
	}
	pub fn edit_text(&mut self, edit: Edit, w: &mut Window, cx: &mut Context<Self>) {
		if !self.inputs.edit_enabled(edit) {
			return;
		}
		self.inputs.menu = None;
		let f = self.inputs.current_mut();
		let selected = f.selection();
		f.manual_scroll = false;
		match edit {
			Edit::Undo | Edit::Redo => f.history(edit == Edit::Redo),
			Edit::SelectAll => f.select(0..f.text.len()),
			Edit::Copy | Edit::Cut => {
				cx.write_to_clipboard(ClipboardItem::new_string(f.text[selected].to_owned()));
				if edit == Edit::Cut {
					f.replace(None, "");
				}
			}
			Edit::Paste => {
				if let Some(text) = cx.read_from_clipboard().and_then(|i| i.text()) {
					f.replace(None, &f.normalize(&text));
				}
			}
			Edit::Delete => {
				f.replace(None, "");
			}
		}
		if !matches!(edit, Edit::Copy | Edit::SelectAll) {
			self.text_changed();
		}
		w.notify_text_input_changed(&self.focus);
		cx.stop_propagation();
		w.prevent_default();
		cx.notify();
	}

	pub fn input_key(&mut self, e: &KeyDownEvent, w: &mut Window, cx: &mut Context<Self>) {
		if !self.text_focused() {
			return;
		}
		let mods = e.keystroke.modifiers;
		let key = e.keystroke.key.as_str();
		let ctrl = mods.secondary(cx);
		if let Some(edit) = Edit::shortcut(e, cx) {
			self.edit_text(edit, w, cx);
			return;
		}
		let f = self.inputs.current_mut();
		let selected = f.selection();
		let word = mods.control || mods.alt;
		let line_edge = |end: bool| match &f.layout {
			Some(layout) if f.mode != TextMode::Line => layout.line_edge(f.cursor, end),
			_ if end => f.text.len(),
			_ => 0,
		};
		let destination = match key {
			"backspace" | "delete" => {
				if selected.is_empty() {
					f.anchor = if mods.platform {
						line_edge(key == "delete")
					} else {
						f.step(key == "delete", word)
					};
				}
				f.replace(None, "");
				None
			}
			"enter" if f.mode == TextMode::Lines => {
				f.replace(None, "\n");
				None
			}
			"home" if ctrl => Some(0),
			"end" if ctrl => Some(f.text.len()),
			"up" if mods.platform => Some(0),
			"down" if mods.platform => Some(f.text.len()),
			"left" | "right" if mods.platform => Some(line_edge(key == "right")),
			"home" | "end" => Some(line_edge(key == "end")),
			"left" if !mods.shift && !selected.is_empty() => Some(selected.start),
			"right" if !mods.shift && !selected.is_empty() => Some(selected.end),
			"left" | "right" => Some(f.step(key == "right", word)),
			"up" | "down" | "pageup" | "pagedown" if f.mode != TextMode::Line => {
				let Some(layout) = &f.layout else { return };
				let mut p = layout.position(f.cursor);
				p.y += px(LINE_HEIGHT
					* match key {
						"up" => -0.5,
						"down" => 1.5,
						"pageup" => -4.5,
						_ => 5.5,
					});
				Some(layout.index(p))
			}
			_ => return,
		};
		if let Some(i) = destination {
			f.cursor = i;
			if !mods.shift {
				f.anchor = f.cursor;
			}
		}
		f.manual_scroll = false;
		if destination.is_none() {
			self.text_changed();
		}
		w.notify_text_input_changed(&self.focus);
		cx.stop_propagation();
		w.prevent_default();
		cx.notify();
	}

	pub fn input_field(&self, which: Field, cx: &Context<Self>) -> Div {
		let entity = cx.entity();
		let focus = self.focus.clone();
		let field = self.inputs.field(which);
		let active = self.inputs.active == which;
		let text: SharedString = field.text.clone().into();
		let text_len = text.len();
		let selected = field.selection();
		let cursor = field.cursor;
		let multiline = field.mode != TextMode::Line;
		let manual_scroll = field.manual_scroll;
		let scroll = field.scroll;
		let editor = cx.entity();
		div()
			.relative()
			.w_full()
			.h(px(if multiline { 119. } else { 38. }))
			.px(px(10.))
			.when(multiline, |b| b.pr(px(16.)))
			.py(px(6.))
			.bg(rgb(super::ui::INPUT))
			.rounded(px(4.))
			.border_1()
			.border_color(rgb(if active {
				accent(cx)
			} else {
				super::ui::OUTLINE
			}))
			.cursor(CursorStyle::IBeam)
			.on_mouse_down(
				MouseButton::Left,
				cx.listener(move |v, e: &MouseDownEvent, w, cx| {
					v.inputs.active = which;
					let f = v.inputs.current_mut();
					if let Some(i) = f.index(e.position) {
						f.manual_scroll = false;
						match e.click_count {
							2 => f.select(f.word_at(i)),
							3 => f.select(f.line_at(i)),
							4.. => f.select(0..f.text.len()),
							_ => {
								f.cursor = i;
								if !e.modifiers.shift {
									f.anchor = i;
								}
							}
						}
					}
					w.notify_text_selection_changed(&v.focus);
					cx.notify();
				}),
			)
			.on_mouse_down(
				MouseButton::Right,
				cx.listener(move |v, e: &MouseDownEvent, w, cx| {
					let same = v.inputs.active == which;
					v.inputs.active = which;
					let f = v.inputs.current_mut();
					if let Some(i) = f.index(e.position)
						&& (!same || !(f.selection().start..=f.selection().end).contains(&i))
					{
						f.select(i..i);
					}
					v.show_text_menu(Some(e.position), cx);
					w.notify_text_selection_changed(&v.focus);
					cx.stop_propagation();
				}),
			)
			.on_scroll(cx.listener(move |v, e: &ScrollEvent, _, cx| {
				if !multiline {
					return;
				}
				let f = &mut v.inputs.fields[which.index()];
				let Some(layout) = &f.layout else { return };
				let next = (f.scroll - e.delta.pixel_delta(px(LINE_HEIGHT * 3.)).y)
					.clamp(px(0.), layout.max_scroll);
				if next != f.scroll {
					f.scroll = next;
					f.manual_scroll = true;
					cx.stop_propagation();
					cx.notify();
				}
			}))
			.on_mouse_move(cx.listener(move |v, e: &MouseMoveEvent, w, cx| {
				if v.inputs.active == which
					&& e.pressed_button == Some(MouseButton::Left)
					&& let Some(i) = v.inputs.current().index(e.position)
				{
					v.inputs.current_mut().cursor = i;
					v.inputs.current_mut().manual_scroll = false;
					w.notify_text_selection_changed(&v.focus);
					cx.notify();
				}
			}))
			.child(
				div().size_full().overflow_hidden().child(
					canvas(
						|_, _, _| (),
						move |b, _, w, cx| {
							if active {
								w.handle_input(
									&focus,
									ElementInputHandler::new(b, entity.clone()),
									cx,
								);
							}
							let run = w.text_style().to_run(text.len());
							let Ok(lines) = w.text_system().shape_text(
								text,
								px(15.),
								&[run],
								multiline.then_some(b.size.width),
								None,
							) else {
								return;
							};
							let height = px(LINE_HEIGHT);
							let total = lines
								.iter()
								.map(|line| line.size(height).height)
								.sum::<Pixels>();
							let max_scroll = (total - b.size.height).max(px(0.));
							let mut layout = Layout {
								lines: lines.into_vec(),
								origin: b.origin,
								max_scroll,
								bounds: b,
							};
							let caret = layout.position(
								if selected.start == 0 && selected.end == text_len {
									0
								} else {
									cursor
								},
							);
							let mut top = scroll.min(max_scroll);
							if multiline {
								if active && !manual_scroll {
									top = top
										.min(caret.y - b.top())
										.max(caret.y + height - b.bottom())
										.clamp(px(0.), max_scroll);
								}
								layout.origin.y -= top;
							} else {
								layout.origin.y += (b.size.height - height) / 2.;
								if active {
									layout.origin.x -= (caret.x - b.right() + px(2.)).max(px(0.));
								}
							}
							if active {
								let start = layout.position(selected.start);
								let end = layout.position(selected.end);
								let skip = ((b.top() - start.y) / height).floor().max(0.);
								let mut y = start.y + height * skip;
								while y <= end.y && y < b.bottom() {
									let x = if y == start.y { start.x } else { b.left() };
									let right = if y == end.y { end.x } else { b.right() };
									w.paint_quad(fill(
										Bounds::new(
											point(x, y),
											size((right - x).max(px(1.)), height),
										),
										rgb(if selected.is_empty() {
											accent(cx)
										} else {
											super::ui::SELECTION
										}),
									));
									y += height;
								}
							}
							let mut p = layout.origin;
							for line in &layout.lines {
								let h = line.size(height).height;
								if p.y + h >= b.top() && p.y <= b.bottom() {
									let _ = line.paint(p, height, TextAlign::Left, None, w, cx);
								}
								p.y += h;
							}
							entity.update(cx, |v, _| {
								let f = &mut v.inputs.fields[which.index()];
								f.layout = Some(layout);
								f.scroll = top;
							});
						},
					)
					.size_full(),
				),
			)
			.when(multiline, |field| {
				let read = editor.clone();
				field.child(crate::ui::scrollbar::track(
					("input-track", which.index()),
					move |cx| {
						let field = read.read(cx).inputs.field(which);
						(
							field.scroll,
							field
								.layout
								.as_ref()
								.map_or(px(0.), |layout| layout.max_scroll),
						)
					},
					move |offset, cx| {
						editor.update(cx, |v, _| {
							let field = &mut v.inputs.fields[which.index()];
							field.scroll = offset;
							field.manual_scroll = true;
						})
					},
				))
			})
	}
}

impl EntityInputHandler for Editor {
	fn text_for_range(
		&mut self,
		range: Range<usize>,
		adjusted: &mut Option<Range<usize>>,
		_: &mut Window,
		_: &mut Context<Self>,
	) -> Option<String> {
		if !self.text_focused() {
			return None;
		}
		let bytes = self.inputs.current().byte_range(range);
		*adjusted = Some(self.inputs.current().to_utf16(bytes.clone()));
		Some(self.inputs.current().text[bytes].to_owned())
	}
	fn selected_text_range(
		&mut self,
		_: bool,
		_: &mut Window,
		_: &mut Context<Self>,
	) -> Option<UTF16Selection> {
		if !self.text_focused() {
			return None;
		}
		let f = self.inputs.current();
		Some(UTF16Selection {
			range: f.to_utf16(f.selection()),
			reversed: f.cursor < f.anchor,
		})
	}
	fn set_selected_text_range(
		&mut self,
		range: Range<usize>,
		w: &mut Window,
		cx: &mut Context<Self>,
	) {
		if !self.text_focused() {
			return;
		}
		let f = self.inputs.current_mut();
		f.select(f.byte_range(range));
		w.notify_text_selection_changed(&self.focus);
		cx.notify();
	}
	fn text_length_utf16(&mut self, _: &mut Window, _: &mut Context<Self>) -> Option<usize> {
		if !self.text_focused() {
			return None;
		}
		Some(self.inputs.current().text.encode_utf16().count())
	}
	fn marked_text_range(&self, _: &mut Window, _: &mut Context<Self>) -> Option<Range<usize>> {
		if !self.text_focused() {
			return None;
		}
		self.inputs
			.current()
			.marked
			.clone()
			.map(|r| self.inputs.current().to_utf16(r))
	}
	fn unmark_text(&mut self, w: &mut Window, cx: &mut Context<Self>) {
		if !self.text_focused() {
			return;
		}
		self.inputs.current_mut().marked = None;
		w.notify_text_input_changed(&self.focus);
		cx.notify();
	}
	fn replace_text_in_range(
		&mut self,
		range: Option<Range<usize>>,
		text: &str,
		w: &mut Window,
		cx: &mut Context<Self>,
	) {
		if !self.text_focused() {
			return;
		}
		let f = self.inputs.current_mut();
		f.replace(range, &f.normalize(text));
		self.text_changed();
		w.notify_text_input_changed(&self.focus);
		cx.notify();
	}
	fn replace_and_mark_text_in_range(
		&mut self,
		range: Option<Range<usize>>,
		text: &str,
		selection: Option<Range<usize>>,
		w: &mut Window,
		cx: &mut Context<Self>,
	) {
		if !self.text_focused() {
			return;
		}
		let f = self.inputs.current_mut();
		let inserted = f.replace(range, text);
		if let Some(r) = selection {
			let start = f.utf16(inserted.start);
			f.select(f.byte_range(start + r.start..start + r.end));
		}
		f.marked = (!inserted.is_empty()).then_some(inserted);
		self.text_changed();
		w.notify_text_input_changed(&self.focus);
		cx.notify();
	}
	fn bounds_for_range(
		&mut self,
		range: Range<usize>,
		b: Bounds<Pixels>,
		_: &mut Window,
		_: &mut Context<Self>,
	) -> Option<Bounds<Pixels>> {
		if !self.text_focused() {
			return None;
		}
		let layout = self.inputs.current().layout.as_ref()?;
		let r = self.inputs.current().byte_range(range);
		Some(Bounds::from_corners(
			layout.position(r.start),
			layout.position(r.end) + point(px(1.), px(LINE_HEIGHT).min(b.size.height)),
		))
	}
	fn character_index_for_point(
		&mut self,
		p: Point<Pixels>,
		_: &mut Window,
		_: &mut Context<Self>,
	) -> Option<usize> {
		if !self.text_focused() {
			return None;
		}
		Some(self.inputs.current().utf16(self.inputs.current().index(p)?))
	}
}

#[test]
fn choices_replace_a_field_as_one_undoable_edit() {
	let mut inputs = Inputs::default();
	inputs.fields[0] = TextField::new("Åbo".into());
	inputs.focus(Field::Name);
	inputs.set_value(Field::Name, "Reykjavík");
	inputs.set_value(Field::Name, "Reykjavík");
	assert_eq!(inputs.current().selection(), 0.."Reykjavík".len());
	inputs.current_mut().history(false);
	assert_eq!(inputs.current().text, "Åbo");
	assert_eq!(inputs.current().selection(), 0.."Åbo".len());
	assert!(!inputs.edit_enabled(Edit::Undo));
	inputs.current_mut().history(true);
	assert_eq!(inputs.current().text, "Reykjavík");
}

#[test]
fn replace_platform_selection_after_non_ascii_text() {
	let mut field = TextField::new("Å😀bo".into());
	field.replace(Some(1..3), "");
	assert_eq!(field.text, "Åbo");
	assert_eq!(field.to_utf16(field.selection()), 1..1);
	field.replace(None, "B");
	assert_eq!(field.text, "ÅBbo");
}

#[test]
fn words_lines_and_graphemes_do_not_split_user_text() {
	let mut f = TextField::new("Borgholm and Åbo\nPorta Nova".into());
	f.select(f.word_at(14));
	assert_eq!(&f.text[f.selection()], "Åbo");
	f.select(f.line_at(f.text.len()));
	assert_eq!(&f.text[f.selection()], "Porta Nova");
	f.select(0..0);
	assert_eq!(f.step(true, true), "Borgholm ".len());
	let at = "Borgholm and Åbo\n".len();
	f.select(at..at);
	assert_eq!(f.step(false, true), "Borgholm and ".len());
	let mut composed = TextField::new("A\u{30a}🇫🇮".into());
	let position = composed.step(false, false);
	assert_eq!(position, "A\u{30a}".len());
	composed.select(position..position);
	assert_eq!(composed.step(true, false), composed.text.len());
	assert_eq!(composed.step(false, false), 0);
}

#[test]
fn field_edits_and_paragraph_paste_have_their_own_history() {
	let mut f = TextField::new("Éire".into());
	f.mode = TextMode::Paragraph;
	f.replace(None, &f.normalize("Tallinn\r\nRīga\tÅbo"));
	assert_eq!(f.text, "Tallinn Rīga Åbo");
	f.history(false);
	assert_eq!(f.text, "Éire");
	assert_eq!(f.selection(), 0.."Éire".len());
	f.history(true);
	assert_eq!(f.text, "Tallinn Rīga Åbo");
	f.mode = TextMode::Lines;
	assert_eq!(f.normalize("Dawn\r\nDusk\rNight"), "Dawn\nDusk\nNight");
}
