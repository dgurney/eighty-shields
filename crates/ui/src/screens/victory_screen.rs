//! The victory screen (`crate::end_screens`): the kind's picture with the
//! leaders of the game around it, each by its mood toward the winner, and
//! their remarks to the screen player in a bubble, one at a time. The
//! remarks' draws of rand stay where the original has them, in its paint:
//! the speaker, a run of draws thrown away, the next remark's time and the
//! remark among those the speaker's fate allows.

use civ3_base::literals::source::{str_pedia_icons, str_pedia_icons_missing_entry};
use civ3_base::symbols::rounds;
use civ3_base::x86::{divide_error, ftol};
use civ3_engine::files::TextReader;
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::game::Game;
use civ3_game::labels;
use civ3_game::player::Player;
use civ3_game::random::Random;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::art::interface_art::line_or_empty;
use crate::art_loader::draw_sprite;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::end_screens::VictoryScreen;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::message_pump::{pump_keyboard, pump_mouse};
use crate::image_strings::*;
use crate::popup::error_message::error_message;
use crate::state::UiCx;
use crate::windows::Held;

mod source_literals {
	civ3_base::string!(pub str_angry_ = b"ANGRY_");
	civ3_base::string!(pub str_happy_ = b"HAPPY_");
	civ3_base::string!(pub str_hurtn_ = b"HURTN_");
	civ3_base::string!(pub str_ilove_ = b"ILOVE_");
	civ3_base::string!(pub str_lhurt_ = b"LHURT_");
	civ3_base::string!(pub str_lkiss_ = b"LKISS_");
	civ3_base::string!(pub str_loved_ = b"LOVED_");
	civ3_base::string!(pub str_shapp_ = b"SHAPP_");
	civ3_base::string!(pub str_skiss_ = b"SKISS_");
	civ3_base::string!(pub str_textbubble_bot = b"Art\\VictoryScreen\\textbubble_bot.pcx");
	civ3_base::string!(pub str_textbubble_mid = b"Art\\VictoryScreen\\textbubble_mid.pcx");
	civ3_base::string!(pub str_textbubble_top = b"Art\\VictoryScreen\\textbubble_top.pcx");
	civ3_base::literal!(pub victory_screen_leader_x: [i32; 80] = [
		409, 281, 449, 614, 218, 371, 528, 681, 409, 281, 449, 614,
		218, 371, 528, 681, 409, 281, 449, 614, 218, 371, 528, 681,
		409, 281, 449, 614, 218, 371, 528, 681, 409, 281, 449, 614,
		218, 371, 528, 681, 409, 281, 449, 614, 218, 371, 528, 681,
		409, 450, 222, 678, 128, 765, 222, 678, 409, 450, 222, 678,
		128, 765, 222, 678, 409, 450, 222, 678, 128, 765, 222, 678,
		409, 281, 449, 614, 218, 371, 528, 681
	]);
	civ3_base::literal!(pub victory_screen_leader_y: [i32; 80] = [
		67, 367, 367, 367, 541, 541, 541, 541, 67, 367, 367, 367,
		541, 541, 541, 541, 67, 367, 367, 367, 541, 541, 541, 541,
		67, 367, 367, 367, 541, 541, 541, 541, 67, 367, 367, 367,
		541, 541, 541, 541, 67, 367, 367, 367, 541, 541, 541, 541,
		302, 57, 141, 141, 355, 355, 562, 562, 302, 57, 141, 141,
		355, 355, 562, 562, 302, 57, 141, 141, 355, 355, 562, 562,
		67, 367, 367, 367, 541, 541, 541, 541
	]);
}
use source_literals::*;

/// image_strings::victory_screen_pictures, a table no code writes: the
/// kind's picture.
const victory_screen_pictures: [civ3_base::literals::Text; 10] = [
	str_victory_screen_pictures_0,
	str_victory_screen_pictures_1,
	str_victory_screen_pictures_2,
	str_victory_screen_pictures_3,
	str_victory_screen_pictures_4,
	str_victory_screen_pictures_5,
	str_victory_screen_pictures_6,
	str_victory_screen_pictures_6,
	str_victory_screen_pictures_6,
	str_victory_screen_pictures_4,
];

