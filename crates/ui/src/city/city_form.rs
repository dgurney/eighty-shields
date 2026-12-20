//! The city screen (`crate::city_form`): its unit's animation, its map's
//! yields and border, its food, its improvements' icons, its production's
//! lines, its opening, its keys, its mouse, its art and its draw.

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::strings::{same_ignoring_case, write_decimal};
use civ3_base::literals::source::{
	DIAGONAL_DX, DIAGONAL_DY, STR_CLOSE_PAREN, STR_LABELS_TXT, STR_MOUSEOVERLEFT, STR_OPEN_PAREN,
	STR_SPACE,
};
use civ3_base::text::cstr;
use civ3_base::x86::{divide_error, ftol};
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::{spot_add, spot_check};
use civ3_engine::unit_art::UnitArt;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::city::{Citizen, City, CityRef, TradeBenefit};
use civ3_game::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
use civ3_game::game::{Game, clamp_int};
use civ3_game::labels;
use civ3_game::map::map::neighbor_offset;
use civ3_game::map::occupancy::count_units_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Culture, Leader};
use civ3_game::scenario::Scenario;
use civ3_game::state::units::Stack;
use civ3_game::state::{GameState, labels as label_text, player, scenario};
use civ3_window::input::{is_key_down, key};

use crate::animator_state::ConsoleRender;
use crate::city::city_draw::{
	city_citizen_id, city_draw_garrisoned_units, city_draw_population,
	city_draw_production_income_icons,
};
use crate::city::city_form_units::mp_send_delete_queue_all;
use crate::city::city_lessons::city_screen_lessons;
use crate::city::tile_yields::draw_tile_yields;
use crate::city_form::{CityManagementWindow, CityProductionText};
use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::governor::Governor;
use crate::list_box::ClickOnlyListBox;
use crate::main_screen::{Console, GameInterface};
use crate::map::map_renderer::{good_icon, toggle_grid, with_resource_sprite};
use crate::popup::BasePopup;
use crate::popup::Dialogs;
use crate::popup::popup::popup_form;
use crate::popup::popup_reset::close_popups;
use crate::scroll_bar::ScrollBar;
use crate::source_literals::{STR_ART_CITY_BACKGROUND, STR_MOUSEOVERLEFTRIGHT, STR_MOUSEOVERRIGHT};
use crate::state::UiCx;

pub mod source_literals {
	pub const STR_ART_CITY_BOTTOM_ALPHA: &[u8] = b"art\\City Screen\\BottomFadeBarAlpha.pcx";
	pub const STR_ART_CITY_BOTTOM_BAR: &[u8] = b"art\\City Screen\\BottomFadeBar.pcx";
	pub const STR_ART_CITY_BUTTONS: &[u8] = b"art\\City Screen\\cityMgmtButtons.pcx";
	pub const STR_ART_CITY_DRAFT: &[u8] = b"art\\City Screen\\DraftButton.pcx";
	pub const STR_ART_CITY_GOVERN: &[u8] = b"Art\\city screen\\govern.pcx";
	pub const STR_ART_CITY_HURRY: &[u8] = b"art\\City Screen\\HurryButton.pcx";
	pub const STR_ART_CITY_ICONS: &[u8] = b"art\\City Screen\\CityIcons.pcx";
	pub const STR_ART_CITY_ICONS42: &[u8] = b"art\\City Screen\\CityIcons42x42.pcx";
	pub const STR_ART_CITY_LUXURIES: &[u8] = b"art\\city screen\\luxuryicons_small.pcx";
	pub const STR_ART_CITY_POPHEAD: &[u8] = b"art\\City Screen\\PopheadHilite.pcx";
	pub const STR_ART_CITY_PROD: &[u8] = b"art\\City Screen\\ProdButton.pcx";
	pub const STR_ART_CITY_QUEUE_BAR: &[u8] = b"art\\City Screen\\ProductionQueueBar.pcx";
	pub const STR_ART_CITY_QUEUE_BOX: &[u8] = b"art\\City Screen\\ProductionQueueBox.pcx";
	pub const STR_ART_CITY_QUEUEBASE: &[u8] = b"art\\City Screen\\queuebase.pcx";
	pub const STR_ART_CITY_TOP_ALPHA: &[u8] = b"art\\City Screen\\TopFadeBarAlpha.pcx";
	pub const STR_ART_CITY_TOP_BAR: &[u8] = b"art\\City Screen\\TopFadeBar.pcx";
	pub const STR_ART_CITY_XANDVIEW: &[u8] = b"art\\City Screen\\xandview.pcx";
	pub const STR_CS_CITY_NAME: &[u8] = b"CS_CITY_NAME";
	pub const STR_CS_CULTURE_PANEL: &[u8] = b"CS_CULTURE_PANEL";
	pub const STR_CS_GARRISON: &[u8] = b"CS_GARRISON";
	pub const STR_CS_MOUSEOVER: &[u8] = b"CS_MOUSEOVER";
	pub const STR_CS_QUEUE: &[u8] = b"CS_QUEUE";
	pub const STR_CS_SECTION_LABELS: &[u8] = b"CS_SECTION_LABELS";
	pub const STR_CULTURE_COUNT: &[u8] = b"%s: %d/%d";
	pub const STR_EDITORBLDG: &[u8] = b"EDITORBLDG";
}

use source_literals::*;

fn form<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a CityManagementWindow {
	cx.ui.windows.part::<CityManagementWindow>(id)
}

fn form_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut CityManagementWindow {
	cx.ui.windows.part_mut::<CityManagementWindow>(id)
}

/// The city it shows, which the screen's methods take as there.
fn shown_city(cx: &UiCx<'_>, id: WindowId) -> CityRef {
	form(cx, id).city.expect("the city screen's city")
}

fn rect(b: [i32; 4]) -> UiRect {
	UiRect {
		left: b[0],
		top: b[1],
		right: b[2],
		bottom: b[3],
	}
}

/// The surface the screen draws on, its window's.
fn surface_of(id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(id)
}

/// A label of Text\labels.txt by its offset, as the text buffer's
/// check_ptr gives it.
fn label(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	label_text::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// The screen's label `k` of its section (`section_labels`), a block of the
/// heap or none.
fn section_label(cx: &UiCx<'_>, id: WindowId, k: usize) -> Option<Vec<u8>> {
	form(cx, id).section_labels[k].clone()
}

/// A sprite drawn onto the surface at `at` (`Sprite::draw`).
fn draw_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef, at: SurfaceAt, x: i32, y: i32) {
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	cx.engine(|calls, ui| match at {
		SurfaceAt::Engine(surface) => calls.with_surface(surface, |calls, d| {
			s.draw(calls, Some(d), x as u32, y as u32, None)
		}),
		SurfaceAt::Form(form) => {
			let dest = &ui.windows.part::<GraphicWindow>(form).surface;
			s.draw(calls, Some(dest), x as u32, y as u32, None)
		}
	});
	cx.es.sprites[sprite] = s;
}

fn sprite_size(cx: &UiCx<'_>, sprite: SpriteRef) -> (i32, i32) {
	let s = &cx.es.sprites[sprite];
	(s.width, s.height)
}

/// The corner of the screen's background in the screen's middle.
fn corner(cx: &UiCx<'_>, id: WindowId) -> (i32, i32) {
	let (w, h) = sprite_size(cx, form(cx, id).background.0);
	(
		(cx.gs.scenario.screen_width - w) / 2,
		(cx.gs.scenario.screen_height - h) / 2,
	)
}

/// The colour the form's jgl surface clears to, 0xff without one.
fn clear_colour(cx: &UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.part::<GraphicWindow>(id).surface.jgl_buffer {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].clear_colour(),
		None => 0xff,
	}
}

/// The player's city, or another's for anyone outside a network game with
/// the debug bits' 4.
fn controls_city(cx: &mut UiCx<'_>, city: CityRef) -> bool {
	let screen = cx
		.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player;
	u32::from(cx.gs.cities[city].owner) == screen as u32
		|| (!is_multiplayer(cx.gs) && Game::has_debug_bit(cx.gs, 4))
}

