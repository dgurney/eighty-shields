//! The victory screen (`crate::end_screens`): the kind's picture with the
//! leaders of the game around it, each by its mood toward the winner, and
//! their remarks to the screen player in a bubble, one at a time. The
//! remarks' draws of rand stay where the original has them, in its paint:
//! the speaker, a run of draws thrown away, the next remark's time and the
//! remark among those the speaker's fate allows.

use civ3_base::literals::source::{STR_PEDIA_ICONS, STR_PEDIA_ICONS_MISSING_ENTRY};
use civ3_base::symbols::rounds;
use civ3_base::x86::{divide_error, ftol};
use civ3_engine::files::TextReader;
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::game::Game;
use civ3_game::labels;
use civ3_game::player::Leader;
use civ3_game::random::Civ3Random;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::art::interface_art::line_or_empty;
use crate::art_loader::draw_sprite;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::end_screens::VictoryScreen;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::message_pump::{pump_keyboard, pump_mouse};
use crate::image_strings::*;
use crate::popup::error_message::error_message;
use crate::state::UiCx;
use crate::windows::Held;

mod source_literals {
	pub const STR_ANGRY: &[u8] = b"ANGRY_";
	pub const STR_HAPPY: &[u8] = b"HAPPY_";
	pub const STR_HURTN: &[u8] = b"HURTN_";
	pub const STR_ILOVE: &[u8] = b"ILOVE_";
	pub const STR_LHURT: &[u8] = b"LHURT_";
	pub const STR_LKISS: &[u8] = b"LKISS_";
	pub const STR_LOVED: &[u8] = b"LOVED_";
	pub const STR_SHAPP: &[u8] = b"SHAPP_";
	pub const STR_SKISS: &[u8] = b"SKISS_";
	pub const STR_TEXTBUBBLE_BOT: &[u8] = b"Art\\VictoryScreen\\textbubble_bot.pcx";
	pub const STR_TEXTBUBBLE_MID: &[u8] = b"Art\\VictoryScreen\\textbubble_mid.pcx";
	pub const STR_TEXTBUBBLE_TOP: &[u8] = b"Art\\VictoryScreen\\textbubble_top.pcx";
	pub const VICTORY_SCREEN_LEADER_X: [i32; 80] = [
		409, 281, 449, 614, 218, 371, 528, 681, 409, 281, 449, 614, 218, 371, 528, 681, 409, 281,
		449, 614, 218, 371, 528, 681, 409, 281, 449, 614, 218, 371, 528, 681, 409, 281, 449, 614,
		218, 371, 528, 681, 409, 281, 449, 614, 218, 371, 528, 681, 409, 450, 222, 678, 128, 765,
		222, 678, 409, 450, 222, 678, 128, 765, 222, 678, 409, 450, 222, 678, 128, 765, 222, 678,
		409, 281, 449, 614, 218, 371, 528, 681,
	];
	pub const VICTORY_SCREEN_LEADER_Y: [i32; 80] = [
		67, 367, 367, 367, 541, 541, 541, 541, 67, 367, 367, 367, 541, 541, 541, 541, 67, 367, 367,
		367, 541, 541, 541, 541, 67, 367, 367, 367, 541, 541, 541, 541, 67, 367, 367, 367, 541,
		541, 541, 541, 67, 367, 367, 367, 541, 541, 541, 541, 302, 57, 141, 141, 355, 355, 562,
		562, 302, 57, 141, 141, 355, 355, 562, 562, 302, 57, 141, 141, 355, 355, 562, 562, 67, 367,
		367, 367, 541, 541, 541, 541,
	];
}
use source_literals::*;

