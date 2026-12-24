//! The trim, stone buttons and parchment come from the same PCX sheets
//! as the game. Keep decorative corners intact when fitting wider text.
use super::paint::{
	Align, Art, BLACK, Caption, Element, Face, INK, IVORY, Paint, TextStyle, UMBER, WHITE,
};
use super::{Action, Layout, Panel};
use civ3_window::Rect;

pub const PAPER: Art = Art("Art/PopUpandMenuBackground.pcx", "");
pub const CITY_BUTTONS: Art = Art("Art/city screen/cityMgmtButtons.pcx", "");
pub const FRAME: Art = Art("Art/popupborders.pcx", "");
pub const SCROLL: Art = Art(
	"Art/interface/box trans color.pcx",
	"Art/interface/box trans alpha.pcx",
);
pub const GEM: Art = Art("Art/buttonsFINAL.pcx", "");
pub const ACCEPT: Art = Art("Art/X-o_ALLstates-sprite.pcx", "");

pub fn inset(area: Rect, x: i32, y: i32) -> Rect {
	Rect::sized(
		area.left + x,
		area.top + y,
		area.width() - 2 * x,
		area.height() - 2 * y,
	)
}

pub fn turns(n: i32) -> String {
	format!("{n} {}", if n == 1 { "turn" } else { "turns" })
}

pub fn centered(area: Rect, width: i32, height: i32) -> Rect {
	Rect::sized(
		(area.left + area.right - width) / 2,
		(area.top + area.bottom - height) / 2,
		width,
		height,
	)
}

pub fn reveal_row(height: i32, min_height: i32, count: i32, row: i32) -> i32 {
	let visible = (height / min_height).max(1);
	(row - visible / 2).clamp(0, (count - visible).max(0)) * (height / visible)
}

impl Layout {
	pub fn picture(&mut self, area: Rect, picture: Option<super::paint::Picture>) {
		if let Some(picture) = picture {
			self.paint(area, Paint::Snapshot(picture.into()));
		}
	}

	pub fn sprite(
		&mut self,
		cx: &crate::state::UiCx<'_>,
		area: Rect,
		sprite: civ3_engine::flc::SpriteRef,
	) {
		if area.intersect(self.clip).empty() {
			return;
		}
		self.picture(area, super::paint::Picture::sprite(cx.es, sprite));
	}

	pub fn divider(&mut self, area: Rect) {
		self.fill(
			Rect::sized(area.left, area.top, area.width(), 1),
			0xffbba276,
		);
		self.fill(
			Rect::sized(area.left, area.top + 1, area.width(), 1),
			0xfffffae5,
		);
	}

	pub fn tab(&mut self, area: Rect, label: &str, selected: bool, action: Action) {
		let pressed = self.hit(area, action);
		let r = inset(area, 2, 2);
		let (light, dark) = (0xfffffae5, 0xff866335);
		if pressed || selected {
			self.fill(r, if pressed { 0xb2dd9743 } else { 0x5b62a0b1 });
			self.bevel(r, dark, light);
		} else {
			self.fill(r, 0x55ecc074);
			self.bevel(r, light, dark);
		}
		self.center(
			inset(r, 1, 0),
			label,
			15,
			if action == Action::None {
				0xff80765d
			} else {
				INK
			},
		);
	}

	// Keep the full label width even on the narrow numeric columns.
	pub fn sort(&mut self, r: Rect, name: &str, selected: bool, ascending: bool, action: Action) {
		self.tab(r, name, selected, action);
		if selected {
			let x = (r.left + r.right) / 2;
			for i in 0..5 {
				let y = if ascending {
					r.top + 3 + i
				} else {
					r.bottom - 4 - i
				};
				self.fill(Rect::sized(x - i, y, 2 * i + 1, 1), 0xff305971);
			}
		}
	}

	pub fn dialog(&mut self, title: &str, w: i32, h: i32) -> Rect {
		self.overlay(title, w, h, Action::Panel(Panel::Closed))
	}

