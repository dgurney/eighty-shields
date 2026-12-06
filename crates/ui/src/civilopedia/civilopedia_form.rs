//! The Civilopedia's form: moving among the entries and in the history,
//! its paint and its alphabet, its keys, clicks, pointer and buttons, its
//! close, and its constructor and destructors.

use civ3_base::literals::source::str_mouseoverleft;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Surface, SurfaceClass, SurfaceOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_at;
use civ3_game::audio_policy::play_sound_effect;

use crate::civilopedia::civilopedia_entry::civilopedia_first_letter;
use crate::civilopedia::{Civilopedia, CivilopediaEntry, CivilopediaStepRef, Entry};
use crate::civilopedia_page::label;
use crate::controls::Button;
use crate::controls::list_box::list_box_selected_id;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::popup::GamePopup;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

civ3_base::literal!(civilopedia_kind_backgrounds: [i32; 17] = [0, 4, 4, 4, 6, 7, 1, 5, 3, 2, 7, 7, 0, 0, 0, 0, 0]);

// The labels the form draws.
/// "CIVILOPEDIA"
const title_label: u32 = 0x590;
/// "Invalid Entry"
const invalid_entry_label: u32 = 0x5d8;
/// "Effects"
const effects_label: u32 = 0x5e4;
/// "Previous"
const previous_label: u32 = 0x5e8;
/// "More"
const more_label: u32 = 0x4a0;

// The cursors: the arrow and the hand.
const arrow_cursor: i32 = 0x7f00;
const hand_cursor: i32 = 0x7f89;

fn form<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Civilopedia {
	cx.ui.windows.part::<Civilopedia>(id)
}
fn form_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Civilopedia {
	cx.ui.windows.part_mut::<Civilopedia>(id)
}

/// The section of an entry's kind: the index for the invalid entry's.
fn section_of(kind: i32) -> u32 {
	const sections: [u32; 13] = [
		Civilopedia::concepts,
		Civilopedia::bonus_resources,
		Civilopedia::luxury_resources,
		Civilopedia::strategic_resources,
		Civilopedia::governments,
		Civilopedia::improvements,
		Civilopedia::advances,
		Civilopedia::worker_jobs,
		Civilopedia::terrains,
		Civilopedia::units,
		Civilopedia::great_wonders,
		Civilopedia::small_wonders,
		Civilopedia::tribes,
	];
	sections
		.get(kind as u32 as usize)
		.copied()
		.unwrap_or(Civilopedia::everything)
}

/// The alphabet's letter at a point, and whether the point is on it (0
/// off it): four letters of 20 pixels in a row of 32. Those past 'Z' are of
/// its last row's empty places.
fn letter_at(x: i32, y: i32) -> (i8, bool) {
	let on = (0x224..0x274).contains(&x) && y - 0x77 >= 0x109 && y - 0x77 < 0x1e9;
	let letter = if on {
		((y - 0x180) / 32 * 4 + (x - 0x224) / 20 + i32::from(b'A')) as i8
	} else {
		0
	};
	(letter, on)
}

/// The lit letter put out, and the alphabet shown again.
fn unlight(cx: &mut UiCx<'_>, id: WindowId) {
	if form(cx, id).hover_letter == -1 {
		return;
	}
	form_mut(cx, id).hover_letter = -1;
	Civilopedia::draw_alphabet(cx, id);
	Form::blit(cx, id);
}

/// A step of the history taken, where there is one.
fn go(cx: &mut UiCx<'_>, id: WindowId, step: Option<CivilopediaStepRef>) {
	let Some(step) = step else {
		return;
	};
	let pedia = form_mut(cx, id);
	pedia.step = Some(step);
	let entry = pedia.steps[step].entry;
	Civilopedia::show_entry(cx, id, entry, 0);
}

/// The history's step's next and previous.
fn step_links(
	cx: &UiCx<'_>,
	id: WindowId,
) -> (Option<CivilopediaStepRef>, Option<CivilopediaStepRef>) {
	let pedia = form(cx, id);
	let step = &pedia.steps[pedia.step.expect("the history's step")];
	(step.next, step.previous)
}

/// The window's identity: its class's vtables.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(civilopedia_vtable);
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: civ3_base::vtable!(civilopedia_surface_vtable),
		owner_window: Some(id),
	};
}

