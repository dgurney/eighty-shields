//! The Historical Ranking (`crate::end_screens::RankView`).
//!
//! The screen player's rank is its score's bulbs, floor(score * 0.004),
//! held to 13 (and in the result's phase to 0 and up): bulb n lights the
//! title labels::rank_titles + 4n ("the Worthless" up). The draws keep the
//! original's x87 sequence: floats multiplied as fild and fmul do, floor
//! (0x0064bf08) as the host's with the condition codes of its own compare
//! of the result with its argument, which its callers' later compares
//! overwrite or leave, and _ftol.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::Text;
use civ3_base::literals::source::{str_mouseoverleft, str_two_texts};
use civ3_base::x86::{divide_error, ftol};
use civ3_engine::audio::SoundProxy;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::{Flc, SpriteRef};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::labels;
use civ3_game::player::Player;
use civ3_game::scenario::Scenario;
use civ3_game::state::labels as label_table;

use crate::art_loader::{copy_from, draw_held, draw_sprite, release_sprite};
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::end_screens::RankView;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::message_pump::{pump_keyboard, pump_mouse};
use crate::image_strings::*;
use crate::state::UiCx;

/// rank_view_art (0x0066b6c4): the art's names, the background, the
/// banner, the 14 bulbs and the four FLCs.
const rank_view_art: [Text; 20] = [
	str_rank_view_art_0,
	str_rank_view_art_1,
	str_rank_view_art_2,
	str_rank_view_art_3,
	str_rank_view_art_4,
	str_rank_view_art_5,
	str_rank_view_art_6,
	str_rank_view_art_7,
	str_rank_view_art_8,
	str_rank_view_art_9,
	str_rank_view_art_10,
	str_rank_view_art_11,
	str_rank_view_art_12,
	str_rank_view_art_13,
	str_rank_view_art_14,
	str_rank_view_art_15,
	str_rank_view_art_16,
	str_rank_view_art_17,
	str_rank_view_art_18,
	str_rank_view_art_19,
];

// The art's names, in the order of their table (rank_view_art): the
// background, the banner, the 14 bulbs and the four FLCs.
const background_art: usize = 0;
const banner_art: usize = 1;
const bulb_art: usize = 2;
const flc_art: usize = 16;
// The banner's two pictures: 0x124 by 0x22, from (1, 1) and (1, 0x25) of
// its file.
const banner_width: i32 = 0x124;
const banner_height: i32 = 0x22;
const banner_step: i32 = 0x24;
// Where the bulbs, the banner's column, the warrior and the close box are
// on the screen, the label's line, and the column the leader's titles are
// centred in.
const bulbs_x: i32 = 0x64;
const column_x: i32 = 0x34;
const column_width: i32 = 0xfb;
const heading_y: i32 = 0x94;
const banner_floor: i32 = 0x295;
const warrior_x: i32 = 0x244;
const warrior_y: i32 = 0x1c7;
const close_x: i32 = 0x3b8;
const close_y: i32 = 0x2ce;
const title_x: i32 = 0x200;
const title_y: i32 = 0x24;
// The fonts: the title's, the heading's and the leader's titles'.
const title_font: i32 = 0x18;
const heading_font: i32 = 0x10;
const rank_font: i32 = 0xc;
// The interface's sound that each bulb plays, pitched by the bulb, and the
// strike's, the scratch's, the cheer's and the fall's.
const bulb_sound: u32 = 0x29;
const smash_sound: u32 = 0x2c;
const scratch_sound: u32 = 0x2b;
const victory_sound: u32 = 0x2d;
const death_sound: u32 = 0x2e;
// The phases' lengths in ms: the wait's cycle of the bulbs, its end; the
// strike's start and its length, over which its FLC plays; the result's
// blink.
const wait_cycle: i32 = 0x600;
const wait_end: i32 = 0xc00;
const smash_start: i32 = 200;
const smash_length: i32 = 0x4b0;
const blink_cycle: i32 = 0x400;
const blink_on: i32 = 0x200;
const blink_fade: i32 = 0x100;
// The bulbs a score lights at most, and those below which the warrior
// falls and below which it scratches its head.
const most_lit: f64 = 13.0;
const falls_below: i32 = 5;
const cheers_from: i32 = 9;

