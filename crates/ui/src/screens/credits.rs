//! The credits' screen (`crate::credits::Credits`): its loaded parts let go
//! of, its frames, its input and its end.

use civ3_base::F32;
use civ3_base::symbols::spins;
use civ3_base::text::cstr;
use civ3_base::x86::{divide_error, ftol};
use civ3_core::timer::{Spin, milliseconds, wait_until};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::flc::ByteAt;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Clip, Surface, SurfaceClass, SurfaceOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::text::text_fields::text_close;
use civ3_window::input::show_cursor;

use crate::art_loader::{Art, copy_from, draw_sprite};
use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::credits::{Credits, CreditsEntry};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::message_pump::{flush_paint_messages, pump_keyboard, pump_mouse};
use crate::engine::window::window_helpers::reset_clip;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_credits_art_dir = b"art\\credits\\");
	civ3_base::string!(pub str_credits_background = b"art\\Credits\\credits_BACKGROUND.pcx");
	civ3_base::string!(pub str_credits_bink = b"art\\Credits\\bink64.pcx");
	civ3_base::string!(pub str_credits_complete_back = b"art\\Credits\\Complete_Credit_Back.pcx");
	civ3_base::string!(pub str_credits_file = b"Text\\complete_credits.txt");
	civ3_base::string!(pub str_credits_mss = b"art\\Credits\\mss64.pcx");
	civ3_base::string!(pub str_credits_section = b"CREDITS");
	civ3_base::string!(pub str_credits_xcredit = b"XCREDIT");
}
use source_literals::*;

const first_scrolled: i32 = 0x54;

/// The stages (Credits::stage).
const pictures: i32 = 1;
const scroll_start: i32 = 2;
const scroll: i32 = 3;
const background_fade: i32 = 4;
/// The screen's size, which the scroll is laid out in.
const screen_w: i32 = 0x400;
const screen_h: i32 = 0x300;
/// The pictures' stage: its wait before the first entry, each entry's time
/// and its fade's (all ms), and where each side's picture and lines are.
const first_wait: i32 = 0x800;
const entry_time: i32 = 0x1400;
const fade_time: i32 = 0x800;
const crossfade_end: i32 = 0x1c00;
const left_x: i32 = 0x8b;
const left_y: i32 = 0x78;
const right_x: i32 = 0x2a7;
const right_y: i32 = 0x199;
/// The lines: the first at the far side's x, and its two lines' y.
const text_left_x: i32 = 0x153;
const text_right_x: i32 = 0x2a7;
const text_y: i32 = 0xb4;
const text_second_y: i32 = 0xe6;
const text_side_step: i32 = 0x121;
/// The fonts: the scroll's, an entry's first line's and its second's
/// (font_get's sizes).
const scroll_font: u32 = 0x18;
const first_font: u32 = 0x24;
const second_font: u32 = 0x14;
/// The fade's step (ms) and its share's step; the whole share.
const step_ms: u32 = 0x50;
const fade_step: f64 = 0.0625;
const opaque: f64 = 1.0;
/// A share of the fade by the ms (1/2048), the grey's level by them
/// (255/2048), and its level by a share.
const per_ms: f64 = 0.00048828125;
const grey_per_ms: f64 = 0.12451171875;
const grey_per_share: f64 = 255.0;
/// The grey's levels too dark to draw the lines in.
const darkest: u8 = 0xf;
/// The scroll's clip: the screen but 0x32 at the left and 0x34 at the
/// right.
const clip_left: i32 = 0x32;
const clip_right: i32 = 0x3cc;
/// White, and the empty grey, in RGB555 (the original asks jgl's
/// IsRGB565, which these colours take its 0 for; the clear's black it
/// pushes whatever the answer, 0x004f85b5).
const white: u32 = 0x80007fff;
const black: u32 = 0x80000000;
const none: u32 = 0xffffffff;
/// The sprites' indexes of the lines' logos (Credits::sprites).
const bink_logo: usize = 1;
const mss_logo: usize = 2;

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