/// A sprite of the engine's arena drawn at (x, y) of the form.
fn draw(cx: &mut UiCx<'_>, id: WindowId, sprite: SpriteRef, x: u32, y: u32) {
	crate::art_loader::draw_sprite(cx, sprite, SurfaceAt::Form(id), x, y, None);
}

impl Civilopedia {
	/// The next entry of the shown one's kind, around from the last to the
	/// first (0x004cbe90); the main section for none shown, and nothing
	/// from the main section.
	pub fn next(cx: &mut UiCx<'_>, id: WindowId) {
		let mut i = form(cx, id).current;
		if i == -1 {
			let main = form(cx, id).section(Civilopedia::main);
			Civilopedia::show_entry(cx, id, main, 1);
			return;
		}
		let pedia = form(cx, id);
		let kind = pedia.entry(i).entry().kind;
		if kind == CivilopediaEntry::main_section {
			return;
		}
		loop {
			i += 1;
			if i == pedia.count {
				i = 0;
			}
			if pedia.entry(i).entry().kind == kind {
				break;
			}
		}
		Civilopedia::show_entry(cx, id, i, 1);
	}

	/// The section the shown entry is of (0x004cbf00): an entry's section's
	/// head, a resources' head's resources, and from a head, none shown or
	/// an invalid entry the main section or the index.
	pub fn up(cx: &mut UiCx<'_>, id: WindowId) {
		let pedia = form(cx, id);
		let mut section = Civilopedia::main;
		if pedia.current != -1 {
			let kind = pedia.entry(pedia.current).entry().kind;
			if kind == CivilopediaEntry::resource_section {
				section = Civilopedia::resources;
			} else if kind != CivilopediaEntry::section && kind != CivilopediaEntry::main_section {
				section = section_of(kind);
			}
		}
		let head = pedia.section(section);
		Civilopedia::show_entry(cx, id, head, 1);
	}

	/// Slot 0x58: its own drawing. Its background (by the shown entry's
	/// kind, the first on a second page), its title, its alphabet, its
	/// buttons (the arrows lit only where they lead somewhere), and the
	/// entry's page with the button of its second page where it has a
	/// description; "Invalid Entry" for none shown.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		cx.with_surface(surface, |calls, s| s.reset_links(calls));
		let clear = match cx.ui.windows.part::<Form>(id).surface.jgl_surface {
			Some(graphics) => cx.es.jgl_state.surfaces[graphics].get_clear_colour(),
			None => 0xff,
		};
		Form::clear(cx, id, clear);
		// The background of the entry's kind; the first for none and for a
		// second page.
		let mut look = 0;
		let pedia = form(cx, id);
		if pedia.current != -1 {
			let e = pedia.entry(pedia.current).entry();
			if e.shown_more == 0 {
				look = civilopedia_kind_backgrounds.get()[e.kind as u32 as usize];
			}
		}
		let background = pedia.backgrounds[look as u32 as usize].0;
		draw(cx, id, background, 0, 0);
		if let Some(title) = label(cx, title_label) {
			let font = form(cx, id).fonts[0];
			Surface::draw_text_right_with_font(
				cx,
				surface,
				font,
				&title,
				0xd0,
				0x17,
				title.len() as i32,
			);
		}
		Civilopedia::draw_alphabet(cx, id);

