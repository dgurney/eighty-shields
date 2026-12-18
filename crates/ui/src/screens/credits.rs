//! The credits' screen (`crate::credits::Credits`): its loaded parts let go
//! of, its frames, its input and its end.

use civ3_base::F32;
use civ3_base::symbols::spins;
use civ3_base::text::cstr;
use civ3_base::x86::{divide_error, ftol};
use civ3_core::timer::{Spin, milliseconds, wait_until};
use civ3_engine::drawing::FontRef;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::flc::ByteAt;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferClass, BufferOwner, Clip};
use civ3_engine::regions::WindowId;
use civ3_engine::text::text_fields::text_close;
use civ3_window::input::show_cursor;

use crate::art_loader::{Art, copy_from, draw_sprite};
use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::credits::{Credits, CreditsEntry};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::message_pump::{flush_paint_messages, pump_keyboard, pump_mouse};
use crate::engine::window::window_helpers::reset_clip;
use crate::state::UiCx;

mod source_literals {
	pub const STR_CREDITS_ART_DIR: &[u8] = b"art\\credits\\";
	pub const STR_CREDITS_BACKGROUND: &[u8] = b"art\\Credits\\credits_BACKGROUND.pcx";
	pub const STR_CREDITS_BINK: &[u8] = b"art\\Credits\\bink64.pcx";
	pub const STR_CREDITS_COMPLETE_BACK: &[u8] = b"art\\Credits\\Complete_Credit_Back.pcx";
	pub const STR_CREDITS_FILE: &[u8] = b"Text\\complete_credits.txt";
	pub const STR_CREDITS_MSS: &[u8] = b"art\\Credits\\mss64.pcx";
	pub const STR_CREDITS_SECTION: &[u8] = b"CREDITS";
	pub const STR_CREDITS_XCREDIT: &[u8] = b"XCREDIT";
}
use source_literals::*;

const FIRST_SCROLLED: i32 = 0x54;

/// The stages (Credits::stage).
const PICTURES: i32 = 1;
const SCROLL_START: i32 = 2;
const SCROLL: i32 = 3;
const BACKGROUND_FADE: i32 = 4;
/// The screen's size, which the scroll is laid out in.
const SCREEN_W: i32 = 0x400;
const SCREEN_H: i32 = 0x300;
/// The pictures' stage: its wait before the first entry, each entry's time
/// and its fade's (all ms), and where each side's picture and lines are.
const FIRST_WAIT: i32 = 0x800;
const ENTRY_TIME: i32 = 0x1400;
const FADE_TIME: i32 = 0x800;
const CROSSFADE_END: i32 = 0x1c00;
const LEFT_X: i32 = 0x8b;
const LEFT_Y: i32 = 0x78;
const RIGHT_X: i32 = 0x2a7;
const RIGHT_Y: i32 = 0x199;
/// The lines: the first at the far side's x, and its two lines' y.
const TEXT_LEFT_X: i32 = 0x153;
const TEXT_RIGHT_X: i32 = 0x2a7;
const TEXT_Y: i32 = 0xb4;
const TEXT_SECOND_Y: i32 = 0xe6;
const TEXT_SIDE_STEP: i32 = 0x121;
/// The fonts: the scroll's, an entry's first line's and its second's
/// (font_get's sizes).
const SCROLL_FONT: u32 = 0x18;
const FIRST_FONT: u32 = 0x24;
const SECOND_FONT: u32 = 0x14;
/// The fade's step (ms) and its share's step; the whole share.
const STEP_MS: u32 = 0x50;
const FADE_STEP: f64 = 0.0625;
const OPAQUE: f64 = 1.0;
/// A share of the fade by the ms (1/2048), the grey's level by them
/// (255/2048), and its level by a share.
const PER_MS: f64 = 0.00048828125;
const GREY_PER_MS: f64 = 0.12451171875;
const GREY_PER_SHARE: f64 = 255.0;
/// The grey's levels too dark to draw the lines in.
const DARKEST: u8 = 0xf;
/// The scroll's clip: the screen but 0x32 at the left and 0x34 at the
/// right.
const CLIP_LEFT: i32 = 0x32;
const CLIP_RIGHT: i32 = 0x3cc;
/// White, and the empty grey, in RGB555 (the original asks jgl's
/// `JGLSys::screen_mask`, which these colours take its 0 for; the clear's black it
/// pushes whatever the answer, 0x004f85b5).
const WHITE: u32 = 0x80007fff;
const BLACK: u32 = 0x80000000;
const NONE: u32 = 0xffffffff;
/// The sprites' indexes of the lines' logos (Credits::sprites).
const BINK_LOGO: usize = 1;
const MSS_LOGO: usize = 2;