/// The tile's index of the map at (x, y), as the original computes it
/// inline.
fn tile_index(cx: &UiCx<'_>, x: i32, y: i32) -> i32 {
	let map = &cx.gs.scenario.map;
	(((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff) as i32
}

/// The unit's animation of its owner's era that the screen shows while the
/// city builds the unit.
fn load_animation_of(cx: &mut UiCx<'_>, id: WindowId, r#type: i32) {
	let city = shown_city(cx, id);
	cx.es.temp_str[0] = 0;
	let owner = i32::from(cx.gs.cities[city].owner);
	let era = player(cx.gs, owner as u32).era;
	let mut path = *cx.es.temp_str;
	Scenario::type_art_path(&mut cx.rules(), r#type, era, path.data_mut());
	*cx.es.temp_str = path;
	let animation = form(cx, id).unit_animation.0;
	let owner = i32::from(cx.gs.cities[shown_city(cx, id)].owner);
	let path = cx.es.temp_str.view().to_vec();
	UnitArt::load_animation(
		&mut cx.rules(),
		&path,
		AnimationAt::Engine(animation),
		owner,
		0xffffffff,
		0xffffffff,
		false,
	);
}

impl CityManagementWindow {
	/// The unit's animation, as the screen's methods inline its load.
	pub fn load_unit_animation(cx: &mut UiCx<'_>, id: WindowId) {
		let order = cx.gs.cities[shown_city(cx, id)].order.id;
		load_animation_of(cx, id, order);
	}

	/// The animation of the unit type `type` of the shown city's owner's era
	/// loaded into the screen's (0x00424950), and whether it loaded.
	pub fn load_unit_art(cx: &mut UiCx<'_>, id: WindowId, r#type: i32) -> bool {
		load_animation_of(cx, id, r#type);
		cx.es.animations[form(cx, id).unit_animation.0].holds_art != 0
	}

	/// The shown city's citizens drawn in the screen's box of them
	/// (0x00424920).
	pub fn draw_citizens(cx: &mut UiCx<'_>, id: WindowId) {
		let city = shown_city(cx, id);
		let mut citizens = rect(form(cx, id).citizens_box);
		city_draw_population(cx, city, Some(surface_of(id)), &mut citizens, 0);
	}

	/// The screen redrawn (0x0041c0b0): its production list filled anew and,
	/// where the city builds a unit, the unit's animation loaded.
	pub fn redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let list = form(cx, id).production_list.id;
		ClickOnlyListBox::city_refresh(cx, list);
		if cx.gs.cities[shown_city(cx, id)].order.r#type == City::UNIT {
			CityManagementWindow::load_unit_animation(cx, id);
		}
		dispatch::redraw(cx, id);
	}

	/// The yields of the city's tiles drawn on the map of the screen
	/// (0x00420c40): of each of the 21 tiles around it that its owner has
	/// explored and that is in its owner's territory, those of its area by
	/// the map's yields' drawing, those of another city's area marked.
	pub fn draw_minimap(cx: &mut UiCx<'_>, id: WindowId) {
		let city = shown_city(cx, id);
		let w = |gs: &GameState| {
			if gs.scenario.map.is_zoomed(gs) {
				0x40
			} else {
				0x80
			}
		};
		let h = |gs: &GameState| {
			if gs.scenario.map.is_zoomed(gs) {
				0x20
			} else {
				0x40
			}
		};
		let (cx_, cy_) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		let main = cx.ui.console.id;
		let (mut sx, mut sy) = Console::tile_to_point(cx, main, cx_, cy_);
		sx += w(cx.gs) / 2;
		sy += h(cx.gs) / 2;
		for k in 0..21 {
			let (mut dx, mut dy) = neighbor_offset(k);
			let map = &cx.gs.scenario.map;
			let x = map.wrap_x(i32::from(cx.gs.cities[city].x) + dx);
			let y = map.wrap_y(i32::from(cx.gs.cities[city].y) + dy);
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				continue;
			}
			let tile = cx.gs.scenario.map.tile(cx.gs, tile_index(cx, x, y));
			let owner = u32::from(cx.gs.cities[city].owner);
			if cx.gs.tiles[tile].explored & (1u32 << (player(cx.gs, owner).id as u32 & 31)) == 0 {
				continue;
			}
			if cx.gs.tiles[tile].territory() != cx.gs.cities[city].owner {
				continue;
			}
			(dx, dy) = neighbor_offset(k);
			let px = w(cx.gs) / 2 * dx + sx;
			let py = h(cx.gs) / 2 * dy + sy;
			let area = i32::from(cx.gs.tiles[tile].city_area);
			if area == -1 {
				continue;
			}
			if area == cx.gs.cities[city].id {
				draw_tile_yields(cx, Some(surface_of(id)), x, y, px, py, owner as i32, false);
			} else {
				// Worked by another city.
				let (th, tw) = (h(cx.gs), w(cx.gs));
				let sprite = cx.ui.worked_elsewhere_sprite;
				draw_sprite(cx, sprite, surface_of(id), px - tw / 2, py - th / 2);
			}
		}
	}

	/// The border of the city's area on the map of the screen (0x00420f20):
	/// of each of the 21 tiles around it in its owner's territory, a line
	/// toward each diagonal neighbour on the map that the city does not
	/// control (one off its 21 tiles, or one that `controls_tile` denies).
	/// The city screen's colours are RGB555's: the original asks jgl's
	/// `JGLSys::screen_mask` (slot 0xb4) for each, even for black, which answers 0.
	pub fn draw_city_radius(cx: &mut UiCx<'_>, id: WindowId) {
		let city = shown_city(cx, id);
		let w = |gs: &GameState| {
			if gs.scenario.map.is_zoomed(gs) {
				0x40
			} else {
				0x80
			}
		};
		let h = |gs: &GameState| {
			if gs.scenario.map.is_zoomed(gs) {
				0x20
			} else {
				0x40
			}
		};
		let on_map = |gs: &GameState, x: i32, y: i32| {
			let map = &gs.scenario.map;
			x >= 0 && x < map.width && y >= 0 && y < map.height
		};
		for k in 0..21 {
			let (dx, dy) = neighbor_offset(k);
			let map = &cx.gs.scenario.map;
			let x = map.wrap_x(i32::from(cx.gs.cities[city].x) + dx);
			let y = map.wrap_y(i32::from(cx.gs.cities[city].y) + dy);
			if !on_map(cx.gs, x, y) {
				continue;
			}
			let t = cx.gs.scenario.map.tile(cx.gs, tile_index(cx, x, y));
			if cx.gs.tiles[t].territory() != cx.gs.cities[city].owner {
				continue;
			}
			// A line toward each diagonal neighbour that the city does not
			// control (off its 21 tiles or not its own), which outlines its
			// area.
			for j in 0..4 {
				let ox = DIAGONAL_DX.get()[j];
				let oy = DIAGONAL_DY.get()[j];
				let map = &cx.gs.scenario.map;
				let nx = map.wrap_x(x + ox);
				let ny = map.wrap_y(y + oy);
				if !on_map(cx.gs, nx, ny) {
					continue;
				}
				let (c_x, c_y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				let n = cx.gs.scenario.map.neighbor_index(c_x, c_y, nx, ny, 21);
				if n != -1 && City::controls_tile(cx.gs, city, n, false) {
					continue;
				}
				let main = cx.ui.console.id;
				let (sx, sy) = Console::tile_to_point(cx, main, x, y);
				let (sx, sy) = (sx + w(cx.gs) / 2, sy + h(cx.gs) / 2);
				let color = 0x80007fffu32;
				let (th, tw) = (h(cx.gs), w(cx.gs));
				let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
				surface.line(
					cx.es,
					(sx + tw / 2 * ox) as u32,
					sy as u32,
					sx as u32,
					(sy + th / 2 * oy) as u32,
					color,
				);
			}
		}
	}

	/// The food's icons (0x004229f0): a food for each the city eats, from
	/// the left of its box, and one for each of its surplus, from the right
	/// of the surplus's box, each centred on its box's height and squeezed
	/// together where they would overflow the box.
	pub fn draw_food(cx: &mut UiCx<'_>, id: WindowId) {
		let city = shown_city(cx, id);
		// The food eaten, from the left.
		{
			let icon = form(cx, id).icons[CityManagementWindow::FOOD_EATEN_ICON].0;
			let form_data = form(cx, id).eaten_box;
			let (w, ih) = sprite_size(cx, icon);
			let room = form_data[2] - form_data[0];
			let n = cx.gs.cities[city].yields[0];
			let mut step = w;
			if n > 1 && (n as u32 * w as u32) as i32 > room {
				step = clamp_int((room - w) / (n - 1), 1, w);
			}
			let (mut k, mut at) = (0, 0);
			while k < cx.gs.cities[city].yields[0] {
				draw_sprite(
					cx,
					icon,
					surface_of(id),
					form_data[0] + at,
					((form_data[3] - form_data[1]) >> 1) - (ih >> 1) + form_data[1],
				);
				k += 1;
				at += step;
			}
		}
		// The surplus, from the right.
		{
			let icon = form(cx, id).icons[CityManagementWindow::FOOD_ICON].0;
			let form_data = form(cx, id).surplus_box;
			let (w, ih) = sprite_size(cx, icon);
			let y = ((form_data[3] - form_data[1]) >> 1) - (ih >> 1) - 1;
			let room = form_data[2] - form_data[0];
			let n = cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
			let mut step = w;
			if n > 1 && (n as u32 * w as u32) as i32 > room {
				let v = (room - w) / (n - 1);
				step = if w < 1 || v < 1 {
					1
				} else if v > w {
					w
				} else {
					v
				};
			}
			let (mut k, mut at) = (0, 0);
			while k < cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] {
				draw_sprite(
					cx,
					icon,
					surface_of(id),
					form_data[2] - at - w,
					form_data[1] + y,
				);
				k += 1;
				at += step;
			}
		}
	}

	/// The production's two lines (0x0041b4c0) into `out`: what the city
	/// builds, its name (asking its owner the cost of it first), and the
	/// turns it takes, with the screen's texts around the count.
	pub fn make_production_button_label(
		cx: &mut UiCx<'_>,
		id: WindowId,
		out: &mut CityProductionText,
	) {
		// The turns' digits.
		let mut digits = FixedString::<0x4c>::new();
		cx.es.temp_str[0] = 0;
		let city = shown_city(cx, id);
		let (r#type, order) = {
			let current_order = &cx.gs.cities[city].order;
			(current_order.r#type, current_order.id)
		};
		let owner = i32::from(cx.gs.cities[city].owner);
		if r#type == City::IMPROVEMENT {
			Leader::improvement_cost(cx.gs, owner, order, false);
			let name = scenario::building(cx.gs, order).name;
			cx.es.temp_str.append(name.view());
		} else if r#type == City::UNIT {
			Leader::unit_cost(cx.gs, owner, order, false);
			let name = scenario::unit_type(cx.gs, order).name;
			cx.es.temp_str.append(name.view());
		}
		out.order.assign(cx.es.temp_str.view());
		cx.es.temp_str[0] = 0;
		// A label of none appends nothing, where the original reads its null
		// pointer: labels.txt's section always gives it.
		let append = |cx: &mut UiCx<'_>, text: Option<Vec<u8>>| {
			if let Some(text) = text {
				cx.es.temp_str.append(cstr::view(&text));
			}
		};
		append(
			cx,
			section_label(cx, id, CityManagementWindow::TURNS_BEFORE_LABEL),
		);
		cx.es.temp_str.append(STR_SPACE.get());
		let turns = |cx: &mut UiCx<'_>| City::turns_to_build(cx.gs, city, r#type, order, true);
		let turns_left = turns(cx);
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.population_note = crate::phone::population_note(cx.gs, city, turns_left);
		}
		write_decimal(digits.data_mut(), turns_left);
		cx.es.temp_str.append(digits.view());
		cx.es.temp_str.append(STR_SPACE.get());
		let k = if turns(cx) == 1 {
			CityManagementWindow::TURN_LABEL
		} else {
			CityManagementWindow::TURNS_LABEL
		};
		append(cx, section_label(cx, id, k));
		out.turns.assign(cx.es.temp_str.view());
	}

	/// The screen opened on a city (0x004216a0), unless it shows one
	/// already: the main screen's state kept (the message log's and two
	/// other windows' being shown, the zoom), the zoom out of the map and
	/// the advisors closed, the map centred two tiles above the city, the
	/// draft button enabled where the city can draft and it is the screen
	/// player's (or any outside a network game with the debug bits' 4), the
	/// citizens drawn, the tutorial stepped, and the controls' buttons set
	/// up for the player's city, or showing only for another's; then the
	/// popups closed and the screen's modal loop run, which returns as it
	/// closes.
	pub fn show_city_management(
		cx: &mut UiCx<'_>,
		id: WindowId,
		city_addr: Option<CityRef>,
		opener: i32,
	) {
		let Some(city) = city_addr else {
			return;
		};
		if form(cx, id).is_open != 0 {
			return;
		}
		let form_data = form_mut(cx, id);
		form_data.unused_tooltip_state = 0;
		form_data.first_unit_row = 0;
		form_data.yields_dirty = 0;
		form_data.hover_tile = None;
		// What the screen restores as it closes.
		let main = cx.ui.console.id;
		let gui = cx.ui.windows.part::<Console>(main).game_interface.id;
		cx.ui.city_form_kept_log = u8::from(cx.ui.windows.part::<GameInterface>(gui).open != 0);
		cx.ui.city_form_kept_zoom = cx.gs.scenario.map_zoomed;
		cx.ui.animator_mut().battle_shown |= 1;
		let domestic = cx.ui.domestic_advisor.id;
		cx.ui.city_form_kept_domestic_advisor = u8::from(Window::shown(cx, domestic) != 0);
		let military = cx.ui.military_advisor.id;
		let b = Window::shown(cx, military) != 0;
		cx.ui.city_form_shift_held = 0;
		cx.ui.city_form_kept_military_advisor = u8::from(b);
		let form_data = form_mut(cx, id);
		form_data.opener = opener;
		form_data.city = Some(city);
		CityManagementWindow::center(cx, id);
		if cx.gs.cities[city].order.r#type == City::UNIT {
			CityManagementWindow::load_unit_animation(cx, id);
		}
		let colour = clear_colour(cx, id);
		GraphicWindow::fill(cx, id, colour);
		let advisors = cx.ui.advisors.id;
		if Window::shown(cx, advisors) != 0
			&& crate::advisors_form::AdvisorWindow::can_close_shown(cx, advisors)
		{
			dispatch::release_modal(cx, advisors);
			crate::controls::window::window_hide(cx, advisors);
		}
		GameInterface::hide_interface(cx, gui, 0);
		cx.gs.scenario.map.renderer.city = Some(city);
		cx.gs.scenario.map_zoomed = 0;
		if cx.ui.phone.is_some() {
			let own = controls_city(cx, city);
			let state = &mut cx.ui.phone.as_mut().unwrap().city;
			state.open();
			state.owned = own;
		}
		form_mut(cx, id).is_open = 1;
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		Console::center_on(cx, main, x, y + 2, 1, 0);
		dispatch::show(cx, id, 0);
		let draft = form(cx, id).draft_button.id;
		if City::can_draft_citizen(cx.gs, city, None) && controls_city(cx, city) {
			dispatch::show(cx, draft, 0);
		} else {
			dispatch::hide(cx, draft);
		}
		ConsoleRender::update_states(cx);
		let mut citizens = rect(form(cx, id).citizens_box);
		city_draw_population(cx, city, Some(surface_of(id)), &mut citizens, 0);
		dispatch::update(cx, id);
		if !is_multiplayer(cx.gs) && cx.gs.tutorial.active != 0 {
			city_screen_lessons(cx);
		}
		// The buttons of the controls: their pictures under the mouse and
		// pressed, and the sound of the mouse over them, for the player's
		// city; the first picture alone and no sound for another's.
		let own = controls_city(cx, city);
		let form_data = form(cx, id);
		let buttons = [
			(form_data.next_button.id, form_data.next_pictures),
			(form_data.previous_button.id, form_data.previous_pictures),
			(form_data.hurry_button.id, form_data.hurry_pictures),
			(form_data.governor_button.id, form_data.governor_pictures),
			(
				form_data.production_button.id,
				form_data.production_pictures,
			),
		];
		// The strategic resources' button: all three pictures for anyone.
		let (resources, resources_pictures) =
			(form_data.resources_button.id, form_data.resources_pictures);
		for (button, pictures) in buttons {
			let b = cx.ui.windows.part_mut::<FlatButton>(button);
			for k in 0..3 {
				b.images[k] = Some(pictures[if own { k } else { 0 }].0);
			}
			b.sound = own.then_some(STR_MOUSEOVERLEFT);
		}
		let b = cx.ui.windows.part_mut::<FlatButton>(resources);
		for k in 0..3 {
			b.images[k] = Some(resources_pictures[k].0);
		}
		b.sound = own.then_some(STR_MOUSEOVERLEFT);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
	}

	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c (0x0041f6d0): with
	/// Shift and Ctrl stripped from `key`, nothing for another's city but
	/// Esc and Enter (unless outside a network game with the debug bits'
	/// 4); Delete takes the selected order off the queue (all but the first
	/// with Shift, sent in a network game), Esc and Enter close the screen
	/// with their sounds, F1 to F6 close it to that advisor, the arrows go
	/// to the previous and next city, G opens the governor (with Ctrl
	/// toggles the map's grid), Q with Shift keeps the queue as the
	/// player's, without sets the kept one where the city can build it, H
	/// hurries, and with the debug bits' 4 outside a network game S adds
	/// 100 shields up to the order's cost, A a citizen, B an improvement of
	/// the player's choice. It returns 1. The original folds the character's
	/// case, or the key's for a letter, and then reads neither: the keys are
	/// told apart by `key` alone.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, raw_key: i32) -> u32 {
		let mut key = raw_key as u32;
		tooltip_hide(cx);
		let shift = (key >> 16) & 1 != 0;
		let ctrl = (key >> 17) & 1 != 0;
		key &= 0xfffcffff;
		let key_code = key as i32;
		let city = shown_city(cx, id);
		let screen = cx
			.ui
			.windows
			.part::<Console>(cx.ui.console.id)
			.screen_player;
		if u32::from(cx.gs.cities[city].owner) != screen as u32
			&& (is_multiplayer(cx.gs) || !Game::has_debug_bit(cx.gs, 4))
			&& key != 0x1b
			&& key != 0x0d
		{
			return 1;
		}
		// The debug keys' test: the debug bits' 4, which a network game
		// clears.
		let debug = |cx: &mut UiCx<'_>| {
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0x0c;
			}
			cx.gs.game.debug_bits & 4 == 4
		};
		match key {
			// Delete
			0x2e => 'delete: {
				let queue = form(cx, id).queue_list.id;
				if Window::shown(cx, queue) == 0 {
					break 'delete;
				}
				let rows = |cx: &UiCx<'_>| {
					cx.ui
						.windows
						.part::<crate::list_box::ListBoxBase>(queue)
						.rows
						.list
						.count
				};
				if is_key_down(cx, key::SHIFT) {
					if is_multiplayer(cx.gs) {
						let city_id = cx.gs.cities[city].id;
						mp_send_delete_queue_all(cx, city_id);
						break 'delete;
					}
					while rows(cx) >= 2 {
						CityManagementWindow::queue_set(cx, id, 0, -1, 0, false);
					}
				} else {
					let selected = cx
						.ui
						.windows
						.part::<crate::list_box::ListBoxBase>(queue)
						.selected;
					CityManagementWindow::queue_set(cx, id, 0, -1, selected, false);
				}
			}
			0x1b | 0x0d => {
				tooltip_hide(cx);
				play_civ_sound(&mut cx.rules(), u32::from(key == 0x1b));
				CityManagementWindow::close_city_management(cx, id);
			}
			0x25 | 0x64 => CityManagementWindow::previous_city(cx, id),
			0x70..=0x75 => {
				tooltip_hide(cx);
				form_mut(cx, id).opener = key_code;
				CityManagementWindow::close_city_management(cx, id);
			}
			0x27 | 0x66 => CityManagementWindow::next_city(cx, id),
			0x47 => {
				// 'G'
				if ctrl {
					toggle_grid(cx);
					cx.ui.animator_mut().map_redraw = 1;
					ConsoleRender::update_states(cx);
					let city = shown_city(cx, id);
					let mut citizens = rect(form(cx, id).citizens_box);
					city_draw_population(cx, city, Some(surface_of(id)), &mut citizens, 0);
				} else {
					let governor = cx.ui.governor.id;
					let city_id = cx.gs.cities[city].id;
					cx.ui.windows.part_mut::<Governor>(governor).city = city_id;
					Governor::open_dialog(cx, governor);
				}
				dispatch::redraw(cx, id);
			}
			0x51 => 'q: {
				// 'Q'
				let queue_window = form(cx, id).queue_window.id;
				if Window::shown(cx, queue_window) == 0 {
					break 'q;
				}
				let screen = screen as u32;
				if shift {
					// The city's queue kept as the player's, the rest of its
					// nine emptied.
					for n in 0..9usize {
						let (queued, count) = {
							let city_data = &cx.gs.cities[city];
							(city_data.queue[n], city_data.queue_count)
						};
						let kept = &mut cx.gs.players[screen as usize].kept_queue[n];
						if (n as i32) < count {
							kept.id = queued.id;
							kept.r#type = queued.r#type;
						} else {
							kept.r#type = City::NOTHING;
						}
					}
					break 'q;
				}
				// The kept queue set where the city can build its orders, the
				// city's orders past them taken off.
				let mut at = 0u32;
				for n in 0..9usize {
					let kept = cx.gs.players[screen as usize].kept_queue[n];
					let can = if kept.r#type == City::IMPROVEMENT {
						City::can_build_improvement(cx.gs, city, kept.id, true)
					} else if kept.r#type == City::UNIT {
						City::can_build_unit(cx.gs, city, kept.id, true, false)
					} else {
						continue;
					};
					if !can {
						continue;
					}
					let kept = cx.gs.players[screen as usize].kept_queue[n];
					CityManagementWindow::queue_set(cx, id, kept.r#type, kept.id, at as i32, true);
					at += 1;
				}
				while at < 9 {
					if (at as i32) < cx.gs.cities[city].queue_count {
						CityManagementWindow::queue_set(cx, id, 0, -1, at as i32, false);
					}
					at += 1;
				}
			}
			0x53 => 'shields: {
				// 'S'
				if is_multiplayer(cx.gs) || !debug(cx) || is_multiplayer(cx.gs) {
					break 'shields;
				}
				let shields = cx.gs.cities[city].shields + 100;
				if shields < City::order_cost(cx.gs, city) {
					cx.gs.cities[city].shields = shields;
				} else {
					cx.gs.cities[city].shields = City::order_cost(cx.gs, city);
				}
				dispatch::redraw(cx, id);
			}
			0x41 => 'add: {
				// 'A'
				if is_multiplayer(cx.gs) || !debug(cx) || is_multiplayer(cx.gs) {
					break 'add;
				}
				City::add_population(cx.gs, city, 1, -1);
				// The citizens' box anew for the city's size, up to 16 heads.
				let (x, y) = corner(cx, id);
				let mut heads = 1;
				if form(cx, id).city.is_some() {
					let size = cx.gs.cities[city].population.size;
					heads = (if size > 15 { 15 } else { size }) + 1;
				}
				let left = x - 25 * heads + 0x200;
				let form_data = &mut form_mut(cx, id).citizens_box;
				form_data[1] = y + 0x1b1;
				form_data[0] = left;
				form_data[3] = y + 0x1b1 + 0x32;
				form_data[2] = left + 2 * (25 * heads + 50);
				dispatch::redraw(cx, id);
			}
			0x42 => 'building: {
				// 'B'
				if is_multiplayer(cx.gs) || is_multiplayer(cx.gs) || !debug(cx) {
					break 'building;
				}
				let popup = popup_form(cx);
				let script = cx.ui.script_path.view().to_vec();
				dispatch::start_popup(cx, popup, &script, STR_EDITORBLDG, -1, None, 0x40, None);
				let mut listed = 0;
				let count = cx.gs.scenario.building_count;
				for b in 0..count {
					if City::has_improvement(cx.gs, city, b, false) {
						continue;
					}
					let name = scenario::building(cx.gs, b).name.view().to_vec();
					let choices = BasePopup::choices(cx, popup);
					Dialogs::add_choice(cx, choices, Some(&name), b);
					listed += 1;
				}
				if listed == 0 {
					break 'building;
				}
				let choice = BasePopup::exec(cx, popup, 0, None);
				if choice < 0 {
					break 'building;
				}
				City::add_or_remove_improvement(&mut cx.rules(), city, choice, 1, 1);
				dispatch::redraw(cx, id);
			}
			0x48 => {
				// 'H'
				City::hurry_production(&mut cx.rules(), city, 0);
				dispatch::redraw(cx, id);
			}
			_ => {}
		}
		1
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c (0x0041e2c0): only
	/// for the player's city (or another's outside a network game with the
	/// debug bits' 4), the region it is over found (the screen's map of
	/// regions, where some need the city to make something of a yield,
	/// then boxes of its panels), the cursor set as the preferences'
	/// 0x80000 has it, and a sound played as it enters another; over the
	/// citizens, the one under it highlighted with the tile it works and its
	/// tip; over the rows of the units in the city, the unit's name as a
	/// tip. It does nothing to the game.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		let (x, y) = (raw_x as i32, raw_y as i32);
		// The units' walk's next slot, in the y parameter's.
		let mut next = y;
		let mut tip = UiRect::default();
		let city = shown_city(cx, id);
		let (left, top) = corner(cx, id);
		let mut counter = 0;
		let screen = cx
			.ui
			.windows
			.part::<Console>(cx.ui.console.id)
			.screen_player;
		if u32::from(cx.gs.cities[city].owner) != screen as u32
			&& (is_multiplayer(cx.gs) || !Game::has_debug_bit(cx.gs, 4))
		{
			return;
		}
		let list = form(cx, id).units_box;
		if x < list[0] || x > list[2] || y > list[3] || y < list[1] {
			form_mut(cx, id).hover_unit_row = -1;
		}
		// The cursor set once, then a sound as the mouse enters another
		// region.
		let enter = |cx: &mut UiCx<'_>, region: i32| {
			if form(cx, id).cursor_set == 0 {
				if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0 {
					const CITY_CURSOR_INDEX: usize = 13;
					let (sprite, hot_x, hot_y) = (
						cx.ui.cursor_sprites[CITY_CURSOR_INDEX],
						cx.ui.cursor_hot_x[CITY_CURSOR_INDEX],
						cx.ui.cursor_hot_y[CITY_CURSOR_INDEX],
					);
					Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
				}
				form_mut(cx, id).cursor_set = 1;
			}
			if form(cx, id).hover_region == region {
				return;
			}
			form_mut(cx, id).hover_region = region;
		};
		if let Some(hit) = spot_check(&cx.ui.windows.window(id).regions, x, y) {
			match hit.index {
				3 | 7 if cx.gs.cities[city].yields[if hit.index == 3 { 1 } else { 2 }] == 0 => {}
				3 | 7 | 8..=12 => {
					enter(cx, hit.id as i32);
					return;
				}
				_ => {}
			}
		}
		// Whether the point is in the rectangle, its right and bottom out.
		let inside = |bounds: &UiRect| {
			x >= bounds.left && x < bounds.right && y >= bounds.top && y < bounds.bottom
		};
		if inside(&rect(form(cx, id).culture_box)) {
			enter(cx, 0xf);
			return;
		}
		let tested = rect([left, top, left + 0x12e, top + 0x57]);
		if inside(&tested) {
			enter(cx, 0x10);
			return;
		}
		let tested = rect([
			left + 0x9c,
			top + 0x1fe,
			left + 0x9c + 0x7d,
			top + 0x1fe + 0xcc,
		]);
		if inside(&tested) {
			if x > left + 0xd6 && x < left + 0x10e {
				// The goods' luxuries the city has [guess: what it once
				// showed]; what the walk finds goes unused.
				for g in 0..cx.gs.scenario.resource_count {
					let luxury =
						civ3_game::state::scenario::record(cx.gs.scenario.resources.as_deref(), g)
							.is_luxury();
					if luxury && City::has_resource(cx.gs, city, g) {
						break;
					}
				}
				enter(cx, 0x11);
			} else {
				enter(cx, 0x12);
			}
			return;
		}
		// The commerce's box, to 0x300 from the background's left and down to
		// the units' box.
		let commerce = form(cx, id).commerce_box;
		let tested = rect([commerce[0], commerce[1], left + 0x300, list[1]]);
		if inside(&tested) {
			enter(cx, 0x13);
			return;
		}
		let tested = rect([left + 0x11a, top + 0x1fe, left + 0x38e, top + 0x22c]);
		if inside(&tested) {
			enter(cx, 0x14);
			return;
		}
		let tested = rect([left + 0x11a, top + 0x22e, left + 0x383, top + 0x25c]);
		if inside(&tested) {
			enter(cx, 0x15);
			return;
		}
		let tested = rect([left + 0x9b, top + 0x2cb, left + 0x118, top + 0x2ff]);
		if inside(&tested) {
			enter(cx, 0x16);
			return;
		}
		if form(cx, id).cursor_set != 0 {
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
			form_mut(cx, id).cursor_set = 0;
			tooltip_hide(cx);
			form_mut(cx, id).unused_hover_index = -1;
		}
		let controls = |cx: &mut UiCx<'_>| {
			if u32::from(cx.gs.cities[city].owner) == screen as u32 {
				return true;
			}
			if is_multiplayer(cx.gs) {
				return false;
			}
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0x0c;
			}
			cx.gs.game.debug_bits & 4 == 4
		};
		// A citizen under the mouse: highlighted, with its tip and the tile
		// it works.
		let mut b = rect(form(cx, id).citizens_box);
		if inside(&b) {
			let n = city_citizen_id(cx, city, x, y, &mut b);
			if let Some(citizen) = cx.gs.cities[city].citizens.object(n) {
				let colour = clear_colour(cx, id);
				GraphicWindow::fill_area(cx, id, &mut b, colour);
				city_draw_population(cx, city, Some(surface_of(id)), &mut b, 0);
				if city_citizen_id(cx, city, x, y, &mut b) != form(cx, id).hover_citizen {
					CityManagementWindow::draw_minimap(cx, id);
					dispatch::update(cx, id);
					form_mut(cx, id).yields_dirty = 0;
				}
				// The citizens' regions follow the screen's 0x17.
				let r = cx.gs.citizens[citizen].index + 0x17;
				if form(cx, id).hover_region != r {
					form_mut(cx, id).hover_region = r;
					let unhappy = cx.gs.citizens[citizen].mood > Citizen::CONTENT;
					let _name = if controls(cx) && unhappy {
						STR_MOUSEOVERLEFTRIGHT
					} else {
						STR_MOUSEOVERRIGHT.get()
					};
				}
				CityManagementWindow::citizen_bubble_text(cx, id, x, y, false, false);
				let worked = cx.gs.citizens[citizen].tile;
				if worked == 0 {
					return;
				}
				let (dx, dy) = neighbor_offset(i32::from(worked));
				let map = &cx.gs.scenario.map;
				let flags = map.wrap_flags;
				let mut wx = i32::from(cx.gs.cities[city].x) + dx;
				if flags & 1 != 0 {
					wx = if wx < 0 {
						wx + map.width
					} else if wx >= map.width {
						wx - map.width
					} else {
						wx
					};
				}
				let mut wy = i32::from(cx.gs.cities[city].y) + dy;
				if flags & 2 != 0 {
					wy = if wy < 0 {
						wy + map.height
					} else if wy >= map.height {
						wy - map.height
					} else {
						wy
					};
				}
				CityManagementWindow::highlight_food_shields_trade(
					cx,
					id,
					wx,
					wy,
					i32::from(worked),
				);
				form_mut(cx, id).yields_dirty = 1;
				return;
			}
		}
		if CityManagementWindow::mouse_over_working_tile(cx, id, x, y) {
			form_mut(cx, id).yields_dirty = 1;
			if form(cx, id).tip_shown != 0 {
				tooltip_hide(cx);
				let form_data = form_mut(cx, id);
				form_data.unused_tooltip_state = 0;
				form_data.tip_shown = 0;
				form_data.hover_citizen = -1;
			}
			dispatch::update(cx, id);
			return;
		}
		// The units' rows of the production list: the unit's name as a tip.
		if x >= list[0] && x <= list[2] && y <= list[3] && y >= list[1] {
			if !inside(&rect(form(cx, id).units_box)) {
				return;
			}
			let Some(row) = CityManagementWindow::unit_row_at(cx, id, x, y) else {
				return;
			};
			let row = row + form(cx, id).first_unit_row;
			if row == form(cx, id).hover_unit_row {
				return;
			}
			let (c_x, c_y) = (
				i32::from(cx.gs.cities[city].x),
				i32::from(cx.gs.cities[city].y),
			);
			let count = count_units_at(cx.gs, c_x, c_y, 0, -1, -1, -1);
			if count == 0 || row > count - 1 {
				return;
			}
			let mut unit = None;
			let map = &cx.gs.scenario.map;
			// Off the map the original leaves y where the unit goes; it never
			// gets there, since count_units_at gives 0 for such a place and
			// the screen returned above.
			if !(c_x < 0 || c_x >= map.width || c_y < 0 || c_y >= map.height) {
				let tile = cx.gs.scenario.map.tile(cx.gs, tile_index(cx, c_x, c_y));
				let mut stack = Stack { next: &mut next };
				let mut uid = stack.first(cx.gs, tile);
				while uid != -1 {
					unit = cx.gs.unit_list.object(uid);
					if unit.is_some() {
						if counter == row {
							break;
						}
						counter += 1;
					}
					uid = stack.after(cx.gs);
				}
			}
			if let Some(unit_ref) = unit {
				form_mut(cx, id).tip_shown = 1;
				let font = font_get(cx, 0xc, 0);
				let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
				surface.set_font(cx.es, font, None, None, None);
				let temp = cx.es.temp_str.view().to_vec();
				let w = Buffer::text_width(cx, surface_of(id), Some(&temp)) as i32;
				tip.left = x - 20;
				tip.top = y - 20;
				tip.bottom = y - 20 + 0xc;
				tip.right = x - 20 + w;
				Window::invalidate(cx, id, &mut tip);
				let name = if cx.gs.units[unit_ref].name[0] != 0 {
					cx.gs.units[unit_ref].name.view().to_vec()
				} else {
					scenario::unit_type(cx.gs, cx.gs.units[unit_ref].r#type)
						.name
						.view()
						.to_vec()
				};
				Window::show_tip(cx, id, Some(&name), Some(&tip));
				controls(cx);
				form_mut(cx, id).hover_region = -1;
			}
			form_mut(cx, id).hover_unit_row = row;
			return;
		}
		if form(cx, id).yields_dirty != 0 {
			CityManagementWindow::draw_minimap(cx, id);
			dispatch::update(cx, id);
			let form_data = form_mut(cx, id);
			form_data.yields_dirty = 0;
			form_data.hover_tile = None;
		}
		if form(cx, id).tip_shown != 0 {
			tooltip_hide(cx);
			let form_data = form_mut(cx, id);
			form_data.unused_tooltip_state = 0;
			form_data.tip_shown = 0;
			form_data.hover_citizen = -1;
		}
		if form(cx, id).citizens_due != 0 {
			let colour = clear_colour(cx, id);
			let mut b = rect(form(cx, id).citizens_box);
			GraphicWindow::fill_area(cx, id, &mut b, colour);
			city_draw_population(cx, city, Some(surface_of(id)), &mut b, 0);
			dispatch::update(cx, id);
			form_mut(cx, id).citizens_due = 0;
		}
		form_mut(cx, id).hover_region = -1;
	}
}

