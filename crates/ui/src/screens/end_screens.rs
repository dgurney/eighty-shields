//! The end of a game's screens, as the game's end shows them in turn: the
//! victory screen, the replay, the demographics, the victory status and the
//! Historical Ranking; the high scores and their Hall of Fame; a campaign's
//! win and its screen. The victory screen and the ranking are windows of
//! the end's frame, and the victory screen's run: its close box, its keys
//! and its deleting destructors.

use civ3_base::FixedString;
use civ3_base::literals::source::str_mouseoverleft;
use civ3_base::x86::ftol;
use civ3_engine::audio::SoundProxy;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::game::Game;
use civ3_game::hall_of_fame::CampaignRecord;
use civ3_game::save::hall_of_fame::scores_write;

use crate::advisor_demographics::Demographics;
use crate::dispatch;
use crate::end_screens::{RankView, VictoryScreen};
use crate::hall_of_fame_screen::{CampaignScreen, HallOfFame};
use crate::main_screen::MainScreen;
use crate::replay_screen::ReplayScreen;
use crate::state::UiCx;
use crate::victory_status::VictoryStatus;

/// Game::flags of a game of victory points, whose score is its points.
const point_games: u32 = 0x26000;
/// The preferences' bit of the music's fade.
const prefs_fade_music: u32 = 0x1;
/// The set-up's kind of a scenario's own rules.
const setup_own_rules: u8 = 2;
const fade_ms: u32 = 2000;

/// The Historical Ranking, a window of the end's frame, where the original
/// has it, run until it closes.
fn show_rank_view(cx: &mut UiCx<'_>) {
	let view = cx.ui.windows.make::<RankView>(cx.es).id;
	RankView::construct(cx, view);
	RankView::show(cx, view);
	RankView::destruct(cx, view);
	cx.ui.windows.free(cx.es, view);
}

/// A campaign's win, where the screen player won the game of a campaign's
/// scenario: its entry of the record, the movie of all of them won, and
/// the Campaigns screen.
fn add_campaign_win(cx: &mut UiCx<'_>) {
	let screen = cx.ui.screen_player();
	let game = &cx.gs.game;
	if screen != game.winner || game.end_kind == Game::end_retirement {
		return;
	}
	let campaign = cx.gs.scenario.game_setup.unknown_1b94;
	if campaign == 0 {
		return;
	}
	let mut name = FixedString::<0x104>::new();
	let file = cx.gs.scenario.file.view();
	let basename = match file.iter().rposition(|&b| b == b'\\') {
		Some(slash) => &file[slash + 1..],
		None => file,
	};
	name.assign(basename);
	if let Some(dot) = basename.iter().rposition(|&b| b == b'.') {
		name.data_mut()[dot] = 0;
	}
	let p = &cx.gs.players[screen as usize];
	let score = if cx.gs.game.flags & point_games != 0 {
		p.victory_points[0]
	} else {
		ftol(f64::from(p.score.get()))
	};
	let (race, difficulty) = (p.race, p.difficulty);
	let end_kind = cx.gs.game.end_kind;
	if !CampaignRecord::add(
		&mut cx.rules(),
		campaign,
		name.view(),
		race,
		score,
		difficulty,
		end_kind,
		race,
	) {
		return;
	}
	if CampaignRecord::all_won(&mut cx.rules()) {
		let main_screen = cx.ui.main_screen.id;
		MainScreen::victory_movie(cx, main_screen, 0);
	}
	let campaigns = cx.ui.campaign_screen.id;
	CampaignScreen::show(cx, campaigns, 0);
}

/// Whether (x, y) is in the screen's close box, top right of its picture,
/// the box's rectangle into `rect`.
fn in_close_box(cx: &UiCx<'_>, id: WindowId, rect: &mut UiRect, x: i32, y: i32) -> bool {
	let picture = cx.ui.windows.part::<VictoryScreen>(id).picture.0;
	let (width, height) = {
		let p = &cx.es.sprites[picture];
		(p.width, p.height)
	};
	let top = (cx.gs.scenario.screen_height - height) / 2 + 0xf;
	let left = (cx.gs.scenario.screen_width - width) / 2 + 0x3cc;
	rect.left = left;
	rect.top = top;
	rect.right = left + 0x2a;
	rect.bottom = top + 0x2a;
	let (x, y) = (x as u32 as i32, y as u32 as i32);
	x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom
}