/// The global reader's text at the parse position (prefs_value), to its
/// NUL: the line just read.
fn prefs_text(cx: &UiCx<'_>) -> Vec<u8> {
	let ByteAt(at) = cx
		.es
		.prefs_value
		.expect("the start-up's statics point prefs_value into the reader's line");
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
fn image_size(cx: &UiCx<'_>, surface: &Surface) -> (i32, i32) {
	match surface.jgl_surface {
		Some(jgl) => {
			let image = &cx.es.jgl_state.surfaces[jgl];
			(image.get_width() as i32, image.get_height() as i32)
		}
		None => (0, 0),
	}
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<DrawingFontRef>) {
	let es: &civ3_engine::state::EngineState = cx.es;
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_font(es, font, None, None, None);
}

fn colour(cx: &mut UiCx<'_>, id: WindowId, value: u32) {
	SurfaceAt::Form(id).get(cx).set_style0(value, none, 2, 2);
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
	let mut e = credits_mut(cx, id).entries.as_deref_mut();
	for _ in 0..at {
		e = e.and_then(|e| e.next.as_deref_mut());
	}
	e.expect("an entry the list has")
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
		sprite.draw_tinted(
			SurfaceOwner::es(calls),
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
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(credits_vtable);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(credits_part_vtable),
			owner_window: Some(id),
		};
	}

	/// (0x004f7580) Its loaded parts let go of: the lines' blocks, the
	/// sprites of the heap (in the order 0, 2, 1, 3), the pictures'
	/// entries; no lines, and the scroll at its start.
	pub fn free(cx: &mut UiCx<'_>, id: WindowId) {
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
		c.scrolled = first_scrolled;
	}

	/// (0x004f7670) Its form in the middle of the screen, its scroll's
	/// font and line height, and its close button.
	pub fn set_up(cx: &mut UiCx<'_>, id: WindowId) {
		let y = (cx.gs.scenario.screen_height as u32).wrapping_sub(screen_h as u32) as i32 / 2;
		let x = (cx.gs.scenario.screen_width as u32).wrapping_sub(screen_w as u32) as i32 / 2;
		Form::create(cx, id, x, y, screen_w, screen_h, None, 0, None, None, None);
		let c = credits_mut(cx, id);
		c.scrolled = first_scrolled;
		c.ticked = 0;
		let font = font_get(cx, scroll_font as i32, 0);
		credits_mut(cx, id).scroll_font = font;
		let f = &cx.es.fonts[font.expect("the font table has the scroll's font")];
		let extra = f.extra_height;
		let line_height = if extra < 0 {
			f.line_height
		} else {
			f.baseline_height + extra
		};
		credits_mut(cx, id).line_height = line_height;
		let button = credits(cx, id).button_59c.id;
		Button::create_button(cx, button, None, 0, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let sprites = cx.ui.advisor_close_sprites;
		let b = cx.ui.windows.part_mut::<Button>(button);
		for k in 0..3 {
			b.images[k] = Some(sprites[k]);
		}
		cx.es.temp_str.data_mut()[0] = 0;
		let exit = label_text(cx, civ3_game::labels::exit_word);
		cx.es.temp_str.assign(cstr::view(&exit));
		let tip = cx.es.temp_str.view().to_vec();
		Button::set_tooltip(cx, button, Some(&tip));
		dispatch::close(cx, button);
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
		let mut surf = Surface::new(cx);
		let read_pcx = |cx: &mut UiCx<'_>, surf: &mut Surface, name: &[u8]| {
			let path = Art::resolve(cx, name);
			surf.read_pcx(cx, &path, None, 0, 0x100, 1);
		};
		let copy_surface_sized = |cx: &mut UiCx<'_>, surf: &mut Surface, sprite: &mut Sprite| {
			let (w, h) = image_size(cx, surf);
			sprite.copy_surface(cx.es, Some(surf), 0, 0, w, h, 1, 1);
		};
		let load_logo = |cx: &mut UiCx<'_>, surf: &mut Surface, index: usize, name: &[u8]| {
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
		Credits::free(cx, id);

		read_pcx(cx, &mut surf, str_credits_complete_back.get());
		let back = credits(cx, id).sprite_1498.0;
		copy_from(cx, back, &mut surf, 0, 0, screen_w, screen_h, 1, 1);

		read_pcx(cx, &mut surf, str_credits_background.get());
		if credits(cx, id).sprites[0].is_none() {
			let sprite = cx.es.sprites.insert(Sprite::new());
			credits_mut(cx, id).sprites[0] = Some(sprite);
			copy_from(cx, sprite, &mut surf, 0, 0, screen_w, screen_h, 1, 1);
		}

		load_logo(cx, &mut surf, bink_logo, str_credits_bink.get());
		load_logo(cx, &mut surf, mss_logo, str_credits_mss.get());

		let xcredit_path = Art::resolve(cx, str_credits_file.get());
		if !text_open(cx.es, Some(&xcredit_path), Some(str_credits_xcredit.get())) {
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
				cx.es.temp_str.assign(str_credits_art_dir.get());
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

		surf.release_surface(cx.es);

		let credits_path = Art::resolve(cx, str_credits_file.get());
		if !text_open(cx.es, Some(&credits_path), Some(str_credits_section.get())) {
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
				let width = civ3_engine::drawing::DrawingFont::text_width(cx.es, font, &raw) as i32;
				credits_mut(cx, id).max_line_width = if current > width {
					current
				} else {
					civ3_engine::drawing::DrawingFont::text_width(cx.es, font, &raw) as i32
				};
			}
			text_close(cx.es);
		}
		surf.destruct(cx);
	}

	/// (0x004f7d80) A frame of the screen's stage: the pictures' entries
	/// faded in and out at either side with their lines, the scroll of the
	/// credits' lines and their logos, and the background's fade.
	pub fn draw(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let font = |cx: &UiCx<'_>, size: u32| font_get(cx, size as i32, 0);
		let times = |ms: i32, by: f64| f64::from(ms) * by;
		let level = |v: f64| ftol(v) as u8;

		let f = font(cx, scroll_font);
		set_font(cx, id, f);
		colour(cx, id, white);
		let back = credits(cx, id).sprite_1498.0;
		if credits(cx, id).stage == scroll {
			draw_sprite(cx, back, at, 0, 0, None);
		}
		// The first line shown and its y: those scrolled off the top gone.
		let mut y = screen_h - credits(cx, id).scrolled;
		let line_height = credits(cx, id).line_height;
		let mut first = 0;
		if y <= 0u32.wrapping_sub(line_height as u32) as i32 {
			if line_height == 0 {
				divide_error("Credits::draw");
			}
			first = 0u32.wrapping_sub((y / line_height) as u32) as i32;
			y %= line_height;
		}

		if credits(cx, id).stage == pictures {
			draw_sprite(cx, back, at, 0, 0, None);
			let end_pictures = |cx: &mut UiCx<'_>| {
				let c = credits_mut(cx, id);
				c.stage = scroll_start;
				c.started = milliseconds();
			};
			if milliseconds().wrapping_sub(credits(cx, id).started) <= first_wait as u32 {
				return;
			}
			let mut entry = credits(cx, id).entries.is_some().then_some(0);
			let mut n = credits(cx, id).entry_shown;
			while n != 0 {
				let Some(e) = entry else {
					return end_pictures(cx);
				};
				entry = next_entry(cx, id, e);
				n -= 1;
			}
			let Some(mut e) = entry else {
				return end_pictures(cx);
			};
			let shown = credits(cx, id).entry_shown;
			let started = credits(cx, id).started;
			let mut t = milliseconds().wrapping_add(
				0u32.wrapping_sub(first_wait as u32)
					.wrapping_sub((shown as u32).wrapping_mul(entry_time as u32))
					.wrapping_sub(started),
			) as i32;
			if t > crossfade_end {
				let next = next_entry(cx, id, e);
				t -= entry_time;
				credits_mut(cx, id).entry_shown = shown + 1;
				let Some(next) = next else {
					return end_pictures(cx);
				};
				e = next;
			}
			let odd = |cx: &UiCx<'_>| credits(cx, id).entry_shown & 1 != 0;
			// An entry's two lines at its side's place (`near` for the side
			// of the entry shown, else the other); the lines go at the left
			// beside a picture at the right.
			let lines = |cx: &mut UiCx<'_>, e: EntryAt, near: bool| {
				let left = odd(cx) == near;
				let x = if left { text_left_x } else { text_right_x };
				let first_line_font = font(cx, first_font);
				let text = entry_at(cx, id, e).first_line.view().to_vec();
				Surface::draw_text_centered_at_with_font(
					cx,
					at,
					first_line_font,
					&text,
					x as u32,
					(text_y + if left { text_side_step } else { 0 }) as u32,
					text.len() as i32,
				);
				let second_left = odd(cx) == near;
				let second_x = if second_left {
					text_left_x
				} else {
					text_right_x
				};
				let second = font(cx, second_font);
				let line = entry_at(cx, id, e).second_line.view().to_vec();
				Surface::draw_text_centered_at_with_font(
					cx,
					at,
					second,
					&line,
					second_x as u32,
					(text_second_y + if second_left { text_side_step } else { 0 }) as u32,
					line.len() as i32,
				);
			};
			let side_x = |right: bool| if right { right_x } else { left_x };
			let side_y = |right: bool| if right { right_y } else { left_y };
			if t < fade_time {
				// Faded in, at the left whichever entry it is.
				draw_entry_tinted(cx, id, e, left_x, left_y, float_bits(times(t, per_ms)));
				let g = level(times(t, grey_per_ms));
				if g <= darkest {
					return;
				}
				colour(cx, id, grey(g));
				lines(cx, e, true);
				return;
			}
			if t < entry_time {
				let right = odd(cx);
				draw_entry(cx, id, e, side_x(right), side_y(right));
				lines(cx, e, true);
				return;
			}
			// The crossfade: this one out, the next in at the other side.
			let left_ms = crossfade_end - t;
			let out = times(left_ms, per_ms);
			let right = odd(cx);
			draw_entry_tinted(cx, id, e, side_x(right), side_y(right), float_bits(out));
			let g = level(times(left_ms, grey_per_ms));
			if g > darkest {
				colour(cx, id, grey(g));
				lines(cx, e, true);
			}
			let Some(next) = next_entry(cx, id, e) else {
				return;
			};
			let right = !odd(cx);
			draw_entry_tinted(
				cx,
				id,
				next,
				side_x(right),
				side_y(right),
				float_bits(times(t - entry_time, per_ms)),
			);
			let g2 = level((opaque - out) * grey_per_share);
			if g2 <= darkest {
				return;
			}
			colour(cx, id, grey(g2));
			lines(cx, next, false);
			return;
		}
		if credits(cx, id).stage == scroll_start {
			draw_sprite(cx, back, at, 0, 0, None);
			let c = credits_mut(cx, id);
			c.stage = scroll;
			c.started = milliseconds();
			c.scrolled = first_scrolled;
			return;
		}
		if first < credits(cx, id).count {
			let clip = Clip {
				left: clip_left,
				top: 0,
				right: clip_right,
				bottom: screen_h,
			};
			cx.with_surface(at, |calls, s| {
				s.set_clip(SurfaceOwner::es(calls), Some(&clip))
			});
			let mut line = first;
			while y < screen_h {
				if line >= credits(cx, id).count || line < 0 {
					break;
				}
				let text = credits(cx, id).stack[line as usize]
					.clone()
					.unwrap_or_default();
				let text = cstr::view(&text).to_vec();
				let is = |s: &[u8]| text == s;
				if !text.is_empty() && !is(b"$bink") && !is(b"$mss") {
					Surface::draw_text_centered(
						cx,
						at,
						&text,
						0,
						y as u32,
						screen_w as u32,
						text.len() as i32,
					);
				}
				if !text.is_empty() && is(b"$bink") {
					let logo =
						credits(cx, id).sprites[bink_logo].expect("the load makes the logos");
					let x = (screen_w - cx.es.sprites[logo].trimmed_width) / 2;
					let mut sprite = std::mem::take(&mut cx.es.sprites[logo]);
					cx.with_surface(at, |calls, s| {
						sprite.draw_direct(
							SurfaceOwner::es(calls),
							Some(s),
							x as u32,
							y as u32,
							None,
						)
					});
					cx.es.sprites[logo] = sprite;
				}
				if !text.is_empty() && is(b"$mss") {
					let logo = credits(cx, id).sprites[mss_logo].expect("the load makes the logos");
					let x = (screen_w - cx.es.sprites[logo].trimmed_width) / 2;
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
		// set only to 0 and 1 by Credits::run_credits (0x004f8a2b,
		// 0x004f8a55), 2 to 4 here (0x004f84bb, 0x004f84f0, 0x004f8556) and
		// 6 and 7 in those stages (0x004f86bd, 0x004f86f1), never to 5; the
		// object is the global credits, whose address only 0x004f7471,
		// 0x004f7491 and 0x0055057a take. Nor does anything make the fourth
		// sprite (0x004f755a and Credits::free set it to none), which they
		// would draw.
		while show_cursor(false) >= 0 {}
		let button = credits(cx, id).button_59c.id;
		if Window::shown(cx, button) != 0 {
			dispatch::close(cx, button);
		}
		if credits(cx, id).stage == scroll {
			let c = credits_mut(cx, id);
			c.stage = background_fade;
			c.step_time = milliseconds();
			return;
		}
		if credits(cx, id).stage != background_fade {
			return;
		}
		if milliseconds().wrapping_sub(credits(cx, id).step_time) <= step_ms {
			return;
		}
		let alpha = f64::from(credits(cx, id).alpha.get());
		if alpha == fade_step {
			let c = credits_mut(cx, id);
			c.alpha = F32::new(0.0);
			c.done = 1;
			return;
		}
		Form::clear(cx, id, black);
		let amount = credits(cx, id).alpha.stored();
		let mut sprite = std::mem::take(&mut cx.es.sprites[back]);
		cx.with_surface(at, |calls, s| {
			sprite.draw_tinted(SurfaceOwner::es(calls), Some(s), 0, 0, amount, None, 0)
		});
		cx.es.sprites[back] = sprite;
		let c = credits_mut(cx, id);
		c.alpha = F32::new((f64::from(c.alpha.get()) - fade_step) as f32);
		c.step_time = milliseconds();
	}

	/// `void paint()`, slot 0x58 (0x004f89c0): the scroll moved on by an
	/// eighth of a line and a frame drawn, once a stage has begun.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		if credits(cx, id).stage == 0 {
			return;
		}
		let h = Surface::line_height(cx, SurfaceAt::Form(id)) as i32;
		let c = credits_mut(cx, id);
		c.scrolled += h / 8;
		Credits::draw(cx, id);
	}

	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c (0x004f8970):
	/// Escape and Return end it. 1.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		const escape: i32 = 0x1b;
		const enter: i32 = 0xd;
		if key == escape || key == enter {
			credits_mut(cx, id).done = 1;
		}
		1
	}

	/// `uint32_t invoke_button(int32_t)`, slot 0xd4 (0x004f89a0): its close
	/// button (0) ends it; the button's id.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		if button == 0 {
			credits_mut(cx, id).done = 1;
		}
		button as u32
	}

	/// (0x004f8a00) The credits run: set up, shown with its sound, loaded,
	/// opened with its button, and refreshed a tick at a time until it is
	/// done; then its sound, closed, and the main screen and the pointer
	/// shown again.
	pub fn run_credits(cx: &mut UiCx<'_>, id: WindowId) {
		// The sound of its opening and its close, and the time between
		// ticks (ms): a tick comes once more than this passed since the
		// last.
		const whoosh: u32 = 0x15;
		const tick_ms: u32 = 0x32;
		let drain = |cx: &mut UiCx<'_>| {
			pump_mouse(cx);
			pump_keyboard(cx);
			flush_paint_messages(cx);
		};
		Credits::set_up(cx, id);
		Window::show(cx, id);
		civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), whoosh);
		credits_mut(cx, id).done = 0;
		Credits::load(cx, id);
		let c = credits_mut(cx, id);
		c.stage = 0;
		c.alpha = F32::new(1.0);
		window_open(cx, id, 0);
		let button = credits(cx, id).button_59c.id;
		dispatch::open(cx, button, 0);
		let c = credits_mut(cx, id);
		c.stage = pictures;
		c.entry_shown = 0;
		drain(cx);
		let started = milliseconds();
		let c = credits_mut(cx, id);
		c.ticked = started;
		c.started = started;
		while credits(cx, id).done == 0 {
			// The original's own test, after every wait too.
			let ticked = credits(cx, id).ticked;
			if milliseconds().wrapping_sub(ticked) > tick_ms {
				credits_mut(cx, id).ticked = milliseconds();
				dispatch::refresh(cx, id);
				drain(cx);
			} else {
				// The only change from the original, which spins on the
				// clock here (0x004f8a96, 0x004f8ac4) until the test holds.
				let spin = Spin::proven_at(spins::Proven::credits_run_tick.address());
				wait_until(spin, ticked.wrapping_add(tick_ms).wrapping_add(1));
			}
		}
		civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), whoosh);
		dispatch::close(cx, id);
		Form::reset_form(cx, id);
		let main_screen = cx.ui.main_screen.id;
		Window::show(cx, main_screen);
		while show_cursor(true) < 0 {}
	}

	/// Its destructor (0x004f8b20): its vtables, its form reset, then its
	/// members' destructors, the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		Credits::set_class(cx, id);
		Form::reset_form(cx, id);
		cx.engine(|calls, ui| {
			let graphics = calls.es().jgl;
			ui.windows
				.part_mut::<Credits>(id)
				.timer
				.destruct(graphics, calls);
		});
		let c = credits(cx, id);
		let (button_1cf4, surface, form, sprite, button_59c) = (
			c.button_1cf4.id,
			c.surface_1a3c.0,
			c.form_14c4.id,
			c.sprite_1498.0,
			c.button_59c.id,
		);
		Button::destruct(cx, button_1cf4);
		cx.with_surface(SurfaceAt::Engine(surface), |calls, s| s.destruct(calls));
		Form::destruct(cx, form);
		let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
		lent.destruct(cx.es);
		cx.es.sprites[sprite] = lent;
		Button::destruct(cx, button_59c);
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its scalar deleting
	/// destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Credits::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable
	/// (slot 0xc), whose `this` is 0x274 into the form.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Credits::delete_instance(cx, id, flags);
	}
}