/// The art's load's surface of its frame.
struct ArtSurface {
	surface: Buffer,
}

impl ArtSurface {
	fn width(&self, cx: &UiCx<'_>) -> i32 {
		match self.surface.jgl_buffer {
			Some(jgl) => cx.es.jgl_state.surfaces[jgl].width() as i32,
			None => 0,
		}
	}

	fn height(&self, cx: &UiCx<'_>) -> i32 {
		match self.surface.jgl_buffer {
			Some(jgl) => cx.es.jgl_state.surfaces[jgl].height() as i32,
			None => 0,
		}
	}

	/// A picture read where the scenario resolves it to another path than
	/// the one kept at `paths[kept]`.
	fn read(&mut self, cx: &mut UiCx<'_>, id: WindowId, name: &[u8], kept: usize) -> bool {
		let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
		if same_ignoring_case(cstr::view(&path), form(cx, id).paths[kept].view()) {
			return false;
		}
		form_mut(cx, id).paths[kept].assign(cstr::view(&path));
		self.surface
			.load_pcx(cx, &path, None, 0, 0x100, Buffer::FROM_LIST);
		true
	}

	fn cut(&mut self, cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32, w: i32, h: i32) {
		let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
		s.extract(cx.es, Some(&self.surface), x, y, w, h, 1, 1);
		cx.es.sprites[sprite] = s;
	}