	// Only panels owned by the phone take Escape. A game dialog
	// handles it through its own window, including any cancel hook.
	pub fn overlay(&mut self, title: &str, w: i32, h: i32, close: Action) -> Rect {
		let body = self.window(title, w, h, close);
		self.dismiss = close;
		body
	}

	pub fn window(&mut self, title: impl Into<Caption>, w: i32, h: i32, close: Action) -> Rect {
		self.fill(self.device.bounds(), 0x800e0904);
		self.window_in(self.device.safe, title, w, h, close)
	}

	pub fn window_in(
		&mut self,
		safe: Rect,
		title: impl Into<Caption>,
		w: i32,
		h: i32,
		close: Action,
	) -> Rect {
		self.clear_hits();
		self.scroll_area = Rect::default();
		self.max_offset = 0;
		self.row_height = 0;
		let frame = centered(safe, w.min(safe.width() - 6), h.min(safe.height() - 6));
		self.hit(self.device.safe, close);
		self.paper(frame);
		self.hit(frame, Action::None);
		let title = title.into();
		if title.text.is_empty() && close == Action::None {
			return inset(frame, 12, 10);
		}
		self.center(
			Rect::sized(frame.left + 50, frame.top + 3, frame.width() - 100, 43),
			title,
			21,
			INK,
		);
		if close != Action::None {
			self.confirm(
				Rect::sized(frame.right - 51, frame.top + 2, 48, 46),
				false,
				close,
			);
		}
		self.fill(
			Rect::sized(frame.left + 12, frame.top + 47, frame.width() - 24, 1),
			0xff8a6835,
		);
		Rect::sized(
			frame.left + 12,
			frame.top + 50,
			frame.width() - 24,
			frame.height() - 60,
		)
	}

	// Jump to the first row for a letter. Keep the final page full
	// when there are only a few entries at the end of the alphabet.
	pub fn alphabet(&mut self, entries: impl Iterator<Item = (u8, i32)>) {
		let mut targets = [Action::None; 26];
		for (letter, offset) in entries {
			if letter.is_ascii_uppercase() {
				let slot = &mut targets[usize::from(letter - b'A')];
				if *slot == Action::None {
					*slot = Action::Jump(offset.min(self.max_offset));
				}
			}
		}
		let at = self.overlay("A – Z", 532, 234, Action::Letters(false));
		let w = at.width() / 9;
		for (i, action) in targets.into_iter().enumerate() {
			let k = i as i32;
			let cell = Rect::sized(
				at.left + k % 9 * w,
				at.top + k / 9 * at.height() / 3,
				w,
				at.height() / 3,
			);
			self.button(cell, &char::from(b'A' + i as u8).to_string(), action);
		}
	}

	// With fixed-size choices the arrows should land between rows.
	// Keep free pixel scrolling for a reader dragging the list.
	pub fn rows(
		&mut self,
		mut area: Rect,
		offset: i32,
		count: i32,
		min_height: i32,
	) -> (Rect, i32, i32) {
		let visible = (area.height() / min_height).max(1);
		let h = if count <= visible {
			min_height
				.max(area.height() / count.max(1))
				.min(min_height + 5)
		} else {
			area.height() / visible
		};
		if count > visible {
			area.bottom = area.top + h * visible;
		}
		self.row_height = h;
		let (r, y) = self.list_step(area, offset, h * count, area.height());
		(r, y, h)
	}

	pub fn snap(&self, offset: i32) -> i32 {
		if self.row_height == 0 || self.max_offset == 0 {
			return offset;
		}
		((offset + self.row_height / 2) / self.row_height * self.row_height).min(self.max_offset)
	}

	pub fn list(&mut self, area: Rect, offset: i32, height: i32) -> (Rect, i32) {
		self.list_step(area, offset, height, (area.height() - 48).max(22))
	}

