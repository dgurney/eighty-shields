//! Checks the diplomacy screen's tradable lists, deal texts, and offer
//! parameters on committed saves against readable expected text, and its
//! drawing against expected FNV-1a 64 pixel digests.
//!
//! For each save, resets the screen with generated category and item names,
//! selects the first human player, and for each rival player assembles
//! tradable items (with game and CRT RNGs seeded to 1), places each side's
//! first tradable item per category plus out-of-bounds gold and city offers on
//! the table, reassembles, and records list flags, counts, table entries, deal
//! texts, and offer parameters 0 and 1, followed by network-style mutual/gold
//! offer additions, retraction, and table clear. Skipped without `CIV3_DIR`;
//! `CIV3R_DIPLOMACY_TEXT` optionally writes each save's text to a directory
//! for inspection. Repeated item flags are run-length encoded, and non-UTF-8
//! game text is escaped losslessly.
//!
//! The draw test renders each screen section onto a 1024x768 16-bit surface
//! cleared white (using a 14-point Ahem font table and empty sprites) for the
//! first two rivals across three saves, checking FNV-1a 64 digests of the
//! surface pixels row by row.

use std::fmt::Write as _;

use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_engine::drawing::FontFamily;
use civ3_engine::pcx::{BufferOwner, with_surface_pixels};
use civ3_engine::regions::WindowId;
use civ3_game::player::OfferList;
use civ3_jgl::graphsy::JglSystem;

use crate::diplomacy_form::{DiplomacyWindow, NegotiableItem, NegotiableLabel};
use crate::diplomacy_text::{form, form_mut, items_of, offers_mut, surface_of};
use crate::main_screen::Console;
use crate::state::{InterfaceState, UiCx};

/// The lists' lengths, as the start-up and the scenario's tables make them.
fn list_count(cx: &UiCx<'_>, k: i32) -> usize {
	const COUNTS: [usize; 11] = [3, 32, 32, 2, 32, 0, 0, 2, 0, 0x200, 0x2000];
	match k {
		5 | 6 => cx.gs.scenario.resource_count as usize,
		8 => cx.gs.scenario.tech_count as usize,
		_ => COUNTS[k as usize],
	}
}

/// A list of `count` items, named "<prefix><index>" in the text buffer or of
/// their generated names; none for a count of 0.
fn make_list(
	cx: &mut UiCx<'_>,
	count: usize,
	prefix: &str,
	generated: bool,
) -> Option<Vec<NegotiableItem>> {
	if count == 0 {
		return None;
	}
	let mut items = Vec::with_capacity(count);
	for k in 0..count {
		let label = if generated {
			NegotiableLabel::Generated
		} else {
			let name = format!("{prefix}{k}");
			match cx.es.text_buffer.add(name.as_bytes()) {
				Some(at) => NegotiableLabel::Named(at),
				None => NegotiableLabel::None,
			}
		};
		items.push(NegotiableItem {
			label,
			..NegotiableItem::default()
		});
	}
	Some(items)
}

fn setup(cx: &mut UiCx<'_>, id: WindowId) {
	let categories = make_list(cx, 11, "cat", false);
	form_mut(cx, id).categories = categories;
	const PREFIXES: [&str; 11] = [
		"treaty", "ally", "embargo", "map", "contact", "", "", "gold", "", "", "",
	];
	for k in 0..11 {
		let generated = matches!(k, 5 | 6 | 8 | 9 | 10);
		let count = list_count(cx, k);
		let list = make_list(cx, count, PREFIXES[k as usize], generated);
		form_mut(cx, id).items[k as usize] = list;
	}
	DiplomacyWindow::reset_form(cx, id);
}

