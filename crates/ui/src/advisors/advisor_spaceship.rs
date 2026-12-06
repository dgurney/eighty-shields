//! The spaceship screen (`crate::advisor_spaceship`).

use civ3_base::F32;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_core::timer;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::map::regions::region_map_at;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::city::{City, CityRef};
use civ3_game::net::message::{MessageHead, MessageKind, to_all};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, player, scenario};

use crate::advisor_spaceship::Spaceship;
use crate::advisors::advisor_base::{set_class, sound};
use crate::civilopedia::Civilopedia;
use crate::controls::button_input::draw_sprite;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::message_pump::{pump_keyboard, pump_mouse};
use crate::main::main_screen::{label_at, label_or_none};
use crate::main_screen::MainScreen;
use crate::popup::Popup;
use crate::popup::PopupChoices;
use crate::popup::popup::get_popup_form;
use crate::source_literals::str_mouseoverleftright;
use crate::state::UiCx;
use civ3_base::literals::source::{
	str_link_close, str_link_equals, str_link_open, str_mouseoverleft,
};

mod source_literals {
	civ3_base::string!(pub str_gcon_spaceship = b"GCON_Spaceship");
	civ3_base::string!(pub str_ship_background = b"art\\Spaceship\\SHIPbackground.pcx");
	civ3_base::string!(pub str_ship_big_brother = b"art\\spaceship\\bigbrother.pcx");
	civ3_base::string!(pub str_ship_launch_button = b"art\\Spaceship\\launchbutton.pcx");
	civ3_base::string!(pub str_ship_progress_bar = b"art\\Spaceship\\progressbar.pcx");
	civ3_base::string!(pub str_spacebuzzer = b"spacebuzzer");
	civ3_base::string!(pub str_spacelaunch = b"spacelaunch");
	civ3_base::string!(pub str_spaceship_city_turns = b"%s (%d(%d) %s)");
	civ3_base::string!(pub str_spaceship_needs = b"%s $LINK<%s=%d>.");
	civ3_base::string!(pub str_spaceship_parts_head = b"^%s -- %s(%s)/%s");
	civ3_base::string!(pub str_spaceship_parts_line = b"^%s -- %d(%d)/%d");
	civ3_base::string!(pub str_spaceship_parts_unknown = b"%s %s.");
	civ3_base::string!(pub str_spaceship_queued = b"%s (%s %d)");
	civ3_base::string!(pub str_spaceship_turns = b"%s (%d %s)");
	civ3_base::string!(pub str_spaceship_unbuilt = b">%s");
	civ3_base::string!(pub str_ssview_switch_prod = b"SSVIEW_SWITCH_PROD");
	civ3_base::string!(pub str_spaceship_part_files_0 = b"art\\Spaceship\\fuelcells_bottom.pcx");
	civ3_base::string!(pub str_spaceship_part_files_1 = b"art\\Spaceship\\thrusters_bottom.pcx");
	civ3_base::string!(pub str_spaceship_part_files_2 = b"art\\Spaceship\\cap_bottom.pcx");
	civ3_base::string!(pub str_spaceship_part_files_3 = b"art\\Spaceship\\casing_back_bottom.pcx");
	civ3_base::string!(pub str_spaceship_part_files_4 = b"art\\Spaceship\\engine.pcx");
	civ3_base::string!(pub str_spaceship_part_files_5 = b"art\\Spaceship\\lifesupport.pcx");
	civ3_base::string!(pub str_spaceship_part_files_6 = b"art\\Spaceship\\stasis.pcx");
	civ3_base::string!(pub str_spaceship_part_files_7 = b"art\\Spaceship\\dockingbay.pcx");
	civ3_base::string!(pub str_spaceship_part_files_8 = b"art\\Spaceship\\storage.pcx");
	civ3_base::string!(pub str_spaceship_part_files_9 = b"art\\Spaceship\\partylounge.pcx");
	civ3_base::string!(pub str_spaceship_part_files_10 = b"art\\Spaceship\\cockpit.pcx");
	civ3_base::string!(pub str_spaceship_part_files_11 = b"art\\Spaceship\\casing_back_topA.pcx");
	civ3_base::string!(pub str_spaceship_part_files_12 = b"art\\Spaceship\\casing_back_topB.pcx");
	civ3_base::string!(pub str_spaceship_part_files_13 = b"art\\Spaceship\\casing_all.pcx");
	civ3_base::string!(pub str_spaceship_part_files_14 = b"art\\Spaceship\\fuelcells_top.pcx");
	civ3_base::string!(pub str_spaceship_part_files_15 = b"art\\Spaceship\\thruster_top.pcx");
	civ3_base::string!(pub str_spaceship_part_files_16 = b"art\\Spaceship\\cap_top.pcx");
}
use source_literals::*;

