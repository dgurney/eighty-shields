//! The Campaigns screen (`crate::hall_of_fame_screen::CampaignScreen`): its
//! constructor and destructor, its set-up, its show and run, its paint and
//! its table of the campaigns' record, the search for the next campaign's
//! file, and its buttons; and the key handler that the Hall of Fame shares.
//!
//! The paint's title rectangle, the table's score text and the search's
//! scenario screen are where the original's frames have them.

use civ3_base::crt::strings::write_decimal;
use civ3_base::text::cstr;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::hall_of_fame::CampaignRecord;
use civ3_game::save::hall_of_fame as records;
use civ3_game::state::scenario;

use crate::art_loader::{Art, copy_from, cut_from};
use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_host::window_set_host;
use crate::hall_of_fame_screen::{CampaignScreen, HallOfFame};
use crate::popup::popup_reset::close_popups;
use crate::scenario_list::ScenarioScreen;
use crate::state::UiCx;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::pcx::SurfaceClass;

mod source_literals {
	civ3_base::string!(pub str_campaign_background = b"art\\Advisors\\CampRecBG.pcx");
	civ3_base::string!(pub str_campaign_buttons = b"art\\interface\\campRec.pcx");
}
use source_literals::*;

/// The labels of #CAMPAIGN_RECORD (campaign_labels, lines of 0x104): the
/// title, the table's heads (the scenario, the score, the civilization and
/// the difficulty) and an unplayed campaign's score.
const label_size: u32 = 0x104;
const title_label: usize = 0;
const scenario_label: usize = 3;
const score_label: usize = 6;
const civilization_label: usize = 4;
const difficulty_label: usize = 5;
const unplayed_label: usize = 7;

/// The table's columns past its left (the background's, + 0xc4), and its
/// rows' step.
const score_column: i32 = 0xd8;
const civilization_column: i32 = 0x14a;
const difficulty_column: i32 = 0x1fe;
const row_step: i32 = 0x18;
/// The screen's buttons' ids (campaign_screen_init's): Exit, the Hall of
/// Fame, Next.
const exit_id: i32 = 2;
const hall_of_fame_id: i32 = 3;
const next_id: i32 = 4;
/// The Next button's size, and its sprites' in campRec.pcx, one below the
/// other.
const next_width: i32 = 0x56;
const next_height: i32 = 0x18;
/// The keys that close it: Escape (with the sound of a cancel) and Return.
const key_escape: i32 = 0x1b;
const key_return: i32 = 0xd;