/// A grey of `level` (0 to 255) in RGB555.
fn grey(level: u8) -> u32 {
	let v = u32::from(level >> 3);
	0x80000000 | v << 10 | v << 5 | v
}

/// A float's bits, as the original pushes a float argument.
fn float_bits(v: f64) -> u32 {
	(v as f32).to_bits()
}

fn credits<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Credits {
	cx.ui.windows.part::<Credits>(id)
}

fn credits_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Credits {
	cx.ui.windows.part_mut::<Credits>(id)
}

/// A label's text, empty where the labels have none.
fn label_text(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// The global reader's text at the parse position (prefs_line_cursor), to its
/// NUL: the line just read.
fn prefs_text(cx: &UiCx<'_>) -> Vec<u8> {
	let ByteAt(at) = cx
		.es
		.prefs_line_cursor
		.expect("the start-up's statics point prefs_line_cursor into the reader's line");
	let line = cx
		.es
		.text_reader
		.line
		.as_deref()
		.expect("the global reader has its line from its static constructor");
	cstr::view(&line[at as usize..]).to_vec()
}

/// A sprite of the heap deleted (its scalar deleting destructor, 1).
fn delete_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef) {
	if let Some(mut s) = cx.es.sprites.remove(sprite) {
		s.destruct(cx.es);
	}
}

/// The width and height of a frame's surface's image, 0 without one.
fn image_size(cx: &UiCx<'_>, surface: &Buffer) -> (i32, i32) {
	match surface.jgl_buffer {
		Some(jgl) => {
			let image = &cx.es.jgl_state.surfaces[jgl];
			(image.width() as i32, image.height() as i32)
		}
		None => (0, 0),
	}
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<FontRef>) {
	let es: &civ3_engine::state::EngineState = cx.es;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_font(es, font, None, None, None);
}

fn colour(cx: &mut UiCx<'_>, id: WindowId, value: u32) {
	SurfaceAt::Form(id)
		.get(cx)
		.set_text_color(value, NONE, 2, 2);
}

/// The place of an entry in the pictures' list (Credits::entries), the
/// first 0, where the original holds the entry's address.
type EntryAt = usize;

/// The entry at `at` in the pictures' list.
fn entry_at<'a>(cx: &'a UiCx<'_>, id: WindowId, at: EntryAt) -> &'a CreditsEntry {
	let mut e = credits(cx, id).entries.as_deref();
	for _ in 0..at {
		e = e.and_then(|e| e.next.as_deref());
	}
	e.expect("an entry the list has")
}

fn entry_at_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId, at: EntryAt) -> &'a mut CreditsEntry {
	let mut credits = credits_mut(cx, id).entries.as_deref_mut();
	for _ in 0..at {
		credits = credits.and_then(|e| e.next.as_deref_mut());
	}
	credits.expect("an entry the list has")
}

/// The entry after the one at `at`, if it has one.
fn next_entry(cx: &UiCx<'_>, id: WindowId, at: EntryAt) -> Option<EntryAt> {
	entry_at(cx, id, at).next.is_some().then_some(at + 1)
}

