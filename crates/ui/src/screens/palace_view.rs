//! The palace's view (`crate::palace_view`): its lifetime, its load and
//! unload, its paint and input, its showing, and the network's message of a
//! level built.

use civ3_engine::files::text_open;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferClass, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_fields::{text_read_field, text_read_number};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::net::message::{MessageHead, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;
use civ3_game::state::{labels, player, player_mut, scenario};

use crate::art_loader::{copy_from, destruct_sprite, draw_sprite, release_sprite};
use crate::controls::FlatButton;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::main::main_screen::frame_popup;
use crate::palace_view::{PalaceIndex, PalaceMessage, PalacePlace, PalaceView};
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;

mod source_literals {
	pub const STR_PALACE_INSTRUCTIONS: &[u8] = b"PALACE_INSTRUCTIONS";
	pub const STR_PALACE_VIEW_TXT: &[u8] = b"text\\PalaceView.txt";
	pub const STR_PV_SPRITE_XLOCS: &[u8] = b"PV_SPRITE_XLOCS";
	pub const STR_PV_SPRITE_YLOCS: &[u8] = b"PV_SPRITE_YLOCS";
}
use source_literals::*;

/// The parts to choose's colour where there is none.
const NO_PART: u32 = 0xff;
/// A style's most parts, and its button's pictures.
const PARTS_MOST: i32 = 32;
const PICTURES_PER_STYLE: u32 = 3;
// The sounds played (play_civ_sound's interface sounds): the close
// button's, a style's button's, a part under the mouse that may be built and
// a level built.
const SOUND_CLOSE: u32 = 1;
const SOUND_STYLE: u32 = 0x1c;
const SOUND_HOVER: u32 = 0x12;
const SOUND_BUILD: u32 = 0x1d;
// The keys that close it, and the range of its switch over them
// (0x0057c7c8): Return to F11.
const KEY_RETURN: i32 = 0xd;
const KEY_ESCAPE: i32 = 0x1b;
const KEY_F1: i32 = 0x70;
const KEY_F8: i32 = 0x77;
const KEY_F10: i32 = 0x79;
const KEY_F11: i32 = 0x7a;
/// A player's flag that PALACE_INSTRUCTIONS has been shown to it.
const INSTRUCTIONS_SHOWN: u32 = 0x80;
/// The label of each style's button's tooltip (its name, "Native American
/// Architecture" first).
const STYLE_LABELS: u32 = 0x7f4;
// The pictures' and the buttons' places on the picture, and the size of the
// close button.
const CLOSE_X: i32 = 0x3cc;
const CLOSE_Y: i32 = 0xf;
const CLOSE_SIZE: i32 = 0x2a;
const STYLE_X: i32 = 0x1d6;
const STYLE_STEP: i32 = 0x6c;
const STYLE_Y: i32 = 0x2af;
/// The shade of the part under the mouse: Sprite::draw_translucent's 0.75f, as
/// its bits.
const HOVER_SHADE: u32 = 0x3f40_0000;
/// Each style's sections in Text\PalaceView.txt, by style.
const STYLE_NAMES: [&[u8]; PalaceView::STYLES as usize] = [
	b"AMERICAN",
	b"EUROPEAN",
	b"MEDITERRANEAN",
	b"MIDEAST",
	b"ASIAN",
];
const ART_FOLDER: &[u8] = b"art\\PalaceView\\";

fn view<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a PalaceView {
	cx.ui.windows.part::<PalaceView>(id)
}

fn view_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut PalaceView {
	cx.ui.windows.part_mut::<PalaceView>(id)
}

fn screen_w(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_width
}

fn screen_h(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_height
}

fn picture_size(cx: &UiCx<'_>, id: WindowId) -> (i32, i32) {
	let s = &cx.es.sprites[view(cx, id).picture.0];
	(s.width, s.height)
}

/// The picture's place on the screen: centred.
fn left_of(cx: &UiCx<'_>, id: WindowId) -> i32 {
	(screen_w(cx) - picture_size(cx, id).0) / 2
}

fn top_of(cx: &UiCx<'_>, id: WindowId) -> i32 {
	(screen_h(cx) - picture_size(cx, id).1) / 2
}

/// The palace the view shows.
fn palace_of<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a civ3_game::palace::Palace {
	let PalaceIndex(index) = view(cx, id).palace.expect("the view shows a palace");
	&cx.gs.palaces[index as usize]
}

fn palace_of_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut civ3_game::palace::Palace {
	let PalaceIndex(index) = view(cx, id).palace.expect("the view shows a palace");
	&mut cx.gs.palaces[index as usize]
}

/// The style shown's count of parts, read by the style whatever it is, as
/// the original's; a style outside the five has none, where the original
/// reads the fields beside the counts.
fn count_of_style(view: &PalaceView) -> i32 {
	usize::try_from(view.style)
		.ok()
		.and_then(|s| view.part_counts.get(s).copied())
		.unwrap_or(0)
}

/// The prerequisite slots for part `i` of the current style, when in range:
/// the original allows one past the style's count and reads past the style's
/// array there, which we treat as absent (`None`).
fn needs_of(view: &PalaceView, i: i32) -> Option<u32> {
	let style = usize::try_from(view.style).ok()?;
	let needs = view.part_needs.get(style)?.as_ref()?;
	needs.get(usize::try_from(i).ok()?).copied()
}

/// The sprite of part `i` of `style`, where the style has it.
fn sprite_of(view: &PalaceView, style: i32, i: i32) -> Option<SpriteRef> {
	let sprites = view
		.style_sprites
		.get(usize::try_from(style).ok()?)?
		.as_ref()?;
	sprites.get(usize::try_from(i).ok()?).copied()
}

/// A part's place on the picture, where the view has it.
fn place(view: &PalaceView, i: i32) -> Option<PalacePlace> {
	view.places.as_ref()?.get(usize::try_from(i).ok()?).copied()
}

/// Whether the style shown's part `i` may be built: not built, within the
/// style's count (the original allows one past it), and every place it needs
/// built.
fn may_build(view: &PalaceView, built: u32, i: i32) -> bool {
	if built & (1u32 << (i as u32 & 31)) != 0 {
		return false;
	}
	if i < 0 || i > count_of_style(view) {
		return false;
	}
	let Some(needs) = needs_of(view, i) else {
		return false;
	};
	needs & built == needs
}

/// A sprite of the engine's arena drawn keyed, its pixels in `key`, on the
/// surface at `at`.
fn draw_keyed(cx: &mut UiCx<'_>, sprite: SpriteRef, at: SurfaceAt, x: u32, y: u32, key: u32) {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| match at {
			SurfaceAt::Engine(surface) => calls.with_surface(surface, |calls, dest| {
				s.draw_mono(calls, Some(dest), x, y, key, None)
			}),
			SurfaceAt::Form(form) => {
				let dest = &ui.windows.part::<GraphicWindow>(form).surface;
				s.draw_mono(calls, Some(dest), x, y, key, None)
			}
		})
	});
}