fn label(cx: &UiCx<'_>, k: usize) -> Vec<u8> {
	cx.gs.campaign_labels[k].view().to_vec()
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a CampaignScreen {
	cx.ui.windows.part::<CampaignScreen>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut CampaignScreen {
	cx.ui.windows.part_mut::<CampaignScreen>(id)
}

fn to_temp(cx: &mut UiCx<'_>, src: &[u8]) {
	cx.es.temp_str.assign(src);
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The text of `src` drawn by way of temp_str.
fn draw_text(
	cx: &mut UiCx<'_>,
	id: WindowId,
	font: Option<DrawingFontRef>,
	src: &[u8],
	x: i32,
	y: i32,
) {
	to_temp(cx, src);
	let text = temp(cx);
	Surface::draw_text_at(
		cx,
		SurfaceAt::Form(id),
		font,
		&text,
		x as u32,
		y as u32,
		text.len() as i32,
	);
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<DrawingFontRef>) {
	let es: &civ3_engine::state::EngineState = cx.es;
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_font(es, font, None, None, None);
}

/// The screen's colours are RGB555's: the originals ask jgl's IsRGB565
/// (slot 0xb4) for each, even black, which answers 0.
fn table_text_style(cx: &mut UiCx<'_>, id: WindowId, color: u32) {
	SurfaceAt::Form(id)
		.get(cx)
		.set_style0(color, 0xffffffff, 2, 2);
}

/// The renderer's line set up for the table's rules: half opaque, of 6.
fn rule_style(cx: &mut UiCx<'_>) {
	let line = &mut cx.es.opengl_renderer;
	line.set_opacity(0x80);
	line.set_line_width(6);
}

/// The line object made ready to draw on the screen's surface.
fn lines_init(cx: &mut UiCx<'_>, id: WindowId) {
	let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
	cx.with_surface(SurfaceAt::Form(id), |calls, surface| {
		lines.init(civ3_engine::pcx::SurfaceOwner::es(calls), Some(surface));
	});
	cx.es.opengl_renderer = lines;
}

/// The width and height of a frame's surface's image (its jgl surface's),
/// 0 without one.
fn image_size(cx: &UiCx<'_>, surface: &Surface) -> (i32, i32) {
	match surface.jgl_surface {
		Some(jgl) => {
			let image = &cx.es.jgl_state.surfaces[jgl];
			(image.get_width() as i32, image.get_height() as i32)
		}
		None => (0, 0),
	}
}

fn screen_width(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_width
}
fn screen_height(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_height
}

impl CampaignScreen {
	/// The screen's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(campaign_screen_vtable);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(campaign_screen_part_vtable),
			owner_window: Some(id),
		};
	}

	fn members(cx: &UiCx<'_>, id: WindowId) -> ([civ3_engine::flc::SpriteRef; 4], [WindowId; 3]) {
		let s = screen(cx, id);
		(
			[
				s.background.0,
				s.next_images[0].0,
				s.next_images[1].0,
				s.next_images[2].0,
			],
			[s.exit_button.id, s.hall_of_fame_button.id, s.next_button.id],
		)
	}

	/// Its constructor (0x004a9c00), its members': its form, its
	/// background, its exit and Hall of Fame buttons, Next's three images
	/// and its button.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		CampaignScreen::set_class(cx, id);
		let (sprites, [exit, hall, next]) = CampaignScreen::members(cx, id);
		cx.es.sprites[sprites[0]] = Sprite::new();
		Button::construct(cx, exit);
		Button::construct(cx, hall);
		for &sprite in &sprites[1..] {
			cx.es.sprites[sprite] = Sprite::new();
		}
		Button::construct(cx, next);
	}

	/// Its destructor at the exit, its members' the last first, then its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		CampaignScreen::set_class(cx, id);
		let (sprites, [exit, hall, next]) = CampaignScreen::members(cx, id);
		Button::destruct(cx, next);
		for &sprite in sprites[1..].iter().rev() {
			destruct_sprite(cx, sprite);
		}
		Button::destruct(cx, hall);
		Button::destruct(cx, exit);
		destruct_sprite(cx, sprites[0]);
		Form::destruct(cx, id);
	}

	/// The screen set up (campaign_screen_init): its record read again (or
	/// made), the background and the buttons, the Hall of Fame and Next
	/// ones only with `show_next`. 1. The surface and the rectangle are
	/// where the original's frame has them; the record's read makes and
	/// ends its mapped file, which the original keeps in this frame too.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId, show_next: u8) -> bool {
		let mut surface = Surface::new(cx);
		screen_mut(cx, id).show_next = show_next;
		CampaignRecord::read_file(&mut cx.rules());
		let (width, height) = (screen_width(cx), screen_height(cx));
		surface.init(cx, width as u32, height as u32, 0, 1, 0, 0);
		let path = Art::resolve(cx, str_campaign_background.get());
		surface.read_pcx(cx, &path, None, 0, 0x100, 1);
		// The background's sprite of the whole picture, by its image's size
		// (the surface's +4, an object of jgl's, whose vtable gives it).
		let (w, h) = image_size(cx, &surface);
		let background = screen(cx, id).background.0;
		copy_from(cx, background, &mut surface, 0, 0, w, h, 1, 1);
		surface.release_surface(cx.es);
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: screen_width(cx),
			bottom: screen_height(cx),
		};
		Form::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None);
		let half =
			|dimension: i32, size: i32| (dimension as u32).wrapping_sub(size as u32) as i32 / 2;
		let left = half(screen_width(cx), CampaignScreen::width(cx, id));
		let top = half(screen_height(cx), CampaignScreen::height(cx, id));

		// The four calls leave their arguments on the stack until the last.
		window_set_host(cx, Some(id));
		Window::show(cx, id);
		let main_screen = cx.ui.main_screen.id;
		window_set_host(cx, Some(main_screen));
		Window::show(cx, main_screen);
		if show_next != 0 {
			let hall = screen(cx, id).hall_of_fame_button.id;
			let sprites = cx.ui.ok_button_sprites;
			let (w, h) = sprite_size(cx, sprites[0]);
			Button::create_button(
				cx,
				hall,
				None,
				hall_of_fame_id,
				left + 0x3c0,
				top + 0x2da,
				w,
				h,
				Some(id),
				0,
			);
			images(cx, hall, sprites);
			let tip = label(cx, 1);
			Button::set_tooltip(cx, hall, Some(&tip));
			let path = Art::resolve(cx, str_campaign_buttons.get());
			surface.read_pcx(cx, &path, None, 0, 0x100, 2);
			let next_images = screen(cx, id).next_images.map(|sprite| sprite.0);
			for (k, &sprite) in next_images.iter().enumerate() {
				cut_from(
					cx,
					sprite,
					&surface,
					0,
					k as i32 * next_height,
					next_width,
					next_height,
					1,
					1,
				);
			}
			let next = screen(cx, id).next_button.id;
			let text = label(cx, 8);
			Button::create_button(
				cx,
				next,
				Some(&text),
				next_id,
				left + 200,
				top + 10,
				next_width,
				next_height,
				Some(id),
				0,
			);
			images(cx, next, next_images);
			let tip = label(cx, 9);
			Button::set_tooltip(cx, next, Some(&tip));
			dispatch::close(cx, next);
		}
		let exit = screen(cx, id).exit_button.id;
		let sprites = cx.ui.close_button_sprites;
		let (w, h) = sprite_size(cx, sprites[0]);
		Button::create_button(
			cx,
			exit,
			None,
			exit_id,
			left + 0x3de,
			top + 0x2da,
			w,
			h,
			Some(id),
			0,
		);
		images(cx, exit, sprites);
		let tip = label(cx, 2);
		Button::set_tooltip(cx, exit, Some(&tip));
		surface.destruct(cx);
		true
	}

	/// Its show (set up with `show_next`, opened over the popups closed,
	/// and run), whose result is 1 where Next closed it.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, show_next: u8) -> i32 {
		screen_mut(cx, id).result = 0;
		if CampaignScreen::init(cx, id, show_next) {
			window_open(cx, id, 0);
			close_popups(cx, false);
			dispatch::run(cx, id, 0, None, None);
		}
		screen(cx, id).result
	}

	/// `void paint()`, slot 0x58: the background centred on the screen,
	/// the title in its box (spread as the labels' texts are), the table,
	/// and the buttons redrawn: the Hall of Fame's where it shows, and
	/// Exit.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let x = (screen_width(cx) - CampaignScreen::width(cx, id)) / 2;
		let y = (screen_height(cx) - CampaignScreen::height(cx, id)) / 2;
		lines_init(cx, id);
		Form::clear(cx, id, 0x80000000);
		let background = screen(cx, id).background.0;
		crate::art_loader::draw_sprite(
			cx,
			background,
			SurfaceAt::Form(id),
			x as u32,
			y as u32,
			None,
		);
		let font = font_get(cx, 0x18, 0);
		set_font(cx, id, font);
		table_text_style(cx, id, 0x80000000);
		let title = label(cx, title_label);
		to_temp(cx, &title);
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x1a,
			right: 0x309,
			bottom: 0x34,
		};
		text_spread(cx.es.temp_str.data_mut(), label_size, 0x20, 2);
		let text = temp(cx);
		Surface::draw_text_in_rect(cx, SurfaceAt::Form(id), &text, &mut rect, text.len() as i32);
		CampaignScreen::draw_table(cx, id);
		let s = screen(cx, id);
		let (show_next, hall, exit) = (s.show_next, s.hall_of_fame_button.id, s.exit_button.id);
		if show_next != 0 {
			dispatch::refresh(cx, hall);
		}
		dispatch::refresh(cx, exit);
	}

	/// The table: its heads in a font of 18 and two rules under them, then
	/// a row in a font of 12 for each entry of the record in use: a won
	/// campaign's name, score (weighed by its difficulty), civilization and
	/// difficulty (their names kept in the entry the first time); an
	/// unplayed one's name and the unplayed label, in grey, the first of
	/// them that has its next file with the Next button shown by it.
	pub fn draw_table(cx: &mut UiCx<'_>, id: WindowId) {
		// The score's digits, where the original's frame has them.
		let mut digits = [0u8; 12];
		let heads = font_get(cx, 0x12, 0);
		set_font(cx, id, heads);
		table_text_style(cx, id, 0x80000000);
		let left = (screen_width(cx) - CampaignScreen::width(cx, id)) / 2 + 0xc4;
		let top = (screen_height(cx) - CampaignScreen::height(cx, id)) / 2 + 0x64;
		for (k, x) in [
			(scenario_label, left),
			(score_label, left + score_column),
			(civilization_label, left + civilization_column),
			(difficulty_label, left + difficulty_column),
		] {
			let text = label(cx, k);
			draw_text(cx, id, heads, &text, x, top + 0x19);
		}
		rule_style(cx);
		cx.es.opengl_renderer.set_color(0x80000000);
		for below in [0x31, 0x34] {
			let y = top + below;
			cx.es
				.opengl_renderer
				.draw_line(left - 0x14, y, left + 0x26c, y);
		}
		let rows = font_get(cx, 0xc, 0);
		set_font(cx, id, rows);
		let mut next_shown = false;
		let mut y = top + 0x49;
		let mut k = 0;
		while k < cx.gs.campaign_record.count {
			let (score, difficulty) = {
				let e = cx.gs.campaign_record.entry(k);
				(e.score, e.difficulty)
			};
			rule_style(cx);
			table_text_style(cx, id, 0x80000000);
			if records::score(score, difficulty) > 0 {
				let name = cx.gs.campaign_record.entry(k).name_text();
				draw_text(cx, id, rows, &name, left, y);
				write_decimal(&mut digits, records::score(score, difficulty));
				cx.es.temp_str.data_mut()[0] = 0;
				draw_text(cx, id, rows, cstr::view(&digits), left + score_column, y);
				// A civilization or a difficulty past the scenario's
				// records, of an edited CampaignRecord.hof, keeps its name
				// empty, where the original reads a record past the table.
				let civilization = cx.gs.campaign_record.entry(k).civilization;
				if cx.gs.campaign_record.entry(k).civilization_name.is_empty()
					&& in_table(&cx.gs.scenario.civilizations, civilization)
				{
					let noun = scenario::civilization(cx.gs, civilization)
						.get_noun(cx.es)
						.to_vec();
					cx.gs.campaign_record.entries.first[k as usize]
						.civilization_name
						.assign(cstr::view(&noun));
				}
				let civilization = cx.gs.campaign_record.entry(k).civilization_name_text();
				draw_text(cx, id, rows, &civilization, left + civilization_column, y);
				if cx.gs.campaign_record.entry(k).difficulty_name.is_empty()
					&& in_table(&cx.gs.scenario.difficulties, difficulty)
				{
					let name = scenario::difficulty(cx.gs, difficulty).name.view().to_vec();
					cx.gs.campaign_record.entries.first[k as usize]
						.difficulty_name
						.assign(&name);
				}
				let difficulty_text = cx.gs.campaign_record.entry(k).difficulty_name_text();
				draw_text(cx, id, rows, &difficulty_text, left + difficulty_column, y);
			} else {
				let entry_name = cx.gs.campaign_record.entry(k).name_text();
				if !next_shown && CampaignScreen::find_next(cx, id, &entry_name) {
					let next = screen(cx, id).next_button.id;
					Window::r#move(
						cx,
						next,
						(left + difficulty_column) as u32,
						(y - 0xb) as u32,
					);
					dispatch::open(cx, next, 0);
					next_shown = true;
				}
				draw_text(cx, id, rows, &entry_name, left, y);
				table_text_style(cx, id, 0x80004210);
				let unplayed = label(cx, unplayed_label);
				draw_text(cx, id, rows, &unplayed, left + score_column, y);
			}
			k += 1;
			y += row_step;
		}
	}

	/// The first file of Conquests!' folder for the campaign `name`, its
	/// path into the screen's next_path, found with a scenario screen on the
	/// frame (of Conquests!' folder).
	pub fn find_next(cx: &mut UiCx<'_>, id: WindowId, name: &[u8]) -> bool {
		let finder = cx.ui.windows.make::<ScenarioScreen>(cx.es).id;
		ScenarioScreen::construct(cx, finder, 0);
		let found = ScenarioScreen::find_scenario(cx, finder, name);
		if found {
			let path = cx.ui.windows.part::<ScenarioScreen>(finder).path;
			screen_mut(cx, id).next_path.assign(path.view());
		}
		ScenarioScreen::destruct(cx, finder);
		cx.ui.windows.free(cx.es, finder);
		found
	}

	/// A button (its vtable's slot 0xd4): each plays the click and closes
	/// the screen; the Hall of Fame's shows it then, and Next's makes the
	/// show's result 1.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != exit_id && button != hall_of_fame_id && button != next_id {
			return;
		}
		civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), 0);
		dispatch::close(cx, id);
		if button == hall_of_fame_id {
			let hall = cx.ui.hall_of_fame.id;
			HallOfFame::show(cx, hall);
		} else if button == next_id {
			screen_mut(cx, id).result = 1;
		}
	}

	/// A child list box's row chosen (its vtable's slot 0x10c, which only
	/// list_box_chosen calls, on the box's parent): Exit's button. The
	/// screen has no list box, so nothing calls it.
	pub fn list_chosen(cx: &mut UiCx<'_>, id: WindowId, _row: i32) -> u32 {
		dispatch::invoke_button(cx, id, exit_id);
		0
	}
}

