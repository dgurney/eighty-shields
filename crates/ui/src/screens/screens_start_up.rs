//! What the scenario's start-up asks of each global screen once, as the
//! game starts, after their static constructors and before the main menu:
//! their windows made over the screen of the size the scenario's run set,
//! their parts placed around its middle, and their tables reset.

use civ3_base::F32;
use civ3_base::crt::strings::same_ignoring_case;
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::{region_map_add, region_map_reset};
use civ3_game::map::TheMap;
use civ3_game::palace::Palace;
use civ3_game::scenario::Scenario;

use crate::advisor_demographics::Demographics;
use crate::advisors::AdvisorWords;
use crate::advisors_form::AdvisorsForm;
use crate::aerial_view::AerialView;
use crate::city_form::CityForm;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::ui_styles::font_get;
use crate::diplomacy_form::{DiplomacyForm, TradableItem, TradableLabel};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::window_host::window_set_host;
use crate::main_screen::MainScreen;
use crate::map::map_renderer::{set_map, with_own_surface};
use crate::palace_view::PalaceView;
use crate::popup::popup_setters::popup_set_owner;
use crate::scroll_bar::ScrollBar;
use crate::source_literals::str_art_city_background;
use crate::state::{InterfaceState, UiCx};
use crate::text_field::TextField;

// The screen's size, as the scenario's run set it (1024 by 768 and up);
// the original reads the globals afresh at each use.
fn the_screen_width(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_width
}

fn the_screen_height(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.screen_height
}

// Where a screen of 1024 by 768 starts on the screen, as the original
// halves the margin (toward zero).
fn left_margin(cx: &UiCx<'_>) -> i32 {
	(the_screen_width(cx) - 0x400) / 2
}

fn top_margin(cx: &UiCx<'_>) -> i32 {
	(the_screen_height(cx) - 0x300) / 2
}

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
// before each, even black, which answers 0.

/// Form::create's flags of a window drawn in its parent [guess], and of
/// the main screen's child form.
const child_flags: u32 = 0x1000020;
const main_child_flags: u32 = 0x1000022;
/// The colour a form is cleared with where its surface has no jgl surface
/// to give its own.
const no_clear_color: u32 = 0xff;

/// The turn window's surface cleared to its colour key.
fn turn_window_clear(cx: &mut UiCx<'_>, child: WindowId) {
	let colour = match cx.ui.windows.part::<Form>(child).surface.jgl_surface {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_clear_colour(),
		None => no_clear_color,
	};
	Form::clear(cx, child, colour);
}

/// The turn window's text style.
fn turn_window_style(cx: &mut UiCx<'_>, child: WindowId) {
	SurfaceAt::Form(child)
		.get(cx)
		.set_style0(0x80007fff, 0x80000000, 2, 2);
}

/// Where a 1024 by 768 block in the screen's middle starts, as the
/// start-ups place around it.
pub fn centred_block_corner(cx: &UiCx<'_>) -> (i32, i32) {
	(left_margin(cx), top_margin(cx))
}

/// The form's surface's jgl surface's width and height, its height asked
/// first, none without one.
fn jgl_size(cx: &UiCx<'_>, surface: &Surface) -> (u32, u32) {
	match surface.jgl_surface {
		Some(jgl) => {
			let s = &cx.es.jgl_state.surfaces[jgl];
			(s.get_width(), s.get_height())
		}
		None => (0, 0),
	}
}