const default_text_parameter: i32 = -1;
const no_shadow: u32 = 0xffff_ffff;
/// Treaties' bit of an alliance of the scenario's.
const treaty_alliance: u32 = 4;
// The remark's sound, its margin in its bubble, and the close box's place
// on the picture.
const remark_sound: u32 = 0x13;
const margin: i32 = 0xc;
const close_x: i32 = 0x3cc;
const close_y: i32 = 0xf;
// The remark's times in ms: from its first, which the run sets, to the
// next, at random (0 or 0x200 later); the fade after 0x1400 and its end at
// 0x1800.
const first_after: u32 = 0x600;
const next_after: i32 = 0x1a00;
const fade_from: i32 = 0x1400;
const gone_at: i32 = 0x1800;
// Its fade's share a ms (1/1024), the colour that the remark's text fades
// toward (233, 224, 198), drawn while the share is below a half, and the
// surface's default colour that it goes back to (style 0's RGB black).
const fade_a_ms: f32 = 1.0 / 1024.0;
const red: f32 = 233.0;
const green: f32 = 224.0;
const blue: f32 = 198.0;
const default_colour: u32 = 0x8000_0000;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a VictoryScreen {
	cx.ui.windows.part::<VictoryScreen>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut VictoryScreen {
	cx.ui.windows.part_mut::<VictoryScreen>(id)
}

/// The leaders' moods (Text\PediaIcons.txt's keys, then the
/// civilization's Civilopedia entry), by what the leader saw.
fn mood_key(kind: i32, shown_player: bool, alive: bool, allied: bool) -> &'static [u8] {
	if shown_player {
		if allied {
			return str_happy_.get();
		}
		return match kind {
			VictoryScreen::culture | VictoryScreen::diplomatic => str_lkiss_.get(),
			VictoryScreen::retirement | VictoryScreen::defeat => str_lhurt_.get(),
			_ => str_happy_.get(),
		};
	}
	if !alive {
		return str_hurtn_.get();
	}
	if allied {
		return str_skiss_.get();
	}
	match kind {
		VictoryScreen::conquest => str_hurtn_.get(),
		VictoryScreen::culture => str_ilove_.get(),
		VictoryScreen::diplomatic => str_skiss_.get(),
		VictoryScreen::retirement | VictoryScreen::defeat => str_shapp_.get(),
		_ => str_angry_.get(),
	}
}

fn civilopedia_of(cx: &UiCx<'_>, race: i32) -> Vec<u8> {
	scenario::civilization(cx.gs, race)
		.civilopedia
		.view()
		.to_vec()
}

fn in_game(cx: &UiCx<'_>, p: i32) -> bool {
	let id = cx.gs.players[p as usize].id as u32;
	cx.gs.game.player_bits & (1u32 << (id & 31)) != 0
}

fn leader_x(kind: i32, slot: u32) -> i32 {
	victory_screen_leader_x.get()[(slot + kind as u32 * VictoryScreen::leader_slots) as usize]
}

fn leader_y(kind: i32, slot: u32) -> i32 {
	victory_screen_leader_y.get()[(slot + kind as u32 * VictoryScreen::leader_slots) as usize]
}

fn draw_at(cx: &mut UiCx<'_>, id: WindowId, sprite: Held<Sprite>, x: i32, y: i32) {
	draw_sprite(cx, sprite.0, SurfaceAt::Form(id), x as u32, y as u32, None);
}

fn draw_tinted(cx: &mut UiCx<'_>, id: WindowId, sprite: Held<Sprite>, x: i32, y: i32, tint: u32) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		lent.draw_tinted(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			Some(s),
			x as u32,
			y as u32,
			tint,
			None,
			0,
		)
	});
	cx.es.sprites[sprite.0] = lent;
}

