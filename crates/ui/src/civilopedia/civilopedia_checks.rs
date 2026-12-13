//! Checks Civilopedia parsing, rendering, navigation, and diplomacy screen art
//! loading on a committed save against readable expected lines: each entry's
//! metadata and link tables, each entry's pages drawn via `view_entry` (with
//! modal depth at its limit so no modal loop runs), state and surface digests
//! along a history walk, and the diplomacy screen's art tables and names.
//! Skipped without `CIV3_DIR`.

use std::fmt::Write as _;

use civ3_base::literals::source::{STR_CIVILOPEDIA_FILE, STR_PEDIA_ICONS};
use civ3_jgl::graphsy::JglSystem;

use crate::civilopedia::Civilopedia;
use crate::engine::form::GraphicWindow;
use crate::state::{InterfaceState, UiCx};

struct Fnv(u64);

impl Fnv {
	fn new() -> Self {
		Fnv(0xcbf2_9ce4_8422_2325)
	}
	fn bytes(&mut self, bytes: &[u8]) {
		for &b in bytes {
			self.0 ^= u64::from(b);
			self.0 = self.0.wrapping_mul(0x0000_0100_0000_01b3);
		}
	}
}

/// The form's surface's pixels' digest, row by row, with its size and
/// depth.
fn digest(cx: &UiCx<'_>, id: civ3_engine::regions::WindowId) -> String {
	let Some(surface) = cx.ui.windows.part::<GraphicWindow>(id).surface.jgl_buffer else {
		return "none".into();
	};
	let s = &cx.es.jgl_state.surfaces[surface];
	let bpp = s.info.bit_count as usize / 8;
	let (width, height) = (s.width as usize, s.height as usize);
	let stride = s.pitch as usize * bpp;
	s.with_pixels(|bytes, _| {
		let mut h = Fnv::new();
		for y in 0..height {
			h.bytes(&bytes[y * stride..][..width * bpp]);
		}
		format!("{width}x{height}x{} {:016x}", bpp * 8, h.0)
	})
	.unwrap_or_else(|| "none".into())
}

/// A surface's pixels' digest, as `digest`'s.
fn surface_digest(cx: &UiCx<'_>, surface: &civ3_engine::pcx::Buffer) -> String {
	let Some(graphics) = surface.jgl_buffer else {
		return "none".into();
	};
	let s = &cx.es.jgl_state.surfaces[graphics];
	let bpp = s.info.bit_count as usize / 8;
	let (width, height) = (s.width as usize, s.height as usize);
	let stride = s.pitch as usize * bpp;
	s.with_pixels(|bytes, _| {
		let mut h = Fnv::new();
		for y in 0..height {
			h.bytes(&bytes[y * stride..][..width * bpp]);
		}
		format!("{width}x{height}x{} {:016x}", bpp * 8, h.0)
	})
	.unwrap_or_else(|| "none".into())
}