impl MainScreen {
	/// The main screen's start-up: its scroll speed from the preferences,
	/// its form over the whole screen made the window's host, shown and the
	/// popups' parent and owner, opened without a paint; the line renderer
	/// on its surface; its turn window over it, cleared, opened and styled;
	/// and its animator's start-up.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let speed = civ3_game::prefs::read_int(
			&mut cx.rules(),
			civ3_base::literals::source::str_scroll_speed.get(),
			1,
			0,
		);
		cx.ui.windows.part_mut::<MainScreen>(id).scroll_speed = speed;
		let (w, h) = (the_screen_width(cx), the_screen_height(cx));
		Form::create(cx, id, 0, 0, w, h, None, 0, None, None, None);
		window_set_host(cx, Some(id));
		Window::show(cx, id);
		cx.ui.popup_parent = Some(id);
		let (w, h) = (the_screen_width(cx), the_screen_height(cx));
		popup_set_owner(cx, Some(id), 0, 0, w, h);
		dispatch::open(cx, id, Window::no_paint);
		cx.with_surface(SurfaceAt::Form(id), |calls, s| {
			let es = calls.es();
			let mut renderer = std::mem::take(&mut es.opengl_renderer);
			renderer.init(es, Some(s));
			calls.es().opengl_renderer = renderer;
		});
		let child = cx.ui.windows.part::<MainScreen>(id).turn_window.id;
		let (w, h) = (the_screen_width(cx), the_screen_height(cx));
		Form::create(
			cx,
			child,
			0,
			0,
			w,
			h,
			None,
			main_child_flags,
			Some(id),
			None,
			None,
		);
		turn_window_clear(cx, child);
		dispatch::open(cx, child, 0);
		turn_window_style(cx, child);
		cx.ui.windows.part_mut::<MainScreen>(id).animator.frequency = civ3_core::timer::frequency();
	}

	/// The turn window's surface cleared and styled again, as the start-up
	/// leaves it (the screen following the window's new size).
	pub fn restyle_turn_window(cx: &mut UiCx<'_>, id: WindowId) {
		let child = cx.ui.windows.part::<MainScreen>(id).turn_window.id;
		turn_window_clear(cx, child);
		turn_window_style(cx, child);
	}
}

impl AdvisorsForm {
	/// The advisors' start-up: their form, a 1024 by 768 block in the
	/// screen's middle over the main screen, no tip, nothing under the
	/// mouse, their fonts, and their six screens (the constructor leaves
	/// the last two places empty) taking its place as children of the
	/// form; no mood.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let (left, top) = centred_block_corner(cx);
		let main_screen = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			left,
			top,
			0x400,
			0x300,
			None,
			0x20,
			Some(main_screen),
			None,
			None,
		);
		let plain_font = font_get(cx, 10, 0);
		let bold_font = font_get(cx, 10, 1);
		let form = cx.ui.windows.part_mut::<AdvisorsForm>(id);
		form.tip.data_mut()[0] = 0;
		form.hovered = -1;
		form.plain_font = plain_font;
		form.bold_font = bold_font;
		AdvisorsForm::place_area(cx, id);
		let screens = cx.ui.windows.part::<AdvisorsForm>(id).screens;
		for screen in screens.into_iter().flatten() {
			let f = cx.ui.windows.part::<AdvisorsForm>(id);
			let mut area = UiRect {
				left: f.area_left,
				top: f.area_top,
				right: f.area_right,
				bottom: f.area_bottom,
			};
			Form::set_rect(
				cx,
				screen,
				Some(&mut area),
				None,
				0x1000000,
				Some(id),
				None,
				None,
			);
			dispatch::advisor_screen_made(cx, screen);
		}
		cx.ui.windows.part_mut::<AdvisorsForm>(id).mood = 0;
	}

	/// Its place (its own area_left to area_bottom, not its window's
	/// client area), the 1024 by 768 block in the screen's middle.
	pub fn place_area(cx: &mut UiCx<'_>, id: WindowId) {
		let (left, top) = centred_block_corner(cx);
		let f = cx.ui.windows.part_mut::<AdvisorsForm>(id);
		f.area_left = left;
		f.area_top = top;
		f.area_right = left + 0x400;
		f.area_bottom = top + 0x300;
	}
}

impl PalaceView {
	/// The palace's view's start-up: no style's art and parts, no places,
	/// each palace as palace_reset (0x0057cd70) resets it, no parts, no
	/// style and nothing under the mouse.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let view = cx.ui.windows.part_mut::<PalaceView>(id);
		for k in 0..5 {
			view.style_sprites[k] = None;
			view.part_needs[k] = None;
			view.part_counts[k] = 0;
		}
		view.places = None;
		for p in 0..Palace::count as usize {
			let palace = &mut cx.gs.palaces[p];
			palace.achievements = 0;
			palace.parts = [-1; 32];
			palace.levels_built = 0;
			palace.levels_to_build = 0;
			palace.built = 0;
		}
		let view = cx.ui.windows.part_mut::<PalaceView>(id);
		view.most_parts = 0;
		view.style = -1;
		view.hover = -1;
	}
}

