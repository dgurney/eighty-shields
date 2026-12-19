//! The spaceship screen (`crate::advisor_spaceship`).

use civ3_base::F32;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_core::timer;
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::map::regions::spot_check;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::net::message::{MessageHead, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, player, scenario};

use crate::advisor_spaceship::SpaceShipView;
use crate::advisors::advisor_base::{set_class, sound};
use crate::civilopedia::Civilopedia;
use crate::controls::button_input::draw_sprite;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::message_pump::{pump_keyboard, pump_mouse};
use crate::main::main_screen::{label_at, label_or_none};
use crate::main_screen::Console;
use crate::popup::BasePopup;
use crate::popup::Dialogs;
use crate::popup::popup::popup_form;
use crate::state::UiCx;
use civ3_base::literals::source::{STR_LINK_CLOSE, STR_LINK_EQUALS, STR_LINK_OPEN};

mod source_literals {
	pub const STR_GCON_SPACESHIP: &[u8] = b"GCON_Spaceship";
	pub const STR_SHIP_BACKGROUND: &[u8] = b"art\\Spaceship\\SHIPbackground.pcx";
	pub const STR_SHIP_BIG_BROTHER: &[u8] = b"art\\spaceship\\bigbrother.pcx";
	pub const STR_SHIP_LAUNCH_BUTTON: &[u8] = b"art\\Spaceship\\launchbutton.pcx";
	pub const STR_SHIP_PROGRESS_BAR: &[u8] = b"art\\Spaceship\\progressbar.pcx";
	pub const STR_SPACESHIP_CITY_TURNS: &[u8] = b"%s (%d(%d) %s)";
	pub const STR_SPACESHIP_NEEDS: &[u8] = b"%s $LINK<%s=%d>.";
	pub const STR_SPACESHIP_PARTS_HEAD: &[u8] = b"^%s -- %s(%s)/%s";
	pub const STR_SPACESHIP_PARTS_LINE: &[u8] = b"^%s -- %d(%d)/%d";
	pub const STR_SPACESHIP_PARTS_UNKNOWN: &[u8] = b"%s %s.";
	pub const STR_SPACESHIP_QUEUED: &[u8] = b"%s (%s %d)";
	pub const STR_SPACESHIP_TURNS: &[u8] = b"%s (%d %s)";
	pub const STR_SPACESHIP_UNBUILT: &[u8] = b">%s";
	pub const STR_SSVIEW_SWITCH_PROD: &[u8] = b"SSVIEW_SWITCH_PROD";
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_0 = b"art\\Spaceship\\fuelcells_bottom.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_1 = b"art\\Spaceship\\thrusters_bottom.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_2 = b"art\\Spaceship\\cap_bottom.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_3 = b"art\\Spaceship\\casing_back_bottom.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_4 = b"art\\Spaceship\\engine.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_5 = b"art\\Spaceship\\lifesupport.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_6 = b"art\\Spaceship\\stasis.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_7 = b"art\\Spaceship\\dockingbay.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_8 = b"art\\Spaceship\\storage.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_9 = b"art\\Spaceship\\partylounge.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_10 = b"art\\Spaceship\\cockpit.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_11 = b"art\\Spaceship\\casing_back_topA.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_12 = b"art\\Spaceship\\casing_back_topB.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_13 = b"art\\Spaceship\\casing_all.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_14 = b"art\\Spaceship\\fuelcells_top.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_15 = b"art\\Spaceship\\thruster_top.pcx");
	civ3_base::string!(pub STR_SPACESHIP_PART_FILES_16 = b"art\\Spaceship\\cap_top.pcx");
}
use source_literals::*;

/// The art's 17 parts' files (`image_strings::SPACESHIP_PART_FILES`,
/// 0x0072e640), a table no code writes.
const SPACESHIP_PART_FILES: [&civ3_base::literals::Text; 17] = [
	&STR_SPACESHIP_PART_FILES_0,
	&STR_SPACESHIP_PART_FILES_1,
	&STR_SPACESHIP_PART_FILES_2,
	&STR_SPACESHIP_PART_FILES_3,
	&STR_SPACESHIP_PART_FILES_4,
	&STR_SPACESHIP_PART_FILES_5,
	&STR_SPACESHIP_PART_FILES_6,
	&STR_SPACESHIP_PART_FILES_7,
	&STR_SPACESHIP_PART_FILES_8,
	&STR_SPACESHIP_PART_FILES_9,
	&STR_SPACESHIP_PART_FILES_10,
	&STR_SPACESHIP_PART_FILES_11,
	&STR_SPACESHIP_PART_FILES_12,
	&STR_SPACESHIP_PART_FILES_13,
	&STR_SPACESHIP_PART_FILES_14,
	&STR_SPACESHIP_PART_FILES_15,
	&STR_SPACESHIP_PART_FILES_16,
];

// What the hot spots hold besides a part's index.
pub(crate) const INFO_SPOT: i32 = 0xfc;
const CLOSE_SPOT: i32 = 0xfd;
pub(crate) const LAUNCH_SPOT: i32 = 0xfe;
const NO_SPOT: i32 = 0xff;
pub(crate) const ALL_PARTS: u32 = 0x3ff;
/// A text page of a spaceship's part's (kind 5), and a tech's (6).
const PART_PAGE: i32 = 5;
const TECH_PAGE: i32 = 6;
/// The game's rules allow a space race (Game::flags).
const ALLOWS_SPACE_RACE: u32 = 0x2;
/// The sound of the screen's opening and closing.
const DOOR_SOUND: u32 = 0x15;

/// The art's parts by which of the ten they show, or the last by all the
/// parts of its bits.
const PART_BITS: [u32; 17] = [
	16, 1, 16, 512, 2, 32, 64, 4, 128, 256, 8, 512, 512, 1006, 16, 1, 16,
];

/// A colour of the drawing's. Its colours are RGB555's: the originals ask
/// `JGLSys::screen_mask` (slot 0xb4) for each, which answers 0 (jgl's
/// BufferFormat).
fn pixel(r: u32, g: u32, b: u32) -> u32 {
	let (r, g, b) = (r & 0xff, g & 0xff, b & 0xff);
	0x80000000 | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3
}

fn ship<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a SpaceShipView {
	cx.ui.windows.part::<SpaceShipView>(id)
}

fn ship_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut SpaceShipView {
	cx.ui.windows.part_mut::<SpaceShipView>(id)
}

fn baseline(cx: &UiCx<'_>, font: Option<civ3_engine::drawing::FontRef>) -> i32 {
	font.map_or(0, |f| cx.es.fonts[f].baseline_height)
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player
}

/// The form's first text style a solid colour, its shadow none.
fn set_style(cx: &mut UiCx<'_>, id: WindowId, color: u32) {
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_text_color(color, !0u32, 2, 2);
}

/// One of the screen's own sprites drawn on its form at (x, y).
fn draw_own(
	cx: &mut UiCx<'_>,
	id: WindowId,
	which: impl Fn(&mut SpaceShipView) -> &mut Sprite,
	x: i32,
	y: i32,
) {
	cx.engine(|calls, ui| {
		let ship = ui.windows.part_mut::<SpaceShipView>(id);
		let mut sprite = std::mem::take(which(ship));
		sprite.draw(calls, Some(&ship.form.surface), x as u32, y as u32, None);
		*which(ship) = sprite;
	});
}

