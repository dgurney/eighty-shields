//! The splash of a new era (`crate::era_splash::EraSplash`): its show,
//! its paint, its keys, its buttons, its fade's tick, its choices'
//! answer, its constructor and its destructors.

use civ3_base::F32;
use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{STR_PEDIA_ICONS, STR_PEDIA_ICONS_MISSING_ENTRY};
use civ3_base::text::cstr;
use civ3_core::timer::milliseconds;
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::{Buffer, BufferClass, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_game::player::Leader;
use civ3_game::player::player_names::leader_title;
use civ3_game::scenario::Scenario;

use crate::advisors_form::AdvisorWindow;
use crate::art::interface_art::line_or_empty;
use crate::art_loader::{Art, draw_sprite};
use crate::controls::FlatButton;
use crate::controls::list_box::{list_box_selected_id, list_part_select_id};
use crate::controls::list_part::{choice_list_add, list_part_set_bounds};
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::graphics::snippets::process_text_snippet;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_helpers::surface_bounds;
use crate::era_splash::EraSplash;
use crate::popup::error_message::error_message;
use crate::popup::popup_reset::close_popups;
use crate::radio_list::{RadioButton, RadioButtonChoice, RadioButtonState};
use crate::state::UiCx;

mod source_literals {
	pub const STR_ERA_SPLASH_PREFIX: &[u8] = b"ERA_SPLASH_";
	pub const STR_TECH_NEW_ERA: &[u8] = b"TECH_NEW_ERA";
}
use source_literals::*;

/// The science advisor, which choice 0 opens.
const SCIENCE_ADVISOR: i32 = 5;
/// The keys that close it and take the choice.
const KEY_ESCAPE: i32 = 0x1b;
const KEY_RETURN: i32 = 0xd;
/// The fade's step and its end, and the next picture's share's bounds.
const FADE_STEP: f64 = 0.0625;
const FADE_END: f64 = 0.0;
const SHARE_MOST: f64 = 0.9375;

fn splash<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a EraSplash {
	cx.ui.windows.part::<EraSplash>(id)
}

fn splash_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut EraSplash {
	cx.ui.windows.part_mut::<EraSplash>(id)
}

/// A picture of the heap deleted (its scalar deleting destructor, 1), and
/// its place cleared.
fn delete_sprite(cx: &mut UiCx<'_>, picture: Option<SpriteRef>) -> Option<SpriteRef> {
	if let Some(sprite) = picture
		&& let Some(mut s) = cx.es.sprites.remove(sprite)
	{
		s.destruct(cx.es);
	}
	None
}

/// The global splash's pictures deleted.
fn delete_pictures(cx: &mut UiCx<'_>, id: WindowId) {
	let next = splash(cx, id).next_picture;
	splash_mut(cx, id).next_picture = delete_sprite(cx, next);
	let picture = splash(cx, id).picture;
	splash_mut(cx, id).picture = delete_sprite(cx, picture);
}

/// The choice taken: the science advisor (choice 0) sets the screen
/// player's research to its era's free tech and opens the advisor; the
/// global splash's pictures go and it closes.
fn take(cx: &mut UiCx<'_>, advisor: bool) {
	if advisor {
		let p = cx.ui.screen_player();
		let tech = Leader::pick_random_tech(cx.gs, p, true);
		let again = cx.ui.screen_player();
		cx.gs.players[again as usize].set_researching(tech);
		let advisors = cx.ui.advisors.id;
		AdvisorWindow::open_advisor(cx, advisors, SCIENCE_ADVISOR);
	}
	let g = cx.ui.era_splash.id;
	delete_pictures(cx, g);
	dispatch::hide(cx, g);
	dispatch::release_modal(cx, g);
}

fn take_and_clear(cx: &mut UiCx<'_>, advisor: bool) {
	take(cx, advisor);
	let g = cx.ui.era_splash.id;
	GraphicWindow::close(cx, g);
}

fn advisor_chosen(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	let list = splash(cx, id).choices.id;
	list_box_selected_id(cx, list) as u32 == 0
}

/// A picture read into the surface and copied into a new sprite: the
/// sprite, none where it could not be read.
fn picture(cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8]) -> Option<SpriteRef> {
	let path = Art::resolve(cx, name);
	if surface.load_pcx(cx, &path, None, 0, 0x100, 1) != 0 {
		return None;
	}
	let sprite = cx.es.sprites.insert(Sprite::new());
	let (w, h) = match surface.jgl_buffer {
		Some(jgl) => {
			let image = &cx.es.jgl_state.surfaces[jgl];
			(image.width() as i32, image.height() as i32)
		}
		None => (0, 0),
	};
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.extract_private_palette(cx.es, Some(surface), 0, 0, w, h, 1, 1);
	cx.es.sprites[sprite] = lent;
	Some(sprite)
}