impl Demographics {
	/// The demographics' start-up: no labels, no best cities, each
	/// statistic's value -1.0 (as the original stores its bits) and rank
	/// -1, no background.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let d = cx.ui.windows.part_mut::<Demographics>(id);
		for label in d.labels.iter_mut() {
			label.data_mut()[0] = 0;
		}
		d.best_cities = [-1; 5];
		for k in 0..Demographics::statistic_count as usize {
			d.values[k] = F32::new(-1.0);
			d.ranks[k] = -1;
		}
		d.background = None;
		true
	}
}

impl AerialView {
	/// The city view's start-up (0x00407940): the close button's box, no
	/// sprites, the first half of the arts taken by none, no terrain,
	/// culture or city, its art released and its tables filled.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let v = cx.ui.windows.part_mut::<AerialView>(id);
		v.close_box = [0x3cc, 0xf, 0x3f0, 0x35];
		for k in 0..0xf {
			v.road_sprites[k] = None;
		}
		for k in 0xf..0x12 {
			v.road_sprites[k] = None;
		}
		for k in 0..6 {
			v.low_tower_sprites[k] = None;
			v.low_tower_shadows[k] = None;
			if k < 4 {
				v.high_tower_sprites[k] = None;
				v.high_tower_shadows[k] = None;
			}
		}
		for k in 0..8 {
			v.plot_sprites[k] = None;
			v.plot_shadows[k] = None;
		}
		// The first half of each array of 0x9e sprites, which the release
		// below deletes whole.
		for k in 0..0x4f {
			v.building_sprites[k] = None;
			v.building_shadows[k] = None;
			v.art_taken[k] = 0;
			v.art_of[k] = AerialView::no_art;
		}
		for k in 0..0xc {
			v.house_sprites[k] = None;
			v.house_shadows[k] = None;
		}
		v.pieces = [None; 0xe];
		// No terrain, no culture, no city.
		v.terrain = 4;
		v.city = None;
		v.era = 0;
		v.culture = -1;
		AerialView::release_art(cx, id);
		let v = cx.ui.windows.part_mut::<AerialView>(id);
		v.lot_override = [AerialView::empty; 0xdd];
		v.landmark_twice = [-1; 0xff];
	}
}