fn rand_mod(cx: &mut UiCx<'_>, n: i32) -> i32 {
	let r = cx.es.rand.rand() as i32;
	if n == 0 || (r == i32::MIN && n == -1) {
		divide_error("VictoryScreen::paint");
	}
	r % n
}

/// The remark's bubble, its top, a middle for each of its lines and its
/// bottom, drawn as `draw` does each, then its text.
fn bubble(cx: &mut UiCx<'_>, id: WindowId, draw: impl Fn(&mut UiCx<'_>, Held<Sprite>, i32, i32)) {
	let (top, middle, bottom, x, y, lines) = {
		let s = screen(cx, id);
		(
			s.bubble_top,
			s.bubble_middle,
			s.bubble_bottom,
			s.bubble_x,
			s.bubble_y,
			s.remark_lines,
		)
	};
	let top_height = cx.es.sprites[top.0].height;
	let middle_height = cx.es.sprites[middle.0].height;
	draw(cx, top, x, y);
	for k in 0..lines {
		draw(cx, middle, x, middle_height * k + y + top_height);
	}
	draw(cx, bottom, x, middle_height * lines + top_height + y);
}

fn draw_remark(cx: &mut UiCx<'_>, id: WindowId) {
	let (remark, x, y, top) = {
		let s = screen(cx, id);
		(
			s.remark.view().to_vec(),
			s.bubble_x,
			s.bubble_y,
			s.bubble_top,
		)
	};
	let width = cx.es.sprites[top.0].width;
	Surface::draw_wrapped_at(
		cx,
		SurfaceAt::Form(id),
		Some(&remark),
		x + margin,
		y + margin,
		width - 2 * margin,
	);
}

/// The labels a new remark is drawn from, as the paint lists them: each
/// the byte offset of a label (labels::remarks_*), some listed more than
/// once to weigh them.
struct Remarks {
	at: [u32; 0x3c],
	n: i32,
}

impl Remarks {
	fn new() -> Self {
		Self {
			at: [0xffff_ffff; 0x3c],
			n: 0,
		}
	}
	fn add(&mut self, first: u32, count: i32) {
		for k in 0..count {
			self.at[self.n as usize] = first + 4 * k as u32;
			self.n += 1;
		}
	}
	fn repeat(&mut self, label: u32, count: i32) {
		for _ in 0..count {
			self.at[self.n as usize] = label;
			self.n += 1;
		}
	}
}

/// The labels of the speaker `p`'s remark, by the end's kind and its fate.
fn remarks_of(cx: &UiCx<'_>, id: WindowId, p: i32) -> Remarks {
	let mut r = Remarks::new();
	let (kind, winner) = (screen(cx, id).kind, screen(cx, id).winner);
	let sp = cx.ui.screen_player();
	let who = &cx.gs.players[p as usize];
	if winner == sp && kind != VictoryScreen::retirement {
		// To the screen player's victory.
		if cx.gs.scenario.game_setup.has_alliances() {
			if who.treaties[winner as usize] & treaty_alliance != 0 {
				r.add(labels::remarks_winning_alliance, 5);
			} else {
				r.add(labels::remarks_losing_alliance, 5);
			}
			return r;
		}
		let alive = in_game(cx, p);
		if alive && (kind == VictoryScreen::culture || kind == VictoryScreen::diplomatic) {
			r.add(labels::remarks_peaceful_victory, 10);
			return r;
		}
		r.add(labels::remarks_beaten, 10);
		if alive {
			// The pairs' loops count down the kind itself (0x005ceca2,
			// 0x005cecc7): three of the space race's, four of the
			// domination's.
			if kind == VictoryScreen::space_race {
				for _ in 0..3 {
					r.add(labels::remarks_space_race, 2);
				}
			} else if kind == VictoryScreen::domination {
				for _ in 0..4 {
					r.add(labels::remarks_domination, 2);
				}
			}
		} else if i32::from(who.destroyed_by) == sp {
			for _ in 0..2 {
				r.add(labels::remarks_eliminated, 4);
			}
			if kind == VictoryScreen::diplomatic {
				r.repeat(labels::remark_needed_no_allies, 8);
			}
			if kind == VictoryScreen::culture {
				r.repeat(labels::remark_assimilated, 8);
			}
		} else if cx.gs.players[sp as usize].contact[p as usize] & Player::has_contact == 0 {
			for _ in 0..2 {
				r.add(labels::remarks_never_met, 2);
			}
		}
		return r;
	}
	if kind == VictoryScreen::retirement {
		r.add(labels::remarks_retirement, 10);
		if !in_game(cx, p) {
			let pair = if i32::from(who.destroyed_by) == sp {
				labels::remarks_retired_killer
			} else {
				labels::remarks_retired_survivor
			};
			for _ in 0..3 {
				r.add(pair, 2);
			}
		}
		return r;
	}
	// To the screen player's defeat. The original adds more by the kind of
	// the defeat here (0x005ced8a to 0x005ceea3: a diplomatic, a cultural, a
	// conquest's or a score's), but tests the screen's kind, which is 7 in
	// every defeat (VictoryScreen::show, 0x005ce830), so they never come.
	r.add(labels::remarks_defeat, 10);
	if !in_game(cx, p) {
		let remark = if i32::from(who.destroyed_by) == sp {
			labels::remark_killed_off
		} else {
			labels::remark_together
		};
		r.repeat(remark, 4);
	}
	r
}