/// image_strings::victory_screen_pictures, a table no code writes: the
/// kind's picture.
const VICTORY_SCREEN_PICTURES: [civ3_base::literals::Text; 10] = [
	STR_VICTORY_SCREEN_PICTURES_0,
	STR_VICTORY_SCREEN_PICTURES_1,
	STR_VICTORY_SCREEN_PICTURES_2,
	STR_VICTORY_SCREEN_PICTURES_3,
	STR_VICTORY_SCREEN_PICTURES_4,
	STR_VICTORY_SCREEN_PICTURES_5,
	STR_VICTORY_SCREEN_PICTURES_6,
	STR_VICTORY_SCREEN_PICTURES_6,
	STR_VICTORY_SCREEN_PICTURES_6,
	STR_VICTORY_SCREEN_PICTURES_4,
];

const DEFAULT_TEXT_PARAMETER: i32 = -1;
const NO_SHADOW: u32 = 0xffff_ffff;
// The remark's sound, its margin in its bubble, and the close box's place
// on the picture.
const REMARK_SOUND: u32 = 0x13;
const MARGIN: i32 = 0xc;
const CLOSE_X: i32 = 0x3cc;
const CLOSE_Y: i32 = 0xf;
// The remark's times in ms: from its first, which the run sets, to the
// next, at random (0 or 0x200 later); the fade after 0x1400 and its end at
// 0x1800.
const FIRST_AFTER: u32 = 0x600;
const NEXT_AFTER: i32 = 0x1a00;
const FADE_FROM: i32 = 0x1400;
const GONE_AT: i32 = 0x1800;
// Its fade's share a ms (1/1024), the colour that the remark's text fades
// toward (233, 224, 198), drawn while the share is below a half, and the
// surface's default colour that it goes back to (style 0's RGB black).
const FADE_A_MS: f32 = 1.0 / 1024.0;
const RED: f32 = 233.0;
const GREEN: f32 = 224.0;
const BLUE: f32 = 198.0;
const DEFAULT_COLOUR: u32 = 0x8000_0000;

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
			return STR_HAPPY;
		}
		return match kind {
			VictoryScreen::CULTURE | VictoryScreen::DIPLOMATIC => STR_LKISS,
			VictoryScreen::RETIREMENT | VictoryScreen::DEFEAT => STR_LHURT,
			_ => STR_HAPPY,
		};
	}
	if !alive {
		return STR_HURTN;
	}
	if allied {
		return STR_SKISS;
	}
	match kind {
		VictoryScreen::CONQUEST => STR_HURTN,
		VictoryScreen::CULTURE => STR_ILOVE,
		VictoryScreen::DIPLOMATIC => STR_SKISS,
		VictoryScreen::RETIREMENT | VictoryScreen::DEFEAT => STR_SHAPP,
		_ => STR_ANGRY,
	}
}

fn civilopedia_of(cx: &UiCx<'_>, race: i32) -> Vec<u8> {
	scenario::civilization(cx.gs, race)
		.civilopedia
		.view()
		.to_vec()
}

pub(crate) fn in_game(cx: &UiCx<'_>, player: i32) -> bool {
	let id = cx.gs.players[player as usize].id as u32;
	cx.gs.game.active_players & (1u32 << (id & 31)) != 0
}

pub(crate) fn leader_x(kind: i32, slot: u32) -> i32 {
	VICTORY_SCREEN_LEADER_X[(slot + kind as u32 * VictoryScreen::LEADER_SLOTS) as usize]
}

pub(crate) fn leader_y(kind: i32, slot: u32) -> i32 {
	VICTORY_SCREEN_LEADER_Y[(slot + kind as u32 * VictoryScreen::LEADER_SLOTS) as usize]
}

fn draw_at(cx: &mut UiCx<'_>, id: WindowId, sprite: Held<Sprite>, x: i32, y: i32) {
	draw_sprite(cx, sprite.0, SurfaceAt::Form(id), x as u32, y as u32, None);
}

fn draw_tinted(cx: &mut UiCx<'_>, id: WindowId, sprite: Held<Sprite>, x: i32, y: i32, tint: u32) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		lent.draw_translucent(
			civ3_engine::pcx::BufferOwner::es(calls),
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
		divide_error("VictoryScreen::on_redraw");
	}
	r % n
}

