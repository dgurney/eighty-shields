//! The main screen's revolutions, the offer of each government a new tech
//! allows and the person's request of a revolution.

use civ3_base::literals::source as literals;
use civ3_engine::flc::SpriteRef;
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::player::player_names::leader_title;
use civ3_game::state::scenario;

use crate::advisor_tree::TechTree;
use crate::choice_grid::ChoiceGridState;
use crate::civilopedia::Civilopedia;
use crate::controls::choice_grid::popup_picture_set;
use crate::dispatch;
use crate::main::main_screen::frame_popup;
use crate::main_screen::MainScreen;
use crate::popup::Popup;
use crate::popup::popup::get_popup_form;
use crate::state::UiCx;

mod source_literals {
	pub const STR_ALREADY_REVOLTING: &[u8] = b"ALREADYREVOLTING";
	pub const STR_CONFIRM_REVOLUTION: &[u8] = b"CONFIRMREVOLUTION";
	pub const STR_REVOLUTION_NOT_AVAILABLE: &[u8] = b"REVOLUTIONNOTAVAILABLE";
}

const NONE: u32 = 0xffff_ffff;
/// The civilopedia's kind of a government's link.
const LINK_GOVERNMENT: i32 = 4;
/// The network's pending message (the mp object's 0x2064 on) of a new
/// government.
const PENDING_GOVERNMENT: u32 = 0x40;

/// A tech's icon (tech_icons, the tech tree's), which the tree's start-up
/// loads for each tech.
pub(crate) fn tech_icon(cx: &UiCx<'_>, tech: i32) -> SpriteRef {
	let tree = cx.ui.tech_tree.id;
	cx.ui
		.windows
		.part::<TechTree>(tree)
		.icons
		.as_ref()
		.expect("the techs' icons, which the tech tree loads")[tech as usize]
}

/// The popup's picture: `picture`, kept in the popup unless it has one of
/// its own, with its grid's id `id`.
pub(crate) fn show_picture(cx: &mut UiCx<'_>, popup: WindowId, picture: SpriteRef, id: i32) {
	let grid = Popup::choices(cx, popup);
	let count = ChoiceGridState::of(&cx.ui.windows, grid)
		.pictures
		.list
		.count;
	cx.ui.windows.part_mut::<Popup>(popup).unknown_13d8 =
		if count == 0 { Some(picture) } else { None };
	popup_picture_set(cx, grid, Some(picture), None, id);
}

/// Not to be shown in a network game's AI turn.
fn popup_flag(cx: &UiCx<'_>) -> u32 {
	if is_multiplayer(cx.gs) {
		Popup::NOT_NOW
	} else {
		0
	}
}

impl MainScreen {
	/// Outside a network game (where it is a pending message), for each
	/// government the tech allows: the offer of a revolution
	/// (NEW_GOVERNMENT_AVAILABLE) with its civilopedia entry, until it is
	/// answered; the second answer starts one.
	pub fn new_government_available(cx: &mut UiCx<'_>, id: WindowId, tech: i32) {
		let popup = get_popup_form(cx);
		if is_multiplayer(cx.gs) {
			let owner = &mut cx.gs.mp_object;
			owner.deferred_popup = PENDING_GOVERNMENT;
			owner.deferred_args[0] = tech;
			owner.deferred_args[1..4].fill(NONE as i32);
			return;
		}
		// The offers' popups pump messages, so the count is read anew for
		// each government, as the original's loop does.
		let mut g = 0;
		while g < cx.gs.scenario.government_count {
			if is_multiplayer(cx.gs) {
				return;
			}
			if scenario::government(cx.gs, g).required_tech == tech {
				MainScreen::offer_government(cx, id, popup, tech, g);
			}
			g += 1;
		}
	}

