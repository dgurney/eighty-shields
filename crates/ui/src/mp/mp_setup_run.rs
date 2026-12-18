//! The setup screen's reset and run from the main menu, its set-up, art
//! and pickers' choices.

use civ3_base::literals::source::{STR_CIVILOPEDIA_DESCRIPTION_BOX, STR_ELLIPSIS, STR_NONE};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::biq::civilization::GameRace;
use civ3_game::biq::world_size::WorldSize;
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::scenario::Scenario;

use crate::controls::FlatButton;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::GraphicWindow;
use crate::libs::gamespy;
use crate::mp::{
	clear_choices, copy_cut, cut, label, local_slot, picker_field_font, read_art, release_sprite,
	seek_rows, session, set_font, set_images, set_screen_text, text_width,
};
use crate::mp_joining::ConnectionWindow;
use crate::mp_setup_screen::{NetSetupComboBox, NetSetupWindow};
use crate::net::layer_state::layer_local_id;
use crate::net::mp_setup;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::popup::popup_reset::close_popups;
use crate::popup::{BasePopup, GamePopup};
use crate::scroll_bar::ScrollBar;
use crate::source_literals::{STR_LOBBY_BUTTONS, STR_MP_CONNECT_FAILED};
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::windows::Held;

const STR_ESPIONAGE_PARTS2: &[u8] = b"art\\Espionage\\x_espionage parts2.pcx";
const STR_MP_SETUP_BACKGROUND: &[u8] = b"art\\Multiplayer\\x_setup background.pcx";

/// A choice added to a picker of the screen.
fn add(cx: &mut UiCx<'_>, picker: ComboBoxRef, text: &[u8], id: i32) {
	ComboBox::add_item(cx, picker, Some(text), id);
}

/// The local player's row marked (`own_row`), as the run and the reset
/// place it, mp_local_player_slot asked twice, inlined: nothing where the
/// first finds none or the slot is none.
fn place_own_row(cx: &mut UiCx<'_>, id: WindowId) {
	let slot = if cx.gs.mp_peer.use_network_player_id == 0 {
		cx.ui.screen_player()
	} else {
		let local = layer_local_id(cx);
		let mut slot = 0;
		for k in 1..=mp_player::MACHINES as i32 {
			if slot != 0 {
				break;
			}
			if cx.ui.net.record(k as u32).id == local {
				slot = k;
			}
		}
		if slot == 0 {
			return;
		}
		slot
	};
	if slot <= 0 {
		return;
	}
	let row = local_slot(cx);
	session(cx, id).own_row = UiRect {
		left: 0x3c9,
		top: 0x56 + NetSetupWindow::ROW_HEIGHT * row,
		right: 0x3e1,
		bottom: 0x56 + NetSetupWindow::ROW_HEIGHT * row + 0x17,
	};
}

/// The host's ready buttons, the second to the eighth, with the ready
/// sprites, made closed.
fn make_ready_buttons(cx: &mut UiCx<'_>, id: WindowId) {
	for k in 1..8 {
		let (button, sprites) = {
			let session_data = session(cx, id);
			(
				session_data.ready_buttons[k as usize].id,
				session_data.ready_sprites,
			)
		};
		FlatButton::create_button(
			cx,
			button,
			None,
			k,
			0x3a7,
			0x9c + NetSetupWindow::ROW_HEIGHT * (k - 1),
			0x18,
			0x17,
			Some(id),
			0,
		);
		set_images(cx, button, sprites.map(|s| s.0));
		dispatch::hide(cx, button);
	}
}