/// The art's 17 parts' files (`image_strings::spaceship_part_files`,
/// 0x0072e640), a table no code writes.
const spaceship_part_files: [&civ3_base::literals::Text; 17] = [
	&str_spaceship_part_files_0,
	&str_spaceship_part_files_1,
	&str_spaceship_part_files_2,
	&str_spaceship_part_files_3,
	&str_spaceship_part_files_4,
	&str_spaceship_part_files_5,
	&str_spaceship_part_files_6,
	&str_spaceship_part_files_7,
	&str_spaceship_part_files_8,
	&str_spaceship_part_files_9,
	&str_spaceship_part_files_10,
	&str_spaceship_part_files_11,
	&str_spaceship_part_files_12,
	&str_spaceship_part_files_13,
	&str_spaceship_part_files_14,
	&str_spaceship_part_files_15,
	&str_spaceship_part_files_16,
];

// What the hot spots hold besides a part's index.
const info_spot: i32 = 0xfc;
const close_spot: i32 = 0xfd;
const launch_spot: i32 = 0xfe;
const no_spot: i32 = 0xff;
const all_parts: u32 = 0x3ff;
const arrow_cursor: i32 = 0x7f00;
const link_cursor: i32 = 0x7f89;
const hand_preference: u32 = 0x80000;
/// A text page of a spaceship's part's (kind 5), and a tech's (6).
const part_page: i32 = 5;
const tech_page: i32 = 6;
/// The game's rules allow a space race (Game::flags).
const allows_space_race: u32 = 0x2;
/// The sound of the screen's opening and closing.
const door_sound: u32 = 0x15;

/// The art's parts by which of the ten they show, or the last by all the
/// parts of its bits.
const part_bits: [u32; 17] = [
	16, 1, 16, 512, 2, 32, 64, 4, 128, 256, 8, 512, 512, 1006, 16, 1, 16,
];

/// A colour of the drawing's. Its colours are RGB555's: the originals ask
/// jgl's IsRGB565 (slot 0xb4) for each, which answers 0 (jgl's
/// SurfaceFormat).
fn pixel(r: u32, g: u32, b: u32) -> u32 {
	let (r, g, b) = (r & 0xff, g & 0xff, b & 0xff);
	0x80000000 | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3
}

fn ship<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Spaceship {
	cx.ui.windows.part::<Spaceship>(id)
}

fn ship_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Spaceship {
	cx.ui.windows.part_mut::<Spaceship>(id)
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui
		.windows
		.part::<MainScreen>(cx.ui.main_screen.id)
		.screen_player
}

/// The form's first text style a solid colour, its shadow none.
fn set_style(cx: &mut UiCx<'_>, id: WindowId, color: u32) {
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_style0(color, !0u32, 2, 2);
}

/// One of the screen's own sprites drawn on its form at (x, y).
fn draw_own(
	cx: &mut UiCx<'_>,
	id: WindowId,
	which: impl Fn(&mut Spaceship) -> &mut Sprite,
	x: i32,
	y: i32,
) {
	cx.engine(|calls, ui| {
		let ship = ui.windows.part_mut::<Spaceship>(id);
		let mut sprite = std::mem::take(which(ship));
		sprite.draw(calls, Some(&ship.form.surface), x as u32, y as u32, None);
		*which(ship) = sprite;
	});
}