/// The remark's bubble, its top, a middle for each of its lines and its
/// bottom, drawn as `draw` does each, then its text.
fn bubble(cx: &mut UiCx<'_>, id: WindowId, draw: impl Fn(&mut UiCx<'_>, Held<Sprite>, i32, i32)) {
	let (top, middle, bottom, x, y, lines) = {
		let screen_data = screen(cx, id);
		(
			screen_data.bubble_top,
			screen_data.bubble_middle,
			screen_data.bubble_bottom,
			screen_data.bubble_x,
			screen_data.bubble_y,
			screen_data.remark_lines,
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
		let screen_data = screen(cx, id);
		(
			screen_data.remark.view().to_vec(),
			screen_data.bubble_x,
			screen_data.bubble_y,
			screen_data.bubble_top,
		)
	};
	let width = cx.es.sprites[top.0].width;
	Buffer::draw_wrapped_at(
		cx,
		SurfaceAt::Form(id),
		Some(&remark),
		x + MARGIN,
		y + MARGIN,
		width - 2 * MARGIN,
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

/// The labels of the speaker `player`'s remark, by the end's kind and its fate.
fn remarks_of(cx: &UiCx<'_>, id: WindowId, player: i32) -> Remarks {
	let mut remarks = Remarks::new();
	let (kind, winner) = (screen(cx, id).kind, screen(cx, id).winner);
	let screen_player = cx.ui.screen_player();
	let who = &cx.gs.players[player as usize];
	if winner == screen_player && kind != VictoryScreen::RETIREMENT {
		// To the screen player's victory.
		if cx.gs.scenario.game_setup.has_alliances() {
			if who.treaties[winner as usize] & Leader::TREATY_LOCKED_ALLIANCE != 0 {
				remarks.add(labels::REMARKS_WINNING_ALLIANCE, 5);
			} else {
				remarks.add(labels::REMARKS_LOSING_ALLIANCE, 5);
			}
			return remarks;
		}
		let alive = in_game(cx, player);
		if alive && (kind == VictoryScreen::CULTURE || kind == VictoryScreen::DIPLOMATIC) {
			remarks.add(labels::REMARKS_PEACEFUL_VICTORY, 10);
			return remarks;
		}
		remarks.add(labels::REMARKS_BEATEN, 10);
		if alive {
			// The pairs' loops count down the kind itself (0x005ceca2,
			// 0x005cecc7): three of the space race's, four of the
			// domination's.
			if kind == VictoryScreen::SPACE_RACE {
				for _ in 0..3 {
					remarks.add(labels::REMARKS_SPACE_RACE, 2);
				}
			} else if kind == VictoryScreen::DOMINATION {
				for _ in 0..4 {
					remarks.add(labels::REMARKS_DOMINATION, 2);
				}
			}
		} else if i32::from(who.destroyed_by) == screen_player {
			for _ in 0..2 {
				remarks.add(labels::REMARKS_ELIMINATED, 4);
			}
			if kind == VictoryScreen::DIPLOMATIC {
				remarks.repeat(labels::REMARK_NEEDED_NO_ALLIES, 8);
			}
			if kind == VictoryScreen::CULTURE {
				remarks.repeat(labels::REMARK_ASSIMILATED, 8);
			}
		} else if cx.gs.players[screen_player as usize].contact[player as usize]
			& Leader::HAS_CONTACT
			== 0
		{
			for _ in 0..2 {
				remarks.add(labels::REMARKS_NEVER_MET, 2);
			}
		}
		return remarks;
	}
	if kind == VictoryScreen::RETIREMENT {
		remarks.add(labels::REMARKS_RETIREMENT, 10);
		if !in_game(cx, player) {
			let pair = if i32::from(who.destroyed_by) == screen_player {
				labels::REMARKS_RETIRED_KILLER
			} else {
				labels::REMARKS_RETIRED_SURVIVOR
			};
			for _ in 0..3 {
				remarks.add(pair, 2);
			}
		}
		return remarks;
	}
	// To the screen player's defeat. The original adds more by the kind of
	// the defeat here (0x005ced8a to 0x005ceea3: a diplomatic, a cultural, a
	// conquest's or a score's), but tests the screen's kind, which is 7 in
	// every defeat (VictoryScreen::show, 0x005ce830), so they never come.
	remarks.add(labels::REMARKS_DEFEAT, 10);
	if !in_game(cx, player) {
		let remark = if i32::from(who.destroyed_by) == screen_player {
			labels::REMARK_KILLED_OFF
		} else {
			labels::REMARK_TOGETHER
		};
		remarks.repeat(remark, 4);
	}
	remarks
}

/// The draw's still at the reading `reading`: the reading until which its
/// remark's part stays the same, from its compares of the reading with the
/// remark's times, all signed (VictoryScreen::on_redraw, 0x005cea75,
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
	let fade = i64::from(screen.last_change.wrapping_add(FADE_FROM as u32) as i32);
	let gone = i64::from(screen.last_change.wrapping_add(GONE_AT as u32) as i32);
	if t >= next {
		// a new remark
		return None;
	}
	let ahead = screen.next_change.wrapping_sub(reading);
	if ahead == NEXT_AFTER as u32 || ahead == NEXT_AFTER as u32 + 0x200 {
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
		let mut rng = Civ3Random::default();
		Window::set_default_focus(cx, id);
		let screen_data = screen_mut(cx, id);
		screen_data.winner = winner;
		screen_data.done = 0;
		rng.state = (cx.gs.scenario.map.seed as u32).wrapping_mul(31);
		rng.step();
		rng.step();
		if winner == cx.ui.screen_player() {
			// The screen player's victory, by the end's kind (Game::EndKind).
			const KINDS: [i32; 9] = [
				VictoryScreen::DOMINATION,
				VictoryScreen::CONQUEST,
				VictoryScreen::CULTURE,
				VictoryScreen::DIPLOMATIC,
				VictoryScreen::SPACE_RACE,
				VictoryScreen::SCORE,
				VictoryScreen::RETIREMENT,
				VictoryScreen::WONDERS,
				VictoryScreen::VICTORY_POINTS,
			];
			if let Some(&k) = KINDS.get(kind as u32 as usize) {
				screen_mut(cx, id).kind = k;
			}
		} else {
			screen_mut(cx, id).kind = if kind == Game::END_RETIREMENT {
				VictoryScreen::RETIREMENT
			} else {
				VictoryScreen::DEFEAT
			};
		}
		VictoryScreen::init(cx, id);
		let delay = rng.draw(0x200) as u32 & 0xffff;
		let first = delay
			.wrapping_add(civ3_core::timer::milliseconds())
			.wrapping_add(FIRST_AFTER);
		let screen_data = screen_mut(cx, id);
		screen_data.next_change = first;
		screen_data.last_change = first;
		window_show(cx, id, 0);
		dispatch::update(cx, id);
		// Until a click or a key ends it.
		let round =
			civ3_window::Round::proven_at(rounds::Proven::VICTORY_SCREEN_SHOW_ROUND.address());
		while screen(cx, id).done == 0 {
			dispatch::redraw(cx, id);
			dispatch::update(cx, id);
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
		let main_screen = cx.ui.console.id;
		Window::set_default_focus(cx, main_screen);
		let screen_data = screen(cx, id);
		let sprites: Vec<Held<Sprite>> = std::iter::once(screen_data.picture)
			.chain(screen_data.leader_pictures)
			.chain(std::iter::once(screen_data.loved))
			.collect();
		for sprite in sprites {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.close(cx.es);
			cx.es.sprites[sprite.0] = lent;
		}
		GraphicWindow::close(cx, id);
	}

	/// Its set-up (0x005cdea0): the form over the whole screen, the kind's
	/// picture and the bubble's three parts read, the leaders but the
	/// barbarians' in their places (the screen player's in place 0, the
	/// others in turn, the winner in place 1 of a defeat's) with their
	/// pictures by their moods, and a culture victory's winner's icon.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		// The surface and the reader, where the original's frame has them.
		let mut surface = Buffer::new(cx);
		let mut reader = TextReader::new();
		VictoryScreen::set_up_with(cx, id, &mut surface, &mut reader);
		reader.destruct();
		surface.destruct(cx);
	}

	fn set_up_with(cx: &mut UiCx<'_>, id: WindowId, surface: &mut Buffer, reader: &mut TextReader) {
		let alliances = cx.gs.scenario.game_setup.has_alliances();
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: sw,
			bottom: sh,
		};
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		screen_mut(cx, id).hovered = -1;
		reader.init(0x400);
		surface.init(cx, sw as u32, sh as u32, 0, 1, 0);
		let resolve = |cx: &mut UiCx<'_>, name: &[u8]| {
			Scenario::resolve(&mut cx.rules(), name, true).to_vec()
		};
		// A picture read, and its size, its height asked first.
		let read = |cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8]| -> (u32, u32) {
			let path = resolve(cx, name);
			surface.load_pcx(cx, &path, None, 0, 0x100, 1);
			match surface.jgl_buffer {
				Some(jgl) => {
					let s = &cx.es.jgl_state.surfaces[jgl];
					(s.width(), s.height())
				}
				None => (0, 0),
			}
		};
		let load = |cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8], sprite: Held<Sprite>| {
			let (w, h) = read(cx, surface, name);
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.extract_private_palette(cx.es, Some(surface), 0, 0, w as i32, h as i32, 1, 1);
			cx.es.sprites[sprite.0] = lent;
		};
		// The key's entry of Text\PediaIcons.txt read: the art's path, or
		// its error, which ends the game. A line past the file's end is
		// empty, where the original resolves the null line and faults.
		let entry_of = |cx: &mut UiCx<'_>, reader: &mut TextReader| -> Option<Vec<u8>> {
			let icons = resolve(cx, STR_PEDIA_ICONS);
			let key = cx.es.temp_str.view().to_vec();
			if !reader.open(cx.es, Some(&icons), Some(&key)) {
				return Some(line_or_empty(reader.read_line()));
			}
			if let Some(path) = cx.gs.extra_icon(&key, 0) {
				return Some(path.to_vec());
			}
			let icons = resolve(cx, STR_PEDIA_ICONS);
			text_param_string(
				cx.es,
				0,
				&icons,
				DEFAULT_TEXT_PARAMETER,
				DEFAULT_TEXT_PARAMETER,
			);
			text_param_string(
				cx.es,
				1,
				&key,
				DEFAULT_TEXT_PARAMETER,
				DEFAULT_TEXT_PARAMETER,
			);
			error_message(cx, STR_PEDIA_ICONS_MISSING_ENTRY, 1);
			None
		};
		let screen_data = screen(cx, id);
		let (picture, top, bottom, middle, kind) = (
			screen_data.picture,
			screen_data.bubble_top,
			screen_data.bubble_bottom,
			screen_data.bubble_middle,
			screen_data.kind,
		);
		load(
			cx,
			surface,
			VICTORY_SCREEN_PICTURES[kind as usize].get(),
			picture,
		);
		load(cx, surface, STR_TEXTBUBBLE_TOP, top);
		load(cx, surface, STR_TEXTBUBBLE_BOT, bottom);
		load(cx, surface, STR_TEXTBUBBLE_MID, middle);
		let screen_data = screen_mut(cx, id);
		screen_data.leaders = [-1; 8];
		screen_data.leader_count = 0;
		// The leaders but the barbarians': the screen player's in place 0,
		// the others in turn, the winner in place 1 of a defeat's.
		let mut next = 1i32;
		for k in 1..Leader::COUNT as i32 {
			let winner = screen(cx, id).winner;
			if next >= VictoryScreen::LEADER_SLOTS as i32 && k >= winner {
				break;
			}
			if k > cx.gs.game.last_player {
				continue;
			}
			let (screen_player, w, kind) = (cx.ui.screen_player(), winner, screen(cx, id).kind);
			let mut slot = next;
			cx.es.temp_str.data_mut()[0] = 0;
			let allied = k != w
				&& alliances
				&& cx.gs.players[w as usize].treaties[k as usize] & Leader::TREATY_LOCKED_ALLIANCE
					!= 0;
			let key = if screen_player == k {
				slot = 0;
				mood_key(kind, true, true, allied)
			} else {
				if kind == VictoryScreen::DEFEAT
					|| (kind == VictoryScreen::RETIREMENT && w != screen_player)
				{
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
				if slot >= VictoryScreen::LEADER_SLOTS as i32 {
					continue;
				}
				next += 1;
			}
			if slot >= VictoryScreen::LEADER_SLOTS as i32 {
				continue;
			}
			let screen_data = screen_mut(cx, id);
			screen_data.leader_count += 1;
			screen_data.leaders[slot as usize] = k;
			let sprite = screen_data.leader_pictures[slot as usize];
			load(cx, surface, &path, sprite);
		}
		if screen(cx, id).kind == VictoryScreen::CULTURE {
			// The winner's civilization's icon, keyed, over the leaders.
			cx.es.temp_str.data_mut()[0] = 0;
			cx.es.temp_str.append(STR_LOVED);
			let winner = screen(cx, id).winner;
			let race = cx.gs.players[winner as usize].race;
			let civilopedia = civilopedia_of(cx, race);
			cx.es.temp_str.append(&civilopedia);
			if let Some(line) = entry_of(cx, reader) {
				let (w, h) = read(cx, surface, &line);
				let loved = screen(cx, id).loved;
				let mut lent = std::mem::take(&mut cx.es.sprites[loved.0]);
				lent.extract_range_private_palette(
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

	/// `void on_redraw()`, slot 0x58 (0x005cea10): the picture and the
	/// leaders, a culture victory's icon over each leader in the game; then
	/// by the time a new remark (its speaker, a run of draws thrown away,
	/// the next one's time, its bubble over the speaker and its sound), the
	/// remark fading, or the remark shown; and the close box.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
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
		for k in 0..VictoryScreen::LEADER_SLOTS {
			let screen_data = screen(cx, id);
			let p = screen_data.leaders[k as usize];
			if p <= -1 {
				continue;
			}
			let (sprite, loved) = (screen_data.leader_pictures[k as usize], screen_data.loved);
			draw_at(
				cx,
				id,
				sprite,
				leader_x(kind, k) + left,
				leader_y(kind, k) + top,
			);
			if kind == VictoryScreen::CULTURE && k > 0 && in_game(cx, p) {
				let (x, y) = (
					leader_x(VictoryScreen::CULTURE, k) + left,
					leader_y(VictoryScreen::CULTURE, k) + top,
				);
				draw_at(cx, id, loved, x, y);
			}
		}
		let now = civ3_core::timer::milliseconds() as i32;
		let (last_change, next_change) = {
			let screen_data = screen(cx, id);
			(screen_data.last_change, screen_data.next_change)
		};
		if now >= next_change as i32 {
			// A new remark: its speaker (any leader but the screen player's
			// place), a run of draws thrown away, the next one's time.
			let count = screen(cx, id).leader_count;
			let speaker = rand_mod(cx, count - 1) + 1;
			let screen_data = screen_mut(cx, id);
			screen_data.speaker = speaker;
			screen_data.last_change = screen_data.next_change;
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
			let screen_data = screen_mut(cx, id);
			screen_data.remark.data_mut()[0] = 0;
			screen_data.next_change = late
				.wrapping_add(now as u32)
				.wrapping_add(NEXT_AFTER as u32);
			let speaker_player = screen_data.leaders[screen_data.speaker as usize];
			let r = remarks_of(cx, id, speaker_player);
			let n = r.n;
			let at_label = r.at[rand_mod(cx, n) as usize];
			let text = civ3_game::state::labels::get(cx.gs, cx.es, at_label)
				.unwrap_or_default()
				.to_vec();
			screen_mut(cx, id).remark.append(&text);
			let (remark, bubble_top, bubble_middle, bubble_bottom) = {
				let screen_data = screen(cx, id);
				(
					screen_data.remark.view().to_vec(),
					screen_data.bubble_top,
					screen_data.bubble_middle,
					screen_data.bubble_bottom,
				)
			};
			let top_width = cx.es.sprites[bubble_top.0].width;
			Buffer::wrap(cx, at, Some(&remark), top_width - 2 * MARGIN, None, None);
			// The bubble over the speaker, centred on its place, but not
			// above the screen's top.
			let lines = at.get(cx).lines as i32;
			let height = cx.es.sprites[bubble_middle.0].height * lines
				+ cx.es.sprites[bubble_bottom.0].height
				+ cx.es.sprites[bubble_top.0].height;
			let speaker = screen(cx, id).speaker as u32;
			let y = leader_y(kind, speaker) - height / 2 + top;
			let x = leader_x(kind, speaker) - top_width / 2 + left;
			let screen_data = screen_mut(cx, id);
			screen_data.remark_lines = lines;
			screen_data.bubble_y = if y < 0 { 0 } else { y };
			screen_data.bubble_x = x;
			bubble(cx, id, |cx, sprite, x, y| draw_at(cx, id, sprite, x, y));
			play_civ_sound(&mut cx.rules(), REMARK_SOUND);
			draw_remark(cx, id);
		} else if now > last_change.wrapping_add(FADE_FROM as u32) as i32 {
			if now < last_change.wrapping_add(GONE_AT as u32) as i32 {
				// The bubble fades out, and its text from its colour toward
				// the background's while the bubble's share is above a half.
				let faded =
					(f64::from(now - last_change as i32 - FADE_FROM) * f64::from(FADE_A_MS)) as f32;
				let tint = ((1.0 - f64::from(faded)) as f32).to_bits();
				bubble(cx, id, |cx, sprite, x, y| {
					draw_tinted(cx, id, sprite, x, y, tint)
				});
				if f64::from(faded) < 0.5 {
					let r = ftol(f64::from(faded) * f64::from(RED)) as u32 & 0xff;
					let g = ftol(f64::from(faded) * f64::from(GREEN)) as u32 & 0xff;
					let b = ftol(f64::from(faded) * f64::from(BLUE)) as u32 & 0xff;
					// An RGB colour (bit 31) of the display's format.
					let colour = ((r >> 3 | 0xffe0_0000) << 5 | g >> 3) << 5 | b >> 3;
					at.get(cx).set_text_color(colour, NO_SHADOW, 2, 2);
					draw_remark(cx, id);
					at.get(cx).set_text_color(DEFAULT_COLOUR, NO_SHADOW, 2, 2);
				}
			}
		} else if now > last_change as i32 {
			bubble(cx, id, |cx, sprite, x, y| draw_at(cx, id, sprite, x, y));
			draw_remark(cx, id);
		}
		let hovered = screen(cx, id).hovered;
		let r#box = cx.ui.exit_x_sprites[usize::from(hovered == VictoryScreen::CLOSE_BOX)];
		draw_at(cx, id, Held(r#box), left + CLOSE_X, top + CLOSE_Y);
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
