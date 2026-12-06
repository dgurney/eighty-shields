//! The scenario screen's own (the Load Scenario window that scenario_load
//! runs where no scenario is named): its texts and art, its buttons, its
//! run, its paint and the description of the chosen scenario, its row
//! icons, its buttons' handler and the end of Conquests!' list of
//! scenarios. Its lists (`screens::scenario_list`) are filled and shown by
//! the run.

use civ3_base::crt::strings::write_decimal;
use civ3_base::text::cstr;
use civ3_engine::files::TextReader;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::game::Game;
use civ3_game::scenario::Scenario;

use crate::advisor_text::{set_font, style};
use crate::advisors::advisors_map_view::minimap_draw;
use crate::art::interface_art::line_or_empty;
use crate::art::interface_art::source_literals::str_main_gui_labels;
use crate::controls::Button;
use crate::controls::button_input::set_class;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::list_box::{ListBox, ListBoxBase};
use crate::popup::popup_reset::close_popups;
use crate::scenario_list::ScenarioScreen;
use crate::screens::scenario_list::{
	ScenarioList, cursor_id, list, list_mut, search_from_first, search_next,
};
use crate::state::UiCx;

mod source_literals {
	civ3_base::literal!(pub rule_bits: [i32; 12] = [
		64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 131072, 262144
	]);
	civ3_base::string!(pub str_by = b" X ");
	civ3_base::string!(pub str_file_icons = b"Art\\file.pcx");
	civ3_base::string!(pub str_scenario_background = b"Art\\Scenario Mgmt\\x_Scenario Mgmt Back.pcx");
	civ3_base::string!(pub str_scenario_pane = b"Art\\Scenario Mgmt\\SCENARIO POP UP.PCX");
	civ3_base::string!(pub str_scenario_window_labels = b"SCENARIO_WINDOW_LABELS");
	civ3_base::literal!(pub victory_condition_bits: [i32; 6] = [1, 2, 4, 8, 16, 65536]);
}

/// A label's line, from 0x958: its tooltips (0, 1), the prompts without and
/// with a preview (2, 3), the players' and the map's captions (4, 5), the
/// victory conditions' captions with and without the defaults (6, 7), the
/// rules' (8, 9) and the title (10).
fn label(cx: &UiCx<'_>, id: WindowId, k: usize) -> Vec<u8> {
	cx.ui.windows.part::<ScenarioScreen>(id).labels[k]
		.view()
		.to_vec()
}

fn resolve(cx: &mut UiCx<'_>, name: &[u8]) -> Vec<u8> {
	Scenario::resolve(&mut cx.rules(), name, true).to_vec()
}

/// The sprite cut from the frame's surface at (x, y), w by h.
fn cut(cx: &mut UiCx<'_>, sprite: SpriteRef, surface: &Surface, x: u32, y: u32, w: u32, h: u32) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.from_surface(
		cx.es,
		Some(surface),
		x as i32,
		y as i32,
		w as i32,
		h as i32,
		1,
		1,
	);
	cx.es.sprites[sprite] = lent;
}

/// The surface's jgl surface's height and width (asked in that order), 0
/// where it has none.
fn jgl_size(cx: &UiCx<'_>, surface: &Surface) -> (u32, u32) {
	match surface.jgl_surface {
		Some(jgl) => {
			let s = &cx.es.jgl_state.surfaces[jgl];
			(s.get_width(), s.get_height())
		}
		None => (0, 0),
	}
}

/// The paint's colour, RGB555's black: each text's set-up asks jgl's
/// IsRGB565 (slot 0xb4), which answers 0.
const black: u32 = 0x8000_0000;

/// The font set (font_get's size and style) and the style's colour, as
/// each text sets them.
fn font(cx: &mut UiCx<'_>, at: SurfaceAt, size: i32, style_: i32, colour: u32) {
	let f = font_get(cx, size, style_);
	set_font(cx, at, f);
	style(cx, at, colour);
}

fn centered(cx: &mut UiCx<'_>, at: SurfaceAt, s: &[u8], x: u32, y: u32, w: u32) {
	let s = cstr::view(s);
	Surface::draw_text_centered(cx, at, s, x, y, w, s.len() as i32);
}