/// A sprite of the engine's arena drawn tinted on the surface at `at`.
fn draw_tinted(cx: &mut UiCx<'_>, sprite: SpriteRef, at: SurfaceAt, x: u32, y: u32, amount: u32) {
	cx.with_surface(at, |calls, dest| {
		let es = calls.es();
		let mut lent = std::mem::take(&mut es.sprites[sprite]);
		lent.draw_translucent(es, Some(dest), x, y, amount, None, 0);
		es.sprites[sprite] = lent;
	});
}

/// The view's surface of the parts to choose's pixel at (x, y).
fn pixel_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	let surface = view(cx, id).surface.0;
	cx.with_surface(SurfaceAt::Engine(surface), |calls, s| {
		s.get_pixel(calls.es(), x as u32, y as u32)
	}) as i32
}

/// The close button made at its box, with the exit cross's pictures.
fn make_close_button(cx: &mut UiCx<'_>, id: WindowId) {
	let (button, b) = {
		let view_data = view(cx, id);
		(view_data.close_button.id, view_data.close_box)
	};
	FlatButton::create_button(
		cx,
		button,
		None,
		PalaceView::CLOSE_ID,
		b[0],
		b[1],
		b[2] - b[0],
		b[3] - b[1],
		Some(id),
		0,
	);
	let images = cx.ui.exit_x_sprites.map(Some);
	cx.ui.windows.part_mut::<FlatButton>(button).images = images;
}