/// Formats the diplomacy screen's art tables and names: sprite paths, each
/// sprite drawn onto a scratch surface, and text-buffer names.
fn diplomacy(cx: &mut UiCx<'_>) -> Vec<String> {
	use crate::diplomacy_form::{DiplomacyWindow, NegotiableItem, NegotiableLabel};
	use civ3_engine::flc::SpriteRef;
	use civ3_engine::pcx::{Buffer, BufferOwner};

	let id = cx.ui.diplomacy_window.id;
	DiplomacyWindow::load_tables(cx, id);
	let mut lines = Vec::new();
	let d = cx.ui.windows.part::<DiplomacyWindow>(id);
	for (k, path) in d.paths.iter().enumerate() {
		lines.push(format!(
			"U13 diplomacy path {k} {}",
			String::from_utf8_lossy(path.view())
		));
	}
	let mut sprites: Vec<(String, SpriteRef)> = vec![
		("talk".into(), d.talk_art.0),
		("proposal".into(), d.proposal_art.0),
		("trade".into(), d.trade_art.0),
		("up".into(), d.up_arrow.0),
		("down".into(), d.down_arrow.0),
		("person".into(), d.person_art.0),
	];
	for (k, (expanded, icon)) in d.expanded_icons.iter().zip(&d.icons).enumerate() {
		sprites.push((format!("expanded{k}"), expanded.0));
		sprites.push((format!("icon{k}"), icon.0));
	}
	sprites.push(("advice".into(), d.advice_box.0));
	let mut scratch = Buffer::new(cx);
	scratch.init(cx, 1024, 768, 16, 1, 0);
	for (what, sprite) in sprites {
		scratch.clear(cx.es(), 0);
		let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
		lent.draw(cx, Some(&scratch), 0, 0, None);
		let (w, h) = (lent.width, lent.height);
		cx.es.sprites[sprite] = lent;
		lines.push(format!(
			"U13 diplomacy sprite {what} {w} {h} {}",
			surface_digest(cx, &scratch)
		));
	}
	scratch.destruct(cx);
	let text = |cx: &UiCx<'_>, label: NegotiableLabel| match label {
		NegotiableLabel::Named(at) => {
			String::from_utf8_lossy(cx.es.text_buffer.text(at)).into_owned()
		}
		_ => "<null>".into(),
	};
	let d = cx.ui.windows.part::<DiplomacyWindow>(id);
	for (k, mood) in d.moods.iter().enumerate() {
		let label = mood.map_or(NegotiableLabel::None, NegotiableLabel::Named);
		lines.push(format!("U13 diplomacy mood {k} {}", text(cx, label)));
	}
	let items = |cx: &UiCx<'_>, what: &str, list: &Option<Vec<NegotiableItem>>| {
		let mut line = format!("U13 diplomacy {what}:");
		match list {
			None => line.push_str(" none"),
			Some(list) => {
				for item in list {
					write!(line, " [{}]", text(cx, item.label)).unwrap();
				}
			}
		}
		line
	};
	lines.push(items(cx, "categories", &d.categories));
	for k in [0, 1, 2, 3, 4, 7] {
		lines.push(items(cx, &format!("items{k}"), &d.items[k]));
	}
	lines
}

/// The entries and the kinds' tables of links, a line each, as the
/// recording printed them.
fn entries(cx: &UiCx<'_>, id: civ3_engine::regions::WindowId) -> Vec<String> {
	let pedia = cx.ui.windows.part::<Civilopedia>(id);
	let text = |t: &[u8]| String::from_utf8_lossy(t).into_owned();
	let mut lines = vec![format!(
		"U13 count {} texts {} icons {}",
		pedia.count,
		text(pedia.texts.view()),
		text(pedia.icons.view())
	)];
	for i in 0..pedia.count {
		let e = pedia.entry(i).entry();
		let mut line = format!(
			"U13 entry {i} vt {} place {} kind {} record {} name {} | key {} | small {} | large {} | allowed {}:",
			e.vtable.0,
			e.place,
			e.kind,
			e.record,
			text(e.name.view()),
			text(e.key.view()),
			text(e.small_picture.view()),
			text(e.large_picture.view()),
			e.allowed_count
		);
		for linked in e.allowed_places() {
			write!(line, " {linked}").unwrap();
		}
		lines.push(line);
	}
	let s = &cx.gs.scenario;
	let sizes = [
		0,
		s.resource_count,
		s.resource_count,
		s.resource_count,
		s.government_count,
		s.building_count,
		s.tech_count,
		s.worker_job_count + 1,
		s.terrain_count + 3,
		s.unit_type_count,
		s.building_count,
		s.building_count,
		s.civilization_count,
		17,
		0,
		0,
		0,
	];
	for (k, size) in sizes.into_iter().enumerate() {
		let mut line = format!("U13 links {k}:");
		for j in 0..size {
			write!(line, " {}", pedia.link(k as i32, j).unwrap_or(-1)).unwrap();
		}
		lines.push(line);
	}
	lines
}