impl CityForm {
	/// The city screen's start-up: its form over the whole screen, a child
	/// of the main screen, closed; its units' scroll bar, placed by the 1024
	/// by 768 block's corner; no culture group or era; its background read
	/// where its path differs from the one kept; its boxes placed; its
	/// queue's window placed by the background's corner, with its frame
	/// drawn on it.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		// The background's surface, where the original's frame has it.
		let mut surface = Surface::new(cx);
		CityForm::init_with(cx, id, &mut surface);
		surface.destruct(cx);
	}

	fn init_with(cx: &mut UiCx<'_>, id: WindowId, surface: &mut Surface) {
		let (left, top) = centred_block_corner(cx);
		let (w, h) = (the_screen_width(cx), the_screen_height(cx));
		let main_screen = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			0,
			0,
			w,
			h,
			None,
			child_flags,
			Some(main_screen),
			None,
			None,
		);
		dispatch::close(cx, id);
		let f = cx.ui.windows.part_mut::<CityForm>(id);
		f.hover_unit_row = -1;
		f.cursor_set = 0;
		let units = f.units_scroll_bar.id;
		scroll_bar_defaults_small(cx);
		ScrollBar::create(
			cx,
			units,
			left + 0x176,
			top + 0x2ce,
			0x184,
			10,
			Some(id),
			0,
			0,
		);
		// Its 0x5dc, which the scroll bar's layout counts among its
		// colours.
		let list_bar = cx.ui.list_bar_sprite;
		cx.ui.windows.part_mut::<ScrollBar>(units).colors[1] = Some(list_bar);
		dispatch::close(cx, units);
		let f = cx.ui.windows.part_mut::<CityForm>(id);
		f.first_unit_row = 0;
		f.culture_group = -1;
		f.art_culture_group = -1;
		f.era = -1;
		f.art_era = -1;
		let (w, h) = (the_screen_width(cx), the_screen_height(cx));
		surface.init(cx, w as u32, h as u32, 0, 1, 0, 0);
		let path = Scenario::resolve(&mut cx.rules(), str_art_city_background.get(), true).to_vec();
		// The background read anew where its path differs from the one
		// kept, whose copy is the original's inlined strcpy.
		let kept = cx.ui.windows.part::<CityForm>(id).paths[1];
		if !same_ignoring_case(&path, kept.view()) {
			cx.ui.windows.part_mut::<CityForm>(id).paths[1].assign(&path);
			surface.read_pcx(cx, &path, None, 0, 0x100, 2);
			let (width, height) = jgl_size(cx, surface);
			let background = cx.ui.windows.part::<CityForm>(id).background;
			let mut lent = std::mem::take(&mut cx.es.sprites[background.0]);
			lent.from_surface(
				cx.es,
				Some(surface),
				0,
				0,
				width as i32,
				height as i32,
				1,
				1,
			);
			cx.es.sprites[background.0] = lent;
		}
		// The original releases the background's surface after placing the
		// first box, which nothing of the boxes reads.
		surface.release_surface(cx.es);
		CityForm::place_boxes(cx, id);
		let (x, y) = CityForm::background_corner(cx, id);
		let f = cx.ui.windows.part::<CityForm>(id);
		let (queue, b, queue_box) = (f.queue_window.id, f.queue_window_box, f.queue_box);
		let mut rect = UiRect {
			left: b[0],
			top: b[1],
			right: b[2],
			bottom: b[3],
		};
		Form::set_rect(cx, queue, Some(&mut rect), None, 0xa0, Some(id), None, None);
		// The original passes the window's surface after a test of the
		// window's address for null, which the global screen's never is.
		crate::art_loader::draw_sprite(
			cx,
			queue_box.0,
			SurfaceAt::Form(queue),
			x as u32,
			y as u32,
			None,
		);
		cx.ui.windows.part_mut::<CityForm>(id).unknown_19c4 = 1;
	}

	/// Where its background is, in the screen's middle.
	pub fn background_corner(cx: &UiCx<'_>, id: WindowId) -> (i32, i32) {
		let bg = &cx.es.sprites[cx.ui.windows.part::<CityForm>(id).background.0];
		(
			(the_screen_width(cx) - bg.width) / 2,
			(the_screen_height(cx) - bg.height) / 2,
		)
	}

	/// Its boxes placed around its background's corner.
	pub fn place_boxes(cx: &mut UiCx<'_>, id: WindowId) {
		let (x, y) = CityForm::background_corner(cx, id);
		// The citizens' row, as wide as the city's size up to 15 and one
		// more: 1 with no city, which its constructor leaves (0x00416691)
		// and the start-up has.
		let places = match cx.ui.windows.part::<CityForm>(id).city {
			Some(city) => {
				let size = cx.gs.cities[city].population.size;
				(if size > 0xf { 0xf } else { size }) + 1
			}
			None => 1,
		};
		let left_end = x - places * 0x19 + 0x200;
		let f = cx.ui.windows.part_mut::<CityForm>(id);
		f.map_box = [x, y + 0x5c, x + 0x3ff, y + 0x1fc];
		f.citizens_box = [
			left_end,
			y + 0x1b1,
			left_end + (places * 5 + 10) * 10,
			y + 0x1e3,
		];
		f.unknown_687c = [x, y + 0x1e8, x + 0x400, y + 0x1fc];
		f.unknown_688c = [x, y + 0x5c, x + 0x400, y + 0x74];
		f.improvements_box = [x + 2, y + 0x200, x + 0x98, y + 0x304];
		f.unknown_682c = [x + 0x9b, y + 0x20a, x + 0x114, y + 1];
		f.culture_box = [x + 0x2c6, y + 1, x + 0x346, y + 0x58];
		f.shields_box = [x + 0x11a, y + 0x1fe, x + 0x341, y + 0x23a];
		f.unknown_66dc = [x + 0x11a, y + 0x168, x + 0x37f, y + 0x168];
		f.surplus_box = [x + 0x217, y + 0x23a, x + 0x303, y + 0x24e];
		f.eaten_box = [x + 0x120, y + 0x23a, x + 0x1f8, y + 0x24e];
		f.commerce_box = [x + 0x11a, y + 0x25e, x + 0x2be, y + 0x300];
		f.tax_box = [x + 0x1e4, y + 0x26d, x + 0x2a2, y + 0x281];
		f.science_box = [x + 0x1e4, y + 0x28c, x + 0x2a2, y + 0x2a0];
		f.luxury_box = [x + 0x1e4, y + 0x2ad, x + 0x2a2, y + 0x2c1];
		f.corruption_box = [x + 0x12a, y + 0x28d, x + 0x1be, y + 0x2a9];
		f.food_box = [x + 0x303, y + 0x243, x + 0x384, y + 0x2f8];
		f.shields_stock_box = [x + 0x387, y + 0x26d, x + 0x400, y + 0x300];
		f.units_box = [x + 0x127, y + 0x2cb, x + 0x300, y + 0x300];
		f.pollution_box = [x + 0x8e, y + 0x2d6, x + 0x118, y + 0x300];
		f.unknown_686c = [x, y + 0x1fc, x + 0x400, y + 0x300];
		f.queue_window_box = [x + 0x32e, y + 0x80, x + 0x3f9, y + 0x1e8];
	}
}