/// One of the screen's own sprites drawn keyed onto its hot spots with
/// `key`.
fn key_own(cx: &mut UiCx<'_>, id: WindowId, k: usize, x: u32, y: u32, key: u32) {
	cx.engine(|calls, ui| {
		let ship = ui.windows.part_mut::<Spaceship>(id);
		let mut sprite = std::mem::take(&mut ship.parts[k]);
		sprite.draw_keyed(calls, Some(&ship.hot_spots), x, y, key, None);
		ship.parts[k] = sprite;
	});
}

/// The hot spots' fill of a rectangle with `value`.
fn fill_spots(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, w: u32, h: u32, value: u32) {
	let spots = &mut cx.ui.windows.part_mut::<Spaceship>(id).hot_spots;
	spots.fill(cx.es, x, y, w, h, value);
}

/// The hot spot at (x, y).
fn spot_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	let spots = &mut cx.ui.windows.part_mut::<Spaceship>(id).hot_spots;
	spots.get_pixel(cx.es, x as u32, y as u32) as i32
}

fn draw_centered(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], x: i32, y: i32) {
	let length = cstr::len(text) as i32;
	Surface::draw_text_centered_at(cx, SurfaceAt::Form(id), text, x as u32, y as u32, length);
}

fn draw_left(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], x: i32, y: i32) {
	let length = cstr::len(text) as i32;
	Surface::draw_text(cx, SurfaceAt::Form(id), text, x as u32, y as u32, length);
}

/// "$LINK<name" onto the game's temporary string, emptied first.
fn append_link(cx: &mut UiCx<'_>, name: &[u8]) {
	cx.es.temp_str[0] = 0;
	cx.es.temp_str.append(str_link_open.get());
	cx.es.temp_str.append(cstr::view(name));
}

/// "=entry>" after it.
fn append_link_end(cx: &mut UiCx<'_>, entry: i32) {
	cx.es.temp_str.append(str_link_equals.get());
	cx.es.temp_str.append(entry.to_string().as_bytes());
	cx.es.temp_str.append(str_link_close.get());
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The game's temporary string made the formatted text.
fn format_temp(cx: &mut UiCx<'_>, format: &[u8], args: &[Arg<'_>]) {
	let text = sprintf(format, args);
	cx.es.temp_str.assign_truncated(&text);
}

fn play_if_sounds(cx: &mut UiCx<'_>, name: &[u8]) {
	if feedback_on(cx.es) != 0 {
		feedback_play(name);
	}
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
			City::ai_set_production(&mut cx.rules(), city, 0);
		}
	} else {
		let building = ship(cx, id).building[part as usize];
		cx.gs.cities[city].queue_set(1, building, slot - 1, 0);
	}
}