/// An entry's sprite drawn tinted on the screen's surface, lent out of its
/// entry for the draw.
fn draw_entry_tinted(cx: &mut UiCx<'_>, id: WindowId, at: EntryAt, x: i32, y: i32, amount: u32) {
	let mut sprite = std::mem::take(&mut entry_at_mut(cx, id, at).sprite);
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		sprite.draw_translucent(
			BufferOwner::es(calls),
			Some(s),
			x as u32,
			y as u32,
			amount,
			None,
			0,
		)
	});
	entry_at_mut(cx, id, at).sprite = sprite;
}

fn draw_entry(cx: &mut UiCx<'_>, id: WindowId, at: EntryAt, x: i32, y: i32) {
	let mut sprite = std::mem::take(&mut entry_at_mut(cx, id, at).sprite);
	crate::art_loader::draw_held(
		cx,
		&mut sprite,
		SurfaceAt::Form(id),
		x as u32,
		y as u32,
		None,
	);
	entry_at_mut(cx, id, at).sprite = sprite;
}

impl Credits {
	/// The screen's vtables, as its destructor writes them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(CREDITS_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(CREDITS_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// (0x004f7580) Its loaded parts let go of: the lines' blocks, the
	/// sprites of the heap (in the order 0, 2, 1, 3), the pictures'
	/// entries; no lines, and the scroll at its start.
	pub fn unload(cx: &mut UiCx<'_>, id: WindowId) {
		let c = credits_mut(cx, id);
		for line in c.stack.iter_mut() {
			*line = None;
		}
		for k in [0, 2, 1, 3] {
			if let Some(sprite) = credits(cx, id).sprites[k] {
				delete_sprite(cx, sprite);
				credits_mut(cx, id).sprites[k] = None;
			}
		}
		while let Some(mut gone) = credits_mut(cx, id).entries.take() {
			credits_mut(cx, id).entries = gone.next.take();
			gone.sprite.destruct(cx.es);
		}
		let c = credits_mut(cx, id);
		c.count = 0;
		c.scrolled = FIRST_SCROLLED;
	}

	/// (0x004f7670) Its form in the middle of the screen, its scroll's
	/// font and line height, and its close button.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let y = (cx.gs.scenario.screen_height as u32).wrapping_sub(SCREEN_H as u32) as i32 / 2;
		let x = (cx.gs.scenario.screen_width as u32).wrapping_sub(SCREEN_W as u32) as i32 / 2;
		GraphicWindow::init(cx, id, x, y, SCREEN_W, SCREEN_H, None, 0, None, None, None);
		let c = credits_mut(cx, id);
		c.scrolled = FIRST_SCROLLED;
		c.ticked = 0;
		let font = font_get(cx, SCROLL_FONT as i32, 0);
		credits_mut(cx, id).scroll_font = font;
		let f = &cx.es.fonts[font.expect("the font table has the scroll's font")];
		let extra = f.extra_height;
		let line_height = if extra < 0 {
			f.line_height
		} else {
			f.baseline_height + extra
		};
		credits_mut(cx, id).line_height = line_height;
		let button = credits(cx, id).exit_button.id;
		FlatButton::create_button(cx, button, None, 0, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let sprites = cx.ui.advisor_close_sprites;
		let b = cx.ui.windows.part_mut::<FlatButton>(button);
		for k in 0..3 {
			b.images[k] = Some(sprites[k]);
		}
		cx.es.temp_str.data_mut()[0] = 0;
		let exit = label_text(cx, civ3_game::labels::EXIT_WORD);
		cx.es.temp_str.assign(cstr::view(&exit));
		let tip = cx.es.temp_str.view().to_vec();
		FlatButton::set_bubble_text(cx, button, Some(&tip));
		dispatch::hide(cx, button);
		let font = credits(cx, id).scroll_font;
		set_font(cx, id, font);
	}