fn dump(cx: &UiCx<'_>, id: WindowId, out: &mut Vec<u8>, phase: &str, player_slot: i32) {
	let form_data = form(cx, id);
	let mut text = format!("phase={phase} player={player_slot}\n");
	for k in 0..11usize {
		write!(
			text,
			"  category={k} our_open={} their_open={} our_count={} their_count={} item_flags=[",
			form_data.our_open[k],
			form_data.their_open[k],
			form_data.our_counts[k],
			form_data.their_counts[k]
		)
		.unwrap();
		if let Some(items) = &form_data.items[k] {
			let mut flags = items
				.iter()
				.take(list_count(cx, k as i32))
				.map(|item| {
					[
						u32::from(item.ours),
						u32::from(item.ours_tradable),
						u32::from(item.theirs),
						u32::from(item.theirs_tradable),
						item.offered,
					]
				})
				.peekable();
			let mut first = true;
			while let Some(flag) = flags.next() {
				let mut count = 1;
				while flags.peek() == Some(&flag) {
					flags.next();
					count += 1;
				}
				if !first {
					text.push(' ');
				}
				first = false;
				write!(
					text,
					"{}/{}/{}/{}/{}",
					flag[0], flag[1], flag[2], flag[3], flag[4]
				)
				.unwrap();
				if count > 1 {
					write!(text, "*{count}").unwrap();
				}
			}
		}
		text.push_str("]\n");
	}
	for ours in [false, true] {
		let other = form_data.other as usize;
		let (side, list) = if ours {
			("our_offers", &form_data.our_offers[other])
		} else {
			("their_offers", &form_data.their_offers[other])
		};
		write!(text, "  {side} count={} items=[", list.count).unwrap();
		for (index, [kind, sub, amount]) in items_of(list).into_iter().enumerate() {
			if index > 0 {
				text.push(' ');
			}
			write!(text, "{kind}/{sub}/{amount}").unwrap();
		}
		text.push_str("]\n");
	}
	out.extend_from_slice(text.as_bytes());
}

/// A line of `label` and the game's text, escaping non-UTF-8 bytes losslessly.
fn text_line(out: &mut Vec<u8>, label: &str, text: &[u8]) {
	out.extend_from_slice(label.as_bytes());
	match std::str::from_utf8(text) {
		Ok(text) => out.extend_from_slice(text.as_bytes()),
		Err(_) => out.extend(text.escape_ascii()),
	}
	out.push(b'\n');
}

/// Formats the diplomacy state dump for a loaded save.
fn run_save(cx: &mut UiCx<'_>, save: &str) -> Vec<u8> {
	let id = cx.ui.diplomacy_window.id;
	setup(cx, id);
	let mut me = 0;
	for player in 1..32 {
		let player_id = cx.gs.players[player as usize].id;
		if cx.gs.game.human_players & (1u32 << (player_id as u32 & 31)) != 0 {
			me = player;
			break;
		}
	}
	let screen = cx.ui.console.id;
	cx.ui.windows.part_mut::<Console>(screen).screen_player = me;
	let mut out = format!(
		"# item_flags entries are ours/ours_tradable/theirs/theirs_tradable/offered; *N repeats an entry.\n\
		 # offer items are kind/subkind/amount.\n\
		 save={save} human_player={me}\n"
	)
	.into_bytes();
	for player in 1..32 {
		let player_id = cx.gs.players[player as usize].id;
		if player == me || cx.gs.game.active_players & (1u32 << (player_id as u32 & 31)) == 0 {
			continue;
		}
		let form_data = form_mut(cx, id);
		form_data.other = player;
		form_data.meeting = 0;
		form_data.mode = 2;
		form_data.trade_state = 1;
		cx.gs.game.random.state = 1;
		cx.es.rand.srand(1);
		DiplomacyWindow::rebuild_table(cx, id);
		dump(cx, id, &mut out, "assembled", player);
		for ours in [false, true] {
			for k in 0..11 {
				let count = list_count(cx, k);
				let Some(items) = form(cx, id).items[k as usize].clone() else {
					continue;
				};
				for (j, item) in items.iter().take(count).enumerate() {
					let tradable = if ours {
						item.ours_tradable
					} else {
						item.theirs_tradable
					};
					if tradable != 0 {
						let amount = if k == 7 { if ours { 9 } else { 7 } } else { 0 };
						offers_mut(cx, id, ours).insert_at_end(k, j as i32, amount);
						break;
					}
				}
			}
		}
		let mine = &cx.gs.players[me as usize];
		let treasury = mine.gold_rest + mine.gold_key;
		offers_mut(cx, id, true).insert_at_end(7, 1, treasury + 1);
		offers_mut(cx, id, false).insert_at_end(9, 0x1ff, 0);
		DiplomacyWindow::rebuild_table(cx, id);
		dump(cx, id, &mut out, "offers_added", player);
		for ours in [false, true] {
			let list: OfferList = crate::diplomacy_text::offers(cx, id, ours).clone();
			for [kind, sub, amount] in items_of(&list) {
				let mut deal = Vec::new();
				DiplomacyWindow::parse_offer_data(cx, id, &mut deal, kind, sub, amount);
				text_line(&mut out, "  deal_text=", &deal);
			}
		}
		let theirs = crate::diplomacy_text::offers(cx, id, false).clone();
		DiplomacyWindow::parse_deal(cx, id, 0, &theirs, true);
		let ours = crate::diplomacy_text::offers(cx, id, true).clone();
		DiplomacyWindow::parse_deal(cx, id, 1, &ours, false);
		let (first, second) = (cx.es.entered_text[0], cx.es.entered_text[1]);
		text_line(&mut out, "  offer_parameters_0=", first.view());
		text_line(&mut out, "  offer_parameters_1=", second.view());
		// The network game's table: a mutual offer and one of each side, the
		// mutual one taken back by us, then the table cleared.
		let mut q = 1;
		while q == me || q == player {
			q += 1;
		}
		DiplomacyWindow::insert_dual_deal(cx, id, 2, q, 0);
		DiplomacyWindow::insert_deal(cx, id, 7, 0, 5, me);
		DiplomacyWindow::insert_deal(cx, id, 7, 0, 6, player);
		DiplomacyWindow::insert_deal(cx, id, 7, 0, 6, player);
		dump(cx, id, &mut out, "network_offers", player);
		let list = crate::diplomacy_text::offers(cx, id, true);
		let mut offer = None;
		let mut node = list.head;
		while let Some(at) = node {
			let item = list.nodes[at].item;
			if item[0] == 2 && item[1] == q {
				offer = Some(at);
			}
			node = list.nodes[at].next;
		}
		if let Some(offer) = offer {
			DiplomacyWindow::remove_dual_deal(cx, id, 2, q, offer, me);
		}
		dump(cx, id, &mut out, "mutual_withdrawn", player);
		DiplomacyWindow::clear_deal(cx, id);
		dump(cx, id, &mut out, "cleared", player);
		out.extend_from_slice(format!("drawn={}\n", form(cx, id).drawn).as_bytes());
		form_mut(cx, id).drawn = 0;
		offers_mut(cx, id, false).clear();
		offers_mut(cx, id, true).clear();
	}
	out
}