	/// The whole picture, its height asked first.
	fn whole(&mut self, cx: &mut UiCx<'_>, sprite: SpriteRef) {
		let (h, w) = (self.height(cx), self.width(cx));
		self.cut(cx, sprite, 0, 0, w, h);
	}
}

/// An array of sprites of the heap deleted (its vector deleting
/// destructor, each from the last), and its slot cleared.
fn delete_sprites(cx: &mut UiCx<'_>, array: Option<Vec<SpriteRef>>) {
	for sprite in array.into_iter().flatten().rev() {
		if let Some(mut s) = cx.es.sprites.remove(sprite) {
			s.destruct(cx.es);
		}
	}
}

impl CityManagementWindow {
	/// The screen's art read, its buttons made and its texts read
	/// (0x00417520): each picture of `City Screen` that the scenario
	/// resolves to another path than the copy of its name the screen kept,
	/// read and cut into the screen's sprites; the controls' buttons made at
	/// their places beside the screen's middle with their pictures and
	/// tooltips from the labels; and, where Text\labels.txt resolves anew,
	/// its sections' lines kept in blocks of the heap and the regions of the
	/// mouse's sounds and tips set. The improvements' two arrays of sprites
	/// are deleted.
	pub fn load_resources(cx: &mut UiCx<'_>, id: WindowId) {
		// The picture's surface, the text reader and a line's copy, where the
		// original's frame has them.
		let mut art = ArtSurface {
			surface: Buffer::new(cx),
		};
		let mut line_copy = FixedString::<0x104>::new();
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		art.surface.init(cx, width as u32, height as u32, 0, 1, 0);
		// A button made in its box, its three pictures, and the label's
		// tooltip (copied to temp_str first).
		let button = |cx: &mut UiCx<'_>,
		              b: WindowId,
		              button_id: i32,
		              b_box: [i32; 4],
		              pictures: [SpriteRef; 3]| {
			FlatButton::create_button(
				cx,
				b,
				None,
				button_id,
				b_box[0],
				b_box[1],
				b_box[2] - b_box[0],
				b_box[3] - b_box[1],
				Some(id),
				0,
			);
			let button = cx.ui.windows.part_mut::<FlatButton>(b);
			for k in 0..3 {
				button.images[k] = Some(pictures[k]);
			}
		};
		let tooltip = |cx: &mut UiCx<'_>, b: WindowId, offset: u32| {
			cx.es.temp_str[0] = 0;
			let text = label(cx, offset).unwrap_or_default();
			cx.es.temp_str.assign(cstr::view(&text));
			let text = cx.es.temp_str.view().to_vec();
			FlatButton::set_bubble_text(cx, b, Some(&text));
		};
		let set_630 = |cx: &mut UiCx<'_>, b: WindowId| {
			cx.ui.windows.part_mut::<FlatButton>(b).tooltip_delay_ms = 0;
		};
		let held = |pictures: [crate::windows::Held<Sprite>; 3]| pictures.map(|p| p.0);

		let background = form(cx, id).background.0;
		if art.read(
			cx,
			id,
			STR_ART_CITY_BACKGROUND,
			CityManagementWindow::BACKGROUND_PATH,
		) {
			art.whole(cx, background);
		}
		let (left, top) = corner(cx, id);
		if art.read(cx, id, STR_ART_CITY_ICONS, CityManagementWindow::ICONS_PATH) {
			// 25 icons in a row, the picture's width split among them.
			let w = (art.width(cx) - 1) / 25;
			let h = art.height(cx);
			let mut x = 1;
			for k in 0..25 {
				let icon = form(cx, id).icons[k].0;
				art.cut(cx, icon, x, 1, w - 1, h - 2);
				x += w;
			}
		}
		if art.read(
			cx,
			id,
			STR_ART_CITY_BUTTONS,
			CityManagementWindow::BUTTONS_PATH,
		) {
			// The previous button's three pictures then the next's, in two
			// columns of three; they run on into the next button's array, as
			// the original's pointer does.
			let form_data = form(cx, id);
			let sprites: Vec<SpriteRef> = form_data
				.previous_pictures
				.iter()
				.chain(form_data.next_pictures.iter())
				.map(|s| s.0)
				.collect();
			let mut sprite = 0;
			let mut x = 1;
			while x < 0x59 {
				let mut y = 1;
				while y < 0x91 {
					art.cut(cx, sprites[sprite], x, y, 0x2b, 0x30);
					y += 0x30;
					sprite += 1;
				}
				x += 0x2c;
			}
			let b = [left + 0x170, top + 0x23, left + 0x198, top + 0x4b];
			form_mut(cx, id).previous_box = b;
			let (previous, pictures) = (
				form(cx, id).previous_button.id,
				held(form(cx, id).previous_pictures),
			);
			button(cx, previous, CityManagementWindow::PREVIOUS_ID, b, pictures);
			tooltip(cx, previous, labels::PREVIOUS_CITY);
			set_630(cx, previous);
			let b = [left + 0x261, top + 0x23, left + 0x289, top + 0x4b];
			form_mut(cx, id).next_box = b;
			let (next, pictures) = (
				form(cx, id).next_button.id,
				held(form(cx, id).next_pictures),
			);
			button(cx, next, CityManagementWindow::NEXT_ID, b, pictures);
			tooltip(cx, next, labels::NEXT_CITY);
			set_630(cx, next);
		}
		if art.read(
			cx,
			id,
			STR_ART_CITY_XANDVIEW,
			CityManagementWindow::XANDVIEW_PATH,
		) {
			let (mut k, mut x) = (0, 0);
			while x < 0xd8 {
				let sprite = form(cx, id).city_view_pictures[k].0;
				art.cut(cx, sprite, x, 1, 0x48, 0x2a);
				k += 1;
				x += 0x48;
			}
			let (vw, vh) = sprite_size(cx, form(cx, id).city_view_pictures[0].0);
			let b = [left + 0x367, top + 0x16, left + 0x367 + vw, vh + top + 0x16];
			form_mut(cx, id).city_view_box = b;
			let (view, pictures) = (
				form(cx, id).city_view_button.id,
				held(form(cx, id).city_view_pictures),
			);
			button(cx, view, CityManagementWindow::CITY_VIEW_ID, b, pictures);
			tooltip(cx, view, labels::CITY_VIEW);
			set_630(cx, view);
			let (mut k, mut x) = (0, 1);
			while x < 0x70 {
				let sprite = form(cx, id).close_pictures[k].0;
				art.cut(cx, sprite, x, 0x2d, 0x25, 0x2d);
				k += 1;
				x += 0x25;
			}
			// A square of the first picture's width.
			let side = sprite_size(cx, form(cx, id).close_pictures[0].0).0;
			let b = [
				left + 0x3bc,
				top + 0x16,
				left + 0x3bc + side,
				top + 0x16 + side,
			];
			form_mut(cx, id).close_box = b;
			let (close, pictures) = (
				form(cx, id).close_button.id,
				held(form(cx, id).close_pictures),
			);
			button(cx, close, CityManagementWindow::CLOSE_ID, b, pictures);
		}
		// A button's box of its picture's size at an offset from the screen.
		let placed = |w: i32, h: i32, dx: i32, dy: i32| {
			let b = [0, 0, w, h];
			[
				left + dx,
				b[1] + top + dy,
				b[2] + left + dx,
				b[3] + top + dy,
			]
		};
		if art.read(cx, id, STR_ART_CITY_HURRY, CityManagementWindow::HURRY_PATH) {
			let (mut k, mut x) = (0, 0);
			while x < 0x54 {
				let sprite = form(cx, id).hurry_pictures[k].0;
				art.cut(cx, sprite, x + 1 + k as i32, 0, 0x1c, 0x1c);
				k += 1;
				x += 0x1c;
			}
			let b = placed(0x1c, 0x1c, 0x35c, 0x208);
			form_mut(cx, id).hurry_box = b;
			let (hurry, pictures) = (
				form(cx, id).hurry_button.id,
				held(form(cx, id).hurry_pictures),
			);
			button(cx, hurry, CityManagementWindow::HURRY_ID, b, pictures);
			tooltip(cx, hurry, labels::HURRY_PRODUCTION);
			set_630(cx, hurry);
		}
		if art.read(
			cx,
			id,
			STR_ART_CITY_XANDVIEW,
			CityManagementWindow::RESOURCES_PATH,
		) {
			let (mut k, mut x) = (0, 0);
			while x < 0xd8 {
				let sprite = form(cx, id).resources_pictures[k].0;
				art.cut(cx, sprite, x, 1, 0x48, 0x2a);
				k += 1;
				x += 0x48;
			}
			let (fw, fh) = sprite_size(cx, form(cx, id).resources_pictures[0].0);
			let b = placed(fw, fh, 0x11, 0x28);
			form_mut(cx, id).resources_box = b;
			let (resources, pictures) = (
				form(cx, id).resources_button.id,
				held(form(cx, id).resources_pictures),
			);
			button(
				cx,
				resources,
				CityManagementWindow::RESOURCES_ID,
				b,
				pictures,
			);
			tooltip(cx, resources, labels::STRATEGIC_RESOURCES);
			set_630(cx, resources);
		}
		if art.read(
			cx,
			id,
			STR_ART_CITY_GOVERN,
			CityManagementWindow::GOVERN_PATH,
		) {
			let (mut k, mut x) = (0, 1);
			while x < 0x58 {
				let sprite = form(cx, id).governor_pictures[k].0;
				art.cut(cx, sprite, x, 0, 0x1c, 0x1c);
				k += 1;
				x += 0x1d;
			}
			let b = placed(0x1c, 0x1c, 0x345, 0x208);
			form_mut(cx, id).governor_box = b;
			let (governor, pictures) = (
				form(cx, id).governor_button.id,
				held(form(cx, id).governor_pictures),
			);
			button(cx, governor, CityManagementWindow::GOVERNOR_ID, b, pictures);
			tooltip(cx, governor, labels::CONTACT_GOVERNOR);
			set_630(cx, governor);
		}
		if art.read(cx, id, STR_ART_CITY_DRAFT, CityManagementWindow::DRAFT_PATH) {
			let (mut k, mut x) = (0, 1);
			while x < 0x3d {
				let sprite = form(cx, id).draft_pictures[k].0;
				art.cut(cx, sprite, x, 1, 0x14, 0x15);
				k += 1;
				x += 0x14;
			}
			let b = placed(0x14, 0x15, 0x376, 0x20c);
			form_mut(cx, id).draft_box = b;
			let (draft, pictures) = (
				form(cx, id).draft_button.id,
				held(form(cx, id).draft_pictures),
			);
			button(cx, draft, CityManagementWindow::DRAFT_ID, b, pictures);
			tooltip(cx, draft, labels::DRAFT_CITIZEN);
			set_630(cx, draft);
		}
		if art.read(
			cx,
			id,
			STR_ART_CITY_ICONS42,
			CityManagementWindow::ICONS42_PATH,
		) {
			let (mut k, mut x) = (0, 1);
			while x < 0xad {
				let sprite = form(cx, id).large_icons[k].0;
				art.cut(cx, sprite, x, 1, 0x2a, 0x2a);
				k += 1;
				x += 0x2b;
			}
		}
		let form_data = form(cx, id);
		let bars: [(&[u8], usize, SpriteRef); 7] = [
			(
				STR_ART_CITY_QUEUEBASE,
				CityManagementWindow::QUEUEBASE_PATH,
				form_data.queue_base.0,
			),
			(
				STR_ART_CITY_QUEUE_BOX,
				CityManagementWindow::QUEUE_BOX_PATH,
				form_data.queue_box.0,
			),
			(
				STR_ART_CITY_QUEUE_BAR,
				CityManagementWindow::QUEUE_BAR_PATH,
				form_data.queue_bar.0,
			),
			(
				STR_ART_CITY_BOTTOM_BAR,
				CityManagementWindow::BOTTOM_BAR_PATH,
				form_data.bottom_bar.0,
			),
			(
				STR_ART_CITY_BOTTOM_ALPHA,
				CityManagementWindow::BOTTOM_ALPHA_PATH,
				form_data.bottom_alpha.0,
			),
			(
				STR_ART_CITY_TOP_BAR,
				CityManagementWindow::TOP_BAR_PATH,
				form_data.top_bar.0,
			),
			(
				STR_ART_CITY_TOP_ALPHA,
				CityManagementWindow::TOP_ALPHA_PATH,
				form_data.top_alpha.0,
			),
		];
		for (file, kept, sprite) in bars {
			if art.read(cx, id, file, kept) {
				art.whole(cx, sprite);
			}
		}
		if art.read(cx, id, STR_ART_CITY_PROD, CityManagementWindow::PROD_PATH) {
			let (mut k, mut x) = (0, 0);
			while x < 0x159 {
				let sprite = form(cx, id).production_pictures[k].0;
				art.cut(cx, sprite, x + k as i32, 0, 0x73, 0x5f);
				k += 1;
				x += 0x73;
			}
			let (fw, fh) = sprite_size(cx, form(cx, id).production_pictures[0].0);
			let b = [
				left + 0x389,
				top + 0x204,
				left + 0x389 + fw,
				top + 0x204 + fh,
			];
			form_mut(cx, id).production_box = b;
			let (production, pictures) = (
				form(cx, id).production_button.id,
				held(form(cx, id).production_pictures),
			);
			button(
				cx,
				production,
				CityManagementWindow::PRODUCTION_ID,
				b,
				pictures,
			);
			let control = cx
				.ui
				.windows
				.part_mut::<crate::controls::BaseButton>(production);
			control.text_offset_x = 0;
			control.text_offset_y = 0x20;
			tooltip(cx, production, labels::PRODUCTION);
			set_630(cx, production);
		}
		if art.read(
			cx,
			id,
			STR_ART_CITY_POPHEAD,
			CityManagementWindow::POPHEAD_PATH,
		) {
			let head = form(cx, id).citizens_head.0;
			art.whole(cx, head);
		}
		if art.read(
			cx,
			id,
			STR_ART_CITY_LUXURIES,
			CityManagementWindow::LUXURIES_PATH,
		) {
			// Cells of 22 pixels, at most 8 across, in an array of the heap,
			// the old one deleted.
			let mut cols = art.width(cx) / 0x16;
			cols = if cols < 8 { art.width(cx) / 0x16 } else { 8 };
			let mut rows = art.height(cx) / 0x16;
			let old = form_mut(cx, id).luxury_icons.take();
			delete_sprites(cx, old);
			if cols != 0 && rows != 0 {
				let count = rows as u32 * cols as u32;
				let sprites: Vec<SpriteRef> = (0..count)
					.map(|_| cx.es.sprites.insert(Sprite::new()))
					.collect();
				form_mut(cx, id).luxury_icons = Some(sprites.clone());
				let mut sprite = 0usize;
				let mut y = 0;
				while rows > 0 {
					let (mut col, mut x) = (0, 0);
					while col < cols {
						art.cut(cx, sprites[sprite], x, y, 0x16, 0x16);
						col += 1;
						x += 0x16;
						sprite += 1;
					}
					rows -= 1;
					y += 0x16;
				}
			}
		}
		art.surface.close(cx.es);
		// The texts, where Text\labels.txt resolves anew: each section's lines
		// copied into blocks of the heap.
		let file = Scenario::resolve(&mut cx.rules(), STR_LABELS_TXT, true).to_vec();
		if !same_ignoring_case(
			cstr::view(&file),
			form(cx, id).paths[CityManagementWindow::LABELS_PATH].view(),
		) {
			form_mut(cx, id).paths[CityManagementWindow::LABELS_PATH].assign(cstr::view(&file));
			let mut reader = TextReader::new();
			CityManagementWindow::load_texts(cx, id, &mut reader, &file, &mut line_copy);
			reader.destruct();
		}
		let old = form_mut(cx, id).improvement_icons_small.take();
		delete_sprites(cx, old);
		let old = form_mut(cx, id).improvement_icons_large.take();
		delete_sprites(cx, old);
		art.surface.destruct(cx);
	}

	/// `load_art`'s texts, read with its frame's reader.
	fn load_texts(
		cx: &mut UiCx<'_>,
		id: WindowId,
		reader: &mut TextReader,
		file: &[u8],
		line_copy: &mut FixedString<0x104>,
	) {
		reader.init(0x400);
		// A block of the heap of the line read next.
		let line = |reader: &mut TextReader| -> Vec<u8> {
			cstr::view(reader.read_line().unwrap_or_default()).to_vec()
		};
		type Texts = fn(&mut CityManagementWindow) -> &mut [Option<Vec<u8>>];
		let sections: [(&[u8], Texts); 5] = [
			(STR_CS_SECTION_LABELS, |f| &mut f.section_labels),
			(STR_CS_CITY_NAME, |f| &mut f.city_name_texts),
			(STR_CS_CULTURE_PANEL, |f| &mut f.culture_texts),
			(STR_CS_QUEUE, |f| &mut f.queue_texts),
			(STR_CS_GARRISON, |f| &mut f.garrison_texts),
		];
		for (section, at) in sections {
			if reader.open(cx.es, Some(file), Some(section)) {
				continue;
			}
			let count = at(form_mut(cx, id)).len();
			for k in 0..count {
				let text = line(reader);
				at(form_mut(cx, id))[k] = Some(text);
			}
		}
		if reader.open(cx.es, Some(file), Some(STR_CS_MOUSEOVER)) {
			return;
		}
		// The regions of the mouse's tips: the food's two boxes, the halves
		// of the shields', the six boxes from the tax's, and the signs of the
		// tax's, the science's and the luxuries' rows past their boxes, each
		// with its line.
		let region = |cx: &mut UiCx<'_>,
		              reader: &mut TextReader,
		              region: i32,
		              x: i32,
		              y: i32,
		              w: i32,
		              h: i32| {
			let text = line(reader);
			let regions = &mut cx.ui.windows.window_mut(id).regions;
			spot_add(cx.es, regions, region, 0, x, y, w, h, Some(&text));
		};
		let boxed = |cx: &mut UiCx<'_>, reader: &mut TextReader, k: i32, at: [i32; 4]| {
			region(cx, reader, k, at[0], at[1], at[2] - at[0], at[3] - at[1]);
		};
		let form_data = form(cx, id);
		let (eaten, surplus, shields) = (
			form_data.eaten_box,
			form_data.surplus_box,
			form_data.shields_box,
		);
		boxed(cx, reader, 0, eaten);
		boxed(cx, reader, 1, surplus);
		{
			let (l, t, r, b) = (shields[0], shields[1], shields[2], shields[3]);
			let mid = (r - l) / 2 + l;
			region(cx, reader, 2, mid, t, r - mid, b - t);
			region(cx, reader, 3, l, t, ((r - l) / 2 + l) - l, b - t);
		}
		let form_data = form(cx, id);
		let rows = [
			form_data.tax_box,
			form_data.science_box,
			form_data.luxury_box,
			form_data.corruption_box,
			form_data.food_box,
			form_data.shields_stock_box,
		];
		for (k, at) in rows.into_iter().enumerate() {
			boxed(cx, reader, 4 + k as i32, at);
		}
		let form_data = form(cx, id);
		let signs = [
			(
				form_data.tax_box,
				form_data.icons[CityManagementWindow::TAX_ICON].0,
			),
			(
				form_data.science_box,
				form_data.icons[CityManagementWindow::SCIENCE_ICON].0,
			),
			(
				form_data.luxury_box,
				form_data.icons[CityManagementWindow::LUXURY_ICON].0,
			),
		];
		for (k, (at, sign)) in signs.into_iter().enumerate() {
			let (w, h) = sprite_size(cx, sign);
			region(cx, reader, 10 + k as i32, at[2] + 0xf, at[1], w, h);
		}
		// The last line, kept anew, cut to the frame's buffer, which a longer
		// labels.txt line runs the original's on past.
		let text = line(reader);
		line_copy.assign_truncated(&text);
		form_mut(cx, id).line_copy = None;
		form_mut(cx, id).line_copy = Some(line_copy.view().to_vec());
		cx.ui.windows.window_mut(id).regions.hover_delay = 500;
	}

	/// `void on_redraw()`, slot 0x58 (0x004196f0): its background and map with
	/// the city's tiles' yields and border, the citizens, the header, the
	/// improvements' list; the culture with its bar, the turns to the
	/// borders' expansion and its count against the next power of the border
	/// factor; the food with the turns to grow (or to starve), the shields,
	/// the commerce with its corruption and its tax, science and luxury at
	/// their rates, each with its icons; the food's and the shields' stocks;
	/// the luxuries, the strategic resources (or the button that shows them,
	/// past 8); the units in the city with their scroll bar, the pollution,
	/// the production's picture and turns, and the buttons.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let Some(city) = form(cx, id).city else {
			return;
		};
		paint_city(cx, id, city);
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.painted = Some(city);
		}
	}
}