	/// The offer of a revolution to government `g`, which `tech` allows,
	/// on the game's popup, shown again after each first answer, which
	/// opens the government's civilopedia entry; the second answer starts
	/// the revolution.
	fn offer_government(cx: &mut UiCx<'_>, id: WindowId, popup: WindowId, tech: i32, g: i32) {
		let who = |cx: &UiCx<'_>| cx.ui.windows.part::<MainScreen>(id).screen_player;
		let player = who(cx);
		let gov = cx.gs.players[player as usize].government;
		let gender = Player::leader_gender(cx.gs, player);
		let title = leader_title(&mut cx.rules(), gov, gender).to_vec();
		text_param_string(cx.es, 0, &title, NONE as i32, NONE as i32);
		let own = cx.gs.players[who(cx) as usize].government;
		let own_name = scenario::government(cx.gs, own).name.view().to_vec();
		text_param_string(cx.es, 2, &own_name, NONE as i32, NONE as i32);
		let name = scenario::government(cx.gs, g).name.view().to_vec();
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::linked_entry(cx.ui, pedia, g, LINK_GOVERNMENT);
		text_param_link(cx.es, 0, &name, link);
		let script = cx.ui.script_path.view().to_vec();
		dispatch::set_script_text(
			cx,
			popup,
			&script,
			literals::STR_NEW_GOVERNMENT_AVAILABLE,
			-1,
			None,
			0,
			None,
		);
		let icon = tech_icon(cx, tech);
		show_picture(cx, popup, icon, tech);
		let answer = loop {
			let answer = Popup::show(cx, popup, 0, None);
			if answer != 0 {
				break answer;
			}
			let entry = scenario::government(cx.gs, g).civilopedia.view().to_vec();
			Civilopedia::open_entry(cx, pedia, &entry, 1);
		};
		if answer == 1 {
			let player = who(cx);
			Player::start_revolution(&mut cx.rules(), player);
		}
	}

	/// The screen player's request of a revolution: none in anarchy
	/// (ALREADYREVOLTING), none with no government but its own to go to
	/// (REVOLUTIONNOTAVAILABLE, counting the governments but anarchy whose
	/// tech it knows, its own among them), else confirmed on a popup on the
	/// stack, through the network in a network game. The popup's text is
	/// set through its vtable's slot, read from the vtable the original
	/// stores.
	pub fn confirm_revolution(cx: &mut UiCx<'_>, id: WindowId) {
		let who = cx.ui.windows.part::<MainScreen>(id).screen_player;
		let popup = get_popup_form(cx);
		let transition = cx.gs.scenario.transition_government;
		if transition == cx.gs.players[who as usize].government {
			let noun = Player::civ_noun(&mut cx.rules(), who);
			text_param_string(cx.es, 0, &noun, -1, -1);
			let flag = popup_flag(cx);
			let script = cx.ui.script_path.view().to_vec();
			Popup::form_set_text(
				cx,
				popup,
				&script,
				source_literals::STR_ALREADY_REVOLTING,
				NONE as i32,
				None,
				flag,
				None,
			);
			Popup::show(cx, popup, 0, None);
			return;
		}
		let open = (0..cx.gs.scenario.government_count)
			.filter(|&g| {
				g != transition
					&& Player::has_tech(cx.gs, who, scenario::government(cx.gs, g).required_tech)
			})
			.count();
		if open <= 1 {
			let flag = popup_flag(cx);
			let script = cx.ui.script_path.view().to_vec();
			dispatch::set_script_text(
				cx,
				popup,
				&script,
				source_literals::STR_REVOLUTION_NOT_AVAILABLE,
				-1,
				None,
				flag,
				None,
			);
			Popup::show(cx, popup, 0, None);
			return;
		}
		frame_popup(cx, |cx, local| {
			crate::net::popup_text::set_base_script_text(
				cx,
				local,
				source_literals::STR_CONFIRM_REVOLUTION,
				0,
			);
			if Popup::show(cx, local, 0, None) == 0 {
				if is_multiplayer(cx.gs) {
					crate::net::senders::start_revolution(cx, who);
				} else {
					Player::start_revolution(&mut cx.rules(), who);
				}
			}
		});
	}
}