/// The screens of a game's end of `kind` won by `winner`, in the end's
/// order, each run until it closes; then the high scores written and shown
/// where the game has its own rules, a campaign's win added, and the music
/// faded.
pub fn end_screens_show(cx: &mut UiCx<'_>, kind: i32, winner: i32) {
	// The victory screen, a window of the end's frame, where the original
	// has it; its destructor (0x004f1990) ends the end.
	let screen = cx.ui.windows.make::<VictoryScreen>(cx.es).id;
	VictoryScreen::construct(cx, screen);
	VictoryScreen::show(cx, screen, kind, winner);
	let replay = cx.ui.replay_screen.id;
	ReplayScreen::show(cx, replay);
	let demographics = cx.ui.demographics.id;
	Demographics::show(cx, demographics);
	let status = cx.ui.victory_status.id;
	VictoryStatus::show(cx, status);
	if cx.gs.scenario.game_setup.unknown_1a72 == 0 {
		show_rank_view(cx);
	}

	if !Game::has_setup_kind(cx.gs, setup_own_rules) {
		let game = &cx.gs.game;
		let won = game.winner == cx.ui.screen_player() && game.end_kind != Game::end_retirement;
		let end_kind = game.end_kind;
		scores_write(&mut cx.rules(), end_kind, i32::from(won));
		let hall = cx.ui.hall_of_fame.id;
		HallOfFame::show(cx, hall);
	}
	add_campaign_win(cx);
	if cx.gs.new_game.preferences & prefs_fade_music != 0 {
		let (menu, credits) = (cx.gs.menu_music, cx.gs.credits_music);
		SoundProxy::fade_out(cx.es, menu, fade_ms);
		SoundProxy::fade_out(cx.es, credits, fade_ms);
	}
	VictoryScreen::destruct(cx, screen);
	cx.ui.windows.free(cx.es, screen);
}

impl VictoryScreen {
	/// The mouse (its slot 0x6c): the close box lit under it, with the
	/// feedback's sound, and the screen refreshed where that changes.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let mut rect = UiRect::default();
		if in_close_box(cx, id, &mut rect, x, y) {
			if cx.ui.windows.part::<VictoryScreen>(id).hovered == VictoryScreen::close_box {
				return;
			}
			if feedback_on(cx.es) != 0 {
				feedback_play(str_mouseoverleft.get());
			}
			cx.ui.windows.part_mut::<VictoryScreen>(id).hovered = VictoryScreen::close_box;
		} else {
			if cx.ui.windows.part::<VictoryScreen>(id).hovered == -1 {
				return;
			}
			cx.ui.windows.part_mut::<VictoryScreen>(id).hovered = -1;
		}
		dispatch::refresh(cx, id);
	}

	/// A click (its slot 0x78): in the close box, its sound and the screen
	/// done.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let mut rect = UiRect::default();
		if !in_close_box(cx, id, &mut rect, x, y) {
			return;
		}
		civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), 1);
		cx.ui.windows.part_mut::<VictoryScreen>(id).done = 1;
	}

	/// A key (its slot 0x8c): Return the next remark now, Escape the screen
	/// done with its sound. 0.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: u32) -> i32 {
		if key == 0xd {
			cx.ui.windows.part_mut::<VictoryScreen>(id).next_change =
				civ3_core::timer::milliseconds();
		} else if key == 0x1b {
			civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), 1);
			cx.ui.windows.part_mut::<VictoryScreen>(id).done = 1;
		}
		0
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its scalar deleting
	/// destructor.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		VictoryScreen::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable,
	/// whose `this` is 0x274 into the form.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		VictoryScreen::delete_instance(cx, id, flags);
	}
}