	/// (0x004f77b0) Its art (art\Credits\) and its texts
	/// (Text\complete_credits.txt): the scroll's background, the
	/// background and the two logos, the pictures' entries of XCREDIT
	/// ("first line;second line;picture"), and the lines of CREDITS with
	/// the widest's width.
	pub fn load(cx: &mut UiCx<'_>, id: WindowId) {
		// Its frame's surface (at esp+0x1c, entry_esp-0x2c4).
		let mut surf = Buffer::new(cx);
		let read_pcx = |cx: &mut UiCx<'_>, surf: &mut Buffer, name: &[u8]| {
			let path = Art::resolve(cx, name);
			surf.load_pcx(cx, &path, None, 0, 0x100, 1);
		};
		let copy_surface_sized = |cx: &mut UiCx<'_>, surf: &mut Buffer, sprite: &mut Sprite| {
			let (w, h) = image_size(cx, surf);
			sprite.extract_private_palette(cx.es, Some(surf), 0, 0, w, h, 1, 1);
		};
		let load_logo = |cx: &mut UiCx<'_>, surf: &mut Buffer, index: usize, name: &[u8]| {
			read_pcx(cx, surf, name);
			if credits(cx, id).sprites[index].is_some() {
				return;
			}
			let sprite = cx.es.sprites.insert(Sprite::new());
			credits_mut(cx, id).sprites[index] = Some(sprite);
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			copy_surface_sized(cx, surf, &mut lent);
			cx.es.sprites[sprite] = lent;
		};

		// The entries of a load before are let go of without their blocks
		// freed, as the original drops its list's head before its free.
		let c = credits_mut(cx, id);
		c.count = 0;
		c.entries = None;
		Credits::unload(cx, id);

		read_pcx(cx, &mut surf, STR_CREDITS_COMPLETE_BACK);
		let back = credits(cx, id).scroll_background.0;
		copy_from(cx, back, &mut surf, 0, 0, SCREEN_W, SCREEN_H, 1, 1);

		read_pcx(cx, &mut surf, STR_CREDITS_BACKGROUND);
		if credits(cx, id).sprites[0].is_none() {
			let sprite = cx.es.sprites.insert(Sprite::new());
			credits_mut(cx, id).sprites[0] = Some(sprite);
			copy_from(cx, sprite, &mut surf, 0, 0, SCREEN_W, SCREEN_H, 1, 1);
		}

		load_logo(cx, &mut surf, BINK_LOGO, STR_CREDITS_BINK);
		load_logo(cx, &mut surf, MSS_LOGO, STR_CREDITS_MSS);

		let xcredit_path = Art::resolve(cx, STR_CREDITS_FILE);
		if !text_open(cx.es, Some(&xcredit_path), Some(STR_CREDITS_XCREDIT)) {
			let mut tail: Option<EntryAt> = None;
			loop {
				// A section that runs to the file's end ends there, where
				// the original's next read gives none, which it reads
				// through.
				let Some(line) = text_read_line(cx.es).map(<[u8]>::to_vec) else {
					break;
				};
				let line = cstr::view(&line).to_vec();
				if line.first().copied().unwrap_or(0) == 0 {
					break;
				}
				if line[0] == b'#' {
					break;
				}
				let Some(first_sep) = line.iter().position(|&b| b == b';') else {
					break;
				};
				let first_line = &line[..first_sep];
				let rest = &line[first_sep + 1..];
				let Some(second_sep) = rest.iter().position(|&b| b == b';') else {
					break;
				};
				let second_line = &rest[..second_sep];
				let art_name = &rest[second_sep + 1..];

				cx.es.temp_str.data_mut()[0] = 0;
				cx.es.temp_str.assign(STR_CREDITS_ART_DIR);
				cx.es.temp_str.append(art_name);
				let name = cx.es.temp_str.view().to_vec();
				read_pcx(cx, &mut surf, &name);

				let mut e = Box::new(CreditsEntry {
					sprite: Sprite::new(),
					..CreditsEntry::default()
				});
				e.first_line.assign(first_line);
				e.second_line.assign(second_line);
				copy_surface_sized(cx, &mut surf, &mut e.sprite);
				e.next = None;
				let at = match tail {
					Some(tail) if credits(cx, id).entries.is_some() => {
						entry_at_mut(cx, id, tail).next = Some(e);
						tail + 1
					}
					_ => {
						credits_mut(cx, id).entries = Some(e);
						0
					}
				};
				tail = Some(at);
			}
		}

		surf.close(cx.es);

		let credits_path = Art::resolve(cx, STR_CREDITS_FILE);
		if !text_open(cx.es, Some(&credits_path), Some(STR_CREDITS_SECTION)) {
			credits_mut(cx, id).max_line_width = 0;
			loop {
				// The section's end without its '#' ends it at the file's
				// end, as for XCREDIT.
				let Some(line) = text_read_line(cx.es) else {
					break;
				};
				if line.first().copied() == Some(b'#') {
					break;
				}
				let raw = prefs_text(cx);
				let count = credits(cx, id).count;
				// The lines past the stack's 0x200, of an edited file, are
				// read and kept nowhere, where the original writes their
				// blocks past it.
				if count as u32 as usize >= credits(cx, id).stack.len() {
					continue;
				}
				credits_mut(cx, id).stack[count as usize] = Some(raw.clone());
				credits_mut(cx, id).count = count + 1;
				// The original's max() macro (0x004f7d00 to 0x004f7d3a)
				// measures the line a second time where the widest so far
				// is not wider.
				let font = credits(cx, id)
					.scroll_font
					.expect("the set-up gives the scroll its font");
				let current = credits(cx, id).max_line_width;
				let width = civ3_engine::drawing::Font::width(cx.es, font, &raw) as i32;
				credits_mut(cx, id).max_line_width = if current > width {
					current
				} else {
					civ3_engine::drawing::Font::width(cx.es, font, &raw) as i32
				};
			}
			text_close(cx.es);
		}
		surf.destruct(cx);
	}

	/// (0x004f7d80) A frame of the screen's stage: the pictures' entries
	/// faded in and out at either side with their lines, the scroll of the
	/// credits' lines and their logos, and the background's fade.
	pub fn draw_credits(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let font = |cx: &UiCx<'_>, size: u32| font_get(cx, size as i32, 0);
		let times = |ms: i32, by: f64| f64::from(ms) * by;
		let level = |v: f64| ftol(v) as u8;

		let f = font(cx, SCROLL_FONT);
		set_font(cx, id, f);
		colour(cx, id, WHITE);
		let back = credits(cx, id).scroll_background.0;
		if credits(cx, id).stage == SCROLL {
			draw_sprite(cx, back, at, 0, 0, None);
		}
		// The first line shown and its y: those scrolled off the top gone.
		let mut y = SCREEN_H - credits(cx, id).scrolled;
		let line_height = credits(cx, id).line_height;
		let mut first = 0;
		if y <= 0u32.wrapping_sub(line_height as u32) as i32 {
			if line_height == 0 {
				divide_error("Credits::draw_credits");
			}
			first = 0u32.wrapping_sub((y / line_height) as u32) as i32;
			y %= line_height;
		}

		if credits(cx, id).stage == PICTURES {
			draw_sprite(cx, back, at, 0, 0, None);
			let end_pictures = |cx: &mut UiCx<'_>| {
				let c = credits_mut(cx, id);
				c.stage = SCROLL_START;
				c.started = milliseconds();
			};
			if milliseconds().wrapping_sub(credits(cx, id).started) <= FIRST_WAIT as u32 {
				return;
			}
			let mut entry = credits(cx, id).entries.is_some().then_some(0);
			let mut n = credits(cx, id).entry_shown;
			while n != 0 {
				let Some(current_entry) = entry else {
					return end_pictures(cx);
				};
				entry = next_entry(cx, id, current_entry);
				n -= 1;
			}
			let Some(mut current_entry) = entry else {
				return end_pictures(cx);
			};
			let shown = credits(cx, id).entry_shown;
			let started = credits(cx, id).started;
			let mut elapsed = milliseconds().wrapping_add(
				0u32.wrapping_sub(FIRST_WAIT as u32)
					.wrapping_sub((shown as u32).wrapping_mul(ENTRY_TIME as u32))
					.wrapping_sub(started),
			) as i32;
			if elapsed > CROSSFADE_END {
				let next = next_entry(cx, id, current_entry);
				elapsed -= ENTRY_TIME;
				credits_mut(cx, id).entry_shown = shown + 1;
				let Some(next) = next else {
					return end_pictures(cx);
				};
				current_entry = next;
			}
			let odd = |cx: &UiCx<'_>| credits(cx, id).entry_shown & 1 != 0;
			// An entry's two lines at its side's place (`near` for the side
			// of the entry shown, else the other); the lines go at the left
			// beside a picture at the right.
			let lines = |cx: &mut UiCx<'_>, e: EntryAt, near: bool| {
				let left = odd(cx) == near;
				let x = if left { TEXT_LEFT_X } else { TEXT_RIGHT_X };
				let first_line_font = font(cx, FIRST_FONT);
				let text = entry_at(cx, id, e).first_line.view().to_vec();
				Buffer::draw_text_centered_at_with_font(
					cx,
					at,
					first_line_font,
					&text,
					x as u32,
					(TEXT_Y + if left { TEXT_SIDE_STEP } else { 0 }) as u32,
					text.len() as i32,
				);
				let second_left = odd(cx) == near;
				let second_x = if second_left {
					TEXT_LEFT_X
				} else {
					TEXT_RIGHT_X
				};
				let second = font(cx, SECOND_FONT);
				let line = entry_at(cx, id, e).second_line.view().to_vec();
				Buffer::draw_text_centered_at_with_font(
					cx,
					at,
					second,
					&line,
					second_x as u32,
					(TEXT_SECOND_Y + if second_left { TEXT_SIDE_STEP } else { 0 }) as u32,
					line.len() as i32,
				);
			};
			let side_x = |right: bool| if right { RIGHT_X } else { LEFT_X };
			let side_y = |right: bool| if right { RIGHT_Y } else { LEFT_Y };
			if elapsed < FADE_TIME {
				// Faded in, at the left whichever entry it is.
				draw_entry_tinted(
					cx,
					id,
					current_entry,
					LEFT_X,
					LEFT_Y,
					float_bits(times(elapsed, PER_MS)),
				);
				let g = level(times(elapsed, GREY_PER_MS));
				if g <= DARKEST {
					return;
				}
				colour(cx, id, grey(g));
				lines(cx, current_entry, true);
				return;
			}
			if elapsed < ENTRY_TIME {
				let right = odd(cx);
				draw_entry(cx, id, current_entry, side_x(right), side_y(right));
				lines(cx, current_entry, true);
				return;
			}
			// The crossfade: this one out, the next in at the other side.
			let left_ms = CROSSFADE_END - elapsed;
			let out = times(left_ms, PER_MS);
			let right = odd(cx);
			draw_entry_tinted(
				cx,
				id,
				current_entry,
				side_x(right),
				side_y(right),
				float_bits(out),
			);
			let g = level(times(left_ms, GREY_PER_MS));
			if g > DARKEST {
				colour(cx, id, grey(g));
				lines(cx, current_entry, true);
			}
			let Some(next) = next_entry(cx, id, current_entry) else {
				return;
			};
			let right = !odd(cx);
			draw_entry_tinted(
				cx,
				id,
				next,
				side_x(right),
				side_y(right),
				float_bits(times(elapsed - ENTRY_TIME, PER_MS)),
			);
			let g2 = level((OPAQUE - out) * GREY_PER_SHARE);
			if g2 <= DARKEST {
				return;
			}
			colour(cx, id, grey(g2));
			lines(cx, next, false);
			return;
		}
		if credits(cx, id).stage == SCROLL_START {
			draw_sprite(cx, back, at, 0, 0, None);
			let c = credits_mut(cx, id);
			c.stage = SCROLL;
			c.started = milliseconds();
			c.scrolled = FIRST_SCROLLED;
			return;
		}
		if first < credits(cx, id).count {
			let clip = Clip {
				left: CLIP_LEFT,
				top: 0,
				right: CLIP_RIGHT,
				bottom: SCREEN_H,
			};
			cx.with_surface(at, |calls, s| {
				s.set_clip(BufferOwner::es(calls), Some(&clip))
			});
			let mut line = first;
			while y < SCREEN_H {
				if line >= credits(cx, id).count || line < 0 {
					break;
				}
				let text = credits(cx, id).stack[line as usize]
					.clone()
					.unwrap_or_default();
				let text = cstr::view(&text).to_vec();
				let is = |s: &[u8]| text == s;
				if !text.is_empty() && !is(b"$bink") && !is(b"$mss") {
					Buffer::draw_text_centered(
						cx,
						at,
						&text,
						0,
						y as u32,
						SCREEN_W as u32,
						text.len() as i32,
					);
				}
				if !text.is_empty() && is(b"$bink") {
					let logo =
						credits(cx, id).sprites[BINK_LOGO].expect("the load makes the logos");
					let x = (SCREEN_W - cx.es.sprites[logo].trimmed_width) / 2;
					let mut sprite = std::mem::take(&mut cx.es.sprites[logo]);
					cx.with_surface(at, |calls, s| {
						sprite.draw_254(BufferOwner::es(calls), Some(s), x as u32, y as u32, None)
					});
					cx.es.sprites[logo] = sprite;
				}
				if !text.is_empty() && is(b"$mss") {
					let logo = credits(cx, id).sprites[MSS_LOGO].expect("the load makes the logos");
					let x = (SCREEN_W - cx.es.sprites[logo].trimmed_width) / 2;
					draw_sprite(cx, logo, at, x as u32, y as u32, None);
				}
				y += credits(cx, id).line_height;
				line += 1;
			}
			reset_clip(cx, at);
			return;
		}
		// Every line has gone up: the pointer hidden, the button closed, and
		// the background faded out. The original's stages 5 to 7 after it
		// (the fourth sprite faded in, held and faded out, 0x004f8617 to
		// 0x004f87ec) are left out, as no state reaches them: the stage is
		// set only to 0 and 1 by Credits::show (0x004f8a2b,
		// 0x004f8a55), 2 to 4 here (0x004f84bb, 0x004f84f0, 0x004f8556) and
		// 6 and 7 in those stages (0x004f86bd, 0x004f86f1), never to 5; the
		// object is the global credits, whose address only 0x004f7471,
		// 0x004f7491 and 0x0055057a take. Nor does anything make the fourth
		// sprite (0x004f755a and Credits::unload set it to none), which they
		// would draw.
		while show_cursor(false) >= 0 {}
		let button = credits(cx, id).exit_button.id;
		if Window::shown(cx, button) != 0 {
			dispatch::hide(cx, button);
		}
		if credits(cx, id).stage == SCROLL {
			let c = credits_mut(cx, id);
			c.stage = BACKGROUND_FADE;
			c.step_time = milliseconds();
			return;
		}
		if credits(cx, id).stage != BACKGROUND_FADE {
			return;
		}
		if milliseconds().wrapping_sub(credits(cx, id).step_time) <= STEP_MS {
			return;
		}
		let alpha = f64::from(credits(cx, id).alpha.get());
		if alpha == FADE_STEP {
			let c = credits_mut(cx, id);
			c.alpha = F32::new(0.0);
			c.done = 1;
			return;
		}
		GraphicWindow::fill(cx, id, BLACK);
		let amount = credits(cx, id).alpha.stored();
		let mut sprite = std::mem::take(&mut cx.es.sprites[back]);
		cx.with_surface(at, |calls, s| {
			sprite.draw_translucent(BufferOwner::es(calls), Some(s), 0, 0, amount, None, 0)
		});
		cx.es.sprites[back] = sprite;
		let c = credits_mut(cx, id);
		c.alpha = F32::new((f64::from(c.alpha.get()) - FADE_STEP) as f32);
		c.step_time = milliseconds();
	}

	/// `void on_redraw()`, slot 0x58 (0x004f89c0): the scroll moved on by an
	/// eighth of a line and a frame drawn, once a stage has begun.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		if credits(cx, id).stage == 0 {
			return;
		}
		let h = Buffer::line_height(cx, SurfaceAt::Form(id)) as i32;
		let c = credits_mut(cx, id);
		c.scrolled += h / 8;
		Credits::draw_credits(cx, id);
	}

	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c (0x004f8970):
	/// Escape and Return end it. 1.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		const ESCAPE: i32 = 0x1b;
		const ENTER: i32 = 0xd;
		if key == ESCAPE || key == ENTER {
			credits_mut(cx, id).done = 1;
		}
		1
	}

	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4 (0x004f89a0): its close
	/// button (0) ends it; the button's id.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		if button == 0 {
			credits_mut(cx, id).done = 1;
		}
		button as u32
	}

	/// (0x004f8a00) The credits run: set up, shown with its sound, loaded,
	/// opened with its button, and refreshed a tick at a time until it is
	/// done; then its sound, closed, and the main screen and the pointer
	/// shown again.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		// The sound of its opening and its close, and the time between
		// ticks (ms): a tick comes once more than this passed since the
		// last.
		const WHOOSH: u32 = 0x15;
		const TICK_MS: u32 = 0x32;
		let drain = |cx: &mut UiCx<'_>| {
			pump_mouse(cx);
			pump_keyboard(cx);
			flush_paint_messages(cx);
		};
		Credits::init(cx, id);
		Window::set_default_focus(cx, id);
		civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), WHOOSH);
		credits_mut(cx, id).done = 0;
		Credits::load(cx, id);
		let c = credits_mut(cx, id);
		c.stage = 0;
		c.alpha = F32::new(1.0);
		window_show(cx, id, 0);
		let button = credits(cx, id).exit_button.id;
		dispatch::show(cx, button, 0);
		let c = credits_mut(cx, id);
		c.stage = PICTURES;
		c.entry_shown = 0;
		drain(cx);
		let started = milliseconds();
		let c = credits_mut(cx, id);
		c.ticked = started;
		c.started = started;
		while credits(cx, id).done == 0 {
			// The original's own test, after every wait too.
			let ticked = credits(cx, id).ticked;
			if milliseconds().wrapping_sub(ticked) > TICK_MS {
				credits_mut(cx, id).ticked = milliseconds();
				dispatch::redraw(cx, id);
				drain(cx);
			} else {
				// The only change from the original, which spins on the
				// clock here (0x004f8a96, 0x004f8ac4) until the test holds.
				let spin = Spin::proven_at(spins::Proven::CREDITS_RUN_TICK.address());
				wait_until(spin, ticked.wrapping_add(TICK_MS).wrapping_add(1));
			}
		}
		civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), WHOOSH);
		dispatch::hide(cx, id);
		GraphicWindow::close(cx, id);
		let main_screen = cx.ui.console.id;
		Window::set_default_focus(cx, main_screen);
		while show_cursor(true) < 0 {}
	}

	/// Its destructor (0x004f8b20): its vtables, its form reset, then its
	/// members' destructors, the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		Credits::set_class(cx, id);
		GraphicWindow::close(cx, id);
		cx.engine(|calls, ui| {
			let graphics = calls.es().jgl;
			ui.windows
				.part_mut::<Credits>(id)
				.timer
				.destruct(graphics, calls);
		});
		let c = credits(cx, id);
		let (unused_button, surface, form, sprite, exit_button) = (
			c.unused_button.id,
			c.unused_surface.0,
			c.unused_form.id,
			c.scroll_background.0,
			c.exit_button.id,
		);
		FlatButton::destruct(cx, unused_button);
		cx.with_surface(SurfaceAt::Engine(surface), |calls, s| s.destruct(calls));
		GraphicWindow::destruct(cx, form);
		let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
		lent.destruct(cx.es);
		cx.es.sprites[sprite] = lent;
		FlatButton::destruct(cx, exit_button);
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its scalar deleting
	/// destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		Credits::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable
	/// (slot 0xc), whose `this` is 0x274 into the form.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		Credits::delete_instance(cx, id, free);
	}
}