/// The paint's body, of the city it shows.
fn paint_city(cx: &mut UiCx<'_>, id: WindowId, city: CityRef) {
	// The locals whose addresses the callees get: the digits, the box of a
	// stock, the units' box and the two counts its drawing returns, and the
	// production's two lines.
	let mut digits = FixedString::<12>::new();
	let mut units_box = UiRect::default();
	let mut production = CityProductionText::default();
	let surface = surface_of(id);
	let owner = i32::from(cx.gs.cities[city].owner);
	let food_cost = |cx: &mut UiCx<'_>| Leader::food_cost_factor(cx.gs, owner, false);
	let size_level = |cx: &mut UiCx<'_>| City::size_level(cx.gs, city);
	let font = |cx: &mut UiCx<'_>, size: i32, shadow: i32| {
		let font = font_get(cx, size, shadow);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(cx.es, font, None, None, None);
	};
	let style = |cx: &mut UiCx<'_>, color: u32| {
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_text_color(color, !0, 2, 2);
	};
	// The usual fonts: the headings' (0xc) and the values' (0xa), white.
	let font_style = |cx: &mut UiCx<'_>, size: i32| {
		font(cx, size, 0);
		style(cx, 0x80000000);
	};
	let draw_text = |cx: &mut UiCx<'_>, text: &[u8], x: i32, y: i32| {
		let text = cstr::view(text);
		Buffer::draw_text(cx, surface, text, x as u32, y as u32, text.len() as i32) as i32
	};
	// A heading of the screen's texts at (x, y), returning where it ends.
	let heading = |cx: &mut UiCx<'_>, k: usize, x: i32, y: i32| match section_label(cx, id, k) {
		Some(text) => draw_text(cx, &text, x, y),
		None => x,
	};
	let temp = |cx: &UiCx<'_>| cx.es.temp_str.view().to_vec();
	let clear_temp = |cx: &mut UiCx<'_>| cx.es.temp_str[0] = 0;
	let append = |cx: &mut UiCx<'_>, text: &[u8]| cx.es.temp_str.append(cstr::view(text));
	// A label of none appends nothing, where the original reads its null
	// pointer: the install's labels.txt always gives it.
	let append_label = |cx: &mut UiCx<'_>, text: Option<Vec<u8>>| {
		if let Some(text) = text {
			cx.es.temp_str.append(cstr::view(&text));
		}
	};
	let mut append_number = |cx: &mut UiCx<'_>, v: i32| {
		write_decimal(digits.data_mut(), v);
		cx.es.temp_str.append(digits.view());
	};
	let sprite =
		|cx: &mut UiCx<'_>, s: SpriteRef, x: i32, y: i32| draw_sprite(cx, s, surface, x, y);
	let icon_of = |cx: &UiCx<'_>, k: usize| form(cx, id).icons[k].0;
	// n icons of width w in `room`: each its width apart, or squeezed
	// together to fit, at least 1 apart.
	let step_of = |n: i32, w: i32, room: i32| {
		if n <= 1 || (n as u32 * w as u32) as i32 <= room {
			return w;
		}
		let v = (room - w) / (n - 1);
		if w < 1 || v < 1 {
			1
		} else if v > w {
			w
		} else {
			v
		}
	};

	let cost_factor = food_cost(cx);
	let (left, top) = corner(cx, id);
	if let Some(jgl) = cx.ui.windows.part::<GraphicWindow>(id).surface.jgl_buffer {
		cx.es.jgl_state.surfaces[jgl].reset_clip();
	}
	GraphicWindow::fill(cx, id, 0x80000000);
	{
		let state = clear_colour(cx, id);
		let (bw, bh) = sprite_size(cx, form(cx, id).background.0);
		GraphicWindow::fill_rect(cx, id, left as u32, top as u32, bw as u32, bh as u32, state);
	}
	CityManagementWindow::draw_minimap(cx, id);
	CityManagementWindow::draw_city_radius(cx, id);
	let background = form(cx, id).background.0;
	sprite(cx, background, left, top);
	let mut citizens = rect(form(cx, id).citizens_box);
	city_draw_population(cx, city, Some(surface), &mut citizens, 0);
	CityManagementWindow::draw_header(cx, id, left, top + 8);
	font_style(cx, 0xc);
	if let Some(text) = section_label(cx, id, CityManagementWindow::IMPROVEMENTS_LABEL) {
		let x = form(cx, id).improvements_box[0] + 9;
		draw_text(cx, &text, x, top + 0x202);
	}
	CityManagementWindow::show_city_improvements(cx, id);

	// The culture: its owner's in the city against the next power of the
	// border factor, its bar, the turns to that, and the two numbers.
	let culture = cx.gs.cities[city].culture[owner as usize];
	let factor = cx.gs.scenario.rules.border_factor;
	let mut next = factor;
	if factor > 1 {
		let mut v = factor;
		while v <= culture {
			next = (next as u32 * factor as u32) as i32;
			v = (v as u32 * factor as u32) as i32;
		}
	}
	// The original divides on the x87 at double precision and keeps a
	// float; _ftol makes the bar's width of it, the low half of a 64-bit
	// integer.
	let share = (f64::from(culture) / f64::from(next)) as f32;
	{
		let x = form(cx, id).culture_box[0] + 3;
		let end = heading(cx, CityManagementWindow::CULTURE_LABEL, x, top + 8);
		font_style(cx, 0xa);
		clear_temp(cx);
		let income = cx.gs.cities[city].culture_income;
		append_number(cx, income);
		append(cx, STR_SPACE.get());
		append_label(
			cx,
			section_label(cx, id, CityManagementWindow::PER_TURN_LABEL),
		);
		let text = temp(cx);
		draw_text(cx, &text, end + 10, top + 8);
	}
	if culture > 0 {
		let color = 0x80006f0a;
		let width = ftol(f64::from(share) * 105.0) as u32;
		GraphicWindow::fill_rect(
			cx,
			id,
			(left + 0x2d0) as u32,
			(top + 0x26) as u32,
			width,
			0xe,
			color,
		);
		if cx.gs.cities[city].culture_income > 0 {
			clear_temp(cx);
			append_label(cx, label(cx, labels::EXPAND));
			append(cx, STR_SPACE.get());
			append_label(cx, label(cx, labels::IN));
			append(cx, STR_SPACE.get());
			let left_over = (next as u32 - culture as u32) as i32;
			let income = cx.gs.cities[city].culture_income;
			let mut turns = left_over / income;
			if left_over > (turns as u32 * income as u32) as i32 {
				turns += 1;
			}
			append_number(cx, turns);
			append(cx, STR_SPACE.get());
			let k = if turns == 1 {
				CityManagementWindow::TURN_LABEL
			} else {
				CityManagementWindow::TURNS_LABEL
			};
			append_label(cx, section_label(cx, id, k));
			let text = temp(cx);
			draw_text(cx, &text, left + 0x2d6, top + 0x29);
		}
	}
	clear_temp(cx);
	{
		let name = form(cx, id).culture_texts[1].clone();
		let text = sprintf(
			STR_CULTURE_COUNT,
			&[
				Arg::Text(name.as_deref()),
				Arg::Int(culture as u32),
				Arg::Int(next as u32),
			],
		);
		cx.es.temp_str.assign_truncated(&text);
		let text = temp(cx);
		draw_text(cx, &text, left + 0x2d0, top + 0x3e);
	}

	// The food: the turns to grow (red when it starves), its two numbers,
	// the icons and its stock.
	font_style(cx, 0xa);
	clear_temp(cx);
	{
		let surplus = cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
		let mut required = -1;
		let text = if surplus < 0 {
			font(cx, 0xe, 1);
			style(cx, 0x80007c00);
			section_label(cx, id, CityManagementWindow::STARVING_LABEL)
		} else if surplus == 0 {
			section_label(cx, id, CityManagementWindow::STAGNANT_LABEL)
		} else {
			append_label(
				cx,
				section_label(cx, id, CityManagementWindow::GROWTH_LABEL),
			);
			append(cx, STR_SPACE.get());
			let mut turns = 9999;
			if cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] > 0 {
				let cost = food_cost(cx);
				let food = cx.gs.cities[city].food;
				let surplus = cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
				let mut q = (((size_level(cx) as u32 + 1) * cost as u32 * 2) - food as u32) as i32
					/ surplus;
				let need = ((size_level(cx) as u32 * 2 + 2) * cost as u32
					- cx.gs.cities[city].food as u32) as i32;
				if (((q as u32) * (surplus as u32)) as i32) < need {
					q += 1;
				}
				turns = if q == 0 {
					required = City::requires_improvement_to_grow(cx.gs, city);
					if required != -1 { 9999 } else { 1 }
				} else if q < 1 {
					1
				} else {
					q
				};
			}
			append_number(cx, turns);
			append(cx, STR_SPACE.get());
			let k = if turns > 1 {
				CityManagementWindow::TURNS_LABEL
			} else {
				CityManagementWindow::TURN_LABEL
			};
			section_label(cx, id, k)
		};
		append_label(cx, text);
		let food = form(cx, id).food_box;
		let eaten_top = form(cx, id).eaten_box[1];
		let line = temp(cx);
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.growth = if required != -1 {
				let building = scenario::building(cx.gs, required);
				format!(
					"Needs {} to grow",
					crate::labels::text(building.name.view())
				)
			} else {
				crate::labels::text(&line)
			};
		}
		Buffer::draw_text_fit(
			cx,
			surface,
			Some(&line),
			food[0] + 0xf,
			eaten_top - 7,
			food[2] - food[0] - 0x1e,
		);
	}
	// A heading and its number: its yields summed, then the screen's text
	// of a turn.
	let mut heading_number = |cx: &mut UiCx<'_>, k: usize, x: i32, y: i32, number: i32, ny: i32| {
		font_style(cx, 0xc);
		let end = heading(cx, k, x, y);
		font_style(cx, 0xa);
		clear_temp(cx);
		append_number(cx, number);
		append(cx, STR_SPACE.get());
		append_label(
			cx,
			section_label(cx, id, CityManagementWindow::PER_TURN_LABEL),
		);
		let text = temp(cx);
		draw_text(cx, &text, end + 10, ny);
	};
	let yields = cx.gs.cities[city].yields;
	let shields_box = form(cx, id).shields_box;
	let eaten_box = form(cx, id).eaten_box;
	heading_number(
		cx,
		CityManagementWindow::PRODUCTION_LABEL,
		shields_box[0] + 0xc,
		top + 0x202,
		yields[City::SHIELDS_NET as usize] + yields[City::SHIELD_WASTE as usize],
		shields_box[1] + 4,
	);
	let mut shields = rect(shields_box);
	city_draw_production_income_icons(cx, city, Some(surface), &mut shields);
	heading_number(
		cx,
		CityManagementWindow::FOOD_LABEL,
		shields_box[0] + 0xc,
		eaten_box[1] - 10,
		yields[City::FOOD_EATEN as usize] + yields[City::FOOD_SURPLUS as usize],
		eaten_box[1] - 10,
	);
	CityManagementWindow::draw_food(cx, id);
	{
		let food_box = form(cx, id).food_box;
		let mut stock_box = food_box;
		let cost = food_cost(cx);
		let half = ((size_level(cx) as u32 + 1) * cost as u32 * 2) as i32 / 2;
		let granary = City::count_improvements_with_flag(cx.gs, city, 0x200) != 0;
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.granary = granary;
		}
		if granary && cx.gs.cities[city].food >= half {
			// With a granary [guess]: the half that it keeps after the city
			// grows above, the rest below, a line between them.
			stock_box[1] = (stock_box[3] - stock_box[1]) / 2 + stock_box[1] + 4;
			let per = (size_level(cx) as u32 * 2 + 2) as i32;
			// The count and its food wrap as the original's registers do.
			let mut count = (food_cost(cx) / 2) as u32;
			let mut mark = -1;
			if count != 0 {
				let mut v = count * per as u32;
				while (v as i32) < half {
					count += 1;
					mark = half;
					if count == 0 {
						break;
					}
					v += per as u32;
				}
			}
			CityManagementWindow::draw_box(
				cx,
				id,
				6,
				&rect(stock_box),
				per,
				count as i32,
				half,
				mark,
			);
			let x = stock_box[0] + 3;
			let end = match section_label(cx, id, CityManagementWindow::GRANARY_LABEL) {
				Some(text) => draw_text(cx, &text, x, stock_box[1] - 8),
				None => x,
			};
			let color = 0x80000200;
			let y = stock_box[1] - 4;
			let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			surface.line(
				cx.es,
				(end + 4) as u32,
				y as u32,
				(stock_box[2] - 0x28) as u32,
				y as u32,
				color,
			);
			let box_top = food_box[1];
			stock_box[1] = box_top;
			stock_box[3] = (food_box[3] - box_top) / 2 + box_top - 4;
			let amount = (cx.gs.cities[city].food as u32 - half as u32) as i32;
			CityManagementWindow::draw_box(
				cx,
				id,
				6,
				&rect(stock_box),
				per,
				count as i32,
				amount,
				mark,
			);
		} else {
			let per = (size_level(cx) as u32 * 2 + 2) as i32;
			let food = cx.gs.cities[city].food;
			CityManagementWindow::draw_box(cx, id, 6, &rect(stock_box), per, cost_factor, food, -1);
		}
	}

	// The commerce: its sum with what corruption takes, the corruption,
	// then each of tax, science and luxury with its rate.
	let commerce_box = form(cx, id).commerce_box;
	let yields = cx.gs.cities[city].yields;
	heading_number(
		cx,
		CityManagementWindow::COMMERCE_LABEL,
		commerce_box[0] + 0xc,
		commerce_box[1] + 8,
		yields[City::COMMERCE_NET as usize] + yields[City::CORRUPTION as usize],
		commerce_box[1] + 10,
	);
	if cx.gs.cities[city].yields[City::CORRUPTION as usize] > 0 {
		clear_temp(cx);
		append_number(cx, cx.gs.cities[city].yields[City::CORRUPTION as usize]);
		let corruption_box = form(cx, id).corruption_box;
		let text = temp(cx);
		draw_text(cx, &text, corruption_box[0] + 5, corruption_box[3] + 10);
	}
	const RATES: [(TradeBenefit, i32); 3] = [
		(TradeBenefit::Tax, 0x1b),
		(TradeBenefit::Science, 0x3b),
		(TradeBenefit::Luxury, 0x5b),
	];
	let rate = |cx: &UiCx<'_>, kind: TradeBenefit| {
		let leader = player(cx.gs, owner as u32);
		match kind {
			TradeBenefit::Tax => leader.tax_rate,
			TradeBenefit::Science => leader.science_rate,
			TradeBenefit::Luxury => leader.luxury_rate,
		}
	};
	let commerce =
		|cx: &mut UiCx<'_>, kind: TradeBenefit| City::commerce_benefit(cx.gs, city, kind, true);
	for (kind, dy) in RATES {
		clear_temp(cx);
		let value = commerce(cx, kind);
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.income[match kind {
				TradeBenefit::Tax => 0,
				TradeBenefit::Science => 1,
				TradeBenefit::Luxury => 2,
			}] = value;
		}
		append_number(cx, value);
		append(cx, STR_SPACE.get());
		append(cx, STR_OPEN_PAREN.get());
		append_number(cx, rate(cx, kind) * 10);
		append_label(
			cx,
			section_label(cx, id, CityManagementWindow::PERCENT_LABEL),
		);
		append(cx, STR_CLOSE_PAREN.get());
		let text = temp(cx);
		Buffer::draw_text_right(
			cx,
			surface,
			&text,
			(commerce_box[2] + 0x3c) as u32,
			(commerce_box[1] + dy) as u32,
			text.len() as i32,
		);
	}
	// Their icons, from the right of their boxes, and each row's sign past
	// it.
	{
		let w = sprite_size(cx, icon_of(cx, CityManagementWindow::COMMERCE_ICON)).0;
		let form_data = form(cx, id);
		let rows = [
			(
				form_data.tax_box,
				TradeBenefit::Tax,
				CityManagementWindow::TAX_ICON,
			),
			(
				form_data.science_box,
				TradeBenefit::Science,
				CityManagementWindow::SCIENCE_ICON,
			),
			(
				form_data.luxury_box,
				TradeBenefit::Luxury,
				CityManagementWindow::LUXURY_ICON,
			),
		];
		for (b, kind, sign) in rows {
			let y = b[1];
			let mut x = b[2] - w;
			let n = commerce(cx, kind);
			let step = step_of(n, w, b[2] - b[0]);
			let mut k = 0;
			while k < commerce(cx, kind) {
				let icon = icon_of(cx, CityManagementWindow::COMMERCE_ICON);
				sprite(cx, icon, x, y);
				k += 1;
				x = (x as u32 - step as u32) as i32;
			}
			let icon = icon_of(cx, sign);
			sprite(cx, icon, b[2] + 0xf, b[1]);
		}
	}
	// The corruption's, from the left, as far apart as the commerce's.
	{
		let b = form(cx, id).corruption_box;
		let mut x = b[0];
		let y = b[1];
		let corruption = cx.gs.cities[city].yields[City::CORRUPTION as usize];
		let w = sprite_size(cx, icon_of(cx, CityManagementWindow::COMMERCE_ICON)).0;
		let step = step_of(corruption, w, b[2] - x);
		let mut k = 0;
		while k < cx.gs.cities[city].yields[City::CORRUPTION as usize] {
			let icon = icon_of(cx, CityManagementWindow::CORRUPTION_ICON);
			sprite(cx, icon, x, y);
			k += 1;
			x = (x as u32 + step as u32) as i32;
		}
	}
	CityManagementWindow::draw_luxuries(cx, id);

	// The strategic resources the city has, each with the count its owner
	// has to spare plus one; or, where there are more than 8, the button
	// that shows them.
	font_style(cx, 0xc);
	if let Some(text) = section_label(cx, id, CityManagementWindow::RESOURCES_LABEL) {
		draw_text(cx, &text, left + 0x11, top + 8);
	}
	font_style(cx, 0xa);
	let strategic = |cx: &mut UiCx<'_>, g: i32| {
		City::has_resource(cx.gs, city, g)
			&& civ3_game::state::scenario::record(cx.gs.scenario.resources.as_deref(), g)
				.is_strategic()
	};
	let good_count = cx.gs.scenario.resource_count;
	let mut held = 0;
	for g in (0..good_count).rev() {
		if strategic(cx, g) {
			held += 1;
		}
	}
	let more = held > 8;
	let more_button = form(cx, id).resources_button.id;
	if more {
		dispatch::show(cx, more_button, 0);
	} else {
		let mut x = left + 6;
		let icon = |cx: &UiCx<'_>, g: i32| {
			civ3_game::state::scenario::record(cx.gs.scenario.resources.as_deref(), g).icon
		};
		for g in (0..good_count).rev() {
			if !strategic(cx, g) {
				continue;
			}
			// A resource's icon past its pictures is none: nothing drawn,
			// and no height.
			let (ix, iy) = (x, top + 0x15);
			with_resource_sprite(cx, icon(cx, g), false, |cx, s| {
				cx.with_surface(surface, |calls, d| {
					s.draw(calls, Some(d), ix as u32, iy as u32, None)
				});
			});
			clear_temp(cx);
			// The owner's spare copies, an array of the heap by resource, which
			// its game's start makes.
			let spare = player(cx.gs, owner as u32)
				.spare_resources
				.as_deref()
				.and_then(|spare| spare.get(g as u32 as usize))
				.map_or(0, |&copies| i32::from(copies))
				+ 1;
			append_number(cx, spare);
			let h = good_icon(cx.gs, icon(cx, g), false).map_or(0, |s| s.height);
			let text = temp(cx);
			Buffer::draw_text_centered(
				cx,
				surface,
				&text,
				x as u32,
				(h + top + 0x15) as u32,
				0x31,
				text.len() as i32,
			);
			x += 0x24;
		}
		dispatch::hide(cx, more_button);
	}

	// The units in the city, with the scroll bar where they overflow.
	font_style(cx, 0xc);
	if let Some(text) = form(cx, id).garrison_texts[0].clone() {
		let x = form(cx, id).units_box[0] + 9;
		draw_text(cx, &text, x, top + 0x2cf);
	}
	{
		let mut first = 0;
		let mut rows = 0;
		// The units' box, 0x10 below its heading.
		let from = form(cx, id).units_box;
		units_box.left = from[0];
		units_box.top = from[1] + 0x10;
		units_box.right = from[2];
		units_box.bottom = from[3];
		let units = form(cx, id).units_scroll_bar.id;
		let skip = form(cx, id).first_unit_row;
		if city_draw_garrisoned_units(
			cx,
			city,
			Some(surface),
			&mut units_box,
			skip,
			Some(&mut first),
			0,
			&mut rows,
		) {
			ScrollBar::set_range(cx, units, 0, rows);
			form_mut(cx, id).units_rows = rows;
			let position = form(cx, id).first_unit_row;
			ScrollBar::set_position(cx, units, position);
			if Window::shown(cx, units) == 0 {
				dispatch::show(cx, units, 0);
			}
		} else {
			dispatch::hide(cx, units);
		}
	}

	// The pollution's icons.
	font_style(cx, 0xc);
	if let Some(text) = section_label(cx, id, CityManagementWindow::POLLUTION_LABEL) {
		draw_text(cx, &text, left + 0xa2, top + 0x2cf);
	}
	let pollution = City::total_pollution_probability(cx.gs, city);
	if pollution > 0 {
		let mut x = left + 0xa2;
		let icon = icon_of(cx, CityManagementWindow::POLLUTION_ICON);
		let pollution_box = form(cx, id).pollution_box;
		let y = pollution_box[1] + 0xc;
		let step = step_of(pollution, sprite_size(cx, icon).0, pollution_box[2] - x);
		let mut k = pollution;
		while k > 0 {
			sprite(cx, icon, x, y);
			k -= 1;
			x = (x as u32 + step as u32) as i32;
		}
	}
	// What is left in the text buffer, on the first button's surface.
	{
		let production_button = form(cx, id).production_button.id;
		let text = temp(cx);
		Buffer::draw_text(
			cx,
			SurfaceAt::Form(production_button),
			&text,
			left as u32,
			(top + 0x64) as u32,
			text.len() as i32,
		);
	}
	let form_data = form(cx, id);
	for b in [
		form_data.production_button.id,
		form_data.hurry_button.id,
		form_data.governor_button.id,
		form_data.draft_button.id,
	] {
		dispatch::redraw(cx, b);
	}
	if more {
		dispatch::redraw(cx, more_button);
	}

	// The production: its picture, its turns, the buttons and the lists, and
	// its stock of shields.
	let (r#type, order) = {
		let current_order = &cx.gs.cities[city].order;
		(current_order.r#type, current_order.id)
	};
	let production_button = form(cx, id).production_button.id;
	CityManagementWindow::draw_production_unit(cx, r#type, order, Some(production_button));
	CityManagementWindow::make_production_button_label(cx, id, &mut production);
	{
		let b = form(cx, id).shields_stock_box;
		let (y, x) = (b[1] - 9, b[0]);
		let w = b[2] - x;
		let f = font_get(cx, 0xa, 0);
		// The second of the two lines of CityManagementWindow::make_production_button_label.
		let line = production.turns.view().to_vec();
		Buffer::draw_text_centered_in(
			cx,
			surface,
			f,
			&line,
			x as u32,
			y as u32,
			w as u32,
			line.len() as i32,
		);
	}
	// Scenarios omit the City View button.
	let city_view = form(cx, id).city_view_button.id;
	if cx.gs.scenario.game_setup.is_scenario == 0 {
		dispatch::show(cx, city_view, 0);
		dispatch::redraw(cx, city_view);
	} else {
		dispatch::hide(cx, city_view);
	}
	let form_data = form(cx, id);
	for b in [
		form_data.close_button.id,
		form_data.next_button.id,
		form_data.previous_button.id,
	] {
		dispatch::redraw(cx, b);
	}
	// The production list and the queue, virtual bases.
	if form(cx, id).list_shown != 0 {
		let list = form(cx, id).production_list.id;
		dispatch::redraw(cx, list);
	}
	if form(cx, id).queue_shown != 0 {
		let queue = form(cx, id).queue_list.id;
		dispatch::redraw(cx, queue);
	}
	let mut cost = 0;
	if r#type == City::IMPROVEMENT {
		cost = Leader::improvement_cost(cx.gs, owner, order, false);
		if scenario::building(cx.gs, order).flags & 0x80000 != 0 {
			cost = 0;
		}
	} else if r#type == City::UNIT {
		cost = Leader::unit_cost(cx.gs, owner, order, false);
	}
	let shields = cx.gs.cities[city].shields_toward_order();
	// The screen has already accounted for mobilization, custom build costs,
	// and the scenario's own wording. Use the same figures in its phone view.
	if let Some(phone) = &mut cx.ui.phone {
		let food_capacity = (City::size_level(cx.gs, city) + 1) * 2 * cost_factor;
		phone.city.production = crate::labels::text(production.order.view());
		phone.city.turns = crate::labels::text(production.turns.view());
		phone.city.shields = cost;
		phone.city.food = food_capacity;
		phone.city.culture = next;
	}
	if cost_factor == 0 || (cost_factor == -1 && cost == i32::MIN) {
		divide_error("CityManagementWindow::on_redraw");
	}
	let b = rect(form(cx, id).shields_stock_box);
	CityManagementWindow::draw_box(
		cx,
		id,
		4,
		&b,
		cost / cost_factor,
		cost_factor,
		shields,
		cost,
	);
}