fn draw_at(cx: &mut UiCx<'_>, at: SurfaceAt, s: &[u8], x: u32, y: u32) {
	let s = cstr::view(s);
	Surface::draw_text(cx, at, s, x, y, s.len() as i32);
}

/// _itoa's decimal digits of `v`.
fn itoa(v: i32) -> Vec<u8> {
	let mut digits = [0u8; 16];
	write_decimal(&mut digits, v);
	cstr::view(&digits).to_vec()
}

/// The rules' captions, a bit each of GAME's rules: the labels' 0x89c to
/// 0x8b0 for the defaults' victory conditions, 0x8b4 to 0x8e0 for the
/// rules.
fn rules(cx: &mut UiCx<'_>, at: SurfaceAt, bits: &[i32], first: u32, end: u32, x: u32) {
	let mut n = 0u32;
	let mut k = first;
	while k < end {
		let bit = bits[((k - first) / 4) as usize] as u32;
		if cx.gs.scenario.game_setup.rules & bit != 0 {
			cx.es.temp_str.data_mut()[0] = 0;
			let s = civ3_game::state::labels::get(cx.gs, cx.es, k)
				.unwrap_or_default()
				.to_vec();
			cx.es.temp_str.assign(&s);
			let y = Surface::line_height(cx, at)
				.wrapping_mul(n)
				.wrapping_add(0x15d);
			n += 1;
			let text = cx.es.temp_str.view().to_vec();
			draw_at(cx, at, &text, x, y);
		}
		k += 4;
	}
}

/// An engine surface's release, the surface lent out of its arena.
fn release_surface(cx: &mut UiCx<'_>, surface: civ3_engine::pcx::SurfaceRef) -> u32 {
	let mut lent = std::mem::take(&mut cx.es.surfaces[surface]);
	let result = lent.release_surface(cx.es);
	cx.es.surfaces[surface] = lent;
	result
}

/// The atexit end of Conquests!' list (0x0059eb50): its destructor.
pub fn conquests_scenario_list_destroy(cx: &mut UiCx<'_>) {
	cx.ui.conquests_scenario_list.destruct(cx.es);
}

impl ScenarioScreen {
	/// Its labels (0x0059eb70): Text\labels.txt's SCENARIO_WINDOW_LABELS.
	pub fn load_labels(cx: &mut UiCx<'_>, id: WindowId) {
		let mut reader = TextReader::new();
		reader.init(0x104);
		let file = resolve(cx, str_main_gui_labels.get());
		if !reader.open(
			cx.es,
			Some(&file),
			Some(source_literals::str_scenario_window_labels.get()),
		) {
			for k in 0..11 {
				let label = &mut cx.ui.windows.part_mut::<ScenarioScreen>(id).labels[k];
				label.data_mut()[0] = 0;
				// lstrcpynA's: at most 0x103 bytes, and a NUL after them. A
				// line past the file's end is empty, where the original
				// copies through the null line and faults.
				let line = line_or_empty(reader.read_line());
				let n = line.len().min(0x103);
				let data = label.data_mut();
				data[..n].copy_from_slice(&line[..n]);
				data[n] = 0;
			}
			reader.close();
		}
		reader.destruct();
	}