/// Draws each Civilopedia entry page and formats its surface digests.
fn pages(cx: &mut UiCx<'_>, id: civ3_engine::regions::WindowId) -> Vec<String> {
	let mut lines = Vec::new();
	let count = cx.ui.windows.part::<Civilopedia>(id).count;
	for i in 0..count {
		Civilopedia::view_entry(cx, id, i, true);
		let mut line = format!("U13 page {i} {}", digest(cx, id));
		let pedia = cx.ui.windows.part::<Civilopedia>(id);
		let more = pedia.entry(i).entry().more_count;
		if let Some(head) = pedia.entry(i).section() {
			let list = head.list.id;
			write!(line, " list {}", digest(cx, list)).unwrap();
		}
		if more > 0 {
			Civilopedia::button(cx, id, Civilopedia::MORE_ID);
			write!(line, " more {}", digest(cx, id)).unwrap();
			Civilopedia::button(cx, id, Civilopedia::MORE_ID);
		}
		lines.push(line);
	}
	lines
}

/// Walks Civilopedia entries, history, alphabet hover, links, tech row
/// scrolling, and closing, recording state and surface digests after each step.
fn navigation(cx: &mut UiCx<'_>, id: civ3_engine::regions::WindowId) -> Vec<String> {
	let mut lines = Vec::new();
	let mut state = |cx: &mut UiCx<'_>, what: &str| {
		let pedia = cx.ui.windows.part::<Civilopedia>(id);
		let step = match pedia.step {
			Some(step) => {
				let s = &pedia.steps[step];
				format!(
					"{},{} prev {} next {}",
					s.entry,
					s.page,
					u8::from(s.previous.is_some()),
					u8::from(s.next.is_some())
				)
			}
			None => "none".into(),
		};
		lines.push(format!(
			"U13 nav {what} current {} hover {}/{} row {} column {} scrolled {} step {step} {}",
			pedia.current,
			pedia.hover_letter,
			pedia.hover,
			pedia.row,
			pedia.column,
			pedia.page_scrolled,
			digest(cx, id)
		));
	};
	let pottery = Civilopedia::find_key(cx, id, b"TECH_Pottery");
	Civilopedia::view_entry(cx, id, pottery, true);
	state(cx, "pottery");
	Civilopedia::button(cx, id, Civilopedia::NEXT_ID);
	state(cx, "next");
	Civilopedia::button(cx, id, Civilopedia::NEXT_ID);
	state(cx, "next2");
	Civilopedia::button(cx, id, Civilopedia::BACK_ID);
	state(cx, "back");
	Civilopedia::on_key_click(cx, id, 0x25);
	state(cx, "left");
	Civilopedia::on_key_click(cx, id, 0x25);
	state(cx, "left2");
	Civilopedia::on_key_click(cx, id, 0x27);
	state(cx, "right");
	Civilopedia::button(cx, id, Civilopedia::FORWARD_ID);
	state(cx, "forward");
	Civilopedia::button(cx, id, Civilopedia::BACKWARD_ID);
	state(cx, "backward");
	Civilopedia::on_mouse_move(cx, id, 0x224 + 25, 0x180 + 40);
	state(cx, "hover");
	Civilopedia::on_mouse_move(cx, id, 0x224 + 25, 0x180 + 40);
	state(cx, "hover_again");
	Civilopedia::on_mouse_move(cx, id, 0x224 + 65, 0x180 + 200);
	state(cx, "hover_past_z");
	Civilopedia::on_mouse_move(cx, id, 10, 10);
	state(cx, "hover_off");
	Civilopedia::on_name_link_clicked(cx, id, b"PRTO_Warrior");
	state(cx, "warrior");
	Civilopedia::on_number_link_clicked(cx, id, pottery);
	state(cx, "number");
	Civilopedia::on_name_link_clicked(cx, id, b"NO_SUCH_KEY");
	state(cx, "missing");
	// The tech that allows the most, the first of them.
	let pedia = cx.ui.windows.part::<Civilopedia>(id);
	let widest = (0..pedia.count)
		.filter(|&i| pedia.entry(i).entry().kind == crate::civilopedia::PediaItem::TECH)
		.rev()
		.max_by_key(|&i| pedia.entry(i).entry().allowed_count)
		.unwrap_or(-1);
	Civilopedia::view_entry(cx, id, widest, true);
	state(cx, "widest");
	Civilopedia::on_scrolling(cx, id, 0, 1);
	state(cx, "rows");
	Civilopedia::on_scrolling(cx, id, 1, 1);
	state(cx, "columns");
	Civilopedia::button(cx, id, Civilopedia::NEXT_ID);
	state(cx, "next_tech");
	Civilopedia::close_civilopedia(cx, id);
	state(cx, "closed");
	lines
}