/// The four icon counts in an improvement row, in display order.
pub(crate) fn improvement_yields(gs: &GameState, city: CityRef, building: i32) -> [i32; 4] {
	let owner = i32::from(gs.cities[city].owner);
	[
		City::improvement_maintenance(gs, city, building),
		City::tourism_bonus(gs, city, building),
		Culture::adjusted_building_culture_value(gs, owner, building, city),
		improvement_happiness(gs, owner, building),
	]
}

fn improvement_happiness(gs: &GameState, owner: i32, building: i32) -> i32 {
	let improvement = scenario::building(gs, building);
	let (characteristics, required_government, obsolete_by, happy) = (
		improvement.characteristics,
		improvement.required_government,
		improvement.obsolete_by,
		improvement.happy,
	);
	if characteristics & 4 != 0 {
		if required_government != -1 && required_government != player(gs, owner as u32).government {
			return 0;
		}
		if obsolete_by != -1 && Leader::has_tech(gs, owner, obsolete_by) {
			return 0;
		}
	}
	let mut happy = happy;
	if Leader::has_wonder_doubling_happiness_of(gs, owner, building) {
		happy *= 2;
	}
	happy
}

/// The list box's row callback (0x00421240): an improvement's row of the
/// screen's list of them, where the screen is shown: its icon at (x, y),
/// then four groups of small icons, each a quarter of what the list's width
/// leaves beside the icon and squeezed to fit it: the gold it costs the
/// shown city a turn, its tourism [guess] (from where the first group
/// ended), the culture it earns its owner, and, for a building of
/// characteristic 4 that its owner's government allows and that is not
/// obsolete, its happy faces, doubled by a wonder.
pub fn city_management_draw_improvement_icons(
	cx: &mut UiCx<'_>,
	list: WindowId,
	building: i32,
	x: i32,
	y: i32,
) {
	let screen = cx.ui.city_management.id;
	CityManagementWindow::check_and_reload_icons(cx, screen);
	let icon = form(cx, screen)
		.improvement_icons_small
		.as_ref()
		.expect("the improvements' icons, which their load makes")[building as usize];
	if Window::shown(cx, screen) == 0 {
		return;
	}
	let surface = SurfaceAt::Form(list);
	let draw =
		|cx: &mut UiCx<'_>, s: SpriteRef, px: i32, py: i32| draw_sprite(cx, s, surface, px, py);
	draw(cx, icon, x, y);
	let (icon_width, icon_height) = sprite_size(cx, icon);
	let room = cx
		.ui
		.windows
		.part::<GraphicWindow>(list)
		.surface
		.pixel_width(cx.es) as i32;
	let quarter = (room - 10 - icon_width) / 4;
	let middle = icon_height / 2 + y;
	let city = shown_city(cx, screen);
	let [maintenance, tourism, culture, happy] = improvement_yields(cx.gs, city, building);
	// A group of n small icons from `at` to `end`, each its width apart or
	// squeezed together to fit (by its trimmed width, its origin above the
	// middle): the first two clamped by clamp_int, the rest at least 1 even
	// where the icon is narrower.
	let mut at = x + icon_width - 2;
	let mut end = at + quarter;
	let mut step = 0;
	let group = |cx: &mut UiCx<'_>,
	             step: &mut i32,
	             at: &mut i32,
	             end: i32,
	             sprite: SpriteRef,
	             n: i32,
	             from: i32,
	             clamp_call: bool,
	             mid: i32| {
		let (w, origin_y) = {
			let s = &cx.es.sprites[sprite];
			(s.trimmed_width, s.origin_y)
		};
		let room_left = end - from;
		*step = w;
		if n > 1 && (w as u32 * n as u32) as i32 > room_left {
			let v = (room_left - w) / (n - 1);
			*step = if clamp_call {
				clamp_int(v, 1, w)
			} else if w < 1 || v < 1 {
				1
			} else if v > w {
				w
			} else {
				v
			};
		}
		let mut k = n;
		while k > 0 {
			draw(cx, sprite, *at, mid - origin_y);
			k -= 1;
			*at += *step;
		}
	};
	let maintenance_icon = form(cx, screen).icons[1 + 16].0;
	let tourism_icon = form(cx, screen).icons[1 + 13].0;
	let culture_icon = form(cx, screen).icons[1 + 17].0;
	let happy_icon = form(cx, screen).icons[1 + 18].0;
	{
		let mid = middle;
		let n = maintenance;
		let from = at;
		group(
			cx,
			&mut step,
			&mut at,
			end,
			maintenance_icon,
			n,
			from,
			true,
			mid,
		);
	}
	// The second group goes on from the first's end, a step on, where it has
	// icons.
	{
		let from = end + 1;
		end = from + quarter;
		let mid = middle;
		let n = tourism;
		if n > 0 {
			at += step;
			group(
				cx,
				&mut step,
				&mut at,
				end,
				tourism_icon,
				n,
				from,
				true,
				mid,
			);
		}
	}
	{
		at = end + 1;
		end = at + quarter;
		let mid = middle;
		let n = culture;
		let from = at;
		group(
			cx,
			&mut step,
			&mut at,
			end,
			culture_icon,
			n,
			from,
			false,
			mid,
		);
	}
	at = end + 1;
	end = at + quarter;
	let mid = middle;
	let from = at;
	group(
		cx, &mut step, &mut at, end, happy_icon, happy, from, false, mid,
	);
}