	/// Its art (0x0059dab0): the background, the list box's frame (eight
	/// sprites and the middle's surface) from Art\Scenario Mgmt\SCENARIO POP
	/// UP.PCX, and the icons of a BIC, a BIX and another file from
	/// Art\file.pcx, into the screen's globals.
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) {
		let _ = id;
		let mut surface = Surface::new(cx);
		let read = |cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8]| {
			let path = resolve(cx, name);
			surface.read_pcx(cx, &path, None, 0, 0x100, 2);
		};
		read(
			cx,
			&mut surface,
			source_literals::str_scenario_background.get(),
		);
		let (w, h) = jgl_size(cx, &surface);
		let background = cx.ui.scenario_background;
		cut(cx, background, &surface, 0, 0, w, h);
		surface.release_surface(cx.es);
		read(cx, &mut surface, source_literals::str_scenario_pane.get());
		let ui = &*cx.ui;
		let pane = [
			(ui.scenario_pane_top_left, 0xfb, 1),
			(ui.scenario_pane_top, 0x139, 1),
			(ui.scenario_pane_top_right, 0x177, 1),
			(ui.scenario_pane_left, 0xfb, 0x2e),
			(ui.scenario_pane_right, 0x177, 0x2e),
			(ui.scenario_pane_bottom_left, 0xfb, 0x5b),
			(ui.scenario_pane_bottom, 0x139, 0x5b),
			(ui.scenario_pane_bottom_right, 0x177, 0x5b),
		];
		for (sprite, x, y) in pane {
			cut(cx, sprite, &surface, x, y, 0x3d, 0x2c);
		}
		let middle = cx.ui.scenario_pane_middle;
		cx.with_surface(SurfaceAt::Engine(middle), |calls, m| {
			m.init(calls, 0x3d, 0x2c, 0, 1, 0, 0);
			surface.copy_area(calls.es(), Some(m), 0x139, 0x2e, 0, 0, 0x3d, 0x2c);
		});
		surface.release_surface(cx.es);
		read(cx, &mut surface, source_literals::str_file_icons.get());
		let (bic, bix, file) = (
			cx.ui.scenario_icon_bic,
			cx.ui.scenario_icon_bix,
			cx.ui.scenario_icon_file,
		);
		cut(cx, bic, &surface, 0x41, 1, 0x10, 0xe);
		cut(cx, bix, &surface, 0x31, 1, 0x10, 0xe);
		cut(cx, file, &surface, 0x51, 1, 0x10, 0xe);
		surface.release_surface(cx.es);
		surface.destruct(cx);
	}

	/// Its buttons (0x0059d150): OK (-1) and close (-2), with their
	/// tooltips (the labels' 0x104 and 0) and their three sprites each,
	/// shown.
	pub fn make_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let s = cx.ui.windows.part::<ScenarioScreen>(id);
		let buttons = [
			(s.ok_button.id, -1, 0x3c5, cx.ui.ok_button_sprites, 1),
			(s.close_button.id, -2, 0x3e3, cx.ui.close_button_sprites, 0),
		];
		for (button, button_id, x, sprites, tip) in buttons {
			let normal = &cx.es.sprites[sprites[0]];
			let (w, h) = (normal.width, normal.height);
			Button::create_button(cx, button, None, button_id, x, 0x2df, w, h, Some(id), 0);
			cx.ui.windows.part_mut::<Button>(button).images = sprites.map(Some);
			let tip = label(cx, id, tip);
			Button::set_tooltip(cx, button, Some(&tip));
			dispatch::close(cx, button);
		}
	}

	/// The screen run (0x0059ec50): made, filled, shown, played and ended.
	pub fn run_screen(cx: &mut UiCx<'_>, id: WindowId) {
		ScenarioScreen::load_labels(cx, id);
		ScenarioScreen::load_art(cx, id);
		ScenarioScreen::fill_list(cx, id);
		let background = &cx.es.sprites[cx.ui.scenario_background];
		let (w, h) = (background.width, background.height);
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		Form::create(
			cx,
			id,
			(sw - w) / 2,
			(sh - h) / 2,
			w,
			h,
			None,
			0,
			None,
			None,
			None,
		);
		ScenarioScreen::make_buttons(cx, id);
		ScenarioScreen::show_screen(cx, id);
		window_open(cx, id, 0);
		// The list box's window, by its virtual base, its OK and its close
		// button shown (their slot 4).
		let s = cx.ui.windows.part::<ScenarioScreen>(id);
		let (list_box, ok, close) = (s.list.id, s.ok_button.id, s.close_button.id);
		dispatch::open(cx, list_box, 0);
		dispatch::open(cx, ok, 0);
		dispatch::open(cx, close, 0);
		close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
		ScenarioScreen::end_screen(cx, id);
	}

	/// The chosen scenario's map's picture made (0x0059ed20) where it has a
	/// map (the sections' second word): 230 by 110, its height divided by
	/// the map's width over its height (an integer quotient) where that is
	/// above 1, or its width by the height over the width where that is 0;
	/// its width made even; drawn by the minimap's draw, and previewed 2.
	/// Else previewed 0.
	pub fn describe(cx: &mut UiCx<'_>, id: WindowId) {
		let preview = cx.ui.windows.part::<ScenarioScreen>(id).preview;
		release_surface(cx, preview.0);
		if cx.gs.scenario.sections_loaded[1] == 0 {
			cx.ui.windows.part_mut::<ScenarioScreen>(id).previewed = 0;
			return;
		}
		let map = &cx.gs.scenario.map;
		let (mut w, mut h) = (0xe6, 0x6e);
		let ratio = map.width / map.height;
		if ratio > 1 {
			h = 0x6e / ratio;
		} else if ratio < 1 {
			w = 0xe6 / (map.height / map.width);
		}
		if w & 1 != 0 {
			w += 1;
		}
		cx.with_surface(SurfaceAt::Engine(preview.0), |calls, s| {
			s.init(calls, w as u32, h as u32, 0x10, 1, 0, 0)
		});
		minimap_draw(cx, SurfaceAt::Engine(preview.0), w, h);
		cx.ui.windows.part_mut::<ScenarioScreen>(id).previewed = 2;
	}

	/// `void paint()`, slot 0x58 (0x0059fc70): the background, the title,
	/// then the chosen scenario's description, which the original's tail
	/// jump to it draws.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let background = cx.ui.scenario_background;
		crate::art_loader::draw_sprite(cx, background, at, 0, 0, None);
		font(cx, at, 0x18, 0, black);
		let title = label(cx, id, 10);
		cx.es.temp_str.assign(&title);
		text_spread(cx.es.temp_str.data_mut(), 0x1000, 0x20, 2);
		let title = cx.es.temp_str.view().to_vec();
		centered(cx, at, &title, 0xd3, 0x1c, 0x22e);
		ScenarioScreen::draw_description(cx, id);
	}

	/// The description's part of the paint (0x0059fc70's tail): the players
	/// (a scenario's leaders, else the map's civilizations) where the
	/// scenario has a map or leaders and a human one, its title, its
	/// description, the victory conditions (the default ones' caption or
	/// each of GAME's), the rules, then the map's picture or the prompt
	/// (with or without a preview), and the map's size where it has one.
	pub fn draw_description(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let sc = &cx.gs.scenario;
		let has_map = sc.sections_loaded[1] != 0;
		let has_players = sc.leader_count > 0 && sc.first_human_player > -1;
		if has_map || has_players {
			font(cx, at, 0x12, 0, black);
			let mut t = label(cx, id, 4);
			t.extend_from_slice(civ3_base::literals::source::str_space.get());
			let sc = &cx.gs.scenario;
			t.extend_from_slice(&itoa(if has_players {
				sc.leader_count
			} else {
				sc.map.civ_count
			}));
			cx.es.temp_str.assign(&t);
			let t = cx.es.temp_str.view().to_vec();
			centered(cx, at, &t, 0x1f6, 0x5a, 0x1c5);
		}
		let f = font_get(cx, 0x16, 0);
		set_font(cx, at, f);
		style(cx, at, 0x80007fd9);
		let title = cx.gs.scenario.version.title.view().to_vec();
		cx.es.temp_str.assign(&title);
		let title = cx.es.temp_str.view().to_vec();
		centered(cx, at, &title, 0x1f6, 0x7c, 0x1c5);
		font(cx, at, 0xe, 0, black);
		let description = cx.gs.scenario.version.description.view().to_vec();
		Surface::draw_text_fit(cx, at, Some(&description), 0x1f6, 0xaa, 0x1c5);
		font(cx, at, 0x12, 2, black);
		let kind = Game::has_setup_kind(cx.gs, 2);
		let caption = label(cx, id, if kind { 6 } else { 7 });
		centered(cx, at, &caption, 0x1f6, 0x140, 0x1c5);
		let setup = &cx.gs.scenario.game_setup;
		let (default_victory, default_rules) =
			(setup.default_victory_conditions, setup.use_default_rules);
		if default_victory != 0 {
			font(cx, at, 0xe, 2, black);
			let text = label(cx, id, 9);
			draw_at(cx, at, &text, 0x1f6, 0x15d);
		} else {
			font(cx, at, 0xe, 0, black);
			rules(
				cx,
				at,
				source_literals::victory_condition_bits.get(),
				0x89c,
				0x8b4,
				0x1eb,
			);
		}
		if default_rules != 0 {
			font(cx, at, 0xe, 2, black);
			let text = label(cx, id, 8);
			draw_at(cx, at, &text, 0x2e7, 0x15d);
		} else {
			font(cx, at, 0xe, 0, black);
			rules(
				cx,
				at,
				source_literals::rule_bits.get(),
				0x8b4,
				0x8e4,
				0x2dc,
			);
		}
		let (previewed, preview) = {
			let s = cx.ui.windows.part::<ScenarioScreen>(id);
			(s.previewed, s.preview)
		};
		match previewed {
			2 => {
				let (mw, mh) = jgl_size(cx, &cx.es.surfaces[preview.0]);
				let to_x = (0xe6 - mw as i32) / 2 + 0x26f;
				let to_y = (0x6e - mh as i32) / 2 + 0x213;
				cx.with_surfaces(SurfaceAt::Engine(preview.0), at, |calls, map, s| {
					map.copy_area(calls.es(), Some(s), 0, 0, to_x as u32, to_y as u32, mw, mh)
				});
			}
			1 | 0 => {
				font(cx, at, 0x10, 2, black);
				let prompt = label(cx, id, if previewed == 1 { 3 } else { 2 });
				Surface::draw_text_in(
					cx,
					at,
					&prompt,
					0x26f,
					0x213,
					0xe6,
					0x6e,
					prompt.len() as i32,
				);
			}
			_ => {}
		}
		if !has_map {
			return;
		}
		font(cx, at, 0x12, 0, black);
		let mut t = label(cx, id, 5);
		t.extend_from_slice(civ3_base::literals::source::str_space.get());
		t.extend_from_slice(&itoa(cx.gs.scenario.map.width));
		t.extend_from_slice(source_literals::str_by.get());
		t.extend_from_slice(&itoa(cx.gs.scenario.map.height));
		cx.es.temp_str.assign(&t);
		let t = cx.es.temp_str.view().to_vec();
		centered(cx, at, &t, 0x26f, 0x28a, 0xe6);
	}

	/// Its buttons' handler (0x0059f620): close (-2) empties the path, with
	/// sound 1; OK (-1) empties the BIQ data, with sound 0; either closes
	/// the screen (its slot 8).
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == -2 {
			cx.ui.windows.part_mut::<ScenarioScreen>(id).path.data_mut()[0] = 0;
			play_sound_effect(&mut cx.rules(), 1);
		} else if button == -1 {
			Scenario::set_up(&mut cx.rules());
			play_sound_effect(&mut cx.rules(), 0);
		} else {
			return;
		}
		dispatch::close(cx, id);
	}

	/// Its slot that sets the list box's selection (0x0059f670): its slot
	/// 0x104 with the argument, then 0xd4 with none.
	pub fn select_scenario(cx: &mut UiCx<'_>, id: WindowId, arg: u32) {
		dispatch::list_selection(cx, id, arg as i32);
		dispatch::invoke_button(cx, id, -1);
	}

	/// Its end (0x0059ce50): its two buttons hidden (their slot 0x170), its
	/// list box's rows cleared (the list's clear inlined) and the box
	/// cleared, its art released, Conquests!'s three lists of scenarios
	/// cleared (the same) with their cursors' index 0, and its surface at
	/// 0x59c released, a tail call. Its result is the release's.
	pub fn end_screen(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let s = cx.ui.windows.part::<ScenarioScreen>(id);
		let (close, ok, list_box, preview) =
			(s.close_button.id, s.ok_button.id, s.list.id, s.preview);
		dispatch::reset(cx, close);
		dispatch::reset(cx, ok);
		list_box_clear_rows_inline(cx, list_box);
		let b = cx.ui.windows.part_mut::<ListBox>(list_box);
		b.part.selected = 0;
		b.top = 0;
		b.lines = 0;
		ListBox::clear(cx, list_box);
		let middle = cx.ui.scenario_pane_middle;
		release_surface(cx, middle);
		let ui = &*cx.ui;
		let sprites = [
			ui.scenario_background,
			ui.scenario_pane_bottom,
			ui.scenario_pane_bottom_left,
			ui.scenario_pane_bottom_right,
			ui.scenario_pane_left,
			ui.scenario_pane_right,
			ui.scenario_pane_top,
			ui.scenario_pane_top_left,
			ui.scenario_pane_top_right,
			ui.scenario_icon_bic,
			ui.scenario_icon_bix,
		];
		for sprite in sprites {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.release(cx.es);
			cx.es.sprites[sprite] = lent;
		}
		for which in [ScenarioList::bic, ScenarioList::bix, ScenarioList::biq] {
			let l = list_mut(cx.ui, which);
			l.clear_names(cx.es);
			l.list.index = 0;
		}
		release_surface(cx, preview.0)
	}

	/// Its constructor (0x0059cc90): the form, its surface at 0x59c, its two
	/// buttons and its list box (complete), then its argument at 0x2908.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId, scenarios: i32) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(scenario_screen_vtable),
			civ3_base::vtable!(scenario_screen_part_vtable),
		);
		let s = cx.ui.windows.part::<ScenarioScreen>(id);
		let (preview, close, ok, list_box) =
			(s.preview, s.close_button.id, s.ok_button.id, s.list.id);
		let surface = Surface::new(cx);
		cx.es.surfaces[preview.0] = surface;
		Button::construct(cx, close);
		Button::construct(cx, ok);
		ListBox::construct(cx, list_box);
		cx.ui.windows.part_mut::<ScenarioScreen>(id).scenarios = scenarios;
	}

	/// Its destructor (0x0059cd50): its end (as its run's), then its
	/// members' destructors, the last first: its list box (complete), its
	/// two buttons and its surface at 0x59c; then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(scenario_screen_vtable),
			civ3_base::vtable!(scenario_screen_part_vtable),
		);
		ScenarioScreen::end_screen(cx, id);
		let s = cx.ui.windows.part::<ScenarioScreen>(id);
		let (preview, close, ok, list_box) =
			(s.preview, s.close_button.id, s.ok_button.id, s.list.id);
		ListBox::destruct(cx, list_box);
		Button::destruct(cx, ok);
		Button::destruct(cx, close);
		let mut surface = std::mem::take(&mut cx.es.surfaces[preview.0]);
		surface.destruct(cx);
		cx.es.surfaces[preview.0] = surface;
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0 (0x0059cd30): its
	/// destructor, and its storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ScenarioScreen::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface part's deleting
	/// destructor, the screen's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ScenarioScreen::delete_instance(cx, id, flags);
	}
}