	pub fn list_step(
		&mut self,
		mut area: Rect,
		offset: i32,
		height: i32,
		step: i32,
	) -> (Rect, i32) {
		self.max_offset = (height - area.height()).max(0);
		let offset = offset.clamp(0, self.max_offset);
		if self.max_offset > 0 {
			area.right -= 46;
			let x = area.right + 2;
			let side = (area.height() / 2).min(44);
			let h = (area.height() - 94).max(0);
			for (y, delta, src) in [(area.top, -step, 25), (area.bottom - side, step, 2)] {
				let button = Rect::sized(x, y, 44, side);
				let pressed = self.hit(button, Action::Scroll(delta));
				let size = (side - 6).min(36);
				self.image(
					centered(button, size, size),
					Art("Conquests/Art/SCROLL.PCX", ""),
					if pressed { 25 } else { 2 },
					src,
					20,
					20,
				);
			}
			self.scroll_area = area;
			// A short rail has too little travel to scrub with a thumb.
			// Show the current page between its arrows. Dragging the
			// list itself still scrolls one row at a time.
			if h + 6 < 44 {
				if h >= 16 {
					let pages = (self.max_offset + step - 1) / step + 1;
					let current = (offset + step - 1) / step + 1;
					if pages <= 99 {
						self.center(
							Rect::sized(x, area.top + 44, 44, h + 6),
							format!("{current}/{pages}"),
							13,
							UMBER,
						);
					}
				}
				return (area, offset);
			}
			self.fill(Rect::sized(x + 19, area.top + 47, 6, h), 0x6a2b1d05);
			let bar = (h * area.height() / height).max(10).min(h);
			let thumb = Rect::sized(
				x + 15,
				area.top + 47 + (h - bar) * offset / self.max_offset,
				14,
				bar,
			);
			let track = Rect::sized(x, area.top + 47, 44, h);
			if h > bar {
				let slide = Rect::sized(x, track.top + bar / 2, 44, h - bar);
				let rail = self.hit(inset(track, 0, -3), Action::Track(slide));
				let grip = self.hit(
					Rect::sized(x, thumb.top, 44, bar),
					Action::Thumb(slide.height()),
				);
				let pressed = rail || grip;
				self.fill(thumb, if pressed { 0xffb78437 } else { 0xff885e24 });
				self.bevel(thumb, 0xffffda8f, 0xff46361c);
			}
		}
		(area, offset)
	}

	pub fn paint(&mut self, area: Rect, paint: Paint) {
		if !area.intersect(self.clip).empty() {
			self.elements.push(Element {
				area,
				clip: self.clip,
				paint,
			});
		}
	}

	pub fn fill(&mut self, area: Rect, color: u32) {
		self.paint(area, Paint::Fill(color));
	}

	pub fn bevel(&mut self, area: Rect, light: u32, dark: u32) {
		self.fill(Rect::sized(area.left, area.top, area.width(), 1), light);
		self.fill(Rect::sized(area.left, area.top, 1, area.height()), light);
		self.fill(
			Rect::sized(area.left, area.bottom - 1, area.width(), 1),
			dark,
		);
		self.fill(
			Rect::sized(area.right - 1, area.top, 1, area.height()),
			dark,
		);
	}

	pub fn image(&mut self, area: Rect, art: Art, x: i32, y: i32, w: i32, h: i32) {
		self.paint(area, Paint::Image(art, Rect::sized(x, y, w, h)));
	}

	pub fn label(
		&mut self,
		area: Rect,
		text: impl Into<Caption>,
		size: i32,
		face: impl Into<Face>,
		color: u32,
		align: Align,
	) {
		self.paint(
			area,
			Paint::Label(
				text.into(),
				TextStyle {
					size,
					face: face.into(),
					color,
					align,
				},
			),
		);
	}

	pub fn center(&mut self, area: Rect, text: impl Into<Caption>, size: i32, color: u32) {
		self.label(area, text, size, true, color, Align::Center);
	}

	pub fn shadow(&mut self, area: Rect, text: &str, size: i32, color: u32, align: Align) {
		self.label(
			Rect::sized(area.left + 1, area.top + 1, area.width(), area.height()),
			text,
			size,
			true,
			BLACK,
			align,
		);
		self.label(area, text, size, true, color, align);
	}

	pub fn tile(&mut self, area: Rect, art: Art, source: Rect) {
		let mut y = area.top;
		while y < area.bottom {
			let h = source.height().min(area.bottom - y);
			let mut x = area.left;
			while x < area.right {
				let w = source.width().min(area.right - x);
				self.image(Rect::sized(x, y, w, h), art, source.left, source.top, w, h);
				x += w;
			}
			y += h;
		}
	}