impl EraSplash {
	/// The splash's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(ERA_SPLASH_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(ERA_SPLASH_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// The splash's constructor: its form, its choices and its two buttons,
	/// the vtables of its window and surface, and no pictures.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let s = splash(cx, id);
		let (choices, ok, close) = (s.choices.id, s.ok.id, s.close_button.id);
		RadioButton::construct(cx, choices);
		FlatButton::construct(cx, ok);
		FlatButton::construct(cx, close);
		EraSplash::set_class(cx, id);
		let s = splash_mut(cx, id);
		s.picture = None;
		s.next_picture = None;
	}

	/// Its destructor (0x00522f50): its vtables, then its members' and its
	/// form's destructors (its buttons, the last first, then its choices).
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		EraSplash::set_class(cx, id);
		let s = splash(cx, id);
		let (choices, ok, close) = (s.choices.id, s.ok.id, s.close_button.id);
		FlatButton::destruct(cx, close);
		FlatButton::destruct(cx, ok);
		RadioButton::destruct(cx, choices);
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its scalar deleting
	/// destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		EraSplash::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable
	/// (slot 0xc), whose `this` is 0x274 into the form.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		EraSplash::delete_instance(cx, id, free);
	}

	/// (0x00523080) The splash for `era` (1-based) shown: the era's picture
	/// and the next era's (PediaIcons.txt's ERA_SPLASH_ entries), the
	/// script's TECH_NEW_ERA text with the screen player's title and era,
	/// the choices of the science advisor or not, and its two buttons; run
	/// until it closes.
	pub fn show_splash(cx: &mut UiCx<'_>, id: WindowId, era: i32) {
		let mut reader = TextReader::new();
		let mut surface = Buffer::new(cx);
		let mut name = FixedString::<0x104>::new();
		let mut first_path = FixedString::<0x104>::new();
		let mut number = FixedString::<16>::new();
		let s = splash_mut(cx, id);
		s.era = era - 1;
		s.faded = 0;
		s.alpha = F32::new(1.0);
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main_screen = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			(sw - 0x29e) / 2,
			(sh - 0x280) / 2,
			0x29e,
			0x280,
			None,
			0x1000020,
			Some(main_screen),
			None,
			None,
		);
		let canvas = SurfaceAt::Form(id);
		let bounds = surface_bounds(cx, canvas);
		let frame = cx.ui.popup_frame;
		Buffer::draw_sprite_frame(cx, canvas, bounds.as_ref(), Some(frame));
		reader.init(0x820);

		let key_of = |cx: &UiCx<'_>, name: &mut FixedString<0x104>, k: i32| {
			name.data_mut()[0] = 0;
			name.assign(STR_ERA_SPLASH_PREFIX);
			let entry = civ3_game::state::scenario::record(cx.gs.scenario.eras.as_deref(), k)
				.civilopedia_entry
				.view()
				.to_vec();
			name.append(&entry);
		};
		let icons = |cx: &mut UiCx<'_>| Art::resolve(cx, STR_PEDIA_ICONS);
		let read_name = |name: &mut FixedString<0x104>, reader: &mut TextReader| {
			name.data_mut()[0] = 0;
			let line = line_or_empty(reader.read_line());
			name.assign_capped(&line, 0x104);
		};
		key_of(cx, &mut name, era - 1);
		let s = splash_mut(cx, id);
		s.next_picture = None;
		s.picture = None;
		let first = icons(cx);
		if reader.open(cx.es, Some(&first), Some(name.view())) {
			let icons_path = icons(cx);
			text_param_string(cx.es, 0, &icons_path, -1, -1);
			text_param_string(cx.es, 1, name.view(), -1, -1);
			error_message(cx, STR_PEDIA_ICONS_MISSING_ENTRY, 1);
		} else {
			read_name(&mut name, &mut reader);
			first_path.assign_capped(name.data(), 0x104);
			splash_mut(cx, id).picture = picture(cx, &mut surface, name.view());
			let mut next = false;
			if era < cx.gs.scenario.era_count {
				key_of(cx, &mut name, era);
				let icons_path = icons(cx);
				if !reader.open(cx.es, Some(&icons_path), Some(name.view())) {
					read_name(&mut name, &mut reader);
					let at = picture(cx, &mut surface, name.view());
					next = at.is_some();
					if at.is_some() {
						splash_mut(cx, id).next_picture = at;
					}
				}
			}
			if !next {
				// Use the current era's picture again when the next one is
				// unavailable.
				name.data_mut()[0] = 0;
				name.assign_capped(first_path.data(), 0x104);
				if let Some(at) = picture(cx, &mut surface, name.view()) {
					splash_mut(cx, id).next_picture = Some(at);
				}
			}
		}

		// The text: the screen player's title and era, the script's
		// TECH_NEW_ERA1 or 2.
		let s = cx.ui.screen_player();
		let gov = cx.gs.players[s as usize].government;
		let gender = Leader::leader_gender(cx.gs, s);
		let title = leader_title(&mut cx.rules(), gov, gender).to_vec();
		text_param_string(cx.es, 0, &title, -1, -1);
		let own_era = cx.gs.players[cx.ui.screen_player() as usize].era;
		let era_name = Scenario::wise_men_name(&mut cx.rules(), own_era as u32).to_vec();
		text_param_string(cx.es, 1, &era_name, -1, -1);
		cx.es.temp_str.data_mut()[0] = 0;
		cx.es.temp_str.assign(STR_TECH_NEW_ERA);
		let r = cx.es.rand.rand() as i32 % 2;
		write_decimal(number.data_mut(), (r & 0xffff) + 1);
		cx.es.temp_str.append(number.view());
		let script_file = cx.es.script_file.get();
		let script = Art::resolve(cx, script_file);
		let key = cx.es.temp_str.view().to_vec();
		if !reader.open(cx.es, Some(&script), Some(&key)) {
			read_name(&mut name, &mut reader);
			cx.es.temp_str.data_mut()[0] = 0;
		}
		let mut out = *cx.es.temp_str.data();
		process_text_snippet(cx, name.view(), &mut out);
		*cx.es.temp_str.data_mut() = out;
		let text = cx.es.temp_str.view().to_vec();
		let s = splash_mut(cx, id);
		s.text.data_mut()[0] = 0;
		s.text.assign(&text);

		// The choices: the science advisor's label and the other's.
		let list = splash(cx, id).choices.id;
		RadioButtonState::reset_list(cx, list);
		list_part_set_bounds(cx, list, 0xf, 0x22b, 0x118, 0x50, 0);
		for (offset, row) in [(0x2c0, 0), (0x2bc, 1)] {
			cx.es.temp_str.data_mut()[0] = 0;
			let text = civ3_game::state::labels::get(cx.gs, cx.es, offset)
				.unwrap_or_default()
				.to_vec();
			cx.es.temp_str.assign(cstr::view(&text));
			let text = cx.es.temp_str.view().to_vec();
			choice_list_add(cx, list, Some(&text), row);
		}
		let radio = &cx.ui.round_button_sprites[6..9];
		let images = [Some(radio[0]), Some(radio[2]), Some(radio[1])];
		let state = RadioButtonState::of_mut(&mut cx.ui.windows, list);
		state.images = images;
		list_part_select_id(cx, list, 1);
		RadioButtonState::of_mut(&mut cx.ui.windows, list).on_choice =
			Some(RadioButtonChoice::EraSplashAnswer);
		dispatch::attach_to(cx, list, Some(id), 0xf, 0x22b, 0x20);
		dispatch::hide(cx, list);

		// The buttons, OK (0) and close (1), with their sprites.
		let button = |cx: &mut UiCx<'_>,
		              control: WindowId,
		              button_id: i32,
		              x: i32,
		              sprites: [SpriteRef; 3]| {
			let (w, h) = {
				let normal = &cx.es.sprites[sprites[0]];
				(normal.width, normal.height)
			};
			FlatButton::create_button(cx, control, None, button_id, x, 0x262, w, h, Some(id), 0);
			let b = cx.ui.windows.part_mut::<FlatButton>(control);
			for k in 0..3 {
				b.images[k] = Some(sprites[k]);
			}
			dispatch::hide(cx, control);
		};
		let (ok, close) = (splash(cx, id).ok.id, splash(cx, id).close_button.id);
		let sprites = cx.ui.ok_button_sprites;
		button(cx, ok, 0, 0x26c, sprites);
		let sprites = cx.ui.close_button_sprites;
		button(cx, close, 1, 0x285, sprites);

		splash_mut(cx, id).last_step = milliseconds();
		splash_mut(cx, id).opened = milliseconds();
		civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), 0x28);
		window_show(cx, id, 0);
		dispatch::show(cx, ok, 0);
		dispatch::show(cx, close, 0);
		dispatch::show(cx, list, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		surface.destruct(cx);
		reader.destruct();
	}

	/// `void on_redraw()`, slot 0x58: the popup's frame, the era's picture
	/// (alone for its first two seconds), the next era's over it by the
	/// fade's share, or alone once faded, and the text.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let bounds = surface_bounds(cx, at);
		let frame = cx.ui.popup_frame;
		Buffer::draw_sprite_frame(cx, at, bounds.as_ref(), Some(frame));
		let (picture, next_picture) = (splash(cx, id).picture, splash(cx, id).next_picture);
		if let Some(picture) = picture
			&& milliseconds().wrapping_sub(splash(cx, id).opened) < EraSplash::HOLD_MS
		{
			draw_direct(cx, picture, at, 0xf, 0xf);
		}
		if let (true, Some(picture), Some(next_picture)) =
			(splash(cx, id).faded != 1, picture, next_picture)
		{
			draw_sprite(cx, picture, at, 0xf, 0xf, None);
			// The next picture's share, 1 less the era's, held to its
			// bounds.
			let mut share = 1.0 - f64::from(splash(cx, id).alpha.get());
			if share > SHARE_MOST {
				share = SHARE_MOST;
			} else if share <= FADE_END || share.is_nan() {
				share = FADE_END;
			}
			let tint = (share as f32).to_bits();
			let mut sprite = std::mem::take(&mut cx.es.sprites[next_picture]);
			cx.with_surface(at, |calls, s| {
				sprite.draw_translucent(BufferOwner::es(calls), Some(s), 0xf, 0xf, tint, None, 0)
			});
			cx.es.sprites[next_picture] = sprite;
		} else if let Some(next_picture) = next_picture {
			draw_direct(cx, next_picture, at, 0xf, 0xf);
		}
		let font = font_get(cx, 0x10, 0);
		let es: &civ3_engine::state::EngineState = cx.es;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(es, font, None, None, None);
		let text = splash(cx, id).text.view().to_vec();
		Buffer::draw_wrapped_at(cx, at, Some(&text), 0xf, 0x1fe, 0x280);
	}

	/// A key (its vtable's slot 0x8c): Escape closes it without the
	/// choice, Return takes the choice. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if key == KEY_ESCAPE {
			delete_pictures(cx, id);
			dispatch::hide(cx, id);
			dispatch::release_modal(cx, id);
			GraphicWindow::close(cx, id);
		} else if key == KEY_RETURN {
			let advisor = advisor_chosen(cx, id);
			take_and_clear(cx, advisor);
		}
		1
	}

	pub(crate) fn choose(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
		let list = splash(cx, id).choices.id;
		list_part_select_id(cx, list, row);
		Self::command(cx, id, 0);
	}

	/// A button (its vtable's slot 0xd4): the close button (1) chooses the
	/// second choice first; either takes the choice.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 1 {
			let list = splash(cx, id).choices.id;
			list_part_select_id(cx, list, 1);
		}
		let advisor = advisor_chosen(cx, id);
		take_and_clear(cx, advisor);
	}

	/// The modal run's tick (its vtable's slot 0x118): the network polled,
	/// and after the era's picture has shown its time, the fade stepped
	/// every 80 ms, its refresh with it. 1.
	pub fn tick(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::net::poll::poll(cx);
		if milliseconds().wrapping_sub(splash(cx, id).opened) <= EraSplash::HOLD_MS
			|| splash(cx, id).faded == 1
		{
			return 1;
		}
		if milliseconds().wrapping_sub(splash(cx, id).last_step) <= EraSplash::STEP_MS {
			return 1;
		}
		let alpha = f64::from(splash(cx, id).alpha.get()) - FADE_STEP;
		let s = splash_mut(cx, id);
		s.alpha = F32::new(alpha as f32);
		if alpha == FADE_END {
			s.alpha = F32::new(1.0);
			s.faded += 1;
		}
		dispatch::redraw(cx, id);
		splash_mut(cx, id).last_step = milliseconds();
		1
	}
}

/// A sprite of the engine's arena drawn directly on the surface at `at`.
fn draw_direct(cx: &mut UiCx<'_>, sprite: SpriteRef, at: SurfaceAt, x: u32, y: u32) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	cx.with_surface(at, |calls, s| {
		lent.draw_254(BufferOwner::es(calls), Some(s), x, y, None)
	});
	cx.es.sprites[sprite] = lent;
}

/// The era splash's radio list's answer, its choice's id: the choice taken
/// and the global splash's form reset. What it returns nothing reads but
/// the list's answer.
pub fn era_splash_answer(cx: &mut UiCx<'_>, choice: i32) {
	take(cx, choice == 0);
	let g = cx.ui.era_splash.id;
	GraphicWindow::close(cx, g);
}