/// The diplomacy screen's boxes by id: x, y, width and height.
const diplomacy_boxes: [[i32; 4]; 16] = [
	[0x16e, 0x2d1, 0x61, 0x18],
	[0x1cf, 0x2d1, 0x61, 0x18],
	[0x230, 0x2d1, 0x61, 0x18],
	[0x2e7, 0x236, 0x1a, 0x18],
	[0x2e7, 0x24e, 0x1a, 0x18],
	[0x105, 0x236, 0x1a, 0x18],
	[0x105, 0x24e, 0x1a, 0x18],
	[0x13c, 0x1cc, 0x192, 0x50],
	[0x119, 0x1dc, 0x1a, 0x18],
	[0x119, 0x1f4, 0x1a, 0x18],
	[0x2d6, 0x1dc, 0x1a, 0x18],
	[0x2d6, 0x1f4, 0x1a, 0x18],
	[0x352, 0, 0xb6, 0x6b],
	[0x32f, 0x6c, 0xc1, 0x5c],
	[0x220, 0x294, 0x55, 0x18],
	[0x27a, 0x294, 0x55, 0x18],
];

impl DiplomacyForm {
	/// The diplomacy screen's start-up: its form over the whole screen, a
	/// child of the main screen; its boxes; its leader's surface; its chat
	/// field, empty, of 0x104 characters, in its colours and its font; and
	/// the tables of the cities' and the units' items made anew.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let (w, h) = (the_screen_width(cx), the_screen_height(cx));
		let main_screen = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			0,
			0,
			w,
			h,
			None,
			child_flags,
			Some(main_screen),
			None,
			None,
		);
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			let boxes = &mut ui.windows.part_mut::<DiplomacyForm>(id).boxes;
			region_map_reset(boxes, graphics, calls, 16);
		});
		for (k, at) in diplomacy_boxes.iter().enumerate() {
			let boxes = &mut cx.ui.windows.part_mut::<DiplomacyForm>(id).boxes;
			region_map_add(cx.es, boxes, k as i32, 0, at[0], at[1], at[2], at[3], None);
		}
		let leader = cx.ui.windows.part::<DiplomacyForm>(id).leader_surface;
		cx.with_surface(SurfaceAt::Engine(leader.0), |calls, s| {
			s.init(calls, 0xc8, 0xf0, 0, 1, 0, 0)
		});
		let chat = cx.ui.windows.part::<DiplomacyForm>(id).chat.id;
		TextField::create(cx, chat, 0x130, 0x188, 0x1a8, 0x18, Some(id), 0);
		let mut none = civ3_base::literals::source::str_none.get().to_vec();
		TextField::set_text(cx, chat, Some(&mut none));
		TextField::set_limit(cx, chat, 0x104);
		cx.ui.windows.part_mut::<TextField>(chat).background = 0x80007fdb_u32 as i32;
		SurfaceAt::Form(chat)
			.get(cx)
			.set_style0(0x80000000, 0xffffffff, 2, 2);
		let field = cx.ui.windows.part_mut::<TextField>(chat);
		field.frame_dark = 0x800056b2_u32 as i32;
		field.frame_light = 0x800056b2_u32 as i32;
		field.selected_text = 0x80000000_u32 as i32;
		field.selected_background = 0x80005b36_u32 as i32;
		dispatch::set_focus(cx, chat, 1);
		cx.ui.windows.part_mut::<TextField>(chat).padding = 4;
		let font = font_get(cx, 0x10, 0);
		crate::advisor_text::set_font(cx, SurfaceAt::Form(chat), font);
		// The tables of the cities' and the units' items, made anew; the
		// original deletes the old ones, which its start-up never has. Each
		// label's word -1, no label of the game's.
		let table = |count: usize| {
			let item = TradableItem {
				label: TradableLabel::Generated,
				..TradableItem::default()
			};
			Some(vec![item; count])
		};
		let f = cx.ui.windows.part_mut::<DiplomacyForm>(id);
		f.items[DiplomacyForm::cities as usize] = table(512);
		f.items[DiplomacyForm::units as usize] = table(8192);
	}
}