/// The palace's view drawn with the parts its palace may build next, where
/// it has levels to build: its surface cleared (to colour 0xff), then each
/// part of the style shown that is not built at its place and whose places
/// to be built first all are, at its place on the picture, which is centred
/// on the screen. The style and the palace are read anew for each part, and
/// the style's arrays by it whatever it is, as the original's.
fn draw_choices(cx: &mut UiCx<'_>, id: WindowId) {
	let (sw, sh) = (screen_w(cx), screen_h(cx));
	let (pw, ph) = picture_size(cx, id);
	let (ox, oy) = ((sw - pw) / 2, (sh - ph) / 2);
	if palace_of(cx, id).levels_to_build == 0 {
		return;
	}
	let surface = view(cx, id).surface.0;
	cx.with_surface(SurfaceAt::Engine(surface), |calls, s| {
		s.fill(calls.es(), 0, 0, sw as u32, sh as u32, NO_PART);
	});
	let mut i = 0;
	while i < count_of_style(view(cx, id)) {
		let count = count_of_style(view(cx, id));
		let built = palace_of(cx, id).built;
		let k = i;
		i += 1;
		if built & (1u32 << (k as u32 & 31)) != 0 || k < 0 || k > count {
			continue;
		}
		let view_data = view(cx, id);
		let Some(needs) = needs_of(view_data, k) else {
			continue;
		};
		if needs & built != needs {
			continue;
		}
		let (Some(p), Some(sprite)) = (
			place(view_data, k),
			sprite_of(view_data, view_data.style, k),
		) else {
			continue;
		};
		draw_keyed(
			cx,
			sprite,
			SurfaceAt::Engine(surface),
			(p.x + ox) as u32,
			(p.y + oy) as u32,
			k as u32,
		);
	}
}

/// `name` as the scenario resolves it.
fn resolve(cx: &mut UiCx<'_>, name: &[u8]) -> Vec<u8> {
	Scenario::resolve(&mut cx.rules(), name, true).to_vec()
}

/// A section of Text\PalaceView.txt opened: whether it was.
fn open(cx: &mut UiCx<'_>, key: &[u8]) -> bool {
	let path = resolve(cx, STR_PALACE_VIEW_TXT);
	!text_open(cx.es, Some(&path), Some(key))
}

/// A picture read into the surface and copied into `sprite`: whether it
/// was read.
fn read_picture(
	cx: &mut UiCx<'_>,
	pictures: &mut Buffer,
	name: &[u8],
	sprite: SpriteRef,
	checked: bool,
) -> bool {
	let path = resolve(cx, name);
	let status = pictures.load_pcx(cx, &path, None, 0, 0x100, 1);
	if checked && status != 0 {
		return false;
	}
	let (mut w, mut h) = (0, 0);
	if let Some(jgl) = pictures.jgl_buffer {
		h = cx.es.jgl_state.surfaces[jgl].height();
		if let Some(again) = pictures.jgl_buffer {
			w = cx.es.jgl_state.surfaces[again].width();
		}
	}
	copy_from(cx, sprite, pictures, 0, 0, w as i32, h as i32, 1, 1);
	true
}

/// The next line's first field, as a path under art\PalaceView\.
fn read_path(cx: &mut UiCx<'_>) -> Vec<u8> {
	civ3_engine::files::text_read_line(cx.es);
	let field = text_read_field(cx.es).unwrap_or_default().to_vec();
	let mut name = civ3_base::FixedString::<0x104>::new();
	name.assign(ART_FOLDER);
	name.append(civ3_base::text::cstr::view(&field));
	name.view().to_vec()
}

fn name_of(a: &[u8], b: &[u8]) -> Vec<u8> {
	let mut name = civ3_base::FixedString::<0x104>::new();
	name.assign(a);
	name.append(b);
	name.view().to_vec()
}

impl PalaceView {
	/// (0x0057b540) The style none, so that the next showing takes the
	/// screen player's.
	pub fn reset_style(&mut self) {
		self.style = -1;
	}