/// One of the screen's own sprites drawn keyed onto its hot spots with
/// `key`.
fn key_own(cx: &mut UiCx<'_>, id: WindowId, k: usize, x: u32, y: u32, key: u32) {
	cx.engine(|calls, ui| {
		let ship = ui.windows.part_mut::<SpaceShipView>(id);
		let mut sprite = std::mem::take(&mut ship.parts[k]);
		sprite.draw_mono(calls, Some(&ship.hot_spots), x, y, key, None);
		ship.parts[k] = sprite;
	});
}

/// The hot spots' fill of a rectangle with `value`.
fn fill_spots(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, w: u32, h: u32, value: u32) {
	let spots = &mut cx.ui.windows.part_mut::<SpaceShipView>(id).hot_spots;
	spots.fill(cx.es, x, y, w, h, value);
}

/// The hot spot at (x, y).
fn spot_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	let spots = &mut cx.ui.windows.part_mut::<SpaceShipView>(id).hot_spots;
	spots.get_pixel(cx.es, x as u32, y as u32) as i32
}

fn draw_centered(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], x: i32, y: i32) {
	let length = cstr::len(text) as i32;
	Buffer::draw_text_centered_at(cx, SurfaceAt::Form(id), text, x as u32, y as u32, length);
}

fn draw_left(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], x: i32, y: i32) {
	let length = cstr::len(text) as i32;
	Buffer::draw_text(cx, SurfaceAt::Form(id), text, x as u32, y as u32, length);
}

/// "$LINK<name" onto the game's temporary string, emptied first.
fn append_link(cx: &mut UiCx<'_>, name: &[u8]) {
	cx.es.temp_str[0] = 0;
	cx.es.temp_str.append(STR_LINK_OPEN);
	cx.es.temp_str.append(cstr::view(name));
}

/// "=entry>" after it.
fn append_link_end(cx: &mut UiCx<'_>, entry: i32) {
	cx.es.temp_str.append(STR_LINK_EQUALS);
	cx.es.temp_str.append(entry.to_string().as_bytes());
	cx.es.temp_str.append(STR_LINK_CLOSE);
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The game's temporary string made the formatted text.
fn format_temp(cx: &mut UiCx<'_>, format: &[u8], args: &[Arg<'_>]) {
	let text = sprintf(format, args);
	cx.es.temp_str.assign_truncated(&text);
}

/// The building that builds a part of the screen's, none where the scenario
/// has none of the index.
fn part_building(gs: &GameState, b: i32) -> Option<&civ3_game::biq::building::Building> {
	(0..gs.scenario.building_count)
		.contains(&b)
		.then(|| scenario::building(gs, b))
}

/// A building's spaceship part, -1 for none.
fn part_of(gs: &GameState, building: i32) -> i32 {
	scenario::building(gs, building).spaceship_part
}

/// The city of a list id, none where the game has ended it since the screen
/// kept it.
fn city_of(gs: &GameState, city_id: i32) -> Option<CityRef> {
	gs.city_list.object(city_id)
}

/// The part's city gives up the part, its order to the next of its queue
/// or else its AI's, or the queue's place it held.
fn take_from_city(cx: &mut UiCx<'_>, id: WindowId, part: i32) {
	let held = ship(cx, id).city[part as usize];
	if held == -1 {
		return;
	}
	let Some(city) = city_of(cx.gs, held) else {
		return;
	};
	let slot = ship(cx, id).slot[part as usize];
	if slot == 0 {
		if !City::next_in_queue(&mut cx.rules(), city) {
			City::ai_base_reset(&mut cx.rules(), city, false);
		}
	} else {
		let building = ship(cx, id).building[part as usize];
		cx.gs.cities[city].queue_set(1, building, slot - 1, 0);
	}
}