impl NetSetupWindow {
	/// Its art (0x00485a90): the background, the ready buttons' and others'
	/// images, and Game Limits' from the Civilopedia's description box, read
	/// into a surface where the original's frame has it.
	pub fn initialize_art(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		read_art(cx, &mut surface, STR_MP_SETUP_BACKGROUND, 2);
		let (mut width, mut height) = (0, 0);
		if let Some(jgl) = surface.jgl_buffer {
			height = cx.es.jgl_state.surfaces[jgl].height() as i32;
			if let Some(jgl) = surface.jgl_buffer {
				width = cx.es.jgl_state.surfaces[jgl].width() as i32;
			}
		}
		let (background, ready, ready_marks, player_numbers, limits) = {
			let session_data = session(cx, id);
			(
				session_data.background,
				session_data.ready_sprites,
				session_data.ready_mark_sprites,
				session_data.player_number_sprites,
				session_data.limits_sprites,
			)
		};
		cut(cx, &surface, background, 0, 0, width, height);
		surface.close(cx.es);
		read_art(cx, &mut surface, STR_LOBBY_BUTTONS, 2);
		let cut_at = |cx: &mut UiCx<'_>, sprite: Held<_>, x: i32, y: i32| {
			cut(cx, &surface, sprite, x, y, 0x18, 0x17);
		};
		cut_at(cx, ready[0], 0, 0xbc);
		cut_at(cx, ready[1], 0, 0xec);
		cut_at(cx, ready[2], 0x19, 0xec);
		cut_at(cx, ready_marks[0], 0, 0xbc);
		cut_at(cx, ready_marks[1], 0, 0xd4);
		cut_at(cx, ready_marks[2], 0x19, 0xd4);
		cut_at(cx, player_numbers[0], 0, 0xbc);
		surface.close(cx.es);
		read_art(cx, &mut surface, STR_ESPIONAGE_PARTS2, 2);
		cut(cx, &surface, player_numbers[2], 0, 0, 0x18, 0x17);
		cut(cx, &surface, player_numbers[1], 0, 0x19, 0x18, 0x17);
		read_art(cx, &mut surface, STR_CIVILOPEDIA_DESCRIPTION_BOX, 1);
		for (k, sprite) in limits.into_iter().enumerate() {
			copy_cut(cx, &mut surface, sprite, 1 + 0x67 * k as i32, 1, 0x66, 0x11);
		}
		surface.close(cx.es);
		surface.destruct(cx);
	}

	/// The local player's row's mark (0x00486650).
	pub fn place_own_row(cx: &mut UiCx<'_>, id: WindowId) {
		place_own_row(cx, id);
	}

	/// The host's ready buttons (0x004865d0).
	pub fn make_ready_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		if is_multiplayer_host(cx.gs) {
			make_ready_buttons(cx, id);
		}
	}

	/// Random is the old roster's length and may now be a real choice.
	/// On joining, other slots can already have the host's new IDs.
	pub(crate) fn change_roster(cx: &mut UiCx<'_>, id: WindowId, previous: i32) {
		let count = cx.gs.scenario.civilization_count;
		if previous.max(count) <= GameRace::LEGACY_LIMIT {
			return;
		}
		let local = local_slot(cx);
		let host = is_multiplayer_host(cx.gs);
		for slot in 1..=mp_player::MACHINES {
			if (host || slot as i32 == local) && cx.ui.net.record(slot).civ >= previous.min(count) {
				cx.ui.net.record_mut(slot).civ = count;
				session(cx, id).set_owes_record(slot as usize);
			}
		}
		NetSetupWindow::initialize_civ_combo_boxes(cx, id);
	}

	/// The civilizations' pickers' choices (0x0048f5c0): every
	/// civilization's noun, random's last, the random one chosen.
	pub fn initialize_civ_combo_boxes(cx: &mut UiCx<'_>, id: WindowId) {
		for k in 0..8 {
			let slot = session(cx, id).civs[k as usize].picker;
			clear_choices(cx, slot);
			cx.es.temp_str.data_mut()[0] = 0;
			let mut civ = 1;
			while civ < cx.gs.scenario.civilization_count {
				let noun = {
					let record = civ3_game::state::scenario::civilization(cx.gs, civ).clone();
					record.noun(cx.es).to_vec()
				};
				let session_data = session(cx, id);
				session_data.text.data_mut()[0] = 0;
				session_data.text.assign(&noun);
				let text = session_data.text.view().to_vec();
				add(cx, slot, &text, civ);
				civ += 1;
			}
			let random = label(cx, 0x478);
			let text = set_screen_text(cx, id, &random);
			add(cx, slot, &text, civ);
			ComboBox::init(
				cx,
				slot,
				0x2ae,
				0x78 + NetSetupWindow::ROW_HEIGHT * k,
				0xea,
				0x12c,
				Some(id),
				0,
			);
			picker_field_font(cx, slot, 0xe);
			NetSetupComboBox::set_id(&mut cx.ui.windows, slot, NetSetupComboBox::FIRST_CIV + k);
			// The rows' cursor on random's (the civilizations' count),
			// inlined.
			let count = cx.gs.scenario.civilization_count;
			seek_rows(cx, slot, count);
			ComboBox::show(cx, slot);
			let count = cx.gs.scenario.civilization_count;
			ComboBox::set_selected_id(cx, slot, count);
		}
	}

	fn fill_world_sizes(cx: &mut UiCx<'_>, id: WindowId) {
		let slot = session(cx, id).settings[NetSetupComboBox::WORLD_SIZE as usize].picker;
		for k in 0..cx.gs.scenario.size_choices() {
			let name =
				civ3_game::state::scenario::record(cx.gs.scenario.world_sizes.as_deref(), k).name;
			let text = set_screen_text(cx, id, name.view());
			add(cx, slot, &text, WorldSize::choice(k));
		}
		let random = label(cx, 0x884);
		let text = set_screen_text(cx, id, &random);
		add(cx, slot, &text, WorldSize::RANDOM);
	}

	pub(crate) fn refresh_world_sizes(cx: &mut UiCx<'_>, id: WindowId) {
		let slot = session(cx, id).settings[NetSetupComboBox::WORLD_SIZE as usize].picker;
		let drop = cx.ui.windows.pickers[slot].picker.list_box.id;
		let rows = cx
			.ui
			.windows
			.part::<crate::list_box::ListBoxBase>(drop)
			.rows
			.list
			.count;
		let count = cx.gs.scenario.size_choices();
		if count == WorldSize::LEGACY_COUNT && rows <= WorldSize::LEGACY_COUNT + 1 {
			return;
		}
		clear_choices(cx, slot);
		Self::fill_world_sizes(cx, id);
		let size = &mut cx.ui.net.mp_setup.world_size;
		if *size > count {
			*size = WorldSize::RANDOM;
		}
		let choice = *size;
		ComboBox::set_selected_id(cx, slot, choice);
	}

	/// The game's settings' pickers' choices (0x0048ac90), with the players'
	/// and the defaults.
	pub fn initialize_combo_boxes(cx: &mut UiCx<'_>, id: WindowId) {
		let setting = |cx: &mut UiCx<'_>, k: i32| session(cx, id).settings[k as usize].picker;
		for k in 0..11 {
			let slot = setting(cx, k);
			clear_choices(cx, slot);
		}
		let add_label = |cx: &mut UiCx<'_>, k: i32, offset: u32, choice: i32| {
			let text = label(cx, offset);
			let text = set_screen_text(cx, id, &text);
			let slot = setting(cx, k);
			add(cx, slot, &text, choice);
		};
		// The game's types: Simultaneous Moves, Turn Based, Hotseat and Play
		// By Email, their ids those of mp_game_type (2 left out).
		for choice in 0..5 {
			if choice != 2 {
				add_label(
					cx,
					NetSetupComboBox::GAME_TYPE,
					0x1e8 + 4 * choice as u32,
					choice,
				);
			}
		}
		for choice in 0..4 {
			add_label(
				cx,
				NetSetupComboBox::GAME_MODE,
				0x198 + 4 * choice as u32,
				choice,
			);
		}
		for choice in 0..3 {
			add_label(
				cx,
				NetSetupComboBox::TURN_TIMER,
				0xc4 + 4 * choice as u32,
				choice,
			);
		}
		if cx.ui.net.mp_setup.game_type != mp_setup::TURNLESS {
			add_label(cx, NetSetupComboBox::TURN_TIMER, 0x1e0, 3);
		}
		Self::fill_world_sizes(cx, id);
		for k in -1..=4i32 {
			let offset = if k == 4 {
				0x884
			} else {
				0x81c_u32.wrapping_add(4u32.wrapping_mul(k as u32))
			};
			add_label(cx, NetSetupComboBox::BARBARIANS, offset, k + 1);
		}
		for k in 0..=3 {
			let offset = if k == 3 { 0x884 } else { 0x844 - 4 * k as u32 };
			add_label(cx, NetSetupComboBox::LAND_MASS, offset, k);
		}
		for k in 0..=3 {
			let offset = if k == 3 { 0x884 } else { 0x830 + 4 * k as u32 };
			add_label(cx, NetSetupComboBox::WATER, offset, k);
		}
		for k in 0..=3 {
			let offset = if k == 3 { 0x884 } else { 0x84c + 4 * k as u32 };
			add_label(cx, NetSetupComboBox::CLIMATE, offset, k);
		}
		for k in 0..=3 {
			let offset = if k == 3 { 0x884 } else { 0x864 - 4 * k as u32 };
			add_label(cx, NetSetupComboBox::TEMPERATURE, offset, k);
		}
		for k in 0..=3 {
			let offset = if k == 3 { 0x884 } else { 0x86c + 4 * k as u32 };
			add_label(cx, NetSetupComboBox::AGE, offset, k);
		}
		// The scenario's difficulties, by their records' names.
		let mut k = 0;
		while k < cx.gs.scenario.difficulty_count {
			let name = civ3_game::state::scenario::difficulty(cx.gs, k)
				.name
				.view()
				.to_vec();
			let text = set_screen_text(cx, id, &name);
			let slot = setting(cx, NetSetupComboBox::DIFFICULTY);
			add(cx, slot, &text, k);
			k += 1;
		}
		for k in 0..11 {
			let slot = setting(cx, k);
			ComboBox::init(cx, slot, 0x2c, 0xaa + 0x2d * k, 0x112, 0x96, Some(id), 0);
			picker_field_font(cx, slot, 0xe);
			NetSetupComboBox::set_id(&mut cx.ui.windows, slot, k);
			ComboBox::show(cx, slot);
		}
		NetSetupWindow::reinitialize_player_combo_boxes(cx, id);
		const CHOSEN: [i32; 11] = [0, 0, 1, 2, 1, 1, 1, 1, 1, 1, 2];
		for (k, choice) in CHOSEN.into_iter().enumerate() {
			let slot = setting(cx, k as i32);
			ComboBox::set_selected_id(cx, slot, choice);
		}
	}

	/// The players' slots' pickers' choices (0x0048b340, whose argument
	/// nothing reads): open, closed, the AI, and in a hotseat or e-mail game
	/// the record's leader or "Add Human Player".
	pub fn reinitialize_player_combo_boxes(cx: &mut UiCx<'_>, id: WindowId) {
		// Whether the name fits the field with the ellipsis after it.
		let fits = |cx: &mut UiCx<'_>| {
			let room = 0xfb - text_width(cx, id, STR_ELLIPSIS);
			let text = session(cx, id).text;
			text_width(cx, id, text.view()) <= room
		};
		let kind = cx.ui.net.mp_setup.game_type;
		for k in 0..8 {
			let slot = session(cx, id).players[k as usize].picker;
			clear_choices(cx, slot);
			for (offset, choice) in [
				(0x18c, mp_player::OPEN),
				(0x190, mp_player::CLOSED),
				(0x1e4, mp_player::AI),
			] {
				let text = label(cx, offset);
				let text = set_screen_text(cx, id, &text);
				add(cx, slot, &text, choice);
			}
			if kind == 3 || kind == 4 {
				session(cx, id).text.data_mut()[0] = 0;
				let name = cx.ui.net.record(k as u32 + 1).name;
				if !name.is_empty() {
					// The leader's name, cut to fit with the ellipsis.
					session(cx, id).text.assign(name.view());
					if !fits(cx) {
						if !fits(cx) {
							loop {
								let session_data = session(cx, id);
								let length = session_data.text.size();
								session_data.text.data_mut()[length - 1] = 0;
								if fits(cx) {
									break;
								}
							}
						}
						session(cx, id).text.append(STR_ELLIPSIS);
					}
				} else {
					let text = label(cx, 0xa8);
					session(cx, id).text.assign(&text);
				}
				let text = session(cx, id).text.view().to_vec();
				add(cx, slot, &text, mp_player::PERSON);
			}
			ComboBox::init(
				cx,
				slot,
				0x194,
				0x78 + NetSetupWindow::ROW_HEIGHT * k,
				0x111,
				0x82,
				Some(id),
				0,
			);
			picker_field_font(cx, slot, 0xe);
			NetSetupComboBox::set_id(&mut cx.ui.windows, slot, NetSetupComboBox::FIRST_PLAYER + k);
			ComboBox::show(cx, slot);
			let kind = cx.ui.net.record(k as u32 + 1).kind;
			ComboBox::set_selected_id(cx, slot, kind);
		}
	}

	/// Its set-up (0x00485d30): its state cleared, its spots placed, the
	/// chat's field, the scroll bars, the messages emptied, Game* Limits,
	/// the host's rules, a join's connect (0 where it fails, after its
	/// popup), a mode's victory rule and the close box. 1, or 0.
	pub fn initialize_variables(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		let s = session(cx, id);
		s.hovered_number_row = -1;
		s.hovered_rule = -1;
		s.countdown_seconds = -1;
		s.custom_rules = 0;
		s.redraw = 0;
		s.result = 0;
		s.from_save = 0;
		s.sends_scenario = 0;
		s.ready_hovered = 0;
		s.launch_hovered = 0;
		s.leader_name_hovered = 0;
		s.own_number_hovered = 0;
		s.counting_down = 0;
		s.use_random_map = 1;
		s.setup_changed = 0;
		s.session_name_hovered = 0;
		s.leaving = 0;
		s.setup_load_path.data_mut()[0] = 0;
		const RECTS: [[i32; 4]; 5] = [
			[0x17d, 0x18f, 0x28f, 0x1a6],
			[0x29f, 0x18f, 0x38b, 0x1a6],
			[0x168, 0x1be, 0x3ec, 0x24e],
			[0x12, 0x25c, 0x3ec, 0x2c6],
			[0x2a, 0x74, 0x13d, 0x90],
		];
		for (k, [left, top, right, bottom]) in RECTS.into_iter().enumerate() {
			s.hit_boxes[k] = UiRect {
				left,
				top,
				right,
				bottom,
			};
		}
		s.own_row = UiRect::default();
		for k in 0..=8 {
			if k != 8 {
				let top = 0x78 + NetSetupWindow::ROW_HEIGHT * k as i32;
				s.number_spots[k] = UiRect {
					left: 0x172,
					top,
					right: 0x188,
					bottom: top + 0x16,
				};
			}
			s.joined[k] = 0;
			s.joined_at[k] = -1;
			s.owes_record[k] = 1;
			s.ready[k] = 1;
			s.owes_scenario[k] = 0;
			s.owes_save_query[k] = 0;
		}
		s.hosting = 0;
		s.opened_at = civ3_core::timer::milliseconds();
		if is_multiplayer_host(cx.gs) {
			session(cx, id).joined[1] = 1;
		}
		// The chat's field across the foot of the screen, in the RGB555
		// colours that the original picks after asking jgl (`JGLSys::screen_mask`).
		let field = session(cx, id).chat_field.id;
		EditBox::init(cx, field, 0x2c, 0x2d6, 0x376, 0x18, Some(id), 0);
		EditBox::set_text(cx, field, Some(&mut STR_NONE.to_vec()));
		EditBox::set_text_limit(cx, field, 0x104);
		let edit = cx.ui.windows.part_mut::<EditBox>(field);
		edit.background = 0x80007fdb_u32 as i32;
		edit.form.surface.set_text_color(0x80000000, !0, 2, 2);
		edit.frame_dark = 0x800056b2_u32 as i32;
		edit.frame_light = 0x800056b2_u32 as i32;
		edit.selected_text = 0x80000000_u32 as i32;
		edit.selected_background = 0x80005b36_u32 as i32;
		dispatch::on_dialog_focus(cx, field, 1);
		cx.ui.windows.part_mut::<EditBox>(field).padding = 4;
		set_font(cx, field, 0x10);
		dispatch::show(cx, field, 0);
		dispatch::redraw(cx, field);
		// The messages' and the rules' scroll bars.
		let (messages_bar, rules_bar) = {
			let session_data = session(cx, id);
			(session_data.messages_bar.id, session_data.rules_bar.id)
		};
		ScrollBar::create(cx, messages_bar, 0x3d0, 0x260, 0x16, 0x5e, Some(id), 0, 0);
		dispatch::hide(cx, messages_bar);
		session(cx, id).rules_scroll = 0;
		ScrollBar::create(cx, rules_bar, 0x3d0, 0x1c6, 0x16, 0x82, Some(id), 1, 0);
		ScrollBar::set_range(cx, rules_bar, 0, 4);
		let scroll = session(cx, id).rules_scroll;
		ScrollBar::set_position(cx, rules_bar, scroll);
		dispatch::show(cx, rules_bar, 0);
		for k in 1..=mp_player::MACHINES {
			session(cx, id).owes_files[k as usize] = 0;
			cx.ui.net.record_mut(k).player = k as i32;
		}
		let session_data = session(cx, id);
		for k in 0..NetSetupWindow::MESSAGES_COUNT as usize {
			session_data.messages[k].data_mut()[0] = 0;
			session_data.message_colors[k] = 0;
			session_data.message_lines[k] = -1;
		}
		session_data.open_picker_id = -1;
		session_data.countdown_began = -1;
		session_data.first_message = 0;
		session_data.last_message = 0;
		session_data.messages_scroll = 0;
		// Game* Limits, below the settings.
		let (limits, sprites) = (session_data.limits_button.id, session_data.limits_sprites);
		let (w, h) = {
			let image = &cx.es.sprites[sprites[0].0];
			(image.width, image.height)
		};
		let text = label(cx, 0x8c);
		FlatButton::create_button(
			cx,
			limits,
			Some(&text),
			0x10,
			0x7d,
			0x299,
			w,
			h,
			Some(id),
			0,
		);
		set_images(cx, limits, sprites.map(|s| s.0));
		set_font(cx, limits, 0xe);
		dispatch::redraw(cx, limits);
		dispatch::hide(cx, limits);
		dispatch::show(cx, limits, 0);
		// The host's rules: the new game's, or the scenario's where it has
		// rules or victory conditions of its own, the victory's bits apart.
		if is_multiplayer_host(cx.gs) {
			let setup = &cx.gs.scenario.game_setup;
			let (victory_default, rules_default, scenario_rules) = (
				setup.default_victory_conditions,
				setup.use_default_rules,
				setup.rules,
			);
			if victory_default != 0 && rules_default != 0 {
				cx.gs.new_game.rules &= !0x20000;
				cx.ui.net.mp_setup.rules = cx.gs.new_game.rules;
			} else {
				let new_rules = cx.gs.new_game.rules;
				let victory = if victory_default != 0 {
					new_rules
				} else {
					scenario_rules
				};
				let other = if rules_default != 0 {
					new_rules
				} else {
					scenario_rules
				};
				cx.ui.net.mp_setup.rules = (victory & 0x1001f) | (other & 0x6ffe0);
			}
		}
		if session(cx, id).session_joining != 0 {
			let joining = cx.ui.connection_window.id;
			let joined = if cx.ui.net.mp_join_pending != 0 {
				let (name, connect) = (cx.ui.net.mp_join_name, cx.ui.net.mp_join_connect);
				ConnectionWindow::show_ip(cx, joining, name.view(), connect.view())
			} else {
				let (name, flag) = {
					let session_data = session(cx, id);
					(session_data.session_name, session_data.session_name_flag)
				};
				ConnectionWindow::run_address(cx, joining, name.view(), flag as u32)
			};
			// The join's names forgotten: the name cleared, nothing
			// appended to the connection's (the original's strcat of "").
			let forget = |cx: &mut UiCx<'_>| {
				let net = &mut cx.ui.net;
				net.mp_join_name.data_mut()[0] = 0;
				net.mp_join_connect.append(STR_NONE);
				net.mp_join_direct = 0;
				net.mp_join_pending = 0;
				session(cx, id).session_joining = 0;
			};
			if joined == 0 {
				// The popup of a failed join, where the original's frame
				// has it.
				let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
				GamePopup::construct(cx, popup);
				let script = cx.ui.script_path.view().to_vec();
				// The game popup's own slot, called explicitly rather than
				// virtually.
				GamePopup::start_popup(
					cx,
					popup,
					&script,
					STR_MP_CONNECT_FAILED,
					-1,
					None,
					0,
					None,
				);
				BasePopup::exec(cx, popup, 0, None);
				forget(cx);
				GamePopup::destruct(cx, popup);
				cx.ui.windows.free(cx.es, popup);
				return 0;
			}
			forget(cx);
		}
		// A mode's victory (4 to 8) as the rules' bit of it, the others'
		// cleared.
		let mode = cx.ui.net.mp_setup.game_rules;
		if mode != -1 {
			let rules = &mut cx.ui.net.mp_setup.rules;
			*rules &= 0xffff83ff;
			if (mode - 4) as u32 <= 4 {
				*rules |= 0x400 << (mode - 4) as u32;
			}
		}
		// The close box.
		let close = session(cx, id).close_button.id;
		FlatButton::create_button(cx, close, None, 0x11, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let sprites = cx.ui.advisor_close_sprites;
		set_images(cx, close, sprites);
		let text = label(cx, 0x6f0);
		let text = set_screen_text(cx, id, &text);
		FlatButton::set_bubble_text(cx, close, Some(&text));
		dispatch::hide(cx, close);
		1
	}

	/// Its reset (0x004858f0): the screen made and filled.
	pub fn initialize(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		NetSetupWindow::initialize_art(cx, id);
		let x = (cx.gs.scenario.screen_width - 0x400) / 2;
		let y = (cx.gs.scenario.screen_height - 0x300) / 2;
		let main = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			x,
			y,
			0x400,
			0x300,
			None,
			0x20,
			Some(main),
			None,
			None,
		);
		if NetSetupWindow::initialize_variables(cx, id) == 0 {
			return false;
		}
		if is_multiplayer_host(cx.gs) {
			NetSetupWindow::initialize_combo_boxes(cx, id);
		}
		if is_multiplayer_host(cx.gs) {
			make_ready_buttons(cx, id);
		}
		NetSetupWindow::initialize_civ_combo_boxes(cx, id);
		place_own_row(cx, id);
		true
	}

	/// Its run (0x00486710): made again for the game's type, run, and its
	/// choices kept: the new game's rules, the preferences' setup, the
	/// network object's type and timer; then a join forgotten, and the game
	/// reset where it was not started. The run's result.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		cx.ui.net.mp_setup.turn_timer = cx.gs.mp_peer.turn_timer;
		cx.ui.net.mp_setup.game_type = cx.gs.mp_peer.game_type;
		civ3_game::new_game::reset_game(&mut cx.rules());
		if cx.ui.mp_email_chosen != 0 {
			cx.ui.net.mp_setup.game_type = mp_setup::EMAIL;
		} else if cx.ui.mp_hotseat_chosen != 0 {
			cx.ui.net.mp_setup.game_type = mp_setup::HOTSEAT;
		}
		NetSetupWindow::initialize_art(cx, id);
		let y = (cx.gs.scenario.screen_height - 0x300) / 2;
		let x = (cx.gs.scenario.screen_width - 0x400) / 2;
		let main = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			x,
			y,
			0x400,
			0x300,
			None,
			0x20,
			Some(main),
			None,
			None,
		);
		if NetSetupWindow::initialize_variables(cx, id) == 0 {
			return session(cx, id).result;
		}
		if is_multiplayer_host(cx.gs) {
			NetSetupWindow::initialize_combo_boxes(cx, id);
			NetSetupWindow::make_ready_buttons(cx, id);
		}
		NetSetupWindow::initialize_civ_combo_boxes(cx, id);
		NetSetupWindow::place_own_row(cx, id);
		if is_multiplayer_host(cx.gs) {
			session(cx, id).hosting = 1;
		}
		// The game mode's picker on a scenario's, a loaded game's or a
		// tournament's, closed; with a loaded game's, the third player's
		// slot too [what: why the third].
		let mode = cx.ui.net.mp_setup.game_rules;
		if (1..=3).contains(&mode) {
			let slot = session(cx, id).settings[NetSetupComboBox::GAME_MODE as usize].picker;
			ComboBox::set_selected_id(cx, slot, mode);
			// The original calls slot 0x08 of the pickers' vtables as a
			// window's close: their choice's notice.
			crate::controls::picker_classes::choice_changed(cx, slot);
			if mode == 2 {
				let third = session(cx, id).players[2].picker;
				crate::controls::picker_classes::choice_changed(cx, third);
			}
		}
		window_show(cx, id, 0);
		dispatch::show(cx, id, 0);
		let close = session(cx, id).close_button.id;
		dispatch::show(cx, close, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		dispatch::hide(cx, id);
		let background = session(cx, id).background;
		release_sprite(cx, background);
		cx.gs.new_game.rules = cx.ui.net.mp_setup.rules & !0x20000;
		let setup = &cx.gs.scenario.game_setup;
		if setup.default_victory_conditions == 0 || setup.use_default_rules == 0 {
			civ3_game::prefs::read_setup(&mut cx.rules(), 0);
		} else {
			civ3_game::prefs::write_setup(&mut cx.rules());
		}
		cx.gs.mp_peer.game_type = cx.ui.net.mp_setup.game_type;
		cx.gs.mp_peer.turn_timer = cx.ui.net.mp_setup.turn_timer;
		cx.ui.net.mp_setup.ai_patrol = u32::from(cx.gs.game.ai_patrol);
		let peer = cx.ui.gamespy_peer;
		if peer != 0 {
			gamespy::peer_shutdown(cx);
			let lobby = cx.ui.net_lobby.id;
			cx.ui
				.windows
				.part_mut::<crate::mp_lobby::NetLobbyWindow>(lobby)
				.gamespy_tried = 0;
			cx.ui.gamespy_peer = 0;
		}
		let net = &mut cx.ui.net;
		net.mp_join_name.data_mut()[0] = 0;
		net.mp_join_connect.append(STR_NONE);
		net.mp_join_direct = 0;
		net.mp_join_pending = 0;
		let result = session(cx, id).result;
		session(cx, id).session_joining = 0;
		if result != 1 {
			Scenario::load_default(&mut cx.rules(), false);
			civ3_game::new_game::reset_game(&mut cx.rules());
			crate::net::civ3_peer::initialize(cx);
			let main = cx.ui.console.id;
			cx.ui
				.windows
				.part_mut::<crate::main_screen::Console>(main)
				.loading = 0;
		}
		session(cx, id).result
	}
}