/// The committed save `file` loaded as the rules harness loads it, in a scratch
/// overlay of the test `test` (which also takes the fonts' file), then `run` on
/// its states with the interface's, its diplomacy screen constructed.
fn with_save<T>(
	install: &std::path::Path,
	test: &str,
	file: &str,
	run: impl FnOnce(&mut UiCx<'_>, &std::path::Path) -> T,
) -> T {
	let saves = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	let scratch = civ3_game::testing::load::Scratch::new(&format!("diplomacy-{test}-{file}"));
	let conquests = scratch.path().join("Conquests");
	let folder = conquests.join("Saves").join("RuleTest");
	std::fs::create_dir_all(&folder).unwrap();
	std::fs::write(
		conquests.join("conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
	)
	.unwrap();
	std::fs::copy(saves.join(file), folder.join("test.SAV")).unwrap();
	let _files = crate::testing::files(
		install.to_path_buf(),
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let mut session = civ3_game::testing::load::Session::start();
	assert_eq!(
		session.load(b"Saves\\RuleTest\\test.SAV"),
		civ3_game::save::load::LOADED,
		"{file}"
	);
	let (mut gs, mut es) = (session.gs, session.es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let id = cx.ui.diplomacy_window.id;
	DiplomacyWindow::construct(cx, id);
	run(cx, &conquests)
}

#[test]
fn lists_and_deal_texts_match_expected() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let texts = std::env::var_os("CIV3R_DIPLOMACY_TEXT").map(std::path::PathBuf::from);
	for (file, expected) in [
		(
			"benchmark_civ3complete.SAV",
			include_str!("expected/benchmark_civ3complete.txt"),
		),
		(
			"trade_freeze.SAV",
			include_str!("expected/trade_freeze.txt"),
		),
		(
			"hotseat_ai_meeting.SAV",
			include_str!("expected/hotseat_ai_meeting.txt"),
		),
		(
			"pacific_victory_points.SAV",
			include_str!("expected/pacific_victory_points.txt"),
		),
	] {
		let out = with_save(&install, "lists", file, |cx, _| run_save(cx, file));
		if let Some(texts) = &texts {
			std::fs::write(texts.join(format!("{file}.txt")), &out).unwrap();
		}
		let actual = String::from_utf8(out).unwrap();
		civ3_game::testing::assert_expected(file, &actual, expected);
	}
}

/// FNV-1a 64 of the screen's surface's pixels, each its two bytes, row by
/// row.
fn surface_digest(cx: &mut UiCx<'_>, id: WindowId) -> u64 {
	let jgl = surface_of(id)
		.get(cx)
		.jgl_buffer
		.expect("the screen's surface");
	let pitch = 2 * cx.es.jgl_state.surfaces[jgl].pitch() as usize;
	with_surface_pixels(&mut cx.es.jgl_state, jgl, |pixels| {
		let mut hash = FNV_BASIS;
		for y in 0..768 {
			hash = fnv1a64(&pixels[y * pitch..y * pitch + 2 * 1024], hash);
		}
		hash
	})
	.expect("the screen's surface has its pixels")
}

fn clear(cx: &mut UiCx<'_>, id: WindowId) {
	cx.with_surface(surface_of(id), |calls, s| s.clear(calls.es(), 0x8000_7fff));
}

/// Renders each diplomacy screen section for the first two rivals of the
/// loaded save and returns their pixel digests.
fn draw_save(cx: &mut UiCx<'_>, conquests: &std::path::Path) -> Vec<[u64; 7]> {
	let id = cx.ui.diplomacy_window.id;
	civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll")).expect("the graphics object");
	JglSystem::init_font_system(&mut cx.es.jgl_state);
	setup(cx, id);
	cx.with_surface(surface_of(id), |calls, s| {
		s.init(calls, 1024, 768, 0x10, 1, 0)
	});
	// The fonts: Ahem of 14 points in every style, in a table of their own
	// that the interface's takes the place of while the screen draws.
	std::fs::write(conquests.join("ahem.ttf"), font_test_data::AHEM).unwrap();
	let mut ahem = FontFamily::default();
	assert_eq!(ahem.create(cx.es, Some(b"ahem.ttf"), b"Ahem", 14, 14, 1), 0);
	std::mem::swap(&mut cx.ui.font_table, &mut ahem);
	let mut me = 0;
	for player in 1..32 {
		let player_id = cx.gs.players[player as usize].id;
		if cx.gs.game.human_players & (1u32 << (player_id as u32 & 31)) != 0 {
			me = player;
			break;
		}
	}
	let screen = cx.ui.console.id;
	cx.ui.windows.part_mut::<Console>(screen).screen_player = me;
	let mut shots = Vec::new();
	for player in 1..32 {
		if shots.len() == 2 {
			break;
		}
		let player_id = cx.gs.players[player as usize].id;
		if player == me || cx.gs.game.active_players & (1u32 << (player_id as u32 & 31)) == 0 {
			continue;
		}
		let form_data = form_mut(cx, id);
		form_data.other = player;
		form_data.meeting = 0;
		form_data.mode = 2;
		form_data.trade_state = 1;
		cx.gs.game.random.state = 1;
		cx.es.rand.srand(1);
		DiplomacyWindow::rebuild_table(cx, id);
		for ours in [false, true] {
			for k in 0..11 {
				let count = list_count(cx, k);
				let Some(items) = form(cx, id).items[k as usize].clone() else {
					continue;
				};
				let first = items.iter().take(count).position(|item| {
					(if ours {
						item.ours_tradable
					} else {
						item.theirs_tradable
					}) != 0
				});
				if let Some(j) = first {
					let amount = if k == 7 { if ours { 9 } else { 7 } } else { 0 };
					offers_mut(cx, id, ours).insert_at_end(k, j as i32, amount);
				}
			}
		}
		DiplomacyWindow::rebuild_table(cx, id);
		let form_data = form_mut(cx, id);
		form_data.expanded = [1; 11];
		form_data.first_ours = 0;
		form_data.first_theirs = 0;
		form_data.hovered_ours = 2;
		form_data.hovered_theirs = 3;
		form_data.hovered_their_offer = 1;
		form_data.hovered_our_offer = 0;
		form_data.first_their_offer = 0;
		form_data.first_our_offer = 0;
		let mut shot = [0u64; 7];
		clear(cx, id);
		DiplomacyWindow::draw_table(cx, id);
		shot[0] = surface_digest(cx, id);
		clear(cx, id);
		DiplomacyWindow::draw_trade_boxes(cx, id, false);
		shot[1] = surface_digest(cx, id);
		clear(cx, id);
		DiplomacyWindow::draw_trade_boxes(cx, id, true);
		shot[2] = surface_digest(cx, id);
		let form_data = form_mut(cx, id);
		form_data.first_ours = 3;
		form_data.first_their_offer = 1;
		clear(cx, id);
		DiplomacyWindow::draw_trade_boxes(cx, id, true);
		DiplomacyWindow::draw_table(cx, id);
		shot[3] = surface_digest(cx, id);
		clear(cx, id);
		let form_data = form_mut(cx, id);
		form_data.expression = 2;
		form_data.hovered_expression = 0;
		DiplomacyWindow::draw_civ_head_controls(cx, id, true);
		shot[4] = surface_digest(cx, id);
		let form_data = form_mut(cx, id);
		form_data.trade_state = 2;
		form_data.hovered_their_offer = 0;
		form_data.hovered_our_offer = 0;
		clear(cx, id);
		DiplomacyWindow::draw_table(cx, id);
		shot[5] = surface_digest(cx, id);
		cx.ui.advisor_ai.diplo_message.assign(
			b"Some words of advice here, long enough to wrap around the box twice or more.",
		);
		let form_data = form_mut(cx, id);
		form_data.advice_fades = 1;
		form_data.advice_shade = 0x180;
		clear(cx, id);
		DiplomacyWindow::draw_advisor_dialog(cx, id);
		shot[6] = surface_digest(cx, id);
		shots.push(shot);
		offers_mut(cx, id, false).clear();
		offers_mut(cx, id, true).clear();
	}
	std::mem::swap(&mut cx.ui.font_table, &mut ahem);
	shots
}

#[test]
fn diplomacy_screen_draws_saves() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	// Each save's two players' digests: the table, their list, ours, ours
	// scrolled with the table, the expressions, the deals in force and the
	// advisor's words.
	for (file, expected) in [
		(
			"benchmark_civ3complete.SAV",
			[
				[
					0x0d6e_10ae_67b7_43f1u64,
					0x88ca_7a44_1cf8_eee1,
					0x50b8_3138_f783_c8e9,
					0xc917_008c_ce8d_b185,
					0x9bd3_09ff_f5c9_fc7d,
					0xe25a_1e5f_b370_e0ad,
					0xdec1_9593_09c2_bee1,
				],
				[
					0xc1f8_4274_f18f_42f5,
					0x9bfa_831f_5296_0481,
					0x7dcc_494c_15a6_6925,
					0x3464_bff2_b2ff_28a5,
					0x9bd3_09ff_f5c9_fc7d,
					0x3d92_ba2e_9ad9_ee05,
					0xdec1_9593_09c2_bee1,
				],
			],
		),
		(
			"hotseat_ai_meeting.SAV",
			[
				[
					0x88d1_6306_1d58_c6fd,
					0x3f81_44b9_4cb2_0ec5,
					0x2837_7c57_a596_1f91,
					0x1789_ec64_fec7_75fd,
					0x9bd3_09ff_f5c9_fc7d,
					0x56da_aec7_f8e1_5535,
					0xdec1_9593_09c2_bee1,
				],
				[
					0x74dd_f3f3_31c1_c791,
					0xc5bd_9812_697a_b01d,
					0x31bf_a451_0ebc_e6f1,
					0xf1ba_9806_b9f8_3831,
					0x9bd3_09ff_f5c9_fc7d,
					0x0888_6628_e458_df65,
					0xdec1_9593_09c2_bee1,
				],
			],
		),
		(
			"pacific_victory_points.SAV",
			[
				[
					0x3362_7bae_6ac0_f4b1,
					0xfdd4_03f2_a40a_fa51,
					0x6386_725c_2fb3_f00d,
					0x3e78_ed8a_01f0_d005,
					0x9bd3_09ff_f5c9_fc7d,
					0x7a8d_af71_7eab_9ed5,
					0xdec1_9593_09c2_bee1,
				],
				[
					0x9474_b81c_918e_8b49,
					0xe96d_1492_9353_efa1,
					0x862b_89cb_90ea_95b9,
					0x3f07_3c25_412e_465d,
					0x9bd3_09ff_f5c9_fc7d,
					0xa03c_6092_5502_20bd,
					0xdec1_9593_09c2_bee1,
				],
			],
		),
	] {
		let got = with_save(&install, "drawn", file, draw_save);
		for (k, (got, expected)) in got.iter().zip(&expected).enumerate() {
			assert_eq!(
				got,
				expected,
				"{file}, the {k}th player: {}",
				got.iter()
					.map(|d| format!("{d:#018x}"))
					.collect::<Vec<_>>()
					.join(", ")
			);
		}
	}
}