// The original's float constants: the bulbs a point of score is worth
// (0x1.0624dep-8f, 0.004), the wait's bulbs a ms (0x1.155556p-6f), the
// pitch's cents a bulb (1/13 and 1/14: 0x1.3b13b2p-4f, 0x1.24924ap-4f),
// the half tint, the result's fade a ms (1/256).
const bulbs_a_point: f32 = f32::from_bits(0x3b83_126f);
const wait_bulbs_a_ms: f32 = f32::from_bits(0x3c8a_aaab);
const thirteenth: f32 = f32::from_bits(0x3d9d_89d9);
const fourteenth: f32 = f32::from_bits(0x3d92_4925);
const half_tint: f32 = 0.5;
const fade_a_ms: f32 = 1.0 / 256.0;
/// 0x1.921fb54411744p+0, the original's quarter turn (a little below
/// pi / 2).
const quarter_turn: f64 = f64::from_bits(0x3ff9_21fb_5441_1744);
const half: f64 = 0.5;
const one: f64 = 1.0;

fn rank<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a RankView {
	cx.ui.windows.part::<RankView>(id)
}

fn rank_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut RankView {
	cx.ui.windows.part_mut::<RankView>(id)
}

/// A label's text by its offset in the labels' table, as the text buffer
/// checks it.
fn label_text(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	label_table::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// An FLC's frames of a direction, none without its data.
fn frames_of(cx: &UiCx<'_>, flc: civ3_engine::flc::FlcRef) -> u32 {
	if cx.es.flcs[flc].data.is_some() {
		u32::from(Flc::header_of(cx.es, flc).frames_per_direction)
	} else {
		0
	}
}

/// The screen player's score's bulbs, before floor.
fn score_bulbs(cx: &UiCx<'_>) -> f64 {
	let p = civ3_game::state::player(cx.gs, cx.ui.screen_player() as u32);
	f64::from(p.score.get()) * f64::from(bulbs_a_point)
}

fn bulbs_held(cx: &UiCx<'_>) -> f64 {
	let f = score_bulbs(cx).floor();
	if f < most_lit { f } else { most_lit }
}

/// An unsigned division that ends the game on a zero divisor, as the
/// original's div faults.
fn divide(a: u32, b: u32, function: &str) -> u32 {
	if b == 0 {
		divide_error(function);
	}
	a / b
}

/// A bulb's sound, pitched by its count of cents.
fn sound_bulb(cx: &mut UiCx<'_>, pitch_n: i32, per: f32) {
	let pitch = ftol(f64::from(pitch_n) * f64::from(per));
	let sound = cx.gs.interface_sounds[bulb_sound as usize];
	SoundProxy::set_pitch(cx.es, sound, pitch as u32);
	play_sound_effect(&mut cx.rules(), bulb_sound);
}

/// A bulb of the fourteen; none past them, which a score below none
/// would ask for, where the original reads past its bulbs.
fn bulb(cx: &UiCx<'_>, id: WindowId, k: i32) -> Option<SpriteRef> {
	let bulbs = &rank(cx, id).bulbs;
	usize::try_from(k)
		.ok()
		.and_then(|k| bulbs.get(k))
		.map(|b| b.0)
}

fn banner(cx: &UiCx<'_>, id: WindowId, k: usize) -> SpriteRef {
	rank(cx, id).banners[k].0
}

fn sprite_height(cx: &UiCx<'_>, sprite: SpriteRef) -> i32 {
	cx.es.sprites[sprite].height
}

fn draw_at(cx: &mut UiCx<'_>, sprite: Option<SpriteRef>, id: WindowId, x: i32, y: i32) {
	if let Some(sprite) = sprite {
		draw_sprite(cx, sprite, SurfaceAt::Form(id), x as u32, y as u32, None);
	}
}

fn draw_tinted(
	cx: &mut UiCx<'_>,
	sprite: Option<SpriteRef>,
	id: WindowId,
	x: i32,
	y: i32,
	tint: f32,
) {
	let Some(sprite) = sprite else {
		return;
	};
	cx.with_surface(SurfaceAt::Form(id), |calls, dest| {
		let es = civ3_engine::pcx::SurfaceOwner::es(calls);
		let mut lent = std::mem::take(&mut es.sprites[sprite]);
		lent.draw_tinted(es, Some(dest), x as u32, y as u32, tint.to_bits(), None, 0);
		es.sprites[sprite] = lent;
	});
}

/// The label beside bulb row `row`: "<the leader's name> <its title>",
/// centred in the column.
fn draw_title(cx: &mut UiCx<'_>, id: WindowId, title_at: u32, y: i32) {
	cx.es.temp_str.data_mut()[0] = 0;
	let title = label_text(cx, title_at);
	let screen = cx.ui.screen_player();
	let name = Player::leader_name(&mut cx.rules(), screen);
	let text = sprintf(
		str_two_texts.get(),
		&[Arg::Text(Some(&name)), Arg::Text(title.as_deref())],
	);
	cx.es.temp_str.assign(&text);
	let text = cx.es.temp_str.view().to_vec();
	let length = text.len() as i32;
	Surface::draw_text_centered(
		cx,
		SurfaceAt::Form(id),
		&text,
		column_x as u32,
		y as u32,
		column_width as u32,
		length,
	);
}

/// The warrior's frame of FLC player `k`, decoded and drawn; nothing where
/// the player has no FLC (its file missing), whose null sprite the original
/// draws.
fn draw_warrior(cx: &mut UiCx<'_>, id: WindowId, k: u32, frame: i32) {
	let mut player = std::mem::take(&mut rank_mut(cx, id).players[k as usize]);
	if player.decode(cx.es, 0, frame as u32, None) {
		draw_held(
			cx,
			&mut player.sprite,
			SurfaceAt::Form(id),
			warrior_x as u32,
			warrior_y as u32,
			None,
		);
	}
	rank_mut(cx, id).players[k as usize] = player;
}

/// What the three phases share: the heading's font and line, whose bottom
/// the bulbs' rows are counted from; the rows' font; the banner's column.
struct Rows {
	/// The heading's bottom, Surface::draw_text_fit's.
	top: i32,
	/// A row's: the banner's.
	height: i32,
	/// The title's line in its row.
	text_dy: i32,
}

fn lay_out(cx: &mut UiCx<'_>, id: WindowId) -> Rows {
	let heading = label_text(cx, labels::rank_view_heading);
	let top = Surface::draw_text_fit(
		cx,
		SurfaceAt::Form(id),
		heading.as_deref(),
		column_x,
		heading_y,
		column_width,
	) as i32;
	let height = sprite_height(cx, banner(cx, id, 0));
	let font = font_get(cx, rank_font, 0).expect("the interface's fonts are made");
	let text_dy = (height - cx.es.fonts[font].baseline_height) / 2;
	Rows {
		top,
		height,
		text_dy,
	}
}

fn banner_x(cx: &UiCx<'_>, id: WindowId) -> i32 {
	(column_width - cx.es.sprites[banner(cx, id, 0)].width) / 2 + column_x
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, size: i32) {
	let font: Option<DrawingFontRef> = font_get(cx, size, 0);
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_font(es, font, None, None, None);
}

/// The draw's still at the reading `reading` (the round's still), by the
/// ms since the phase began (RankView::paint, 0x005897d4): only in the
/// result's phase (0x005897d6), and there once the warrior's frames are
/// over (RankView::draw_result, 0x0058a552, signed), within the blink's
/// cycle (0x0058a35b) its steady parts: the bulb off from the end of its
/// fade (0x0058a450) until it lights (0x0058a386, whose bulb's sound plays
/// in the round that draws it), and on until the cycle's end. None in the
/// other phases, whose bulbs and strike change with the time, and in the
/// fade.
fn blink_still(phase: i32, phase_started: u32, reading: u32) -> Option<u32> {
	if phase != 2 {
		return None;
	}
	let elapsed = reading.wrapping_sub(phase_started) as i32;
	if elapsed < smash_length {
		return None;
	}
	let blink = elapsed % blink_cycle;
	if blink < blink_fade {
		return None;
	}
	let until = if blink <= blink_on {
		blink_on + 1
	} else {
		blink_cycle
	};
	Some(reading.wrapping_add((until - blink) as u32))
}

fn in_close_box(cx: &UiCx<'_>, x: i32, y: i32) -> bool {
	let b = &cx.es.sprites[cx.ui.exit_box_sprite];
	x >= close_x && x < b.width + close_x && y >= close_y && y < b.height + close_y
}

impl RankView {
	/// (0x00589370) Its pictures read (the background, by whose size the
	/// window is put in the middle of the screen, and nothing more where
	/// that fails; the banner's two, the bulbs) and its FLCs opened with
	/// their players. Its locals: the surface each picture is read into,
	/// and the window's rectangle.
	pub fn set_up(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Surface::new(cx);
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		surface.init(cx, sw as u32, sh as u32, 0, 1, 0, 0);
		let read = |cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8]| {
			let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
			surface.read_pcx(cx, &path, None, 0, 0x100, 1);
		};
		// The read picture's size, its height asked first.
		let size = |cx: &UiCx<'_>, surface: &Surface| -> (u32, u32) {
			let Some(jgl) = surface.jgl_surface else {
				return (0, 0);
			};
			let h = cx.es.jgl_state.surfaces[jgl].get_height();
			let w = match surface.jgl_surface {
				Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_width(),
				None => 0,
			};
			(w, h)
		};
		read(cx, &mut surface, rank_view_art[background_art].get());
		let (w, h) = size(cx, &surface);
		let background = rank(cx, id).background.0;
		copy_from(cx, background, &mut surface, 0, 0, w as i32, h as i32, 1, 1);
		let (bw, bh) = {
			let s = &cx.es.sprites[background];
			(s.width, s.height)
		};
		let (left, top) = ((sw - bw) / 2, (sh - bh) / 2);
		let (w, h) = size(cx, &surface);
		let mut rect = UiRect {
			left,
			top,
			right: left + w as i32,
			bottom: top + h as i32,
		};
		if Form::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) == 0 {
			read(cx, &mut surface, rank_view_art[banner_art].get());
			let mut k = 0;
			let mut y = 1;
			while y < 1 + 2 * banner_step {
				let sprite = banner(cx, id, k);
				copy_from(
					cx,
					sprite,
					&mut surface,
					1,
					y,
					banner_width,
					banner_height,
					1,
					1,
				);
				k += 1;
				y += banner_step;
			}
			for k in 0..RankView::bulb_count as usize {
				read(cx, &mut surface, rank_view_art[bulb_art + k].get());
				let (w, h) = size(cx, &surface);
				let sprite = rank(cx, id).bulbs[k].0;
				copy_from(cx, sprite, &mut surface, 0, 0, w as i32, h as i32, 1, 1);
			}
			surface.release_surface(cx.es);
			for k in 0..4 {
				let flc = rank(cx, id).flcs[k].0;
				let path =
					Scenario::resolve(&mut cx.rules(), rank_view_art[flc_art + k].get(), true)
						.to_vec();
				let flags = cx.es.flcs[flc].load_flags;
				Flc::open(cx.es, flc, &path, flags, None, 1);
				let mut player = std::mem::take(&mut rank_mut(cx, id).players[k]);
				player.attach(cx.es, Some(flc), 0);
				rank_mut(cx, id).players[k] = player;
			}
			let v = rank_mut(cx, id);
			v.closed = 0;
			v.phase_done = 0;
		}
		surface.destruct(cx);
	}

	/// The Historical Ranking shown and run: each phase until its draw or
	/// the input ends it, all until Escape does; then the main screen shown
	/// again and its art let go of.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		let invocation = civ3_window::begin_round_loop();
		RankView::set_up(cx, id);
		Window::show(cx, id);
		let v = rank_mut(cx, id);
		v.bulb_sounded = -1;
		v.phase = 0;
		v.phase_started = civ3_core::timer::milliseconds();
		v.victory_sounded = 0;
		v.smash_sounded = 0;
		v.result_sounded = 0;
		window_open(cx, id, 0);
		// Each phase until its draw or the input ends it, all until Escape
		// does.
		if rank(cx, id).closed == 0 {
			while rank(cx, id).phase < 3 {
				let v = rank_mut(cx, id);
				v.phase_done = 0;
				v.phase_started = civ3_core::timer::milliseconds();
				while rank(cx, id).phase_done == 0 && rank(cx, id).closed == 0 {
					dispatch::refresh(cx, id);
					dispatch::present(cx, id);
					pump_mouse(cx);
					pump_keyboard(cx);
					// The only change from the original, which goes round
					// again at once here (0x005896b1): the round waited out
					// where it repeats.
					let end = civ3_window::end_round(
						civ3_window::Round::proven_at(
							civ3_base::symbols::rounds::Proven::rank_view_show_round.address(),
						),
						invocation,
					);
					let still = end.first_reading().and_then(|t| {
						blink_still(rank(cx, id).phase, rank(cx, id).phase_started, t)
					});
					civ3_window::frame_wait(cx, end, still);
				}
				rank_mut(cx, id).phase += 1;
				if rank(cx, id).closed != 0 {
					break;
				}
			}
		}
		let main = cx.ui.main_screen.id;
		Window::show(cx, main);
		let (background, banners, bulbs, flcs) = {
			let v = rank(cx, id);
			(v.background.0, v.banners, v.bulbs, v.flcs)
		};
		release_sprite(cx, background);
		for b in banners {
			release_sprite(cx, b.0);
		}
		for b in bulbs {
			release_sprite(cx, b.0);
		}
		for (k, flc) in flcs.iter().enumerate() {
			Flc::close(cx.es, flc.0);
			let mut player = std::mem::take(&mut rank_mut(cx, id).players[k]);
			player.release(cx.es);
			rank_mut(cx, id).players[k] = player;
		}
		Form::reset_form(cx, id);
	}

	/// Its paint (slot 0x58): the background and the title, the phase's
	/// draw, and the close box, lit under the mouse.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let background = rank(cx, id).background.0;
		draw_at(cx, Some(background), id, 0, 0);
		let title = label_text(cx, labels::rank_view_title);
		let font = font_get(cx, title_font, 0);
		if let Some(title) = title {
			let length = civ3_base::text::cstr::len(&title) as i32;
			Surface::draw_text_centered_at_with_font(
				cx,
				SurfaceAt::Form(id),
				font,
				&title,
				title_x as u32,
				title_y as u32,
				length,
			);
		}
		let elapsed =
			civ3_core::timer::milliseconds().wrapping_sub(rank(cx, id).phase_started) as i32;
		match rank(cx, id).phase {
			0 => RankView::draw_wait(cx, id, elapsed),
			1 => RankView::draw_smash(cx, id, elapsed),
			2 => RankView::draw_result(cx, id, elapsed),
			_ => {}
		}
		let exit_box = cx.ui.exit_box_sprite;
		draw_at(cx, Some(exit_box), id, close_x, close_y);
		let lit = usize::from(rank(cx, id).hovered == RankView::close_box);
		let close_box = cx.ui.close_button_sprites[lit];
		draw_at(cx, Some(close_box), id, close_x + 0x1d, close_y + 0xf);
	}

	/// The wait's phase: the bulbs cycled up and down, each lit one's
	/// sound, the banner on the floor and the warrior's first frame, until
	/// its end.
	pub fn draw_wait(cx: &mut UiCx<'_>, id: WindowId, elapsed: i32) {
		// The bulb the cycle is at: up the first half, down the second.
		let k = ftol((f64::from(elapsed % wait_cycle) * f64::from(wait_bulbs_a_ms)).floor());
		set_font(cx, id, heading_font);
		let heading = label_text(cx, labels::rank_view_heading);
		Surface::draw_text_fit(
			cx,
			SurfaceAt::Form(id),
			heading.as_deref(),
			column_x,
			heading_y,
			column_width,
		);
		if k < RankView::bulb_count - 1 {
			let (dim, lit) = (bulb(cx, id, k), bulb(cx, id, k + 1));
			draw_tinted(cx, dim, id, bulbs_x, 0, half_tint);
			draw_at(cx, lit, id, bulbs_x, 0);
			if k + 1 != rank(cx, id).bulb_sounded {
				sound_bulb(cx, (k + 1) * 1200, thirteenth);
				rank_mut(cx, id).bulb_sounded = k + 1;
			}
		} else {
			let down = 2 * (RankView::bulb_count - 1) - 1 - k;
			let (dim, lit) = (bulb(cx, id, down + 1), bulb(cx, id, down));
			draw_tinted(cx, dim, id, bulbs_x, 0, half_tint);
			draw_at(cx, lit, id, bulbs_x, 0);
			// Kept negative (-1 less the bulb) while the cycle comes down.
			if down != -1 - rank(cx, id).bulb_sounded {
				sound_bulb(cx, down * 1000, fourteenth);
				rank_mut(cx, id).bulb_sounded = -1 - down;
			}
		}
		let dim = banner(cx, id, 0);
		let (x, y) = (banner_x(cx, id), banner_floor - sprite_height(cx, dim));
		draw_at(cx, Some(dim), id, x, y);
		draw_warrior(cx, id, RankView::smash, 0);
		if elapsed > wait_end {
			rank_mut(cx, id).phase_done = 1;
		}
	}

	/// The strike's phase: the warrior's strike played, the lit banner
	/// risen with the bulbs to the rank's after its 13th frame, each bulb's
	/// sound and title as it rises past it; at its end the rank shown.
	pub fn draw_smash(cx: &mut UiCx<'_>, id: WindowId, elapsed: i32) {
		let lit = ftol(bulbs_held(cx));
		// The ms that each of the strike's frames shows.
		let smash = rank(cx, id).flcs[RankView::smash as usize].0;
		let frame_ms = divide(
			smash_length as u32,
			frames_of(cx, smash).wrapping_sub(1),
			"rank_view_draw_smash",
		);
		set_font(cx, id, heading_font);
		let r = lay_out(cx, id);
		let floor_y = banner_floor - r.height;
		let raised_y = (RankView::bulb_count - lit) * r.height + r.top;
		let bx = banner_x(cx, id);
		let mut frame = 0;
		set_font(cx, id, rank_font);
		let titles = |cx: &mut UiCx<'_>, count: i32| {
			let mut row = RankView::bulb_count;
			for k in 0..count {
				let sprite = bulb(cx, id, k);
				draw_at(cx, sprite, id, bulbs_x, 0);
				let y = sprite_height(cx, banner(cx, id, 0)) * row + r.text_dy + r.top;
				draw_title(cx, id, labels::rank_titles + 4 * k as u32, y);
				row -= 1;
			}
		};
		if elapsed < smash_start {
			rank_mut(cx, id).bulb_sounded = -1;
			let dim = banner(cx, id, 0);
			draw_at(cx, Some(dim), id, bx, floor_y);
		} else if elapsed - smash_start < smash_length {
			let since = elapsed - smash_start;
			if frame_ms == 0 {
				divide_error("RankView::draw_smash");
			}
			frame = since / frame_ms as i32;
			// The light's rise once the strike's 13th frame is on: a quarter
			// of a sine over the frames left.
			let rise_start = frame_ms.wrapping_mul(13) as i32;
			let angle = (f64::from(since - rise_start) * quarter_turn)
				/ f64::from(smash_length - rise_start);
			let mut rise = angle.sin();
			let at;
			if frame < 13 {
				rise = 0.0;
				at = ftol(-1.0);
			} else {
				at = ftol((f64::from(lit) * rise + half).floor());
			}
			if at > 0 {
				titles(cx, at);
			}
			if at != -1 {
				if at != rank(cx, id).bulb_sounded {
					sound_bulb(cx, at * 1000, fourteenth);
					rank_mut(cx, id).bulb_sounded = at;
				}
				let sprite = bulb(cx, id, at);
				draw_at(cx, sprite, id, bulbs_x, 0);
			}
			let y = if frame < 13 {
				ftol(f64::from(floor_y))
			} else {
				let up = f64::from(raised_y - floor_y) * rise + f64::from(floor_y);
				ftol(up.floor() - one)
			};
			let lit_banner = banner(cx, id, 1);
			draw_at(cx, Some(lit_banner), id, bx, y);
			if y == raised_y {
				draw_title(
					cx,
					id,
					labels::rank_titles.wrapping_add(4 * at as u32),
					r.text_dy + y,
				);
			}
		} else {
			frame = frames_of(cx, smash) as i32 - 1;
			let lit_banner = banner(cx, id, 1);
			draw_at(cx, Some(lit_banner), id, bx, raised_y);
			if lit >= 0 {
				titles(cx, lit + 1);
			}
			if lit != rank(cx, id).bulb_sounded {
				sound_bulb(cx, lit * 1000, fourteenth);
				rank_mut(cx, id).bulb_sounded = lit;
			}
			rank_mut(cx, id).phase_done = 1;
		}
		draw_warrior(cx, id, RankView::smash, frame);
		if rank(cx, id).smash_sounded == 0 {
			rank_mut(cx, id).smash_sounded = 1;
			play_sound_effect(&mut cx.rules(), smash_sound);
		}
	}

	/// The result's phase: the bulbs up to the rank, the rank's bulb and
	/// banner blinking (fading as they go off), its title, and the
	/// warrior's fall, scratch or cheer by the rank, its sound once.
	pub fn draw_result(cx: &mut UiCx<'_>, id: WindowId, elapsed: i32) {
		set_font(cx, id, heading_font);
		// The bulbs, from none to most_lit: none where fewer than most_lit
		// are none or fewer.
		let f = score_bulbs(cx).floor();
		let none = f < most_lit && !(f > 0.0);
		let lit = ftol(if none { 0.0 } else { bulbs_held(cx) });
		let r = lay_out(cx, id);
		set_font(cx, id, rank_font);
		let mut row = RankView::bulb_count;
		for k in 0..lit {
			let y = sprite_height(cx, banner(cx, id, 0)) * row + r.text_dy + r.top;
			draw_title(cx, id, labels::rank_titles + 4 * k as u32, y);
			let sprite = bulb(cx, id, k);
			draw_at(cx, sprite, id, bulbs_x, 0);
			row -= 1;
		}
		let blink = elapsed % blink_cycle;
		let bx = banner_x(cx, id);
		let row = RankView::bulb_count - lit;
		let banner_y = sprite_height(cx, banner(cx, id, 0)) * row + r.top;
		if blink > blink_on {
			if lit != rank(cx, id).bulb_sounded {
				sound_bulb(cx, lit * 1000, fourteenth);
				rank_mut(cx, id).bulb_sounded = lit;
			}
			let sprite = bulb(cx, id, lit);
			draw_at(cx, sprite, id, bulbs_x, 0);
			let lit_banner = banner(cx, id, 1);
			draw_at(cx, Some(lit_banner), id, bx, banner_y);
		} else {
			rank_mut(cx, id).bulb_sounded = -1;
			let dim = banner(cx, id, 0);
			draw_at(cx, Some(dim), id, bx, banner_y);
			if blink < blink_fade {
				let tint = (one - f64::from(blink) * f64::from(fade_a_ms)) as f32;
				let sprite = bulb(cx, id, lit);
				draw_tinted(cx, sprite, id, bulbs_x, 0, tint);
				let lit_banner = banner(cx, id, 1);
				draw_tinted(cx, Some(lit_banner), id, bx, banner_y, tint);
			}
		}
		let y = sprite_height(cx, banner(cx, id, 0)) * row + r.text_dy + r.top;
		draw_title(cx, id, labels::rank_titles + 4 * lit as u32, y);
		// The warrior's FLC by the rank: its last frame once the strike's
		// time is over, -1 where it has none. The fall's frames are counted
		// with the scratch's (0x0058a578).
		let frame_of = |cx: &UiCx<'_>, shown: u32, counted: u32| -> i32 {
			let v = rank(cx, id);
			if elapsed >= smash_length {
				let flc = v.flcs[shown as usize].0;
				return if cx.es.flcs[flc].data.is_some() {
					frames_of(cx, flc) as i32 - 1
				} else {
					-1
				};
			}
			let frame_ms = divide(
				smash_length as u32,
				frames_of(cx, v.flcs[counted as usize].0),
				"rank_view_draw_result",
			);
			divide(elapsed as u32, frame_ms, "rank_view_draw_result") as i32
		};
		if lit < falls_below {
			let frame = frame_of(cx, RankView::death, RankView::scratch);
			draw_warrior(cx, id, RankView::death, frame);
			if rank(cx, id).result_sounded == 0 {
				rank_mut(cx, id).result_sounded = 1;
				play_sound_effect(&mut cx.rules(), death_sound);
			}
		} else if lit >= cheers_from {
			let frame = frame_of(cx, RankView::victory, RankView::victory);
			draw_warrior(cx, id, RankView::victory, frame);
			if rank(cx, id).victory_sounded == 0 {
				rank_mut(cx, id).victory_sounded = 1;
				play_sound_effect(&mut cx.rules(), victory_sound);
			}
		} else {
			let frame = frame_of(cx, RankView::scratch, RankView::scratch);
			draw_warrior(cx, id, RankView::scratch, frame);
			if rank(cx, id).result_sounded == 0 {
				rank_mut(cx, id).result_sounded = 1;
				play_sound_effect(&mut cx.rules(), scratch_sound);
			}
		}
	}

	/// Its slot 0x6c: the close box lit under the mouse, its sound as the
	/// mouse comes onto it.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if !in_close_box(cx, x, y) {
			rank_mut(cx, id).hovered = -1;
			return;
		}
		if rank(cx, id).hovered != RankView::close_box && feedback_on(cx.es) != 0 {
			feedback_play(str_mouseoverleft.get());
		}
		rank_mut(cx, id).hovered = RankView::close_box;
	}

	/// Its slot 0x78: a click on the close box ends the phase.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let hovered = if in_close_box(cx, x, y) {
			RankView::close_box
		} else {
			-1
		};
		let v = rank_mut(cx, id);
		v.hovered = hovered;
		v.phase_done = u8::from(v.hovered == RankView::close_box);
	}

	/// Its slot 0x8c: Return ends the phase, Escape the screen; 1 for
	/// those, else 0.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: u32) -> u32 {
		let _ = character;
		if key == 0xd {
			rank_mut(cx, id).phase_done = 1;
			return 1;
		}
		if key == 0x1b {
			let v = rank_mut(cx, id);
			v.closed = 1;
			v.phase_done = 1;
			return 1;
		}
		0
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the full object
	/// deleted, its storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		RankView::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same through the surface part's
	/// slot 3, which adjusts `this`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		RankView::delete_instance(cx, id, flags);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn constants() {
		assert_eq!(bulbs_a_point, 0.004_f32);
		assert_eq!(wait_bulbs_a_ms, 26.0_f32 / 1536.0);
		assert_eq!(thirteenth, 1.0_f32 / 13.0);
		assert_eq!(fourteenth, 1.0_f32 / 14.0);
		assert!((quarter_turn - std::f64::consts::FRAC_PI_2).abs() < 1e-9);
	}

	#[test]
	fn blink_stills() {
		// The fade's first 0x100 ms and the strike's time have none.
		assert_eq!(blink_still(2, 1000, 1000 + 0x4b0 - 1), None);
		assert_eq!(blink_still(2, 1000, 1000 + 0x800), None);
		// Off from the fade's end until it lights, then on to the cycle's
		// end.
		assert_eq!(blink_still(2, 1000, 1000 + 0x900), Some(1000 + 0xa01));
		assert_eq!(blink_still(2, 1000, 1000 + 0xa01), Some(1000 + 0xc00));
		assert_eq!(blink_still(1, 1000, 1000 + 0x900), None);
	}
}