	fn framed(&mut self, area: Rect, art: Art, source: Rect, border: (i32, i32), size: (i32, i32)) {
		let split = |start, end, edge| [start, start + edge, end - edge, end];
		let sx = split(source.left, source.right, border.0);
		let sy = split(source.top, source.bottom, border.1);
		let dx = split(area.left, area.right, size.0);
		let dy = split(area.top, area.bottom, size.1);
		for i in 0..3 {
			for j in 0..3 {
				let to = Rect::sized(dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]);
				let from = Rect::sized(sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j]);
				if i == 1 && j == 1 {
					self.tile(to, art, from);
				} else {
					self.paint(to, Paint::Image(art, from));
				}
			}
		}
	}

	/// Return the parchment between the scroll's two rods.
	pub fn scroll(&mut self, area: Rect) -> Rect {
		let border = (20, 13);
		self.framed(area, SCROLL, Rect::sized(14, 7, 280, 130), (31, 23), border);
		inset(area, border.0, border.1)
	}

	pub fn paper(&mut self, area: Rect) {
		self.fill(
			Rect::sized(area.left + 3, area.top + 4, area.width(), area.height()),
			0x72000000,
		);
		self.fill(area, 0xfff8ebce);
		self.tile(inset(area, 3, 3), PAPER, Rect::sized(2, 2, 1000, 320));
		self.bevel(area, 0xff1d2010, BLACK);
		self.bevel(inset(area, 1, 1), IVORY, 0xff676140);
		self.bevel(inset(area, 2, 2), 0xff85814c, 0xfff8ebce);
	}

	pub fn jewel(&mut self, area: Rect, selected: bool, pressed: bool) {
		let size = 25.min(area.width()).min(area.height());
		self.image(
			centered(area, size, size),
			GEM,
			if pressed {
				22
			} else if selected {
				43
			} else {
				1
			},
			1,
			20,
			20,
		);
	}

	pub fn picker_arrow(&mut self, area: Rect, size: i32) {
		self.image(
			centered(area, size, size),
			Art("Art/interface/comboButtons.pcx", ""),
			1,
			1,
			19,
			20,
		);
	}

	pub fn count_arrow(&mut self, area: Rect, count: i32) {
		self.center(
			Rect::sized(area.left, area.top, area.width() - 21, area.height()),
			count.to_string(),
			15,
			UMBER,
		);
		let arrow = Rect::sized(area.right - 21, (area.top + area.bottom) / 2 - 12, 21, 24);
		self.image(arrow, CITY_BUTTONS, 44, 1, 42, 46);
	}

	pub fn city_arrow(&mut self, r: Rect, next: bool, pressed: bool) {
		self.image(
			centered(r, 39, 42),
			CITY_BUTTONS,
			if next { 44 } else { 1 },
			if pressed { 97 } else { 1 },
			42,
			46,
		);
	}

	pub fn confirm(&mut self, area: Rect, yes: bool, action: Action) {
		let pressed = self.hit(area, action);
		let x = if yes { 1 } else { 20 } + if pressed { 72 } else { 0 };
		self.image(centered(area, 32, 32), ACCEPT, x, 1, 17, 18);
	}

	pub fn button(&mut self, area: Rect, title: impl Into<Caption>, action: Action) {
		let pressed = self.hit(area, action) && action != Action::None;
		let face = inset(area, 2, 2);
		self.fill(face, INK);
		let r = inset(face, 1, 1);
		self.tile(r, FRAME, Rect::sized(315, 48, 55, 39));
		let (light, dark) = (WHITE, 0xff6a4b22);
		if pressed {
			self.fill(r, 0xc0e79731);
			self.bevel(r, dark, light);
		} else {
			self.fill(r, 0x52e6bf75);
			self.bevel(r, light, dark);
		}
		self.center(
			inset(r, 3, 0),
			title,
			15,
			if action == Action::None {
				0xff84745f
			} else {
				INK
			},
		);
	}
}