	/// (0x0057b550) Its surface of the parts to choose made at the screen's
	/// size and filled with 0xff, its window the screen's size, its picture
	/// (art\PalaceView\bkgr.pcx) read, and of each style from
	/// Text\PalaceView.txt its parts' sprites (PVFNAME_), the places each
	/// needs built first (PVRULES_, a string of 0 and 1 a part) and its
	/// button's three pictures (PVICONS_); then the parts' places
	/// (PV_SPRITE_XLOCS and _YLOCS) and its close button at the picture's
	/// top right. 0, or 1 where its window, a section, a picture or a line
	/// is missing or wrong, which leaves what was read so far. Its locals
	/// that the original passes on: the surface each picture is read into
	/// (made here, before the helpers that use it; the original makes it
	/// just after them, which only defines them), and the window's
	/// rectangle.
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let mut pictures = Buffer::new(cx);
		let result = PalaceView::load_into(cx, id, &mut pictures);
		pictures.destruct(cx);
		result
	}

	fn load_into(cx: &mut UiCx<'_>, id: WindowId, pictures: &mut Buffer) -> i32 {
		// A failed load's result.
		const FAILED: i32 = 1;
		view_mut(cx, id).loaded = 0;
		let (sw, sh) = (screen_w(cx), screen_h(cx));
		let surface = view(cx, id).surface.0;
		cx.with_surface(SurfaceAt::Engine(surface), |calls, s| {
			s.init(calls, sw as u32, sh as u32, 8, 1, 0);
		});
		let (w, h) = (screen_w(cx), screen_h(cx));
		cx.with_surface(SurfaceAt::Engine(surface), |calls, s| {
			s.fill(calls.es(), 0, 0, w as u32, h as u32, NO_PART);
		});
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: screen_w(cx),
			bottom: screen_h(cx),
		};
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return FAILED;
		}
		// The background's read is not checked.
		let picture = view(cx, id).picture.0;
		read_picture(
			cx,
			pictures,
			&name_of(ART_FOLDER, b"bkgr.pcx"),
			picture,
			false,
		);
		let (ox, oy) = (left_of(cx, id), top_of(cx, id));
		view_mut(cx, id).most_parts = 0;
		for k in 0..PalaceView::STYLES as usize {
			if !open(cx, &name_of(b"PVFNAME_", STYLE_NAMES[k])) {
				return FAILED;
			}
			civ3_engine::files::text_read_line(cx.es);
			let mut count = text_read_number(cx.es) as i32;
			if count > PARTS_MOST {
				count = PARTS_MOST;
			}
			let v = view_mut(cx, id);
			if v.most_parts < count {
				v.most_parts = count;
			}
			// new[]'s array of sprites, each constructed.
			let n = count.max(0) as usize;
			let sprites: Vec<SpriteRef> = (0..n)
				.map(|_| cx.es.sprites.insert(Sprite::new()))
				.collect();
			let v = view_mut(cx, id);
			v.style_sprites[k] = Some(sprites.clone());
			v.part_counts[k] = count;
			v.part_needs[k] = Some(vec![0; n]);
			for &sprite in &sprites {
				let name = read_path(cx);
				if !read_picture(cx, pictures, &name, sprite, true) {
					return FAILED;
				}
			}
			if !open(cx, &name_of(b"PVRULES_", STYLE_NAMES[k])) {
				return FAILED;
			}
			for i in 0..n {
				view_mut(cx, id).part_needs[k].as_mut().expect("its needs")[i] = 0;
				civ3_engine::files::text_read_line(cx.es);
				let field = text_read_field(cx.es).unwrap_or_default().to_vec();
				let digits = civ3_base::text::cstr::view(&field);
				if digits.len() as i32 != count {
					return FAILED;
				}
				for (j, &digit) in digits.iter().enumerate() {
					if digit != b'0' && digit != b'1' {
						return FAILED;
					}
					if digit == b'1' {
						view_mut(cx, id).part_needs[k].as_mut().expect("its needs")[i] |=
							1u32 << (j as u32 & 31);
					}
				}
			}
			if !open(cx, &name_of(b"PVICONS_", STYLE_NAMES[k])) {
				return FAILED;
			}
			for j in 0..PICTURES_PER_STYLE {
				let name = read_path(cx);
				let sprite =
					view(cx, id).style_pictures[(PICTURES_PER_STYLE * k as u32 + j) as usize].0;
				if !read_picture(cx, pictures, &name, sprite, true) {
					return FAILED;
				}
			}
		}
		let most = view(cx, id).most_parts.max(0) as usize;
		view_mut(cx, id).places = Some(vec![PalacePlace::default(); most]);
		if !open(cx, STR_PV_SPRITE_XLOCS) {
			return FAILED;
		}
		for i in 0..most {
			civ3_engine::files::text_read_line(cx.es);
			let x = text_read_number(cx.es) as i32;
			view_mut(cx, id).places.as_mut().expect("its places")[i].x = x;
			if x < 0 {
				return FAILED;
			}
		}
		if !open(cx, STR_PV_SPRITE_YLOCS) {
			return FAILED;
		}
		for i in 0..most {
			civ3_engine::files::text_read_line(cx.es);
			let y = text_read_number(cx.es) as i32;
			view_mut(cx, id).places.as_mut().expect("its places")[i].y = y;
			if y < 0 {
				return FAILED;
			}
		}
		view_mut(cx, id).loaded = 1;
		pictures.close(cx.es);
		let v = view_mut(cx, id);
		v.close_box[0] = ox + CLOSE_X;
		v.close_box[1] = oy + CLOSE_Y;
		v.close_box[2] = v.close_box[0] + CLOSE_SIZE;
		v.close_box[3] = v.close_box[1] + CLOSE_SIZE;
		make_close_button(cx, id);
		0
	}

	/// (0x0057bff0) What the load made let go of, and the form reset.
	pub fn close_art(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = view(cx, id).surface.0;
		cx.with_surface(SurfaceAt::Engine(surface), |calls, s| {
			s.close(calls.es());
		});
		let close = view(cx, id).close_button.id;
		dispatch::reset(cx, close);
		let picture = view(cx, id).picture.0;
		release_sprite(cx, picture);
		for k in 0..PalaceView::STYLES as usize {
			let sprites = view(cx, id).style_sprites[k].clone();
			let count = view(cx, id).part_counts[k];
			if let Some(sprites) = &sprites {
				for &sprite in sprites.iter().take(count.max(0) as usize) {
					release_sprite(cx, sprite);
				}
				// The sprites' new[]'s array: its vector deleting destructor,
				// with delete[]'s flags: each sprite destroyed, the last
				// first, and the array freed.
				for &sprite in sprites.iter().rev() {
					destruct_sprite(cx, sprite);
					cx.es.sprites.remove(sprite);
				}
			}
			let v = view_mut(cx, id);
			v.style_sprites[k] = None;
			v.part_needs[k] = None;
			v.part_counts[k] = 0;
			for j in 0..PICTURES_PER_STYLE {
				let sprite =
					view(cx, id).style_pictures[(PICTURES_PER_STYLE * k as u32 + j) as usize].0;
				release_sprite(cx, sprite);
			}
		}
		GraphicWindow::close(cx, id);
	}

	/// (0x0057c0d0, its slot 0x58) Its paint: unless it loaded, closed;
	/// else the picture centred on the screen, the parts built at their
	/// places in their styles, the part under the mouse shaded over its
	/// place where it may be built, the close button made; with levels to
	/// build and places left, the styles' buttons made (the style shown's
	/// pictured as pressed) and the first time for the screen player
	/// PALACE_INSTRUCTIONS on a game popup on the frame; else the styles'
	/// buttons closed.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let (ox, oy) = (left_of(cx, id), top_of(cx, id));
		if view(cx, id).loaded == 0 {
			dispatch::hide(cx, id);
			return;
		}
		let surface = SurfaceAt::Form(id);
		let picture = view(cx, id).picture.0;
		draw_sprite(cx, picture, surface, ox as u32, oy as u32, None);
		for i in 0..PARTS_MOST {
			let palace = palace_of(cx, id);
			if palace.built & (1u32 << (i as u32 & 31)) == 0 {
				continue;
			}
			// The style's sprites by the part's style, whatever it is, as
			// the original reads them; a style or a part the view has no
			// sprite of (a palace of other data files) draws nothing, where
			// the original reads past the view's arrays.
			let style = palace.parts[i as usize];
			let view_data = view(cx, id);
			let (Some(sprite), Some(p)) = (sprite_of(view_data, style, i), place(view_data, i))
			else {
				continue;
			};
			draw_sprite(
				cx,
				sprite,
				surface,
				(p.x + ox) as u32,
				(p.y + oy) as u32,
				None,
			);
		}
		if cx.ui.phone.is_some() && palace_of(cx, id).levels_to_build > 0 {
			// A finger has no hover. Show the first available part until
			// the player picks one, with a separate confirmation to build.
			let choices = Self::choices(cx, id);
			if !choices.contains(&view(cx, id).hover) {
				view_mut(cx, id).hover = choices.first().copied().unwrap_or(-1);
			}
		}
		if palace_of(cx, id).levels_to_build != 0 && count_of_style(view(cx, id)) > 0 {
			let mut i = 0;
			while i < count_of_style(view(cx, id)) {
				let k = i;
				i += 1;
				let built = palace_of(cx, id).built;
				let view_data = view(cx, id);
				if !may_build(view_data, built, k) || view_data.hover != k {
					continue;
				}
				let (Some(sprite), Some(p)) = (
					sprite_of(view_data, view_data.style, k),
					place(view_data, k),
				) else {
					continue;
				};
				draw_tinted(
					cx,
					sprite,
					surface,
					(p.x + ox) as u32,
					(p.y + oy) as u32,
					HOVER_SHADE,
				);
			}
		}
		make_close_button(cx, id);
		let close = view(cx, id).close_button.id;
		dispatch::redraw(cx, close);
		let palace = palace_of(cx, id);
		if palace.levels_to_build == 0 || palace.levels_built >= view(cx, id).most_parts {
			for k in 0..PalaceView::STYLES as usize {
				let button = view(cx, id).style_buttons[k].id;
				dispatch::hide(cx, button);
			}
			return;
		}
		for k in 0..PalaceView::STYLES {
			let button = view(cx, id).style_buttons[k as usize].id;
			let pictures: [SpriteRef; 3] = std::array::from_fn(|j| {
				view(cx, id).style_pictures[(PICTURES_PER_STYLE * k + j as u32) as usize].0
			});
			let (w, h) = {
				let up = &cx.es.sprites[pictures[0]];
				(up.width, up.height)
			};
			let (x, y) = (ox + STYLE_X + STYLE_STEP * k as i32, oy + STYLE_Y);
			FlatButton::create_button(cx, button, None, k as i32, x, y, w, h, Some(id), 0);
			let label = labels::get(cx.gs, cx.es, STYLE_LABELS + 4 * k).map(<[u8]>::to_vec);
			FlatButton::set_bubble_text(cx, button, label.as_deref());
			let images = if view(cx, id).style == k as i32 {
				[pictures[2]; 3]
			} else {
				[pictures[0], pictures[1], pictures[1]]
			};
			cx.ui.windows.part_mut::<FlatButton>(button).images = images.map(Some);
			dispatch::redraw(cx, button);
		}
		let viewer = cx.ui.screen_player();
		if player(cx.gs, viewer as u32).flags & INSTRUCTIONS_SHOWN != 0 {
			return;
		}
		if palace_of(cx, id).levels_to_build == 0 {
			return;
		}
		// Its local that the original passes on: the game popup of the
		// instructions.
		frame_popup(cx, |cx, popup| {
			crate::net::popup_text::set_base_script_text(cx, popup, STR_PALACE_INSTRUCTIONS, 0);
			crate::popup::BasePopup::exec(cx, popup, 0, None);
		});
		let again = cx.ui.screen_player();
		let leader = player_mut(cx.gs, again as u32);
		leader.flags |= INSTRUCTIONS_SHOWN;
	}

	/// (0x0057ca80, its slot 0x6c) The pointer at (x, y): the part to
	/// choose under it, its sound where it may be built and the view
	/// repainted, where it changed.
	pub fn hover_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let was = view(cx, id).hover;
		let mut hover = pixel_at(cx, id, x, y);
		if hover == NO_PART as i32 {
			hover = -1;
		}
		view_mut(cx, id).hover = hover;
		if was == hover {
			return;
		}
		// The sound of a part under the mouse, where its file is loaded (the
		// interface sound's inner object's slot 0x60): none without an inner
		// object.
		let sound = cx.gs.interface_sounds[SOUND_HOVER as usize];
		if civ3_engine::audio::SoundProxy::is_loaded(cx.es, sound) != 0 {
			let palace = palace_of(cx, id);
			let (built, levels) = (palace.built, palace.levels_to_build);
			if may_build(view(cx, id), built, view(cx, id).hover) && levels != 0 {
				play_civ_sound(&mut cx.rules(), SOUND_HOVER);
			}
		}
		dispatch::redraw(cx, id);
	}

	/// (0x0057c990, its slot 0x74) A click at (x, y): on the part under the
	/// mouse, with levels to build, a level built there in the style shown
	/// (and told the other players in a network game); its parts to choose
	/// drawn anew and the view repainted.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if pixel_at(cx, id, x, y) != view(cx, id).hover {
			return;
		}
		Self::build(cx, id, Some((x, y)));
	}

	pub(crate) fn choices(cx: &UiCx<'_>, id: WindowId) -> Vec<i32> {
		let form = view(cx, id);
		if form.loaded == 0 || form.palace.is_none() {
			return Vec::new();
		}
		let p = palace_of(cx, id);
		if p.levels_to_build == 0 || p.levels_built >= form.most_parts {
			return Vec::new();
		}
		(0..count_of_style(form))
			.filter(|&i| {
				may_build(form, p.built, i)
					&& sprite_of(form, form.style, i).is_some()
					&& place(form, i).is_some()
			})
			.collect()
	}

	pub(crate) fn confirm(cx: &mut UiCx<'_>, id: WindowId) {
		if Self::choices(cx, id).contains(&view(cx, id).hover) {
			Self::build(cx, id, None);
		}
	}

	fn build(cx: &mut UiCx<'_>, id: WindowId, pointer: Option<(i32, i32)>) {
		if palace_of(cx, id).levels_to_build != 0 {
			play_civ_sound(&mut cx.rules(), SOUND_BUILD);
		}
		let (style, part) = {
			let view_data = view(cx, id);
			(view_data.style, view_data.hover)
		};
		let palace = palace_of_mut(cx, id);
		if palace.levels_to_build != 0 {
			palace.levels_to_build -= 1;
			// The part under the mouse: a pixel of the parts to choose, which
			// draw_choices draws only for parts below 32.
			palace.parts[(part as u32 & 31) as usize] = style;
			palace.built |= 1u32 << (part as u32 & 31);
			palace.levels_built += 1;
		}
		if is_multiplayer(cx.gs) {
			let p = palace_of(cx, id);
			let (achievements, parts, offered, built_levels, built) = (
				p.achievements,
				p.parts,
				p.levels_offered,
				p.levels_built,
				p.built,
			);
			let screen_player = cx.ui.screen_player();
			mp_send_palace_upgrade(
				cx,
				screen_player,
				achievements,
				&parts,
				offered,
				built_levels,
				built,
			);
		}
		draw_choices(cx, id);
		let hover = pointer.map_or(-1, |(x, y)| pixel_at(cx, id, x, y));
		view_mut(cx, id).hover = hover;
		dispatch::redraw(cx, id);
	}

	/// (0x0057c7c0, its slot 0x8c) A key: Return and Escape close it, as
	/// do F1 to F8, F10 and F11, which it keeps to post on as it closes; 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		let kept = (KEY_F1..=KEY_F8).contains(&key) || key == KEY_F10 || key == KEY_F11;
		if key == KEY_RETURN || key == KEY_ESCAPE || kept {
			PalaceView::close_art(cx, id);
			dispatch::hide(cx, id);
			if kept {
				view_mut(cx, id).pending_key = key;
			}
		}
		1
	}

	/// (0x0057c750, its slot 0xd4) A button: the close button's sound and
	/// the view unloaded and closed; a style's, its sound and the style
	/// shown, with its parts to choose drawn and the view repainted where
	/// it has levels to build.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == PalaceView::CLOSE_ID {
			play_civ_sound(&mut cx.rules(), SOUND_CLOSE);
			PalaceView::close_art(cx, id);
			dispatch::hide(cx, id);
			return;
		}
		if button < 0 || button >= PalaceView::STYLES as i32 {
			return;
		}
		play_civ_sound(&mut cx.rules(), SOUND_STYLE);
		view_mut(cx, id).style = button;
		if palace_of(cx, id).levels_to_build == 0 {
			return;
		}
		draw_choices(cx, id);
		dispatch::redraw(cx, id);
	}

	/// (0x0057c8a0) The view of `palace`, shown and run: the right-click
	/// menu dismissed first in a network game, the screen player's culture
	/// group's style the first time, the view loaded and, where it loaded,
	/// its parts to choose drawn and the view opened and run; then a key
	/// that closed it posted on to the game's window.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, palace: i32) {
		let menu = cx.ui.right_click_menu.id;
		if is_multiplayer(cx.gs) && Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		let v = view_mut(cx, id);
		v.pending_key = 0;
		v.palace = Some(PalaceIndex(palace));
		if view(cx, id).style == -1 {
			let viewer = cx.ui.screen_player();
			let race = player(cx.gs, viewer as u32).race;
			let group = scenario::civilization(cx.gs, race).culture_group;
			view_mut(cx, id).style = group;
		}
		if PalaceView::load_art(cx, id) == 0 {
			draw_choices(cx, id);
			window_show(cx, id, 0);
			close_popups(cx, false);
			dispatch::set_modal(cx, id, 0, None, None);
		}
		let key = view(cx, id).pending_key;
		if key != 0 {
			civ3_window::post_key_down(key as u32);
			view_mut(cx, id).pending_key = 0;
		}
	}

	/// The view's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(PALACE_VIEW_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(PALACE_VIEW_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its constructor (0x0057b2c0): its form's and its members': its close
	/// button, its five styles' buttons and fifteen pictures, its picture
	/// and its surface of the parts to choose.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		PalaceView::set_class(cx, id);
		let (close, buttons, pictures, picture, surface) = {
			let view_data = view(cx, id);
			(
				view_data.close_button.id,
				view_data.style_buttons.map(|b| b.id),
				view_data.style_pictures,
				view_data.picture,
				view_data.surface,
			)
		};
		FlatButton::construct(cx, close);
		for button in buttons {
			FlatButton::construct(cx, button);
		}
		for sprite in pictures.iter().chain([&picture]) {
			cx.es.sprites[sprite.0] = Sprite::new();
		}
		let made = Buffer::new(cx);
		cx.es.surfaces[surface.0] = made;
	}

	/// Its destructor (0x0057b3a0): each style's sprites (their new[]'s
	/// array's vector deleting destructor) and places to build first, the
	/// places, then its members' destructors, the last first, the close
	/// button's inlined.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		PalaceView::set_class(cx, id);
		for k in 0..PalaceView::STYLES as usize {
			if let Some(sprites) = view_mut(cx, id).style_sprites[k].take() {
				for &sprite in sprites.iter().rev() {
					destruct_sprite(cx, sprite);
					cx.es.sprites.remove(sprite);
				}
			}
			view_mut(cx, id).part_needs[k] = None;
		}
		view_mut(cx, id).places = None;
		let (close, buttons, pictures, picture, surface) = {
			let view_data = view(cx, id);
			(
				view_data.close_button.id,
				view_data.style_buttons.map(|b| b.id),
				view_data.style_pictures,
				view_data.picture,
				view_data.surface,
			)
		};
		cx.with_surface(SurfaceAt::Engine(surface.0), |calls, s| s.destruct(calls));
		destruct_sprite(cx, picture.0);
		for sprite in pictures.iter().rev() {
			destruct_sprite(cx, sprite.0);
		}
		for button in buttons.into_iter().rev() {
			FlatButton::destruct(cx, button);
		}
		FlatButton::destruct(cx, close);
		GraphicWindow::destruct(cx, id);
	}

	/// Its scalar deleting destructor, slot 0 of its vtable: its
	/// destructor, and its storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		PalaceView::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The same from its surface's (slot 0xc), which `this` 0x274 into the
	/// form is.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		PalaceView::delete_instance(cx, id, free);
	}
}