impl SpaceShipView {
	/// Its constructor: its form's and its members': its hot spots'
	/// surface, its background's, its 17 parts', its progress bar's, the
	/// launch button's six (three each of launch and launched, one array)
	/// and the info buttons' three sprites; then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(SPACE_SHIP_VIEW_VTABLE),
			civ3_base::vtable!(SPACE_SHIP_VIEW_PART_VTABLE),
		);
		let spots = Buffer::new(cx);
		let ship = ship_mut(cx, id);
		ship.hot_spots = spots;
		ship.background = Sprite::new();
		for part in &mut ship.parts {
			*part = Sprite::new();
		}
		ship.bar = Sprite::new();
		for sprite in ship
			.launch_sprites
			.iter_mut()
			.chain(ship.launched_sprites.iter_mut())
			.chain(ship.info_sprites.iter_mut())
		{
			*sprite = Sprite::new();
		}
	}

	/// Its destructor: its members', in the reverse of their construction,
	/// then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(SPACE_SHIP_VIEW_VTABLE),
			civ3_base::vtable!(SPACE_SHIP_VIEW_PART_VTABLE),
		);
		let release = |es: &mut EngineState, sprite: &mut Sprite| sprite.destruct(es);
		{
			let ship = cx.ui.windows.part_mut::<SpaceShipView>(id);
			for sprite in ship
				.info_sprites
				.iter_mut()
				.rev()
				.chain(ship.launched_sprites.iter_mut().rev())
				.chain(ship.launch_sprites.iter_mut().rev())
			{
				release(cx.es, sprite);
			}
			release(cx.es, &mut ship.bar);
			for part in ship.parts.iter_mut().rev() {
				release(cx.es, part);
			}
			release(cx.es, &mut ship.background);
		}
		let mut spots = std::mem::take(&mut ship_mut(cx, id).hot_spots);
		spots.destruct(cx);
		ship_mut(cx, id).hot_spots = spots;
		GraphicWindow::destruct(cx, id);
	}

	/// The parts' fades a step on: each part's colour (lit, brighter under
	/// the mouse, or between them as it fades in or out) and its glow.
	pub fn animate(cx: &mut UiCx<'_>, id: WindowId) {
		let colors = cx.ui.spaceship_colors;
		let ship = ship_mut(cx, id);
		let hover = ship.hover;
		for k in 0..10 {
			let ready = (ship.built >> k & 1) != 0 || ship.city[k] != -1;
			let set = usize::from(ready);
			let (r, g, b) = (colors[set][0], colors[set][1], colors[set][2]);
			let (lit_r, lit_g, lit_b): (u32, u32, u32) = if ready {
				(0xe8, 0x65, 0x22)
			} else {
				(0x44, 0x8c, 0xcb)
			};
			let progress = ship.progress[k].get();
			ship.alpha[k] = ship.progress[k];
			// The glow on top of it: to full under the mouse.
			let mut glow = if f64::from(progress) > 0.5 {
				1.0 - f64::from(progress)
			} else {
				0.5
			} as f32;
			let add_glow = |alpha: &mut F32, glow: f32| {
				*alpha = F32::new((f64::from(glow) + f64::from(alpha.get())) as f32);
			};
			let lit = || pixel(lit_r, lit_g, lit_b);
			let brightest = |alpha: &mut F32, glow: f32| {
				add_glow(alpha, glow);
				pixel(
					(r as u32).wrapping_add(lit_r),
					(g as u32).wrapping_add(lit_g),
					(b as u32).wrapping_add(lit_b),
				)
			};
			let blend = |alpha: &mut F32, glow: f32, share: f64| {
				let mix_b = lit_b.wrapping_add(ftol(f64::from(b) * share) as u32);
				let mix_g = lit_g.wrapping_add(ftol(f64::from(g) * share) as u32);
				let mix_r = lit_r.wrapping_add(ftol(f64::from(r) * share) as u32);
				let mixed = pixel(mix_r, mix_g, mix_b);
				add_glow(alpha, glow);
				mixed
			};
			let fading = ship.state[k];
			if fading == 0 {
				ship.color[k] = if hover == k as i32 {
					brightest(&mut ship.alpha[k], glow)
				} else {
					lit()
				};
				continue;
			}
			let ticks = ship.tick.wrapping_sub(ship.started[k]) as i32;
			ship.animating = 1;
			if fading == 1 {
				if ticks > 8 {
					ship.state[k] = 0;
					ship.color[k] = brightest(&mut ship.alpha[k], glow);
				} else {
					let share = f64::from(ticks) * 0.125;
					glow = (f64::from(glow) * share) as f32;
					ship.color[k] = blend(&mut ship.alpha[k], glow, share);
				}
			} else if ticks > 0x10 {
				ship.state[k] = 0;
				ship.color[k] = lit();
			} else {
				let share = f64::from(ticks) * 0.0625;
				glow = (f64::from(glow) - f64::from(glow) * share) as f32;
				ship.color[k] = blend(&mut ship.alpha[k], glow, 1.0 - share);
			}
		}
	}

	fn draw_controls(cx: &mut UiCx<'_>, id: WindowId, left: i32, top: i32) {
		let surface = SurfaceAt::Form(id);
		let built = |cx: &UiCx<'_>| ship(cx, id).built;
		let spot = |cx: &UiCx<'_>| ship(cx, id).hover;
		let launch_text = label_or_none(cx, 0x6ec);
		// The launch button, and its colour, with all parts built; else the
		// button's art with the close button's.
		let lit = |cx: &UiCx<'_>, which: i32| usize::from(spot(cx) == which);
		let k = lit(cx, LAUNCH_SPOT);
		if built(cx) & ALL_PARTS == ALL_PARTS {
			set_style(cx, id, 0x80007b81);
			draw_own(
				cx,
				id,
				|s| &mut s.launched_sprites[k],
				left + 0x30f,
				top + 0x1d5,
			);
		} else {
			set_style(cx, id, 0x80002239);
			let exit_box = cx.ui.exit_box_sprite;
			draw_sprite(cx, exit_box, surface, left + 0x3b8, top + 0x2ce);
			let close = cx.ui.close_button_sprites[lit(cx, CLOSE_SPOT)];
			draw_sprite(cx, close, surface, left + 0x3d5, top + 0x2dd);
			draw_own(
				cx,
				id,
				|s| &mut s.launch_sprites[k],
				left + 0x30f,
				top + 0x1d5,
			);
		}
		let font = ship(cx, id).font;
		if let Some(text) = launch_text {
			let half = baseline(cx, font) / 2;
			draw_centered(cx, id, &text, left + 0x35a, top + 0x1f6 - half);
		}
		let k = lit(cx, INFO_SPOT);
		draw_own(
			cx,
			id,
			|s| &mut s.info_sprites[k],
			left + 0x319,
			top + 0x171,
		);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(cx.es, font, None, None, None);
		set_style(cx, id, 0x80002239);
		let first_font = cx.ui.windows.part::<GraphicWindow>(id).surface.fonts[0];
		let line_height = baseline(cx, first_font);
		if let Some(info) = label_or_none(cx, 0x72c) {
			draw_left(
				cx,
				id,
				&info,
				left + 0x341,
				(0x20 - line_height) / 2 + top + 0x171,
			);
		}
	}

	/// `void on_redraw()`, slot 0x58: the background, the launch, close and
	/// info buttons, the parts built and those fading, the headings, and
	/// each part's row: the tech it needs, or its name, its bar and its
	/// city, with the row's hot spot.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		ship_mut(cx, id).animating = 0;
		let left = (cx.gs.scenario.screen_width - 0x400) / 2;
		let top = (cx.gs.scenario.screen_height - 0x300) / 2;
		let built = |cx: &UiCx<'_>| ship(cx, id).built;
		draw_own(cx, id, |s| &mut s.background, left, top);
		if cx.ui.phone.is_none() {
			Self::draw_controls(cx, id, left, top);
		}
		cx.with_surface(surface, |calls, s| s.clear_links(calls));
		SpaceShipView::animate(cx, id);
		// The parts built, whole, and those being built, by their fades. A
		// sprite of no single part reads the place before the first's alpha
		// (the last state), which the original compares as a float.
		for (j, &bits) in PART_BITS.iter().enumerate() {
			let mut index: i32 = -1;
			if bits != 0 && bits & (bits - 1) == 0 {
				let mut v = bits >> 1;
				while v != 0 {
					index += 1;
					v >>= 1;
				}
				index += 1;
			}
			if bits & built(cx) == bits {
				draw_own(cx, id, |s| &mut s.parts[j], left, top);
			} else {
				let alpha = if index < 0 {
					F32::from_stored(ship(cx, id).state[9] as u32)
				} else {
					ship(cx, id).alpha[index as usize]
				};
				if f64::from(alpha.get()) > 0.0 {
					cx.engine(|calls, ui| {
						let ship = ui.windows.part_mut::<SpaceShipView>(id);
						let mut part = std::mem::take(&mut ship.parts[j]);
						part.draw_translucent(
							calls.es(),
							Some(&ship.form.surface),
							left as u32,
							top as u32,
							alpha.stored(),
							None,
							0,
						);
						ship.parts[j] = part;
					});
				}
			}
		}
		if cx.ui.phone.is_some() {
			// Leave the blueprint free of text for the phone's separate
			// parts list. Turn counts belong to this redraw, since the
			// city's production query can update game state.
			let mut turns = [0; 10];
			for (k, n) in turns.iter_mut().enumerate() {
				let s = ship(cx, id);
				let part = s.building[k];
				if s.slot[k] == 0
					&& s.built >> k & 1 == 0
					&& let Some(city) = city_of(cx.gs, s.city[k])
					&& let Some(b) = part_building(cx.gs, part)
					&& (b.required_tech == -1
						|| Leader::has_tech(cx.gs, screen_player(cx), b.required_tech))
				{
					*n = City::turns_to_build(cx.gs, city, 1, part, true);
				}
			}
			cx.ui.phone.as_mut().unwrap().reports.turns = turns;
			dispatch::update(cx, id);
			return;
		}
		set_style(cx, id, 0x80002239);
		let (font, underlined) = (ship(cx, id).font, ship(cx, id).underlined_font);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(cx.es, font, font, font, underlined);
		if let Some(text) = label_or_none(cx, 0x6dc) {
			draw_centered(cx, id, &text, left + 0xf1, top + 0x1ff);
		}
		if let Some(text) = label_or_none(cx, 0x6e4) {
			draw_centered(cx, id, &text, left + 0x2e0, top + 0x4d);
		}
		if let Some(text) = label_or_none(cx, 0x6e0) {
			draw_centered(cx, id, &text, left + 0x2e0, top + 0xff);
		}
		for k in 0..10 {
			let row = top + 0xb4 + 0x19 * k as i32;
			let x = left + if k < 4 { 0xaa } else { 0x299 };
			let y = if k < 4 {
				row + 0x164
			} else if k >= 6 {
				row - 0xe4
			} else {
				row
			};
			let b = ship(cx, id).building[k];
			let row_color = ship(cx, id).color[k];
			let (tech, name) = match part_building(cx.gs, b) {
				Some(building) => (building.required_tech, building.name.view().to_vec()),
				None => (-1, Vec::new()),
			};
			let me = screen_player(cx);
			if tech != -1 && !Leader::has_tech(cx.gs, me, tech) {
				// The tech it needs, with a link to its page.
				let civilopedia = cx.ui.civilopedia.id;
				let entry = Civilopedia::entry_index(cx.ui, civilopedia, tech, TECH_PAGE);
				set_style(cx, id, row_color);
				cx.es.temp_str[0] = 0;
				let record_name =
					Civilopedia::entry_name(cx, civilopedia, entry).unwrap_or_default();
				let needs = label_or_none(cx, 0x6e8);
				format_temp(
					cx,
					STR_SPACESHIP_NEEDS,
					&[
						Arg::Text(needs.as_deref()),
						Arg::Text(Some(&record_name)),
						Arg::Int(entry as u32),
					],
				);
				let text = temp(cx);
				draw_centered(cx, id, &text, x + 0x47, y);
				continue;
			}
			set_style(cx, id, row_color);
			// "SS " before a part's name goes; where the labels have none for
			// it, which the original reads through, nothing goes.
			let mut name = name;
			if let Some(prefix) = label_or_none(cx, 0x710)
				&& strncmp_equal(&prefix, &name, cstr::len(&prefix))
			{
				name = name.get(3..).unwrap_or_default().to_vec();
			}
			let length = cstr::len(&name) as i32;
			Buffer::draw_text_right(cx, surface, &name, (x - 0xd) as u32, y as u32, length);
			let progress = ship(cx, id).progress[k];
			let fill =
				|cx: &mut UiCx<'_>, at_x: i32, at_y: i32, width: i32, height: i32, color: u32| {
					GraphicWindow::fill_rect(
						cx,
						id,
						at_x as u32,
						at_y as u32,
						width as u32,
						height as u32,
						color,
					);
				};
			let some = f64::from(progress.get()) > 0.0;
			fill(
				cx,
				x,
				y + 2,
				0x8e,
				8,
				if some { 0x80006566 } else { 0x80003190 },
			);
			cx.es.temp_str[0] = 0;
			if !some && ship(cx, id).city[k] == -1 {
				let unbuilt = label_or_none(cx, 0x6f8);
				format_temp(cx, STR_SPACESHIP_UNBUILT, &[Arg::Text(unbuilt.as_deref())]);
				let text = temp(cx);
				draw_left(cx, id, &text, x + 0x9b, y);
				fill(cx, x + 1, y + 3, 0x8c, 6, 0x800018c8);
			} else {
				draw_own(cx, id, |s| &mut s.bar, x + 1, y + 3);
				if built(cx) >> k & 1 != 0 {
					set_style(cx, id, 0x80000bc3);
					// "Built", empty where the labels have none.
					let done = label_at(cx, 0x6f4);
					cx.es.temp_str.append(cstr::view(&done));
					let text = temp(cx);
					draw_left(cx, id, &text, x + 0x9b, y);
				} else {
					let built_by = ship(cx, id).city[k];
					let slot = ship(cx, id).slot[k];
					if let Some(city) = city_of(cx.gs, built_by) {
						let city_name = cx.gs.cities[city].name.view().to_vec();
						if slot != 0 {
							let in_queue = label_or_none(cx, 0x70c);
							format_temp(
								cx,
								STR_SPACESHIP_QUEUED,
								&[
									Arg::Text(Some(&city_name)),
									Arg::Text(in_queue.as_deref()),
									Arg::Int((slot as u32).wrapping_add(1)),
								],
							);
						} else {
							let turns = label_or_none(cx, 0x370);
							let count = City::turns_to_build(cx.gs, city, 1, b, true) as u32;
							format_temp(
								cx,
								STR_SPACESHIP_TURNS,
								&[
									Arg::Text(Some(&city_name)),
									Arg::Int(count),
									Arg::Text(turns.as_deref()),
								],
							);
						}
					}
					// The bar from its right end, 140 wide when whole.
					let share = progress.get();
					let whole = if f64::from(share) < 1.0 {
						f64::from(share)
					} else {
						1.0
					};
					let start = x - ftol(whole * -140.0) + 1;
					fill(cx, start, y + 3, x - start + 0x8d, 6, 0x800018c8);
					let text = temp(cx);
					draw_left(cx, id, &text, x + 0x9b, y);
				}
			}
			// The row's hot spot: the name's, the bar's and the text's.
			let height = baseline(cx, ship(cx, id).font) + 4;
			let name_width = Buffer::text_width(cx, surface, Some(&name)) as i32;
			let text = temp(cx);
			let text_width = Buffer::text_width(cx, surface, Some(&text)) as i32;
			let width = name_width + text_width + 0xa8;
			let again = Buffer::text_width(cx, surface, Some(&name)) as i32;
			fill_spots(
				cx,
				id,
				(x - again - 0xd) as u32,
				y as u32,
				width as u32,
				height as u32,
				k as u32,
			);
		}
		dispatch::update(cx, id);
	}

	/// The mouse over the screen: the hot spot or the link under it kept,
	/// its cursor and sound, and a part's fade started in or out.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let old = ship(cx, id).hover;
		let mut now = spot_at(cx, id, x, y);
		if now == NO_SPOT {
			now = -1;
		}
		ship_mut(cx, id).hover = now;
		if now == -1 {
			let links = &cx.ui.windows.part::<GraphicWindow>(id).surface.link_spots;
			now = spot_check(links, x, y).map_or(-1, |hit| hit.index);
			ship_mut(cx, id).hover = now;
		}
		if now == INFO_SPOT {
			if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0 {
				const CITY_CURSOR_INDEX: usize = 13;
				let (sprite, hot_x, hot_y) = (
					cx.ui.cursor_sprites[CITY_CURSOR_INDEX],
					cx.ui.cursor_hot_x[CITY_CURSOR_INDEX],
					cx.ui.cursor_hot_y[CITY_CURSOR_INDEX],
				);
				Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
			}
			if now == old {
				return;
			}
		} else if now != -1 && now < INFO_SPOT {
			Window::set_cursor(cx, id, Window::HAND_CURSOR);
		} else {
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
		}
		if now == old {
			return;
		}
		let tick = ship(cx, id).tick;
		if (0..10).contains(&old) {
			sound(cx, 0x22);
			let ship = ship_mut(cx, id);
			ship.state[old as usize] = -1;
			ship.started[old as usize] = tick;
		}
		if (0..10).contains(&now) {
			sound(cx, 0x21);
			let ship = ship_mut(cx, id);
			ship.state[now as usize] = 1;
			ship.started[now as usize] = tick;
		}
		dispatch::redraw(cx, id);
	}

	/// A key: none while it is locked; Enter and Escape close it, as do F1
	/// to F9 and F11, which it keeps for the main screen. Whether it took
	/// the key.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> bool {
		let ship = ship_mut(cx, id);
		if ship.locked != 0 {
			return true;
		}
		if key == 0xd || key == 0x1b {
			ship.closing = 1;
			return true;
		}
		// F1 to F9 and F11.
		if (0x70..=0x78).contains(&key) || key == 0x7a {
			ship.kept_key = key as u32;
			ship.closing = 1;
			return true;
		}
		false
	}

	/// A link's page opened in the Civilopedia.
	pub fn open_page(cx: &mut UiCx<'_>, page: &[u8]) {
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::view_entry_by_key(cx, civilopedia, page, true);
	}

	/// A link's entry shown in the Civilopedia.
	pub fn show_entry(cx: &mut UiCx<'_>, entry: i32) {
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::view_entry(cx, civilopedia, entry, true);
	}

	/// A left press: a button's hot spot pressed, or an unbuilt part's: the
	/// cities that can build it to choose from (or its Civilopedia entry),
	/// then what the chosen city does with it.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let spot = spot_at(cx, id, x, y);
		Self::select(cx, id, spot);
	}

	pub(crate) fn select(cx: &mut UiCx<'_>, id: WindowId, spot: i32) {
		if spot == NO_SPOT {
			return;
		}
		if (INFO_SPOT..=LAUNCH_SPOT).contains(&spot) {
			dispatch::on_button_clicked(cx, id, spot);
			return;
		}
		if spot < 0 || spot >= cx.gs.scenario.rules.spaceship_part_count {
			return;
		}
		if ship(cx, id).built >> (spot & 31) & 1 != 0 {
			return;
		}
		let part = spot as usize;
		// A part of no building leaves the click nothing to offer.
		if part_building(cx.gs, ship(cx, id).building[part]).is_none() {
			return;
		}
		let building = |cx: &UiCx<'_>| ship(cx, id).building[part];
		let held_by = |cx: &UiCx<'_>| ship(cx, id).city[part];
		let popup = popup_form(cx);
		BasePopup::clear_choices(cx, popup, 0x42, 0);
		sound(cx, 0x24);
		// The cities of the player's that can build it, but the one that
		// does.
		let mut choices = 0;
		let mut city_id = 0;
		while city_id <= cx.gs.city_list.last {
			let at = cx.gs.city_list.object(city_id);
			let this_id = city_id;
			city_id += 1;
			let Some(at) = at else {
				continue;
			};
			if u32::from(cx.gs.cities[at].owner) != screen_player(cx) as u32 {
				continue;
			}
			let b = building(cx);
			if !City::can_build_improvement(cx.gs, at, b, false) {
				continue;
			}
			if this_id == held_by(cx) {
				continue;
			}
			choices += 1;
			cx.es.temp_str[0] = 0;
			let turns = label_or_none(cx, 0x370);
			let slow = City::turns_to_build(cx.gs, at, 1, b, false) as u32;
			let fast = City::turns_to_build(cx.gs, at, 1, b, true) as u32;
			let name = cx.gs.cities[at].name.view().to_vec();
			format_temp(
				cx,
				STR_SPACESHIP_CITY_TURNS,
				&[
					Arg::Text(Some(&name)),
					Arg::Int(fast),
					Arg::Int(slow),
					Arg::Text(turns.as_deref()),
				],
			);
			let text = if cx.ui.phone.is_some() {
				let mut label = name;
				let times = if fast == slow {
					crate::phone::turns(fast as i32)
				} else {
					format!(
						"{} now, {} from scratch",
						crate::phone::turns(fast as i32),
						crate::phone::turns(slow as i32)
					)
				};
				label.extend_from_slice(format!("  ({times})").as_bytes());
				label
			} else {
				temp(cx)
			};
			let list = BasePopup::choices(cx, popup);
			Dialogs::add_choice(cx, list, Some(&text), this_id);
		}
		let civilopedia = cx.ui.civilopedia.id;
		if choices == 0 {
			let b = building(cx);
			let entry = Civilopedia::entry_index(cx.ui, civilopedia, b, PART_PAGE) as u32;
			let text = label_or_none(cx, 0x6fc);
			let list = BasePopup::choices(cx, popup);
			Dialogs::add_choice(cx, list, text.as_deref(), entry as i32);
		}
		let title = label_or_none(cx, 0x700);
		BasePopup::set_title(cx, popup, title.as_deref());
		let chosen = BasePopup::exec(cx, popup, 0, None);
		if chosen == -1 {
			return;
		}
		if choices == 0 {
			Civilopedia::view_entry(cx, civilopedia, chosen, true);
			return;
		}
		let Some(at) = city_of(cx.gs, chosen) else {
			return;
		};
		let city_name = cx.gs.cities[at].name.view().to_vec();
		text_param_string(cx.es, 0, &city_name, -1, -1);
		// The parameters of its question: what it builds now, with its link
		// and its name, how many turns' worth its queue holds, and the
		// part's.
		let order = cx.gs.cities[at].order;
		let kind = if order.r#type == 1 {
			civilopedia_kind(cx.gs, order.id as u32) as i32
		} else {
			9
		};
		let entry = Civilopedia::entry_index(cx.ui, civilopedia, order.id, kind) as u32;
		let entry_name = |cx: &mut UiCx<'_>| {
			Civilopedia::entry_name(cx, civilopedia, entry as i32).unwrap_or_default()
		};
		let name = entry_name(cx);
		append_link(cx, &name);
		append_link_end(cx, entry as i32);
		let text = temp(cx);
		text_param_string(cx.es, 1, &text, -1, -1);
		let name = entry_name(cx);
		text_param_string(cx.es, 2, &name, -1, -1);
		let queue_count = cx.gs.cities[at].queue_count;
		text_param_int(cx.es, 0, queue_count);
		let b = building(cx);
		let part_name = part_building(cx.gs, b)
			.map(|building| building.name.view().to_vec())
			.unwrap_or_default();
		append_link(cx, &part_name);
		let link = Civilopedia::entry_index(cx.ui, civilopedia, b, PART_PAGE);
		append_link_end(cx, link);
		let text = temp(cx);
		text_param_string(cx.es, 5, &text, -1, -1);
		text_param_string(cx.es, 4, &part_name, -1, -1);
		// Empty where the labels have none, as "Built" is.
		let queue_text = label_at(cx, if queue_count == 1 { 0x708 } else { 0x704 });
		text_param_string(cx.es, 3, &queue_text, -1, -1);
		cx.with_surface(SurfaceAt::Form(popup), |calls, s| s.clear_links(calls));
		let script = cx.ui.script_path.view().to_vec();
		dispatch::start_popup(
			cx,
			popup,
			&script,
			STR_SSVIEW_SWITCH_PROD,
			-1,
			None,
			0x40,
			None,
		);
		let answer = BasePopup::exec(cx, popup, 0, None);
		if is_multiplayer(cx.gs) {
			let (city, from, slot) = (cx.gs.cities[at].id, held_by(cx), ship(cx, id).slot[part]);
			let b = building(cx);
			mp_send_spaceship_popup(cx, city, from, slot, b, answer);
			return;
		}
		match answer {
			-1 => return,
			0 => {
				SpaceShipView::close_screen(cx, id);
				let main = cx.ui.console.id;
				Window::set_default_focus(cx, main);
				City::zoom_to(&mut cx.rules(), at, 0);
				SpaceShipView::update(cx, id, 0);
				return;
			}
			1 => {
				take_from_city(cx, id, spot);
				let b = building(cx);
				City::set_production(&mut cx.rules(), at, 1, b, 1);
			}
			2 => {
				take_from_city(cx, id, spot);
				let b = building(cx);
				cx.gs.cities[at].queue_add(1, b, 0, true);
			}
			3 => {
				take_from_city(cx, id, spot);
				let b = building(cx);
				cx.gs.cities[at].queue_add(1, b, -1, true);
			}
			_ => {}
		}
		SpaceShipView::fill(cx, id);
		dispatch::redraw(cx, id);
	}

	/// The spaceship screen shown anew: where the rules allow a space race,
	/// its art loaded, its parts filled and its hot spots marked; shown
	/// where its art loaded (unless all its parts are built and it was not
	/// opened locked) and run in its own loop until a click or a key closes
	/// it, refreshed each 32 ms; then closed, and the key that closed it
	/// sent on to the main screen.
	pub fn update(cx: &mut UiCx<'_>, id: WindowId, locked: u8) {
		let menu = cx.ui.right_click_menu.id;
		if is_multiplayer(cx.gs) && Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		if cx.gs.game.flags & ALLOWS_SPACE_RACE == 0 {
			return;
		}
		ship_mut(cx, id).kept_key = 0;
		SpaceShipView::init(cx, id);
		ship_mut(cx, id).locked = locked;
		sound(cx, DOOR_SOUND);
		let ticks = || timer::milliseconds() >> 5;
		let s = ship_mut(cx, id);
		s.tick = ticks();
		s.started = [0; 10];
		s.state = [0; 10];
		s.alpha = [F32::new(0.0); 10];
		SpaceShipView::fill(cx, id);
		SpaceShipView::refresh_mouse_buffer(cx, id);
		// Shown where its art loaded, unless all its parts are built and it
		// was not opened locked.
		let (loaded, built) = (ship(cx, id).loaded, ship(cx, id).built);
		if loaded == 0 || (locked == 0 && built & ALL_PARTS == ALL_PARTS) {
			SpaceShipView::close_screen(cx, id);
			return;
		}
		window_show(cx, id, 0);
		Window::set_default_focus(cx, id);
		// Its own loop until a click or a key closes it, refreshed each 32
		// ms.
		ship_mut(cx, id).closing = 0;
		loop {
			if ticks() > ship(cx, id).tick {
				ship_mut(cx, id).tick = ticks();
				dispatch::redraw(cx, id);
			}
			crate::net::poll::poll(cx);
			pump_mouse(cx);
			pump_keyboard(cx);
			if ship(cx, id).closing != 0 {
				break;
			}
		}
		let main = cx.ui.console.id;
		Window::set_default_focus(cx, main);
		SpaceShipView::close_screen(cx, id);
		cx.ui.animator_mut().map_redraw = 1;
		// The key that closed it, for the main screen.
		let key = ship(cx, id).kept_key;
		if key != 0 {
			civ3_window::post_key_down(key);
			ship_mut(cx, id).kept_key = 0;
		}
	}

	/// Its art and hot spots let go, with the door's sound unless all its
	/// parts are built.
	pub fn close_screen(cx: &mut UiCx<'_>, id: WindowId) {
		if ship(cx, id).built & ALL_PARTS != ALL_PARTS {
			sound(cx, DOOR_SOUND);
		}
		let ship = cx.ui.windows.part_mut::<SpaceShipView>(id);
		ship.hot_spots.close(cx.es);
		ship.background.close(cx.es);
		for part in &mut ship.parts {
			part.close(cx.es);
		}
		ship.bar.close(cx.es);
		for k in 0..3 {
			ship.launch_sprites[k].close(cx.es);
			ship.launched_sprites[k].close(cx.es);
			ship.info_sprites[k].close(cx.es);
		}
		GraphicWindow::close(cx, id);
	}

	/// Its art loaded, where the scenario's space race is the game's (its
	/// ten parts, one of each; else not loaded) (0x005a3470): its window
	/// made the screen's size, its hot spots' surface (8 bits a pixel)
	/// cleared to none, its fonts (14 plain and underlined), its surface's
	/// text style, no part built or building (the city, slot and progress
	/// of each cleared), the part each building builds; then from
	/// art\Spaceship its background, its 17 parts' pictures, the progress
	/// bar, the launch button's six (three each of launch and launched) and
	/// the info buttons' three. Its loaded flag is set first and cleared
	/// where the race is not the game's. A picture's size is its jgl
	/// surface's (its height asked first), none without one.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		// The surface the pictures are read into, of the original's frame.
		let mut surface = Buffer::new(cx);
		SpaceShipView::load_into(cx, id, &mut surface);
		surface.destruct(cx);
	}

	fn load_into(cx: &mut UiCx<'_>, id: WindowId, surface: &mut Buffer) {
		let (sw, sh) = (
			cx.gs.scenario.screen_width as u32,
			cx.gs.scenario.screen_height as u32,
		);
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: sw as i32,
			bottom: sh as i32,
		};
		ship_mut(cx, id).loaded = 1;
		let race = |gs: &GameState| {
			if gs.scenario.rules.spaceship_part_count != 10 {
				return false;
			}
			let counts = gs
				.scenario
				.rules
				.spaceship_parts
				.as_deref()
				.unwrap_or_default();
			(0..10).all(|k| counts.get(k).copied() == Some(1))
		};
		if !race(cx.gs) {
			ship_mut(cx, id).loaded = 0;
			return;
		}
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		ship_mut(cx, id).hover = -1;
		cx.engine(|calls, ui| {
			let ship = ui.windows.part_mut::<SpaceShipView>(id);
			ship.hot_spots.init(calls, sw, sh, 8, 1, 0);
		});
		fill_spots(cx, id, 0, 0, sw, sh, NO_SPOT as u32);
		let font = font_get(cx, 0xe, 0);
		let underlined = font_get(cx, 0xe, 4);
		let ship = ship_mut(cx, id);
		ship.font = font;
		ship.underlined_font = underlined;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_text_color3(0x8000001f, 0xffffffff, 2, 2);
		let ship = ship_mut(cx, id);
		ship.built = 0;
		ship.progress = [F32::new(0.0); 10];
		ship.city = [-1; 10];
		ship.building = [-1; 10];
		for building_id in 0..cx.gs.scenario.building_count {
			// A part past the screen's ten is kept nowhere.
			let part = part_of(cx.gs, building_id);
			if (0..10).contains(&part) {
				ship_mut(cx, id).building[part as usize] = building_id;
			}
		}
		surface.init(cx, sw, sh, 0, 1, 0);
		let read = |cx: &mut UiCx<'_>, surface: &mut Buffer, path: &[u8]| {
			let file = Scenario::resolve(&mut cx.rules(), path, true).to_vec();
			surface.load_pcx(cx, &file, None, 0, 0x100, 1);
		};
		let cut = |cx: &mut UiCx<'_>,
		           surface: &mut Buffer,
		           which: &dyn Fn(&mut SpaceShipView) -> &mut Sprite,
		           x: i32,
		           y: i32,
		           w: i32,
		           h: i32| {
			let mut sprite = std::mem::take(which(ship_mut(cx, id)));
			sprite.extract_private_palette(cx.es, Some(surface), x, y, w, h, 1, 1);
			*which(ship_mut(cx, id)) = sprite;
		};
		// The whole picture into the sprite, of its jgl surface's size.
		let whole = |cx: &mut UiCx<'_>,
		             surface: &mut Buffer,
		             which: &dyn Fn(&mut SpaceShipView) -> &mut Sprite| {
			let (mut width, mut height) = (0, 0);
			if let Some(graphics) = surface.jgl_buffer {
				height = cx.es.jgl_state.surfaces[graphics].height();
				width = cx.es.jgl_state.surfaces[graphics].width();
			}
			cut(cx, surface, which, 0, 0, width as i32, height as i32);
		};
		read(cx, surface, STR_SHIP_BACKGROUND);
		whole(cx, surface, &|s| &mut s.background);
		for (k, file) in SPACESHIP_PART_FILES.iter().enumerate() {
			read(cx, surface, file.get());
			whole(cx, surface, &|s| &mut s.parts[k]);
		}
		read(cx, surface, STR_SHIP_PROGRESS_BAR);
		whole(cx, surface, &|s| &mut s.bar);
		read(cx, surface, STR_SHIP_LAUNCH_BUTTON);
		for k in 0..3 {
			cut(
				cx,
				surface,
				&|s| &mut s.launched_sprites[k],
				1,
				1 + 0x44 * k as i32,
				0x97,
				0x43,
			);
		}
		for k in 0..3 {
			cut(
				cx,
				surface,
				&|s| &mut s.launch_sprites[k],
				0x99,
				1 + 0x44 * k as i32,
				0x97,
				0x43,
			);
		}
		read(cx, surface, STR_SHIP_BIG_BROTHER);
		cut(cx, surface, &|s| &mut s.info_sprites[0], 1, 1, 0x20, 0x20);
		cut(
			cx,
			surface,
			&|s| &mut s.info_sprites[1],
			0x21,
			1,
			0x20,
			0x20,
		);
		cut(
			cx,
			surface,
			&|s| &mut s.info_sprites[2],
			0x40,
			1,
			0x20,
			0x20,
		);
		surface.close(cx.es);
	}

	/// The hot spots' map marked (0x005a3b20): the surface cleared to none,
	/// then each part's pixels (of the art's 17, but the 12th and 13th,
	/// whose bits are a part's one) keyed with the part's index where it is
	/// not built and its building needs no tech or one the screen's player
	/// has; then the launch button's area, the close box (where not all ten
	/// parts are built) and the info button's, at their places on the art,
	/// which is centred on the screen.
	pub fn refresh_mouse_buffer(cx: &mut UiCx<'_>, id: WindowId) {
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let (width, height) = {
			let background = &ship(cx, id).background;
			(background.width, background.height)
		};
		let x = sw / 2 - width / 2;
		let y = sh / 2 - height / 2;
		fill_spots(cx, id, 0, 0, sw as u32, sh as u32, NO_SPOT as u32);
		for (k, &bit) in PART_BITS.iter().enumerate() {
			if bit == 0 || bit & (bit - 1) != 0 || (1u32 << k) & 0x1cfff == 0 {
				continue;
			}
			let mut index: i32 = -1;
			let mut v = bit as i32;
			while v != 0 {
				index += 1;
				v >>= 1;
			}
			if ship(cx, id).built & bit != 0 {
				continue;
			}
			let building = ship(cx, id).building[index as usize];
			// A part of no building is no hot spot.
			let Some(record) = part_building(cx.gs, building) else {
				continue;
			};
			let tech = record.required_tech;
			if tech != -1 {
				let me = screen_player(cx);
				if !Leader::has_tech(cx.gs, me, tech) {
					continue;
				}
			}
			key_own(cx, id, k, x as u32, y as u32, index as u32);
		}
		fill_spots(
			cx,
			id,
			(x + 0x30f) as u32,
			(y + 0x1d5) as u32,
			0x97,
			0x43,
			LAUNCH_SPOT as u32,
		);
		if ship(cx, id).built & ALL_PARTS != ALL_PARTS {
			let exit_box = cx.ui.exit_box_sprite;
			cx.engine(|calls, ui| {
				let spots = &ui.windows.part::<SpaceShipView>(id).hot_spots;
				calls.with_sprite(exit_box, |calls, sprite| {
					sprite.draw_mono(
						calls,
						Some(spots),
						(x + 0x3b8) as u32,
						(y + 0x2ce) as u32,
						CLOSE_SPOT as u32,
						None,
					)
				});
			});
		}
		fill_spots(
			cx,
			id,
			(x + 0x319) as u32,
			(y + 0x171) as u32,
			0x97,
			0x34,
			INFO_SPOT as u32,
		);
	}

	/// The parts the screen's player has, and for the others the city of
	/// its that builds each: the one whose order it is, with its progress,
	/// else the last whose queue holds it, with its place there.
	pub fn fill(cx: &mut UiCx<'_>, id: WindowId) {
		let me = screen_player(cx) as u32;
		// The scenario may have fewer kinds of part than the screen's ten:
		// the original reads on past the player's array into the heap; treat
		// those as not built. With none the array is null, which both fault
		// on; this reads it as none.
		let kinds = cx.gs.scenario.rules.spaceship_part_count;
		let parts: Vec<i16> = player(cx.gs, me)
			.spaceship_parts
			.clone()
			.unwrap_or_default();
		let ship = ship_mut(cx, id);
		ship.built = 0;
		for k in 0..10 {
			let has = ((k as i32) < kinds || kinds == 0) && parts.get(k).is_some_and(|&n| n >= 1);
			if has {
				ship.built |= 1 << k;
			}
			ship.progress[k] = F32::new(if has { 1.0 } else { 0.0 });
			ship.city[k] = -1;
			ship.slot[k] = -1;
		}
		let mut city_id = 0;
		while city_id <= cx.gs.city_list.last {
			let at = cx.gs.city_list.object(city_id);
			let this_id = city_id;
			city_id += 1;
			let Some(city) = at else {
				continue;
			};
			if u32::from(cx.gs.cities[city].owner) != me {
				continue;
			}
			let order = cx.gs.cities[city].order;
			if order.r#type == City::IMPROVEMENT {
				let part = part_of(cx.gs, order.id);
				if part != -1 {
					let shields = cx.gs.cities[city].shields_toward_order() as f32;
					let cost = City::order_cost(cx.gs, city);
					// A part past the screen's ten is kept nowhere.
					if (0..10).contains(&part) {
						let ship = ship_mut(cx, id);
						ship.city[part as usize] = this_id;
						ship.slot[part as usize] = 0;
						ship.progress[part as usize] =
							F32::new((f64::from(shields) / f64::from(cost)) as f32);
					}
				}
			}
			let queue_count = cx.gs.cities[city].queue_count;
			for k in 0..queue_count {
				// An entry past the queue's nine is none.
				let Some(&queued) = cx.gs.cities[city].queue.get(k as usize) else {
					continue;
				};
				if queued.r#type != City::IMPROVEMENT {
					continue;
				}
				let part = part_of(cx.gs, queued.id);
				if (0..10).contains(&part) {
					let ship = ship_mut(cx, id);
					ship.city[part as usize] = this_id;
					ship.slot[part as usize] = k + 1;
				}
			}
		}
	}

	/// A right press: the spaceship's Civilopedia entry on the info button,
	/// a part's on its hot spot.
	pub fn right_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let spot = spot_at(cx, id, x, y);
		let civilopedia = cx.ui.civilopedia.id;
		if spot == INFO_SPOT {
			Civilopedia::view_entry_by_key(cx, civilopedia, STR_GCON_SPACESHIP, true);
			return;
		}
		if spot >= cx.gs.scenario.building_count {
			return;
		}
		// A spot past the ten parts (a button's, where the scenario has
		// that many buildings) reads past the parts' buildings in the
		// original: none here.
		let Some(&building) = ship(cx, id).building.get(spot as u32 as usize) else {
			return;
		};
		let entry = Civilopedia::entry_index(cx.ui, civilopedia, building, PART_PAGE);
		Civilopedia::view_entry(cx, civilopedia, entry, true);
	}

	/// A button pressed: the info button's parts popup, the close button,
	/// or the launch button (the launch where all the parts are built, else
	/// a buzz).
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		match button {
			INFO_SPOT => SpaceShipView::parts_popup(cx),
			CLOSE_SPOT => ship_mut(cx, id).closing = 1,
			LAUNCH_SPOT => {
				if ship(cx, id).built & ALL_PARTS == ALL_PARTS {
					sound(cx, 0x23);
					ship_mut(cx, id).closing = 1;
				} else {
					sound(cx, 0x25);
				}
			}
			_ => sound(cx, 0x24),
		}
	}

	/// The others' spaceships: for each other player in the game but the
	/// barbarians, what it has of the parts where the screen's player has a
	/// spy with it, else its name.
	pub fn parts_popup(cx: &mut UiCx<'_>) {
		let popup = popup_form(cx);
		BasePopup::clear_choices(cx, popup, 0, 0);
		let title = label_or_none(cx, 0x72c);
		BasePopup::set_title(cx, popup, title.as_deref());
		cx.es.temp_str[0] = 0;
		{
			let (d, e, g, h) = (
				label_or_none(cx, 0x718),
				label_or_none(cx, 0x728),
				label_or_none(cx, 0x724),
				label_or_none(cx, 0x71c),
			);
			format_temp(
				cx,
				STR_SPACESHIP_PARTS_HEAD,
				&[
					Arg::Text(h.as_deref()),
					Arg::Text(g.as_deref()),
					Arg::Text(e.as_deref()),
					Arg::Text(d.as_deref()),
				],
			);
		}
		let text = temp(cx);
		BasePopup::add_text(cx, popup, Some(&text), false);
		let part_count = |gs: &GameState| gs.scenario.rules.spaceship_part_count;
		let mut needed = 0u32;
		let needs = cx
			.gs
			.scenario
			.rules
			.spaceship_parts
			.clone()
			.unwrap_or_default();
		for k in 0..part_count(cx.gs) {
			let need = needs.get(k as usize).copied().unwrap_or(0);
			needed = needed.wrapping_add(need as u32);
		}
		// Every other player in the game but the first, the barbarians:
		// what it has of the parts where the screen's player has a spy with
		// it, else its name.
		for player_slot in 1..32 {
			let me = screen_player(cx);
			let who = player(cx.gs, player_slot as u32);
			if cx.gs.game.active_players & (1u32 << (who.id as u32 & 31)) == 0 || me == player_slot
			{
				continue;
			}
			if player(cx.gs, me as u32).spy[player_slot as usize] != 0 {
				let mut has = 0i32;
				let parts = who.spaceship_parts.clone().unwrap_or_default();
				for k in 0..part_count(cx.gs) {
					has += parts.get(k as usize).map_or(0, |&n| i32::from(n));
				}
				let mut building_parts = 0;
				let mut city_id = 0;
				while city_id <= cx.gs.city_list.last {
					let at = cx.gs.city_list.object(city_id);
					city_id += 1;
					let Some(city) = at else {
						continue;
					};
					let city_data = &cx.gs.cities[city];
					if u32::from(city_data.owner) != player_slot as u32
						|| city_data.order.r#type != 1
					{
						continue;
					}
					if part_of(cx.gs, city_data.order.id) != -1 {
						building_parts += 1;
					}
				}
				let name = Leader::civ_formal_name(&mut cx.rules(), player_slot);
				format_temp(
					cx,
					STR_SPACESHIP_PARTS_LINE,
					&[
						Arg::Text(Some(&name)),
						Arg::Int(has as u32),
						Arg::Int(building_parts as u32),
						Arg::Int(needed),
					],
				);
			} else {
				cx.es.temp_str[0] = 0;
				let noun = Leader::civ_noun(&mut cx.rules(), player_slot);
				let unknown = label_or_none(cx, 0x714);
				format_temp(
					cx,
					STR_SPACESHIP_PARTS_UNKNOWN,
					&[Arg::Text(unknown.as_deref()), Arg::Text(Some(&noun))],
				);
			}
			let text = temp(cx);
			BasePopup::add_text(cx, popup, Some(&text), false);
		}
		BasePopup::exec(cx, popup, 0, None);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		SpaceShipView::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		SpaceShipView::delete_instance(cx, id, free);
	}
}