		let create = |cx: &mut UiCx<'_>,
		              button: WindowId,
		              text: Option<&[u8]>,
		              button_id: i32,
		              x: i32,
		              y: i32,
		              width: i32,
		              height: i32| {
			Button::create_button(
				cx,
				button,
				text,
				button_id,
				x,
				y,
				width,
				height,
				Some(id),
				0,
			);
		};
		let pictures = |cx: &mut UiCx<'_>,
		                button: WindowId,
		                normal: SpriteRef,
		                lit: SpriteRef,
		                pressed: SpriteRef| {
			let images = &mut cx.ui.windows.part_mut::<Button>(button).images;
			images[0] = Some(normal);
			images[1] = Some(lit);
			images[2] = Some(pressed);
		};
		let size = |cx: &UiCx<'_>, sprite: SpriteRef| {
			let s = &cx.es.sprites[sprite];
			(s.width, s.height)
		};
		let close_sprites = cx.ui.close_button_sprites;
		let close_button = form(cx, id).close_button.id;
		let (w, h) = size(cx, close_sprites[0]);
		create(
			cx,
			close_button,
			None,
			Civilopedia::close_id,
			0x24c - w / 2,
			0x2ac,
			w,
			h,
		);
		pictures(
			cx,
			close_button,
			close_sprites[0],
			close_sprites[1],
			close_sprites[2],
		);
		dispatch::refresh(cx, close_button);
		// The arrows among the entries, which the main section shows unlit.
		let arrow = |cx: &mut UiCx<'_>,
		             button: WindowId,
		             sprites: [SpriteRef; 3],
		             button_id: i32,
		             x: i32,
		             y: i32| {
			let first = sprites[0];
			let (w, h) = size(cx, first);
			create(cx, button, None, button_id, x, y, w, h);
			let pedia = form(cx, id);
			if pedia.current == pedia.section(Civilopedia::main) {
				pictures(cx, button, first, first, first);
				cx.ui.windows.part_mut::<Button>(button).sound = Some(str_mouseoverleft);
			} else {
				pictures(cx, button, first, sprites[1], sprites[2]);
				cx.ui.windows.part_mut::<Button>(button).sound = None;
			}
			dispatch::refresh(cx, button);
		};
		let pedia = form(cx, id);
		let (ups, backs, nexts) = (
			pedia.up_arrows.map(|s| s.0),
			pedia.back_arrows.map(|s| s.0),
			pedia.next_arrows.map(|s| s.0),
		);
		let (up_button, back_button, next_button) = (
			pedia.up_button.id,
			pedia.back_button.id,
			pedia.next_button.id,
		);
		let up_width = size(cx, ups[0]).0;
		let back_width = size(cx, backs[0]).0;
		arrow(
			cx,
			up_button,
			ups,
			Civilopedia::up_id,
			0x24c - up_width / 2,
			0x14b,
		);
		arrow(
			cx,
			back_button,
			backs,
			Civilopedia::back_id,
			0x243 - back_width / 2 - back_width,
			0x15b,
		);
		let next_width = size(cx, nexts[0]).0;
		arrow(
			cx,
			next_button,
			nexts,
			Civilopedia::next_id,
			next_width / 2 + 0x256,
			0x15b,
		);
		// The history's arrows, unlit where it has no step that way.
		let history = |cx: &mut UiCx<'_>,
		               button: WindowId,
		               sprites: [SpriteRef; 3],
		               button_id: i32,
		               x: i32,
		               step: Option<CivilopediaStepRef>| {
			create(cx, button, None, button_id, x, 0x17, 0x10, 0x18);
			if step.is_some() {
				pictures(cx, button, sprites[0], sprites[1], sprites[2]);
				cx.ui.windows.part_mut::<Button>(button).sound = Some(str_mouseoverleft);
			} else {
				pictures(cx, button, sprites[2], sprites[2], sprites[2]);
				cx.ui.windows.part_mut::<Button>(button).sound = None;
			}
			dispatch::refresh(cx, button);
		};
		let pedia = form(cx, id);
		let (forwards, backwards) = (
			pedia.forward_arrows.map(|s| s.0),
			pedia.backward_arrows.map(|s| s.0),
		);
		let (forward_button, backward_button) = (pedia.forward_button.id, pedia.backward_button.id);
		let (next_step, _) = step_links(cx, id);
		history(
			cx,
			forward_button,
			forwards,
			Civilopedia::forward_id,
			0x10c,
			next_step,
		);
		let (_, previous_step) = step_links(cx, id);
		history(
			cx,
			backward_button,
			backwards,
			Civilopedia::backward_id,
			0xf0,
			previous_step,
		);

		let more = form(cx, id).more_button.id;
		let current = form(cx, id).current;
		if current == -1 {
			dispatch::close(cx, more);
			let bar = form(cx, id).bars[CivilopediaEntry::invalid as usize].0;
			draw(cx, id, bar, 0x1a, 0x3b);
			if let Some(text) = label(cx, invalid_entry_label) {
				let font = form(cx, id).fonts[1];
				Surface::draw_text_at(cx, surface, font, &text, 0x33, 0x41, text.len() as i32);
			}
			return;
		}
		Entry::draw_page(cx, current);
		let current = form(cx, id).current;
		let e = form(cx, id).entry(current).entry();
		if e.more_count <= 0 {
			dispatch::close(cx, more);
			return;
		}
		// The second page's button: a concept's and a civilization's have
		// more text, the others a description.
		let text_only =
			e.kind == CivilopediaEntry::concept_kind || e.kind == CivilopediaEntry::civilization;
		let name = match (text_only, e.shown_more != 0) {
			(true, true) => previous_label,
			(true, false) => more_label,
			(false, true) => effects_label,
			(false, false) => civ3_game::labels::description,
		};
		let text = label(cx, name);
		create(
			cx,
			more,
			text.as_deref(),
			Civilopedia::more_id,
			0x217,
			0xde,
			0x66,
			0x11,
		);
		let pictures_of = form(cx, id).more_pictures.map(|s| s.0);
		pictures(cx, more, pictures_of[0], pictures_of[1], pictures_of[2]);
		dispatch::refresh(cx, more);
	}

	/// Its alphabet drawn (0x004cc600): 26 letters, four in a row, the one
	/// the pointer is on lit, and the shown entry's (a head's list's chosen
	/// row's) marked.
	pub fn draw_alphabet(cx: &mut UiCx<'_>, id: WindowId) {
		// The shown entry's letter: a head's is its list's chosen row's.
		let mut marked: i8 = -1;
		let current = form(cx, id).current;
		if current != -1 {
			let entry = form(cx, id).entry(current);
			let mut name = Some(entry.entry().name.view().to_vec());
			if let Some(head) = entry.section() {
				let list = head.list.id;
				let row = list_box_selected_id(cx, list);
				name = if row == -1 {
					None
				} else {
					Some(form(cx, id).entry(row).entry().name.view().to_vec())
				};
			}
			if let Some(name) = name {
				marked = civilopedia_first_letter(&name);
			}
		}
		let surface = SurfaceAt::Form(id);
		let font = form(cx, id).fonts[2];
		let baseline = cx.es.fonts[font.expect("the Civilopedia's fonts, which it opens with")]
			.baseline_height;
		let down = (0x20 - baseline) / 2;
		let hover = i32::from(form(cx, id).hover_letter);
		for i in 0..26 {
			cx.es.temp_str.chars[1] = 0;
			cx.es.temp_str.chars[0] = b'A' + i as u8;
			// RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
			// answers 0 (SurfaceFormat in jgl's surface).
			let colour = if hover - i32::from(b'A') == i {
				0x80005960
			} else if i32::from(marked) - i32::from(b'A') == i {
				0x800001d7
			} else {
				0x80000000
			};
			cx.ui
				.windows
				.part_mut::<Form>(id)
				.surface
				.set_style0(colour, !0, 2, 2);
			let text = cx.es.temp_str.view().to_vec();
			Surface::draw_text_centered_at_with_font(
				cx,
				surface,
				font,
				&text,
				(i % 4 * 20 + 0x22e) as u32,
				((i / 4 + 0xc) * 32 + down) as u32,
				text.len() as i32,
			);
		}
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_style0(0x80000000, !0, 2, 2);
	}

	/// Slot 0x8c: a key. Escape closes it; left and right (and 4 and 6 of
	/// the number pad) go back and forward in the history; up (and 8) goes
	/// up. 1.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, key: i32) -> u32 {
		match key {
			0x1b => Civilopedia::close_civilopedia(cx, id),
			0x25 | 0x64 => {
				let (_, previous) = step_links(cx, id);
				go(cx, id, previous);
			}
			0x26 | 0x68 => Civilopedia::up(cx, id),
			0x27 | 0x66 => {
				let (next, _) = step_links(cx, id);
				go(cx, id, next);
			}
			_ => {}
		}
		1
	}

	/// Slot 0x74: a click. On a letter of the alphabet: the shown entry's
	/// section's head (the head itself, for one) opened at the letter. Off
	/// it, the lit letter put out.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let (letter, on) = letter_at(x, y);
		if !on {
			unlight(cx, id);
			return;
		}
		if form(cx, id).current == -1 || letter > b'Z' as i8 {
			return;
		}
		let pedia = form_mut(cx, id);
		pedia.hover_letter = letter;
		let e = pedia.entry(pedia.current).entry();
		let head = if e.is_section() {
			pedia.current
		} else {
			pedia.section(section_of(e.kind))
		};
		let section = pedia
			.entry_mut(head)
			.section_mut()
			.expect("a section's head");
		section.page = letter;
		section.paged = 1;
		let place = section.entry.place;
		// The game's one Civilopedia, whichever this is.
		let the = cx.ui.civilopedia.id;
		Civilopedia::show_entry(cx, the, place, 1);
	}

	/// Slot 0x6c: the pointer moved: the letter it is on lit (with a
	/// sound), or the hand's cursor over a link of the page's text.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		let hit = form(cx, id).hit_surface.0;
		let pixel = cx.with_surface(SurfaceAt::Engine(hit), |calls, s| {
			s.get_pixel(calls.es(), x as u32, y as u32)
		});
		let sound = |cx: &UiCx<'_>| {
			if feedback_on(cx.es) != 0 {
				feedback_play(str_mouseoverleft.get());
			}
		};
		let (letter, on) = letter_at(x, y);
		if on {
			if letter > b'Z' as i8 {
				unlight(cx, id);
			} else if form(cx, id).hover_letter != letter {
				sound(cx);
				form_mut(cx, id).hover_letter = letter;
				Civilopedia::draw_alphabet(cx, id);
				Form::blit(cx, id);
			}
			Window::set_cursor(cx, id, arrow_cursor);
			form_mut(cx, id).hover = pixel as i32;
			return;
		}
		unlight(cx, id);
		// The link of the page's text under the pointer.
		let (mut unused_id, mut unused_detail) = (0, 0);
		let link = region_map_at(
			&cx.ui.windows.part::<Form>(id).surface.link_spots,
			x,
			y,
			&mut unused_id,
			&mut unused_detail,
		);
		if link != -1 && link != form(cx, id).hover {
			sound(cx);
		}
		Window::set_cursor(
			cx,
			id,
			if link != -1 {
				hand_cursor
			} else {
				arrow_cursor
			},
		);
		form_mut(cx, id).hover = link;
	}

	/// Slot 0x164: a link of the page's text followed by an entry's key
	/// (none shown where no entry has it). 0.
	pub fn follow_name_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, key: &[u8]) -> u32 {
		let key = civ3_base::text::until_nul(key);
		let pedia = form(cx, id);
		let found = (0..pedia.count)
			.find(|&i| key == pedia.entry(i).entry().key.view())
			.unwrap_or(-1);
		Civilopedia::show_entry(cx, id, found, 1);
		0
	}

	/// Slot 0x160: a link followed by its entry's place. 0.
	pub fn follow_number_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, index: i32) -> u32 {
		Civilopedia::show_entry(cx, id, index, 1);
		0
	}

	/// Slot 0xd4: a button (Civilopedia's button ids), each with its sound.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button_id: i32) {
		let sound = |cx: &mut UiCx<'_>, effect: u32, turns: bool| {
			if turns {
				form_mut(cx, id).page_sound = 0;
			}
			play_sound_effect(&mut cx.rules(), effect);
		};
		match button_id {
			Civilopedia::close_id => {
				sound(cx, 1, false);
				Civilopedia::close_civilopedia(cx, id);
			}
			Civilopedia::next_id => {
				sound(cx, 0x20, true);
				Civilopedia::next(cx, id);
			}
			Civilopedia::back_id => {
				// The entry before of the shown one's kind, around from the
				// first to the last.
				sound(cx, 0x20, true);
				let pedia = form(cx, id);
				let mut i = pedia.current;
				if i == -1 {
					let main = pedia.section(Civilopedia::main);
					Civilopedia::show_entry(cx, id, main, 1);
					return;
				}
				let kind = pedia.entry(i).entry().kind;
				if kind == CivilopediaEntry::main_section {
					return;
				}
				loop {
					if i <= 0 {
						i = pedia.count;
					}
					i -= 1;
					if pedia.entry(i).entry().kind == kind {
						break;
					}
				}
				Civilopedia::show_entry(cx, id, i, 1);
			}
			Civilopedia::up_id => {
				sound(cx, 0x20, true);
				Civilopedia::up(cx, id);
			}
			Civilopedia::forward_id => {
				sound(cx, 0x1f, true);
				let (next, _) = step_links(cx, id);
				go(cx, id, next);
			}
			Civilopedia::backward_id => {
				sound(cx, 0x1f, true);
				let (_, previous) = step_links(cx, id);
				go(cx, id, previous);
			}
			Civilopedia::more_id => {
				sound(cx, 0x1a, false);
				let pedia = form_mut(cx, id);
				let current = pedia.current;
				let e = pedia.entry_mut(current).entry_mut();
				e.shown_more = u8::from(e.shown_more == 0);
				dispatch::refresh(cx, id);
			}
			_ => {}
		}
	}

	/// Slot 0xe8: a scroll bar moved: its position kept, the form redrawn.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, which: i32, position: i32) -> u32 {
		let pedia = form_mut(cx, id);
		if which == 0 {
			pedia.row = position;
		} else {
			pedia.column = position;
		}
		dispatch::refresh(cx, id)
	}

	/// The Civilopedia closed (0x004cd590): its buttons hidden, its art and
	/// the history freed, its scroll bars reset, its window closed and the
	/// shown entry's page left.
	pub fn close_civilopedia(cx: &mut UiCx<'_>, id: WindowId) {
		let pedia = form(cx, id);
		let buttons = [
			pedia.close_button.id,
			pedia.up_button.id,
			pedia.back_button.id,
			pedia.next_button.id,
			pedia.forward_button.id,
			pedia.backward_button.id,
		];
		for button in buttons {
			dispatch::reset(cx, button);
		}
		let release = |cx: &mut UiCx<'_>, sprite: SpriteRef| {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.release(cx.es);
			cx.es.sprites[sprite] = lent;
		};
		for k in 0..3 {
			let pedia = form(cx, id);
			let (forward, backward, more) = (
				pedia.forward_arrows[k].0,
				pedia.backward_arrows[k].0,
				pedia.more_pictures[k].0,
			);
			release(cx, forward);
			release(cx, backward);
			release(cx, more);
		}
		for k in 0..8 {
			let sprite = form(cx, id).advance_boxes[k].0;
			release(cx, sprite);
		}
		// The history, from its first step.
		let pedia = form_mut(cx, id);
		if let Some(mut step) = pedia.step {
			while let Some(previous) = pedia.steps[step].previous {
				step = previous;
			}
			let mut at = Some(step);
			while let Some(step) = at {
				at = pedia.steps[step].next;
				pedia.steps.remove(step);
			}
			pedia.step = None;
		}
		for k in 0..8 {
			let cover = cx.ui.civilopedia_covers[k];
			release(cx, cover);
		}
		for k in 0..8 {
			let sprite = form(cx, id).backgrounds[k].0;
			release(cx, sprite);
		}
		for k in 0..17 {
			let sprite = form(cx, id).bars[k].0;
			release(cx, sprite);
		}
		// The game's one Civilopedia's scroll bars, whichever this is.
		let the = cx.ui.civilopedia.id;
		let (row_bar, column_bar) = (form(cx, the).row_scroll.id, form(cx, the).column_scroll.id);
		ScrollBar::reset_bar(cx, row_bar);
		ScrollBar::reset_bar(cx, column_bar);
		dispatch::end_modal(cx, id);
		let current = form(cx, id).current;
		if current != -1 {
			Entry::leave_page(cx, current);
		}
		Form::reset_form(cx, id);
	}

	/// The Civilopedia's constructor (0x004d71c0): its form, its popup, its
	/// sprites (the original makes the back, next and up arrows as one array
	/// of 9), its buttons, its hit surface and its two scroll bars, then no
	/// entries and no files read.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_vtables(cx, id);
		let popup = form(cx, id).popup.id;
		GamePopup::construct(cx, popup);
		for sprite in sprites(cx, id) {
			cx.es.sprites[sprite] = Sprite::new();
		}
		for button in buttons(cx, id) {
			Button::construct(cx, button);
		}
		let hit = form(cx, id).hit_surface.0;
		cx.es.surfaces[hit] = Surface::new(cx);
		let (row_bar, column_bar) = (form(cx, id).row_scroll.id, form(cx, id).column_scroll.id);
		ScrollBar::construct(cx, row_bar);
		ScrollBar::construct(cx, column_bar);
		let pedia = form_mut(cx, id);
		pedia.entries = None;
		pedia.count = 0;
		pedia.texts.chars[0] = 0;
		pedia.icons.chars[0] = 0;
	}

	/// Its destructor (0x004d73f0): its entries freed, then its members'
	/// destructors, the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		Civilopedia::clear(cx, id);
		let (row_bar, column_bar) = (form(cx, id).row_scroll.id, form(cx, id).column_scroll.id);
		ScrollBar::destruct(cx, column_bar);
		ScrollBar::destruct(cx, row_bar);
		let hit = form(cx, id).hit_surface.0;
		let mut surface = std::mem::take(&mut cx.es.surfaces[hit]);
		surface.destruct(cx);
		cx.es.surfaces[hit] = surface;
		for button in buttons(cx, id).into_iter().rev() {
			Button::destruct(cx, button);
		}
		for sprite in sprites(cx, id).into_iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite] = lent;
		}
		let popup = form(cx, id).popup.id;
		GamePopup::destruct(cx, popup);
		Form::destruct(cx, id);
	}

	/// Its deleting destructor (slot 0, 0x004d77c0).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Civilopedia::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// That of its surface's vtable (civilopedia_surface_vtable's slot 0xc,
	/// 0x004d73e0), `this` moved back to the form.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Civilopedia::delete_instance(cx, id, flags);
	}
}