/// A key (its vtable's slot 0x8c, also the Hall of Fame's, whose code is
/// the same): Escape and Return close the screen, each with its sound. 1.
pub fn screen_key_down(cx: &mut UiCx<'_>, id: WindowId, _character: i32, key: i32) -> u32 {
	if key == key_escape {
		civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), 1);
	} else if key == key_return {
		civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), 0);
	} else {
		return 1;
	}
	dispatch::end_modal(cx, id);
	dispatch::close(cx, id);
	Form::reset_form(cx, id);
	1
}

/// Whether `i` is a record of a table the scenario has (taken unsigned, as
/// the original's subscripts are).
fn in_table<T>(table: &Option<Vec<T>>, i: i32) -> bool {
	table
		.as_ref()
		.is_some_and(|records| (i as u32 as usize) < records.len())
}

/// A button's three images.
fn images(cx: &mut UiCx<'_>, button: WindowId, sprites: [civ3_engine::flc::SpriteRef; 3]) {
	let b = cx.ui.windows.part_mut::<Button>(button);
	for k in 0..3 {
		b.images[k] = Some(sprites[k]);
	}
}

fn sprite_size(cx: &UiCx<'_>, sprite: civ3_engine::flc::SpriteRef) -> (i32, i32) {
	let s = &cx.es.sprites[sprite];
	(s.width, s.height)
}

fn destruct_sprite(cx: &mut UiCx<'_>, sprite: civ3_engine::flc::SpriteRef) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.destruct(cx.es);
	cx.es.sprites[sprite] = lent;
}