impl Spaceship {
	/// Its constructor: its form's and its members': its hot spots'
	/// surface, its background's, its 17 parts', its progress bar's, the
	/// launch button's six (three each of launch and launched, one array)
	/// and the info buttons' three sprites; then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(spaceship_screen_vtable),
			civ3_base::vtable!(spaceship_screen_part_vtable),
		);
		let spots = Surface::new(cx);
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
			civ3_base::vtable!(spaceship_screen_vtable),
			civ3_base::vtable!(spaceship_screen_part_vtable),
		);
		let release = |es: &mut EngineState, sprite: &mut Sprite| sprite.destruct(es);
		{
			let ship = cx.ui.windows.part_mut::<Spaceship>(id);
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
		Form::destruct(cx, id);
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

	/// `void paint()`, slot 0x58: the background, the launch, close and
	/// info buttons, the parts built and those fading, the headings, and
	/// each part's row: the tech it needs, or its name, its bar and its
	/// city, with the row's hot spot.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		ship_mut(cx, id).animating = 0;
		let left = (cx.gs.scenario.screen_width - 0x400) / 2;
		let top = (cx.gs.scenario.screen_height - 0x300) / 2;
		let built = |cx: &UiCx<'_>| ship(cx, id).built;
		let spot = |cx: &UiCx<'_>| ship(cx, id).hover;
		draw_own(cx, id, |s| &mut s.background, left, top);
		let launch_text = label_or_none(cx, 0x6ec);
		// The launch button, and its colour, with all parts built; else the
		// button's art with the close button's.
		let lit = |cx: &UiCx<'_>, which: i32| usize::from(spot(cx) == which);
		let k = lit(cx, launch_spot);
		if built(cx) & all_parts == all_parts {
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
			let close = cx.ui.close_button_sprites[lit(cx, close_spot)];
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
		let baseline = |cx: &UiCx<'_>, font: Option<civ3_engine::drawing::DrawingFontRef>| {
			font.map_or(0, |f| cx.es.fonts[f].baseline_height)
		};
		if let Some(text) = launch_text {
			let half = baseline(cx, font) / 2;
			draw_centered(cx, id, &text, left + 0x35a, top + 0x1f6 - half);
		}
		let k = lit(cx, info_spot);
		draw_own(
			cx,
			id,
			|s| &mut s.info_sprites[k],
			left + 0x319,
			top + 0x171,
		);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_font(cx.es, font, None, None, None);
		set_style(cx, id, 0x80002239);
		let first_font = cx.ui.windows.part::<Form>(id).surface.fonts[0];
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
		cx.with_surface(surface, |calls, s| s.reset_links(calls));
		Spaceship::animate(cx, id);
		// The parts built, whole, and those being built, by their fades. A
		// sprite of no single part reads the place before the first's alpha
		// (the last state), which the original compares as a float.
		for (j, &bits) in part_bits.iter().enumerate() {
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
						let ship = ui.windows.part_mut::<Spaceship>(id);
						let mut part = std::mem::take(&mut ship.parts[j]);
						part.draw_tinted(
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
		set_style(cx, id, 0x80002239);
		let (font, underlined) = (ship(cx, id).font, ship(cx, id).underlined_font);
		cx.ui
			.windows
			.part_mut::<Form>(id)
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
			if tech != -1 && !Player::has_tech(cx.gs, me, tech) {
				// The tech it needs, with a link to its page.
				let civilopedia = cx.ui.civilopedia.id;
				let entry = Civilopedia::linked_entry(cx.ui, civilopedia, tech, tech_page);
				set_style(cx, id, row_color);
				cx.es.temp_str[0] = 0;
				let record_name = Civilopedia::entry_name(cx, civilopedia, entry);
				let needs = label_or_none(cx, 0x6e8);
				format_temp(
					cx,
					str_spaceship_needs.get(),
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
			Surface::draw_text_right(cx, surface, &name, (x - 0xd) as u32, y as u32, length);
			let progress = ship(cx, id).progress[k];
			let fill =
				|cx: &mut UiCx<'_>, at_x: i32, at_y: i32, width: i32, height: i32, color: u32| {
					Form::fill_rect(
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
				format_temp(
					cx,
					str_spaceship_unbuilt.get(),
					&[Arg::Text(unbuilt.as_deref())],
				);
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
								str_spaceship_queued.get(),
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
								str_spaceship_turns.get(),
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
			let name_width = Surface::text_width(cx, surface, Some(&name)) as i32;
			let text = temp(cx);
			let text_width = Surface::text_width(cx, surface, Some(&text)) as i32;
			let width = name_width + text_width + 0xa8;
			let again = Surface::text_width(cx, surface, Some(&name)) as i32;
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
		dispatch::present(cx, id);
	}

	/// The mouse over the screen: the hot spot or the link under it kept,
	/// its cursor and sound, and a part's fade started in or out.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let old = ship(cx, id).hover;
		let mut now = spot_at(cx, id, x, y);
		if now == no_spot {
			now = -1;
		}
		ship_mut(cx, id).hover = now;
		if now == -1 {
			let (mut unread_id, mut unread_detail) = (0, 0);
			let links = &cx.ui.windows.part::<Form>(id).surface.link_spots;
			now = region_map_at(links, x, y, &mut unread_id, &mut unread_detail);
			ship_mut(cx, id).hover = now;
		}
		if now == info_spot {
			if cx.gs.game.preferences & hand_preference != 0 {
				const city_cursor_index: usize = 13;
				let (sprite, hot_x, hot_y) = (
					cx.ui.cursor_sprites[city_cursor_index],
					cx.ui.cursor_hot_x[city_cursor_index],
					cx.ui.cursor_hot_y[city_cursor_index],
				);
				Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
			}
			if now == old {
				return;
			}
			play_if_sounds(cx, str_mouseoverleftright.get());
		} else if now != -1 && now < info_spot {
			if now != old {
				play_if_sounds(cx, str_mouseoverleftright.get());
			}
			Window::set_cursor(cx, id, link_cursor);
		} else {
			if now != -1 && now != old {
				play_if_sounds(cx, str_mouseoverleft.get());
			}
			Window::set_cursor(cx, id, arrow_cursor);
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
		dispatch::refresh(cx, id);
	}

	/// A key: none while it is locked; Enter and Escape close it, as do F1
	/// to F9 and F11, which it keeps for the main screen.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, modifiers: u32, key: i32) -> i32 {
		let ship = ship_mut(cx, id);
		if ship.locked != 0 {
			return 1;
		}
		if key == 0xd || key == 0x1b {
			ship.closing = 1;
			return 1;
		}
		// F1 to F9 and F11.
		if (0x70..=0x78).contains(&key) || key == 0x7a {
			ship.kept_key = key as u32;
			ship.closing = 1;
			return 1;
		}
		0
	}

	/// A link's page opened in the Civilopedia.
	pub fn open_page(cx: &mut UiCx<'_>, id: WindowId, modifiers: u32, page: &[u8]) -> i32 {
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::open_entry(cx, civilopedia, page, 1);
		0
	}

	/// A link's entry shown in the Civilopedia.
	pub fn show_entry(cx: &mut UiCx<'_>, id: WindowId, modifiers: u32, entry: u32) -> i32 {
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::show_entry(cx, civilopedia, entry as i32, 1);
		0
	}

	/// A left press: a button's hot spot pressed, or an unbuilt part's: the
	/// cities that can build it to choose from (or its Civilopedia entry),
	/// then what the chosen city does with it.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let spot = spot_at(cx, id, x, y);
		if spot == no_spot {
			return;
		}
		if (info_spot..=launch_spot).contains(&spot) {
			dispatch::invoke_button(cx, id, spot);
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
		let popup = get_popup_form(cx);
		Popup::clear_choices(cx, popup, 0x42, 0);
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
			if !City::can_build_improvement(cx.gs, at, b, 0) {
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
				str_spaceship_city_turns.get(),
				&[
					Arg::Text(Some(&name)),
					Arg::Int(fast),
					Arg::Int(slow),
					Arg::Text(turns.as_deref()),
				],
			);
			let text = temp(cx);
			let list = Popup::choices(cx, popup);
			PopupChoices::add_choice(cx, list, Some(&text), this_id);
		}
		let civilopedia = cx.ui.civilopedia.id;
		if choices == 0 {
			let b = building(cx);
			let entry = Civilopedia::linked_entry(cx.ui, civilopedia, b, part_page) as u32;
			let text = label_or_none(cx, 0x6fc);
			let list = Popup::choices(cx, popup);
			PopupChoices::add_choice(cx, list, text.as_deref(), entry as i32);
		}
		let title = label_or_none(cx, 0x700);
		Popup::set_title(cx, popup, title.as_deref());
		let chosen = Popup::show(cx, popup, 0, None);
		if chosen == -1 {
			return;
		}
		if choices == 0 {
			Civilopedia::show_entry(cx, civilopedia, chosen, 1);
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
		let entry = Civilopedia::linked_entry(cx.ui, civilopedia, order.id, kind) as u32;
		let entry_name = |cx: &mut UiCx<'_>| Civilopedia::entry_name(cx, civilopedia, entry as i32);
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
		let link = Civilopedia::linked_entry(cx.ui, civilopedia, b, part_page);
		append_link_end(cx, link);
		let text = temp(cx);
		text_param_string(cx.es, 5, &text, -1, -1);
		text_param_string(cx.es, 4, &part_name, -1, -1);
		// Empty where the labels have none, as "Built" is.
		let queue_text = label_at(cx, if queue_count == 1 { 0x708 } else { 0x704 });
		text_param_string(cx.es, 3, &queue_text, -1, -1);
		cx.with_surface(SurfaceAt::Form(popup), |calls, s| s.reset_links(calls));
		let script = cx.ui.script_path.view().to_vec();
		dispatch::set_script_text(
			cx,
			popup,
			&script,
			str_ssview_switch_prod.get(),
			-1,
			None,
			0x40,
			None,
		);
		let answer = Popup::show(cx, popup, 0, None);
		if is_multiplayer(cx.gs) {
			let (city, from, slot) = (cx.gs.cities[at].id, held_by(cx), ship(cx, id).slot[part]);
			let b = building(cx);
			mp_send_spaceship_choice(cx, city, from, slot, b, answer);
			return;
		}
		match answer {
			-1 => return,
			0 => {
				Spaceship::close_screen(cx, id);
				let main = cx.ui.main_screen.id;
				Window::show(cx, main);
				City::zoom_to(&mut cx.rules(), at, 0);
				Spaceship::update(cx, id, 0);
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
		Spaceship::fill(cx, id);
		dispatch::refresh(cx, id);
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
		if cx.gs.game.flags & allows_space_race == 0 {
			return;
		}
		ship_mut(cx, id).kept_key = 0;
		Spaceship::load(cx, id);
		ship_mut(cx, id).locked = locked;
		sound(cx, door_sound);
		let ticks = || timer::milliseconds() >> 5;
		let s = ship_mut(cx, id);
		s.tick = ticks();
		s.started = [0; 10];
		s.state = [0; 10];
		s.alpha = [F32::new(0.0); 10];
		Spaceship::fill(cx, id);
		Spaceship::mark_hot_spots(cx, id);
		// Shown where its art loaded, unless all its parts are built and it
		// was not opened locked.
		let (loaded, built) = (ship(cx, id).loaded, ship(cx, id).built);
		if loaded == 0 || (locked == 0 && built & all_parts == all_parts) {
			Spaceship::close_screen(cx, id);
			return;
		}
		window_open(cx, id, 0);
		Window::show(cx, id);
		// Its own loop until a click or a key closes it, refreshed each 32
		// ms.
		ship_mut(cx, id).closing = 0;
		loop {
			if ticks() > ship(cx, id).tick {
				ship_mut(cx, id).tick = ticks();
				dispatch::refresh(cx, id);
			}
			crate::net::poll::poll(cx);
			pump_mouse(cx);
			pump_keyboard(cx);
			if ship(cx, id).closing != 0 {
				break;
			}
		}
		let main = cx.ui.main_screen.id;
		Window::show(cx, main);
		Spaceship::close_screen(cx, id);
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
		if ship(cx, id).built & all_parts != all_parts {
			sound(cx, door_sound);
		}
		let ship = cx.ui.windows.part_mut::<Spaceship>(id);
		ship.hot_spots.release_surface(cx.es);
		ship.background.release(cx.es);
		for part in &mut ship.parts {
			part.release(cx.es);
		}
		ship.bar.release(cx.es);
		for k in 0..3 {
			ship.launch_sprites[k].release(cx.es);
			ship.launched_sprites[k].release(cx.es);
			ship.info_sprites[k].release(cx.es);
		}
		Form::reset_form(cx, id);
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
	pub fn load(cx: &mut UiCx<'_>, id: WindowId) {
		// The surface the pictures are read into, of the original's frame.
		let mut surface = Surface::new(cx);
		Spaceship::load_into(cx, id, &mut surface);
		surface.destruct(cx);
	}

	fn load_into(cx: &mut UiCx<'_>, id: WindowId, surface: &mut Surface) {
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
		if Form::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		ship_mut(cx, id).hover = -1;
		cx.engine(|calls, ui| {
			let ship = ui.windows.part_mut::<Spaceship>(id);
			ship.hot_spots.init(calls, sw, sh, 8, 1, 0, 0);
		});
		fill_spots(cx, id, 0, 0, sw, sh, no_spot as u32);
		let font = font_get(cx, 0xe, 0);
		let underlined = font_get(cx, 0xe, 4);
		let ship = ship_mut(cx, id);
		ship.font = font;
		ship.underlined_font = underlined;
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_style_brackets(0x8000001f, 0xffffffff, 2, 2);
		let ship = ship_mut(cx, id);
		ship.built = 0;
		ship.progress = [F32::new(0.0); 10];
		ship.city = [-1; 10];
		ship.building = [-1; 10];
		for b in 0..cx.gs.scenario.building_count {
			// A part past the screen's ten is kept nowhere.
			let part = part_of(cx.gs, b);
			if (0..10).contains(&part) {
				ship_mut(cx, id).building[part as usize] = b;
			}
		}
		surface.init(cx, sw, sh, 0, 1, 0, 0);
		let read = |cx: &mut UiCx<'_>, surface: &mut Surface, path: &[u8]| {
			let file = Scenario::resolve(&mut cx.rules(), path, true).to_vec();
			surface.read_pcx(cx, &file, None, 0, 0x100, 1);
		};
		let cut = |cx: &mut UiCx<'_>,
		           surface: &mut Surface,
		           which: &dyn Fn(&mut Spaceship) -> &mut Sprite,
		           x: i32,
		           y: i32,
		           w: i32,
		           h: i32| {
			let mut sprite = std::mem::take(which(ship_mut(cx, id)));
			sprite.copy_surface(cx.es, Some(surface), x, y, w, h, 1, 1);
			*which(ship_mut(cx, id)) = sprite;
		};
		// The whole picture into the sprite, of its jgl surface's size.
		let whole = |cx: &mut UiCx<'_>,
		             surface: &mut Surface,
		             which: &dyn Fn(&mut Spaceship) -> &mut Sprite| {
			let (mut width, mut height) = (0, 0);
			if let Some(graphics) = surface.jgl_surface {
				height = cx.es.jgl_state.surfaces[graphics].get_height();
				width = cx.es.jgl_state.surfaces[graphics].get_width();
			}
			cut(cx, surface, which, 0, 0, width as i32, height as i32);
		};
		read(cx, surface, str_ship_background.get());
		whole(cx, surface, &|s| &mut s.background);
		for (k, file) in spaceship_part_files.iter().enumerate() {
			read(cx, surface, file.get());
			whole(cx, surface, &|s| &mut s.parts[k]);
		}
		read(cx, surface, str_ship_progress_bar.get());
		whole(cx, surface, &|s| &mut s.bar);
		read(cx, surface, str_ship_launch_button.get());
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
		read(cx, surface, str_ship_big_brother.get());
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
		surface.release_surface(cx.es);
	}

	/// The hot spots' map marked (0x005a3b20): the surface cleared to none,
	/// then each part's pixels (of the art's 17, but the 12th and 13th,
	/// whose bits are a part's one) keyed with the part's index where it is
	/// not built and its building needs no tech or one the screen's player
	/// has; then the launch button's area, the close box (where not all ten
	/// parts are built) and the info button's, at their places on the art,
	/// which is centred on the screen.
	pub fn mark_hot_spots(cx: &mut UiCx<'_>, id: WindowId) {
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let (width, height) = {
			let background = &ship(cx, id).background;
			(background.width, background.height)
		};
		let x = sw / 2 - width / 2;
		let y = sh / 2 - height / 2;
		fill_spots(cx, id, 0, 0, sw as u32, sh as u32, no_spot as u32);
		for (k, &bit) in part_bits.iter().enumerate() {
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
				if !Player::has_tech(cx.gs, me, tech) {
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
			launch_spot as u32,
		);
		if ship(cx, id).built & all_parts != all_parts {
			let exit_box = cx.ui.exit_box_sprite;
			cx.engine(|calls, ui| {
				let spots = &ui.windows.part::<Spaceship>(id).hot_spots;
				calls.with_sprite(exit_box, |calls, sprite| {
					sprite.draw_keyed(
						calls,
						Some(spots),
						(x + 0x3b8) as u32,
						(y + 0x2ce) as u32,
						close_spot as u32,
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
			info_spot as u32,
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
			if order.r#type == City::improvement {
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
				if queued.r#type != City::improvement {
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
		if spot == info_spot {
			Civilopedia::open_entry(cx, civilopedia, str_gcon_spaceship.get(), 1);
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
		let entry = Civilopedia::linked_entry(cx.ui, civilopedia, building, part_page);
		Civilopedia::show_entry(cx, civilopedia, entry, 1);
	}

	/// A button pressed: the info button's parts popup, the close button,
	/// or the launch button (the launch where all the parts are built, else
	/// a buzz).
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		match button {
			info_spot => Spaceship::parts_popup(cx, id),
			close_spot => ship_mut(cx, id).closing = 1,
			launch_spot => {
				if ship(cx, id).built & all_parts == all_parts {
					play_if_sounds(cx, str_spacelaunch.get());
					sound(cx, 0x23);
					ship_mut(cx, id).closing = 1;
				} else {
					play_if_sounds(cx, str_spacebuzzer.get());
					sound(cx, 0x25);
				}
			}
			_ => sound(cx, 0x24),
		}
	}

	/// The others' spaceships: for each other player in the game but the
	/// barbarians, what it has of the parts where the screen's player has a
	/// spy with it, else its name.
	pub fn parts_popup(cx: &mut UiCx<'_>, id: WindowId) {
		let popup = get_popup_form(cx);
		Popup::clear_choices(cx, popup, 0, 0);
		let title = label_or_none(cx, 0x72c);
		Popup::set_title(cx, popup, title.as_deref());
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
				str_spaceship_parts_head.get(),
				&[
					Arg::Text(h.as_deref()),
					Arg::Text(g.as_deref()),
					Arg::Text(e.as_deref()),
					Arg::Text(d.as_deref()),
				],
			);
		}
		let text = temp(cx);
		Popup::add_text(cx, popup, Some(&text), false);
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
		for p in 1..32 {
			let me = screen_player(cx);
			let who = player(cx.gs, p as u32);
			if cx.gs.game.player_bits & (1u32 << (who.id as u32 & 31)) == 0 || me == p {
				continue;
			}
			if player(cx.gs, me as u32).spy[p as usize] != 0 {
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
					let c = &cx.gs.cities[city];
					if u32::from(c.owner) != p as u32 || c.order.r#type != 1 {
						continue;
					}
					if part_of(cx.gs, c.order.id) != -1 {
						building_parts += 1;
					}
				}
				let name = Player::civ_formal_name(&mut cx.rules(), p);
				format_temp(
					cx,
					str_spaceship_parts_line.get(),
					&[
						Arg::Text(Some(&name)),
						Arg::Int(has as u32),
						Arg::Int(building_parts as u32),
						Arg::Int(needed),
					],
				);
			} else {
				cx.es.temp_str[0] = 0;
				let noun = Player::civ_noun(&mut cx.rules(), p);
				let unknown = label_or_none(cx, 0x714);
				format_temp(
					cx,
					str_spaceship_parts_unknown.get(),
					&[Arg::Text(unknown.as_deref()), Arg::Text(Some(&noun))],
				);
			}
			let text = temp(cx);
			Popup::add_text(cx, popup, Some(&text), false);
		}
		Popup::show(cx, popup, 0, None);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Spaceship::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Spaceship::delete_instance(cx, id, flags);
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

/// A spaceship part's choice sent to the others (mp_send_spaceship_choice,
/// 0x00475b30): the message's head, made for its kind and size, and its
/// fields: the city, the one that built the part before, its queue's
/// place, the part's building, the choice, and the screen's player. Its
/// kind is none of the few that go out in any state of the connection.
pub fn mp_send_spaceship_choice(
	cx: &mut UiCx<'_>,
	city: i32,
	from: i32,
	slot: i32,
	building: i32,
	choice: i32,
) {
	const depth: u32 = 0x48;
	let mut head = MessageHead::default();
	crate::net::message::make(
		cx,
		&mut head,
		MessageKind::spaceship_choice,
		depth,
		0,
		to_all,
	);
	// The message's body past its head: the city (0x30), the other (0x34),
	// the entry (0x38), the part (0x3c), the choice (0x40) and the player
	// (0x44).
	let me = screen_player(cx);
	let mut body = Vec::with_capacity(0x18);
	for field in [city, from, slot, building, choice, me] {
		body.extend_from_slice(&field.to_le_bytes());
	}
	if cx.gs.mp_object.started() {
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