/// A row's icon, the list box's callback (0x0059fa80): the file's of the
/// row's id in the first list that has it, BIQs', BICs' then BIXs',
/// centred in the row's height a quarter of the icon's width in. Each
/// list's cursor is left at its search's end.
pub fn scenario_row_draw(
	cx: &mut UiCx<'_>,
	form: WindowId,
	id: i32,
	row: i32,
	left: i32,
	top: i32,
	height: i32,
) {
	let _ = row;
	if cx.es.jgl.is_some() {
		civ3_jgl::graphsy::Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
	}
	let icons = [
		(ScenarioList::biq, cx.ui.scenario_icon_file),
		(ScenarioList::bic, cx.ui.scenario_icon_bic),
		(ScenarioList::bix, cx.ui.scenario_icon_bix),
	];
	for (which, icon) in icons {
		if list(cx.ui, which).list.first.is_none() {
			continue;
		}
		search_from_first(list_mut(cx.ui, which));
		for _ in 0..list(cx.ui, which).list.count {
			if cursor_id(cx, list(cx.ui, which)) == id {
				let sprite = &cx.es.sprites[icon];
				let (w, h) = (sprite.width, sprite.height);
				crate::art_loader::draw_sprite(
					cx,
					icon,
					SurfaceAt::Form(form),
					(w / 4 + left) as u32,
					((height - h) / 2 + top) as u32,
					None,
				);
				return;
			}
			search_next(&cx.es.name_nodes, list_mut(cx.ui, which));
		}
	}
}

/// The list box's rows emptied, as the screen's end inlines the list's
/// clear.
fn list_box_clear_rows_inline(cx: &mut UiCx<'_>, list_box: WindowId) {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(list_box).rows;
	rows.clear_names(cx.es);
}