/// The draw's still at the reading `reading`: the reading until which its
/// remark's part stays the same, from its compares of the reading with the
/// remark's times, all signed (VictoryScreen::paint, 0x005cea75,
/// 0x005cf0ba, 0x005cf0c8, 0x005cf2a4), whose sums wrap as its leas do.
/// None at a new remark and while the remark fades; the rest of the draw
/// does not change with the time. None too after the round whose draw made
/// the remark at this reading, its next time 0x1a00 or 0x1c00 on from it
/// (0x005ceae7): that draw drew the new bubble at once, which a draw at the
/// reading with the times it left need not (none at the remark's own time,
/// a fade or nothing where it came late), so the next round need not repeat
/// it.
fn remark_still(screen: &VictoryScreen, reading: u32) -> Option<u32> {
	let t = i64::from(reading as i32);
	let next = i64::from(screen.next_change as i32);
	let last = i64::from(screen.last_change as i32);
	let fade = i64::from(screen.last_change.wrapping_add(fade_from as u32) as i32);
	let gone = i64::from(screen.last_change.wrapping_add(gone_at as u32) as i32);
	if t >= next {
		// a new remark
		return None;
	}
	let ahead = screen.next_change.wrapping_sub(reading);
	if ahead == next_after as u32 || ahead == next_after as u32 + 0x200 {
		return None;
	}
	let mut end = if t > fade {
		if t < gone {
			// its fade
			return None;
		}
		// gone until the next
		next
	} else if t > last {
		// the bubble until its fade
		(fade + 1).min(next)
	} else {
		// Nothing until the remark's time, or its fade where the sum
		// wrapped below it.
		(last + 1).min(fade + 1).min(next)
	};
	// Where the signed reading wraps, which turns every compare.
	end = end.min(i64::from(i32::MAX) + 1);
	Some(reading.wrapping_add((end - t).min(i64::from(i32::MAX)) as u32))
}