#[test]
fn civilopedia_and_diplomacy_checks() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let saves = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	let scratch = civ3_game::testing::load::Scratch::new("civilopedia");
	let conquests = scratch.path().join("Conquests");
	let folder = conquests.join("Saves").join("RuleTest");
	std::fs::create_dir_all(&folder).unwrap();
	std::fs::write(
		conquests.join("conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
	)
	.unwrap();
	std::fs::copy(
		saves.join("benchmark_civ3complete.SAV"),
		folder.join("test.SAV"),
	)
	.unwrap();
	let _files = crate::testing::files(
		install,
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let mut session = civ3_game::testing::load::Session::start();
	assert_eq!(
		session.load(b"Saves\\RuleTest\\test.SAV"),
		civ3_game::save::load::LOADED
	);
	let (mut gs, mut es) = (session.gs, session.es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	cx.gs.scenario.screen_width = 1024;
	cx.gs.scenario.screen_height = 768;

	// The start: as the rule tests' runner's, to the window's start, the
	// fonts and the controls' art; then the interface's art that the pages
	// draw.
	crate::engine::engine_start::engine_start(cx, Some(b"jgl.dll"), 0x9a87);
	let graphics = cx.es.window_graphics().unwrap();
	JglSystem::init_display_quick(cx, graphics, 1024, 768, 16);
	cx.es.color_key = 0x80007c1f;
	JglSystem::show_app(cx);
	crate::controls::interface_start_up::fonts_init(cx);
	crate::controls::control_art::load_icons(cx);
	crate::art::interface_art::load_building_icons(cx, None);
	crate::art::interface_art::load_unit_icons(cx);

	let id = cx.ui.civilopedia.id;
	Civilopedia::construct(cx, id);
	Civilopedia::init(cx, id, STR_CIVILOPEDIA_FILE, STR_PEDIA_ICONS, false);
	let entry_lines = entries(cx, id);
	let main = cx.ui.console.id;
	cx.ui
		.windows
		.part_mut::<crate::main_screen::Console>(main)
		.screen_player = 1;
	cx.ui.window_system.modal_count = 4;
	let page_lines = pages(cx, id);
	let navigation_lines = navigation(cx, id);
	cx.ui.window_system.modal_count = 0;
	let count = cx.ui.windows.part::<Civilopedia>(id).count;
	let diplomacy_lines = diplomacy(cx);

	assert_eq!(count, 480);
	civ3_game::testing::assert_lines(
		"civilopedia_entries_expected.txt",
		entry_lines,
		include_str!("civilopedia_entries_expected.txt").lines(),
	);
	civ3_game::testing::assert_lines(
		"civilopedia_pages_expected.txt",
		page_lines,
		include_str!("civilopedia_pages_expected.txt").lines(),
	);
	civ3_game::testing::assert_lines(
		"civilopedia_navigation_expected.txt",
		navigation_lines,
		include_str!("civilopedia_navigation_expected.txt").lines(),
	);
	civ3_game::testing::assert_lines(
		"civilopedia_diplomacy_expected.txt",
		diplomacy_lines,
		include_str!("civilopedia_diplomacy_expected.txt").lines(),
	);

	// Its entries freed with it: the 17 sections' lists, and the scroll bar
	// and its two arrows of each of the three lists whose rows passed their
	// height as their pages were shown.
	let windows = cx.ui.windows.len();
	Civilopedia::destruct(cx, id);
	assert_eq!(cx.ui.windows.len(), windows - 17 - 3 * 3);
	assert_eq!(cx.ui.windows.part::<Civilopedia>(id).count, 0);
}