/// Its sprites, in the order of its fields.
fn sprites(cx: &UiCx<'_>, id: WindowId) -> Vec<SpriteRef> {
	let pedia = form(cx, id);
	pedia
		.backgrounds
		.iter()
		.chain(&pedia.advance_boxes)
		.chain(&pedia.bars)
		.chain(&pedia.forward_arrows)
		.chain(&pedia.backward_arrows)
		.chain(&pedia.more_pictures)
		.chain(&pedia.back_arrows)
		.chain(&pedia.next_arrows)
		.chain(&pedia.up_arrows)
		.map(|sprite| sprite.0)
		.collect()
}

/// Its buttons, in the order of its fields.
fn buttons(cx: &UiCx<'_>, id: WindowId) -> [WindowId; 7] {
	let pedia = form(cx, id);
	[
		pedia.close_button.id,
		pedia.up_button.id,
		pedia.next_button.id,
		pedia.back_button.id,
		pedia.forward_button.id,
		pedia.backward_button.id,
		pedia.more_button.id,
	]
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn the_alphabet_has_four_letters_a_row() {
		assert_eq!(letter_at(0x224, 0x180), (b'A' as i8, true));
		assert_eq!(letter_at(0x224 + 19, 0x180 + 31), (b'A' as i8, true));
		assert_eq!(letter_at(0x224 + 20, 0x180), (b'B' as i8, true));
		assert_eq!(letter_at(0x224 + 60, 0x180 + 32), (b'H' as i8, true));
		assert_eq!(letter_at(0x224 + 20, 0x180 + 6 * 32), (b'Z' as i8, true));
		// The last row's empty places are past 'Z'.
		assert_eq!(
			letter_at(0x224 + 40, 0x180 + 6 * 32),
			(b'Z' as i8 + 1, true)
		);
		assert_eq!(letter_at(0x223, 0x180), (0, false));
		assert_eq!(letter_at(0x274, 0x180), (0, false));
		assert_eq!(letter_at(0x224, 0x17f), (0, false));
		assert_eq!(letter_at(0x224, 0x77 + 0x1e9), (0, false));
	}

	#[test]
	fn each_kind_has_its_section() {
		assert_eq!(
			section_of(CivilopediaEntry::concept_kind),
			Civilopedia::concepts
		);
		assert_eq!(section_of(CivilopediaEntry::tech), Civilopedia::advances);
		assert_eq!(
			section_of(CivilopediaEntry::civilization),
			Civilopedia::tribes
		);
		assert_eq!(
			section_of(CivilopediaEntry::invalid),
			Civilopedia::everything
		);
		assert_eq!(section_of(-1), Civilopedia::everything);
	}
}