impl VictoryScreen {
	/// The victory screen shown (0x005ce7a0) for the end's kind and winner:
	/// the first remark's time drawn from a generator seeded by the map,
	/// its set-up, then until a click or a key ends it the screen drawn and
	/// the mouse and the keyboard pumped; then the main screen again, its
	/// art released and its form reset.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, kind: i32, winner: i32) {
		let invocation = civ3_window::begin_round_loop();
		// The generator of the first remark's time, seeded by the map: on
		// the original's frame, as random_step is given its address.
		let mut rng = Random::default();
		Window::show(cx, id);
		let s = screen_mut(cx, id);
		s.winner = winner;
		s.done = 0;
		rng.state = (cx.gs.scenario.map.seed as u32).wrapping_mul(31);
		rng.step();
		rng.step();
		if winner == cx.ui.screen_player() {
			// The screen player's victory, by the end's kind (Game::EndKind).
			const kinds: [i32; 9] = [
				VictoryScreen::domination,
				VictoryScreen::conquest,
				VictoryScreen::culture,
				VictoryScreen::diplomatic,
				VictoryScreen::space_race,
				VictoryScreen::score,
				VictoryScreen::retirement,
				VictoryScreen::wonders,
				VictoryScreen::victory_points,
			];
			if let Some(&k) = kinds.get(kind as u32 as usize) {
				screen_mut(cx, id).kind = k;
			}
		} else {
			screen_mut(cx, id).kind = if kind == Game::end_retirement {
				VictoryScreen::retirement
			} else {
				VictoryScreen::defeat
			};
		}
		VictoryScreen::set_up(cx, id);
		let delay = rng.draw(0x200) as u32 & 0xffff;
		let first = delay
			.wrapping_add(civ3_core::timer::milliseconds())
			.wrapping_add(first_after);
		let s = screen_mut(cx, id);
		s.next_change = first;
		s.last_change = first;
		window_open(cx, id, 0);
		dispatch::present(cx, id);
		// Until a click or a key ends it.
		let round =
			civ3_window::Round::proven_at(rounds::Proven::victory_screen_show_round.address());
		while screen(cx, id).done == 0 {
			dispatch::refresh(cx, id);
			dispatch::present(cx, id);
			pump_mouse(cx);
			pump_keyboard(cx);
			// The only change from the original, which goes round again at
			// once here (0x005ce8a9): the round waited out where it
			// repeats.
			let end = civ3_window::end_round(round, invocation);
			let still = end
				.first_reading()
				.and_then(|t| remark_still(screen(cx, id), t));
			civ3_window::frame_wait(cx, end, still);
		}
		let main_screen = cx.ui.main_screen.id;
		Window::show(cx, main_screen);
		let s = screen(cx, id);
		let sprites: Vec<Held<Sprite>> = std::iter::once(s.picture)
			.chain(s.leader_pictures)
			.chain(std::iter::once(s.loved))
			.collect();
		for sprite in sprites {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.release(cx.es);
			cx.es.sprites[sprite.0] = lent;
		}
		Form::reset_form(cx, id);
	}

	/// Its set-up (0x005cdea0): the form over the whole screen, the kind's
	/// picture and the bubble's three parts read, the leaders but the
	/// barbarians' in their places (the screen player's in place 0, the
	/// others in turn, the winner in place 1 of a defeat's) with their
	/// pictures by their moods, and a culture victory's winner's icon.
	pub fn set_up(cx: &mut UiCx<'_>, id: WindowId) {
		// The surface and the reader, where the original's frame has them.
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		VictoryScreen::set_up_with(cx, id, &mut surface, &mut reader);
		reader.destruct();
		surface.destruct(cx);
	}

	fn set_up_with(
		cx: &mut UiCx<'_>,
		id: WindowId,
		surface: &mut Surface,
		reader: &mut TextReader,
	) {
		let alliances = cx.gs.scenario.game_setup.has_alliances();
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: sw,
			bottom: sh,
		};
		if Form::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		screen_mut(cx, id).hovered = -1;
		reader.init(0x400);
		surface.init(cx, sw as u32, sh as u32, 0, 1, 0, 0);
		let resolve = |cx: &mut UiCx<'_>, name: &[u8]| {
			Scenario::resolve(&mut cx.rules(), name, true).to_vec()
		};
		// A picture read, and its size, its height asked first.
		let read = |cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8]| -> (u32, u32) {
			let path = resolve(cx, name);
			surface.read_pcx(cx, &path, None, 0, 0x100, 1);
			match surface.jgl_surface {
				Some(jgl) => {
					let s = &cx.es.jgl_state.surfaces[jgl];
					(s.get_width(), s.get_height())
				}
				None => (0, 0),
			}
		};
		let load = |cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8], sprite: Held<Sprite>| {
			let (w, h) = read(cx, surface, name);
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.copy_surface(cx.es, Some(surface), 0, 0, w as i32, h as i32, 1, 1);
			cx.es.sprites[sprite.0] = lent;
		};
		// The key's entry of Text\PediaIcons.txt read: the art's path, or
		// its error, which ends the game. A line past the file's end is
		// empty, where the original resolves the null line and faults.
		let entry_of = |cx: &mut UiCx<'_>, reader: &mut TextReader| -> Option<Vec<u8>> {
			let icons = resolve(cx, str_pedia_icons.get());
			let key = cx.es.temp_str.view().to_vec();
			if !reader.open(cx.es, Some(&icons), Some(&key)) {
				return Some(line_or_empty(reader.read_line()));
			}
			let icons = resolve(cx, str_pedia_icons.get());
			text_param_string(
				cx.es,
				0,
				&icons,
				default_text_parameter,
				default_text_parameter,
			);
			text_param_string(
				cx.es,
				1,
				&key,
				default_text_parameter,
				default_text_parameter,
			);
			error_message(cx, str_pedia_icons_missing_entry.get(), 1);
			None
		};
		let s = screen(cx, id);
		let (picture, top, bottom, middle, kind) = (
			s.picture,
			s.bubble_top,
			s.bubble_bottom,
			s.bubble_middle,
			s.kind,
		);
		load(
			cx,
			surface,
			victory_screen_pictures[kind as usize].get(),
			picture,
		);
		load(cx, surface, str_textbubble_top.get(), top);
		load(cx, surface, str_textbubble_bot.get(), bottom);
		load(cx, surface, str_textbubble_mid.get(), middle);
		let s = screen_mut(cx, id);
		s.leaders = [-1; 8];
		s.leader_count = 0;
		// The leaders but the barbarians': the screen player's in place 0,
		// the others in turn, the winner in place 1 of a defeat's.
		let mut next = 1i32;
		for k in 1..Player::count as i32 {
			let winner = screen(cx, id).winner;
			if next >= VictoryScreen::leader_slots as i32 && k >= winner {
				break;
			}
			if k > cx.gs.game.last_player {
				continue;
			}
			let (sp, w, kind) = (cx.ui.screen_player(), winner, screen(cx, id).kind);
			let mut slot = next;
			cx.es.temp_str.data_mut()[0] = 0;
			let allied = k != w
				&& alliances && cx.gs.players[w as usize].treaties[k as usize]
				& treaty_alliance
				!= 0;
			let key = if sp == k {
				slot = 0;
				mood_key(kind, true, true, allied)
			} else {
				if kind == VictoryScreen::defeat || (kind == VictoryScreen::retirement && w != sp) {
					if k == w {
						slot = 1;
					} else if k < w {
						slot += 1;
					}
				}
				let alive = in_game(cx, k);
				mood_key(kind, false, alive, alive && allied)
			};
			cx.es.temp_str.append(key);
			let race = cx.gs.players[k as usize].race;
			let civilopedia = civilopedia_of(cx, race);
			cx.es.temp_str.append(&civilopedia);
			let path = entry_of(cx, reader).unwrap_or_default();
			if slot != 0 {
				if slot >= VictoryScreen::leader_slots as i32 {
					continue;
				}
				next += 1;
			}
			if slot >= VictoryScreen::leader_slots as i32 {
				continue;
			}
			let s = screen_mut(cx, id);
			s.leader_count += 1;
			s.leaders[slot as usize] = k;
			let sprite = s.leader_pictures[slot as usize];
			load(cx, surface, &path, sprite);
		}
		if screen(cx, id).kind == VictoryScreen::culture {
			// The winner's civilization's icon, keyed, over the leaders.
			cx.es.temp_str.data_mut()[0] = 0;
			cx.es.temp_str.append(str_loved_.get());
			let winner = screen(cx, id).winner;
			let race = cx.gs.players[winner as usize].race;
			let civilopedia = civilopedia_of(cx, race);
			cx.es.temp_str.append(&civilopedia);
			if let Some(line) = entry_of(cx, reader) {
				let (w, h) = read(cx, surface, &line);
				let loved = screen(cx, id).loved;
				let mut lent = std::mem::take(&mut cx.es.sprites[loved.0]);
				lent.copy_surface_scaled(
					cx.es,
					Some(surface),
					0,
					0,
					w as i32,
					h as i32,
					0xfe,
					0xef,
					0xff,
					1,
					1,
				);
				cx.es.sprites[loved.0] = lent;
			}
		}
	}

	/// `void paint()`, slot 0x58 (0x005cea10): the picture and the
	/// leaders, a culture victory's icon over each leader in the game; then
	/// by the time a new remark (its speaker, a run of draws thrown away,
	/// the next one's time, its bubble over the speaker and its sound), the
	/// remark fading, or the remark shown; and the close box.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let picture = screen(cx, id).picture;
		let (picture_width, picture_height) = {
			let s = &cx.es.sprites[picture.0];
			(s.width, s.height)
		};
		let left = (cx.gs.scenario.screen_width - picture_width) / 2;
		let top = (cx.gs.scenario.screen_height - picture_height) / 2;
		let font = font_get(cx, 0xc, 0);
		crate::advisor_text::set_font(cx, at, font);
		draw_at(cx, id, picture, left, top);
		let kind = screen(cx, id).kind;
		for k in 0..VictoryScreen::leader_slots {
			let s = screen(cx, id);
			let p = s.leaders[k as usize];
			if p <= -1 {
				continue;
			}
			let (sprite, loved) = (s.leader_pictures[k as usize], s.loved);
			draw_at(
				cx,
				id,
				sprite,
				leader_x(kind, k) + left,
				leader_y(kind, k) + top,
			);
			if kind == VictoryScreen::culture && k > 0 && in_game(cx, p) {
				let (x, y) = (
					leader_x(VictoryScreen::culture, k) + left,
					leader_y(VictoryScreen::culture, k) + top,
				);
				draw_at(cx, id, loved, x, y);
			}
		}
		let now = civ3_core::timer::milliseconds() as i32;
		let (last_change, next_change) = {
			let s = screen(cx, id);
			(s.last_change, s.next_change)
		};
		if now >= next_change as i32 {
			// A new remark: its speaker (any leader but the screen player's
			// place), a run of draws thrown away, the next one's time.
			let count = screen(cx, id).leader_count;
			let speaker = rand_mod(cx, count - 1) + 1;
			let s = screen_mut(cx, id);
			s.speaker = speaker;
			s.last_change = s.next_change;
			if rand_mod(cx, 0x1f) >= 0 {
				let mut thrown = 0;
				loop {
					cx.es.rand.rand();
					thrown += 1;
					if thrown > rand_mod(cx, 0x1f) {
						break;
					}
				}
			}
			let late = cx.es.rand.rand() & 0x200;
			let s = screen_mut(cx, id);
			s.remark.data_mut()[0] = 0;
			s.next_change = late
				.wrapping_add(now as u32)
				.wrapping_add(next_after as u32);
			let speaker_player = s.leaders[s.speaker as usize];
			let r = remarks_of(cx, id, speaker_player);
			let n = r.n;
			let at_label = r.at[rand_mod(cx, n) as usize];
			let text = civ3_game::state::labels::get(cx.gs, cx.es, at_label)
				.unwrap_or_default()
				.to_vec();
			screen_mut(cx, id).remark.append(&text);
			let (remark, bubble_top, bubble_middle, bubble_bottom) = {
				let s = screen(cx, id);
				(
					s.remark.view().to_vec(),
					s.bubble_top,
					s.bubble_middle,
					s.bubble_bottom,
				)
			};
			let top_width = cx.es.sprites[bubble_top.0].width;
			Surface::wrap(cx, at, Some(&remark), top_width - 2 * margin, None, None);
			// The bubble over the speaker, centred on its place, but not
			// above the screen's top.
			let lines = at.get(cx).lines as i32;
			let height = cx.es.sprites[bubble_middle.0].height * lines
				+ cx.es.sprites[bubble_bottom.0].height
				+ cx.es.sprites[bubble_top.0].height;
			let speaker = screen(cx, id).speaker as u32;
			let y = leader_y(kind, speaker) - height / 2 + top;
			let x = leader_x(kind, speaker) - top_width / 2 + left;
			let s = screen_mut(cx, id);
			s.remark_lines = lines;
			s.bubble_y = if y < 0 { 0 } else { y };
			s.bubble_x = x;
			bubble(cx, id, |cx, sprite, x, y| draw_at(cx, id, sprite, x, y));
			play_sound_effect(&mut cx.rules(), remark_sound);
			draw_remark(cx, id);
		} else if now > last_change.wrapping_add(fade_from as u32) as i32 {
			if now < last_change.wrapping_add(gone_at as u32) as i32 {
				// The bubble fades out, and its text from its colour toward
				// the background's while the bubble's share is above a half.
				let faded =
					(f64::from(now - last_change as i32 - fade_from) * f64::from(fade_a_ms)) as f32;
				let tint = ((1.0 - f64::from(faded)) as f32).to_bits();
				bubble(cx, id, |cx, sprite, x, y| {
					draw_tinted(cx, id, sprite, x, y, tint)
				});
				if f64::from(faded) < 0.5 {
					let r = ftol(f64::from(faded) * f64::from(red)) as u32 & 0xff;
					let g = ftol(f64::from(faded) * f64::from(green)) as u32 & 0xff;
					let b = ftol(f64::from(faded) * f64::from(blue)) as u32 & 0xff;
					// An RGB colour (bit 31) of the display's format.
					let colour = if civ3_jgl::graphsy::is_rgb565() == 1 {
						((r >> 3 | 0xfff0_0000) << 6 | g >> 2) << 5 | b >> 3
					} else {
						((r >> 3 | 0xffe0_0000) << 5 | g >> 3) << 5 | b >> 3
					};
					at.get(cx).set_style0(colour, no_shadow, 2, 2);
					draw_remark(cx, id);
					civ3_jgl::graphsy::is_rgb565();
					at.get(cx).set_style0(default_colour, no_shadow, 2, 2);
				}
			}
		} else if now > last_change as i32 {
			bubble(cx, id, |cx, sprite, x, y| draw_at(cx, id, sprite, x, y));
			draw_remark(cx, id);
		}
		let hovered = screen(cx, id).hovered;
		let r#box = cx.ui.exit_x_sprites[if hovered == VictoryScreen::close_box {
			1
		} else {
			0
		}];
		draw_at(cx, id, Held(r#box), left + close_x, top + close_y);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	fn screen_at(last: u32, next: u32) -> VictoryScreen {
		let mut windows = crate::windows::Windows::new();
		let mut es = civ3_engine::state::EngineState::new();
		let mut s = <VictoryScreen as crate::windows::WindowClass>::zeroed(&mut windows, &mut es);
		s.last_change = last;
		s.next_change = next;
		s
	}

	/// The still follows the paint's compares: none at a new remark or in
	/// its fade, the bubble kept until the fade, nothing kept until the
	/// remark's time, and none right after the round that made a remark.
	#[test]
	fn remark_still_follows_the_paints_compares() {
		let s = screen_at(1000, 1000 + 0x1a00);
		// A new remark at or past its time.
		assert_eq!(remark_still(&s, 1000 + 0x1a00), None);
		// Just after the round that made it, 0x1a00 ahead.
		assert_eq!(remark_still(&s, 1000), None);
		// The bubble until its fade.
		assert_eq!(remark_still(&s, 1001), Some(1000 + 0x1401));
		// Its fade.
		assert_eq!(remark_still(&s, 1000 + 0x1401), None);
		// Gone until the next.
		assert_eq!(remark_still(&s, 1000 + 0x1800), Some(1000 + 0x1a00));
		// Before its time.
		let s = screen_at(5000, 5000 + 0x1000);
		assert_eq!(remark_still(&s, 4000), Some(5001));
	}
}