/// The global view's destroyer at exit (0x0057b2b0), which
/// palace_view_initialize registers.
pub fn palace_view_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.palace_view.id;
	PalaceView::destruct(cx, id);
}

/// (0x00475830) The network object's message of a player's palace
/// (PalaceView::click's level built), to all, where the connection is up.
/// Its local that the original passes on: the message, its head made and
/// its fields the palace's. Its kind, which the maker stores in the head
/// (0x0049b007), is none of those the original's switch (0x004758aa)
/// sends in any state of the connection.
#[allow(clippy::too_many_arguments)]
pub fn mp_send_palace_upgrade(
	cx: &mut UiCx<'_>,
	player: i32,
	achievements: u32,
	parts: &[i32; 32],
	levels_offered: i32,
	levels_built: i32,
	built: u32,
) {
	let depth = <PalaceMessage as civ3_base::layout::OriginalLayout>::LAYOUT.size;
	let mut head = MessageHead::default();
	crate::net::message::make(cx, &mut head, PalaceMessage::KIND, depth, 0, TO_ALL);
	// The message's body past its head: the player (0x30), the
	// achievements (0x34), the parts (0x38), the levels offered (0xb8) and
	// built (0xbc), and the built mask (0xc0).
	let mut body = Vec::with_capacity((depth - 0x30) as usize);
	body.extend_from_slice(&player.to_le_bytes());
	body.extend_from_slice(&achievements.to_le_bytes());
	for part in parts {
		body.extend_from_slice(&part.to_le_bytes());
	}
	body.extend_from_slice(&levels_offered.to_le_bytes());
	body.extend_from_slice(&levels_built.to_le_bytes());
	body.extend_from_slice(&built.to_le_bytes());
	if cx.gs.mp_peer.started() {
		crate::net::layer_state::message_send(cx, 0, &mut head, &body, 8);
	}
}