impl AdvisorWords {
	/// What the advisors say, reset: no trade word, no kind, no words, none
	/// said.
	pub fn init(&mut self) {
		self.trade_word.data_mut()[0] = 0;
		self.kind = 0;
		for k in 0..6 {
			self.words[k].data_mut()[0] = 0;
			self.said[k] = 0;
		}
	}
}

/// The map's renderer's start-up (MapRenderer::init): its surface of the
/// size, of 16 bits, its place on the screen, its map, and no city.
pub fn map_renderer_init(cx: &mut UiCx<'_>, left: i32, top: i32, width: i32, height: i32) {
	with_own_surface(cx, |cx, at| {
		cx.with_surface(at, |calls, s| {
			s.init(calls, width as u32, height as u32, 0x10, 1, 0, 0)
		})
	});
	let r = &mut cx.gs.scenario.map.renderer;
	r.area_left = left;
	r.area_top = top;
	r.area_right = left + width;
	r.area_bottom = top + height;
	set_map(r, Some(TheMap));
	r.city = None;
}

/// The screens' part of the scenario's start-up, in its order: the main
/// screen, the map's renderer over the whole screen, the advisors, the
/// palace's view, the demographics, the aerial view, the city screen and
/// the diplomacy screen.
pub fn screens_start_up(cx: &mut UiCx<'_>) {
	let main_screen = cx.ui.main_screen.id;
	MainScreen::init(cx, main_screen);
	let (w, h) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
	map_renderer_init(cx, 0, 0, w, h);
	let advisors = cx.ui.advisors.id;
	AdvisorsForm::init(cx, advisors);
	let palace_view = cx.ui.palace_view.id;
	PalaceView::init(cx, palace_view);
	let demographics = cx.ui.demographics.id;
	Demographics::init(cx, demographics);
	let aerial_view = cx.ui.aerial_view.id;
	AerialView::init(cx, aerial_view);
	let city_form = cx.ui.city_form.id;
	CityForm::init(cx, city_form);
	let diplomacy_form = cx.ui.diplomacy_form.id;
	DiplomacyForm::init(cx, diplomacy_form);
}

/// Its later part, after the lists by id: what the advisors say.
pub fn advisor_words_start_up(ui: &mut InterfaceState) {
	ui.advisor_words.init();
}