/// Whether the first `n` bytes of `a` and `b` (each to its NUL) compare
/// equal, as strncmp's 0.
fn strncmp_equal(a: &[u8], b: &[u8], n: usize) -> bool {
	for k in 0..n {
		let (x, y) = (
			a.get(k).copied().unwrap_or(0),
			b.get(k).copied().unwrap_or(0),
		);
		if x != y {
			return false;
		}
		if x == 0 {
			return true;
		}
	}
	true
}

/// A spaceship part's choice sent to the others (mp_send_spaceship_popup,
/// 0x00475b30): the message's head, made for its kind and size, and its
/// fields: the city, the one that built the part before, its queue's
/// place, the part's building, the choice, and the screen's player. Its
/// kind is none of the few that go out in any state of the connection.
pub fn mp_send_spaceship_popup(
	cx: &mut UiCx<'_>,
	city: i32,
	from: i32,
	slot: i32,
	building: i32,
	choice: i32,
) {
	const DEPTH: u32 = 0x48;
	let mut head = MessageHead::default();
	crate::net::message::make(cx, &mut head, MessageKind::SpaceshipPopup, DEPTH, 0, TO_ALL);
	// The message's body past its head: the city (0x30), the other (0x34),
	// the entry (0x38), the part (0x3c), the choice (0x40) and the player
	// (0x44).
	let me = screen_player(cx);
	let mut body = Vec::with_capacity(0x18);
	for field in [city, from, slot, building, choice, me] {
		body.extend_from_slice(&field.to_le_bytes());
	}
	if cx.gs.mp_peer.started() {
		crate::net::layer_state::message_send(cx, 0, &mut head, &body, 8);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	/// The colours as the screen makes them: RGB555 with the solid bit,
	/// each channel cut to its byte first.
	#[test]
	fn pixel_is_rgb555() {
		assert_eq!(pixel(0, 0, 0), 0x8000_0000);
		assert_eq!(pixel(0xff, 0xff, 0xff), 0x8000_7fff);
		assert_eq!(pixel(0xe8, 0x65, 0x22), 0x8000_7584);
		assert_eq!(pixel(0x1e8, 0x165, 0x122), pixel(0xe8, 0x65, 0x22));
	}

	/// strncmp's 0: the first `n` bytes alike, or both ended before them.
	#[test]
	fn strncmp_equal_compares_to_the_nul() {
		assert!(strncmp_equal(b"SS ", b"SS Engine", 3));
		assert!(!strncmp_equal(b"SS ", b"Space", 3));
		assert!(strncmp_equal(b"", b"anything", 0));
		assert!(strncmp_equal(b"ab\0x", b"ab\0y", 4));
		assert!(!strncmp_equal(b"ab", b"abc", 3));
	}
}
