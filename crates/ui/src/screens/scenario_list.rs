//! The scenario lists' fill from the folders, the search of Conquests!'
//! folder for a campaign's file, the list box's set-up and its choice
//! (`crate::scenario_list`).
//!
//! The folders are listed with the platform's directory search, as the
//! originals list them with FindFirstFileA, whose find data nothing reads
//! but the attributes, which tell the directories, left out, and the name,
//! which the lists' add copies. Each pattern and path is built in the
//! game's temporary string as the originals' string copies leave it. The
//! set-up copies Latest Scenario on the host, where the original copies it
//! into a buffer of its frame that only it and _stricmp read.

use civ3_base::crt::strings::compare_ignoring_case;
use civ3_base::text::cstr;
use civ3_base::{Arena, FixedString};
use civ3_engine::frame::SurfaceFrame;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;
use civ3_engine::ui::name_list::{NameList, NameNode};
use civ3_game::image_strings::{
	str_scenario_extensions_0, str_scenario_extensions_1, str_scenario_extensions_2,
};
use civ3_game::scenario::Scenario;
use civ3_game::source_literals::{str_any_extension, str_conquests_folder, str_latest_scenario};

use crate::controls::list_box::{list_part_set_fonts, list_set_normal_text_style};
use crate::controls::list_part::{list_part_set_bounds, name_list_construct};
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::list_box::{ListBox, ListBoxBase, ListRowDraw};
use crate::scenario_list::{ScenarioScreen, tag_civ3, tag_conquests, tag_ptw};
use crate::screens::screen_statics::ScreenStatic;
use crate::state::{InterfaceState, UiCx};

mod source_literals {
	civ3_base::string!(pub str_scenarios = b"Scenarios\\");
}

/// The three lists, in the order the originals go through them: the
/// current folder's BIQ files, the BIX files and the other folders' BIQs,
/// and the BIC files.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum ScenarioList {
	biq,
	bix,
	bic,
}

pub(crate) const lists: [ScenarioList; 3] =
	[ScenarioList::biq, ScenarioList::bix, ScenarioList::bic];

pub(crate) fn list_mut(ui: &mut InterfaceState, which: ScenarioList) -> &mut NameList {
	match which {
		ScenarioList::biq => &mut ui.scenario_list_biq,
		ScenarioList::bix => &mut ui.scenario_list_bix,
		ScenarioList::bic => &mut ui.scenario_list_bic,
	}
}

pub(crate) fn list(ui: &InterfaceState, which: ScenarioList) -> &NameList {
	match which {
		ScenarioList::biq => &ui.scenario_list_biq,
		ScenarioList::bix => &ui.scenario_list_bix,
		ScenarioList::bic => &ui.scenario_list_bic,
	}
}

/// A list's cursor's node's id.
pub(crate) fn cursor_id(cx: &UiCx<'_>, list: &NameList) -> i32 {
	cx.es.name_nodes[list.list.cursor.expect("a list's cursor")].id
}

/// A list's cursor's item's name and tag.
pub(crate) fn cursor_item(cx: &UiCx<'_>, list: &NameList) -> (Vec<u8>, u32) {
	let item = list.list.current(&cx.es.name_nodes).expect("a node's item");
	let item = &cx.es.name_items[item];
	(item.name.clone().unwrap_or_default(), item.tag)
}

/// The list's cursor at its first node, its index 0 (the originals' inlined
/// search's start).
pub(crate) fn search_from_first(list: &mut NameList) {
	list.list.index = 0;
	list.list.cursor = list.list.first;
}

/// The list's cursor at the next node, as the inlined search moves it.
pub(crate) fn search_next(nodes: &Arena<NameNode>, list: &mut NameList) {
	list.list.index += 1;
	list.list.cursor = nodes[list.list.cursor.expect("a list's cursor")].next;
}

/// The folder the screen lists: Conquests!' (0x00593f30's) or the
/// Scenarios folders (0x00593f20's).
pub(crate) fn folder(scenarios: i32) -> Vec<u8> {
	if scenarios != 0 {
		source_literals::str_scenarios.get().to_vec()
	} else {
		cstr::view(str_conquests_folder.get()).to_vec()
	}
}

/// The scenario files' extensions, by the pointers to "BIC", "BIX" and
/// "BIQ" (image_strings::scenario_extensions, a table no code writes).
#[derive(Clone, Copy)]
enum Extension {
	bic,
	bix,
	biq,
}

fn extension(e: Extension) -> &'static [u8] {
	match e {
		Extension::bic => str_scenario_extensions_0.get(),
		Extension::bix => str_scenario_extensions_1.get(),
		Extension::biq => str_scenario_extensions_2.get(),
	}
}

/// The folder of the game a tag names, which the scenario keeps:
/// Civilization III's for "BIC ", Play the World's for "BICX", none for
/// the current folder's.
pub(crate) fn root(cx: &mut UiCx<'_>, tag: u32) -> Vec<u8> {
	if tag == tag_civ3 {
		return Scenario::get_civ3_folder(&mut cx.rules()).to_vec();
	}
	if tag == tag_ptw {
		return Scenario::get_ptw_folder(&mut cx.rules()).to_vec();
	}
	Vec::new()
}

/// strcpy into the screen's path (0x104 bytes): the originals' longer paths
/// (a folder of up to 0x103 bytes and a file name) run on into the labels
/// after it, so the spill is written into them in turn. The paths the
/// screen makes are 286 bytes at most (an install folder of 16 characters,
/// "Scenarios\\" and a listed name of up to 259), far short of the labels'
/// end.
pub(crate) fn put_path(cx: &mut UiCx<'_>, id: WindowId, s: &[u8]) {
	let mut text = cstr::view(s).to_vec();
	text.push(0);
	let screen = cx.ui.windows.part_mut::<ScenarioScreen>(id);
	let mut rest = &text[..];
	let fields = std::iter::once(&mut screen.path).chain(screen.labels.iter_mut());
	for field in fields {
		if rest.is_empty() {
			break;
		}
		let n = rest.len().min(field.data().len());
		field.data_mut()[..n].copy_from_slice(&rest[..n]);
		rest = &rest[n..];
	}
	if !rest.is_empty() {
		civ3_core::log::fatal(format_args!(
			"a scenario path past the scenario screen's labels"
		));
	}
}

/// The screen's path as the game reads it, a C string from its field that
/// goes on into the labels where `put_path` spilled into them.
pub(crate) fn path_text(cx: &UiCx<'_>, id: WindowId) -> Vec<u8> {
	let screen = cx.ui.windows.part::<ScenarioScreen>(id);
	let mut text = Vec::new();
	for field in std::iter::once(&screen.path).chain(screen.labels.iter()) {
		let data = field.data();
		match data.iter().position(|&b| b == 0) {
			Some(end) => {
				text.extend_from_slice(&data[..end]);
				return text;
			}
			None => text.extend_from_slice(data),
		}
	}
	text
}

/// Which list a find fills: one of the three, or Conquests!' list of its
/// own.
#[derive(Clone, Copy)]
enum Into {
	list(ScenarioList),
	conquests,
}

fn into_mut(ui: &mut InterfaceState, into: Into) -> &mut NameList {
	match into {
		Into::list(which) => list_mut(ui, which),
		Into::conquests => &mut ui.conquests_scenario_list,
	}
}

/// The files that `pattern` finds, but the directories, added to the list
/// with `tag` and the next ids, the pattern in the game's temporary string.
fn list_files(cx: &mut UiCx<'_>, into: Into, pattern: &[u8], tag: u32, id: &mut i32) {
	cx.es.temp_str.assign(pattern);
	let Ok(found) = civ3_io::file::find(cx.es.temp_str.view()) else {
		return;
	};
	for entry in found {
		if entry.directory {
			continue;
		}
		let mut name = FixedString::<260>::new();
		name.assign(&entry.name);
		let list = into_mut(cx.ui, into);
		list.name = Some(name.view().to_vec());
		list.unknown_20 = Word::Integer(0);
		list.tag = tag;
		list.add(cx.es, *id);
		*id += 1;
	}
}

impl ScenarioScreen {
	/// The lists made from the folders (0x0059dd50): Conquests!'
	/// (`scenarios` 0), its BIQ files, or the Scenarios folders of the
	/// current folder, Play the World's and Civilization III's, each BIQ,
	/// BIX and BIC file, the current folder's BIQs in the first list, the
	/// BICs in the third and the rest in the second, each tagged with its
	/// folder's game; then each list sorted by name, without case.
	pub fn fill_list(cx: &mut UiCx<'_>, id: WindowId) {
		let scenarios = cx.ui.windows.part::<ScenarioScreen>(id).scenarios;
		let any = str_any_extension.get();
		let mut next = 0;
		// Each folder's root asked for before the folder is listed.
		let mut search = |cx: &mut UiCx<'_>, tag: u32, e: Extension, list: ScenarioList| {
			let mut pattern = root(cx, tag);
			pattern.extend_from_slice(&folder(scenarios));
			pattern.extend_from_slice(any);
			pattern.extend_from_slice(extension(e));
			list_files(cx, Into::list(list), &pattern, tag, &mut next);
		};
		use Extension::*;
		use ScenarioList as L;
		if scenarios == 0 {
			search(cx, tag_conquests, biq, L::biq);
		} else {
			search(cx, tag_conquests, biq, L::biq);
			search(cx, tag_ptw, biq, L::bix);
			search(cx, tag_civ3, biq, L::bix);
			search(cx, tag_ptw, bix, L::bix);
			search(cx, tag_civ3, bix, L::bix);
			search(cx, tag_conquests, bix, L::bix);
			search(cx, tag_civ3, bic, L::bic);
			search(cx, tag_ptw, bic, L::bic);
			search(cx, tag_conquests, bic, L::bic);
		}
		// By name without case (1; 0 sorts with strcmp).
		for which in [L::bic, L::bix, L::biq] {
			list_mut(cx.ui, which).sort(cx.es, 1);
		}
	}

	/// The first BIQ file of Conquests!' folder whose name has `name` in it
	/// (0x0059e840), listed into a static list of its own: the path into
	/// the screen's `path` and true; else the list emptied and false. The
	/// list keeps what it found, and a later search lists the folder after
	/// it again.
	pub fn find_scenario(cx: &mut UiCx<'_>, id: WindowId, name: &[u8]) -> bool {
		// The list is a static of the original's, made at its first call.
		let made = cx.ui.conquests_scenario_list_made;
		if made & 1 == 0 {
			cx.ui.conquests_scenario_list_made = made | 1;
			name_list_construct(cx.es, &mut cx.ui.conquests_scenario_list);
			at_exit(
				cx,
				ExitDestroyer::screen(ScreenStatic::conquests_scenario_list_destroy),
			);
		}
		cx.ui.windows.part_mut::<ScenarioScreen>(id).path.data_mut()[..0x104].fill(0);
		let scenarios = cx.ui.windows.part::<ScenarioScreen>(id).scenarios;
		let mut pattern = folder(scenarios);
		pattern.extend_from_slice(str_any_extension.get());
		pattern.extend_from_slice(extension(Extension::biq));
		let mut next = 0;
		list_files(cx, Into::conquests, &pattern, tag_conquests, &mut next);
		cx.ui.conquests_scenario_list.list.rewind();
		let name = cstr::view(name);
		for _ in 0..cx.ui.conquests_scenario_list.list.count {
			let (file, _) = cursor_item(cx, &cx.ui.conquests_scenario_list);
			if contains(&file, name) {
				let mut path = folder(scenarios);
				path.extend_from_slice(&file);
				cx.es.temp_str.assign(&path);
				let path = cx.es.temp_str.view().to_vec();
				put_path(cx, id, &path);
				return true;
			}
			let list = &mut cx.ui.conquests_scenario_list.list;
			list.advance(&cx.es.name_nodes);
		}
		// None: the list emptied, each item's name freed by the list's slot
		// 4, and the item and its node deleted.
		cx.ui.conquests_scenario_list.clear_names(cx.es);
		cx.ui.conquests_scenario_list.list.index = 0;
		false
	}

	/// The list box set up and given the lists' files, and the scenario of
	/// conquests.ini's Latest Scenario selected, or the first file listed
	/// (0x0059d220).
	pub fn show_screen(cx: &mut UiCx<'_>, id: WindowId) {
		let screen = cx.ui.windows.part_mut::<ScenarioScreen>(id);
		screen.path.data_mut()[0] = 0;
		let (frame, list_box, scenarios) = (screen.frame, screen.list.id, screen.scenarios);
		let ui = &*cx.ui;
		cx.es.surface_frames[frame.0] = SurfaceFrame {
			corners: [
				Some(ui.scenario_pane_top_left),
				Some(ui.scenario_pane_top_right),
				Some(ui.scenario_pane_bottom_left),
				Some(ui.scenario_pane_bottom_right),
			],
			horizontal: [Some(ui.scenario_pane_top), Some(ui.scenario_pane_bottom)],
			vertical: [Some(ui.scenario_pane_left), Some(ui.scenario_pane_right)],
			background: Some(ui.scenario_pane_middle),
			key: 7,
		};
		ListBox::clear(cx, list_box);
		list_part_set_bounds(cx, list_box, 0x49, 0x73, 0x190, 0x21c, 0);
		cx.ui.windows.part_mut::<ListBox>(list_box).row_draw = Some(ListRowDraw::scenario_row_draw);
		// The rows 1.5 times as high as the wider of the BIC and BIX icons is
		// wide, truncated.
		let icon = cx.es.sprites[cx.ui.scenario_icon_bic]
			.width
			.max(cx.es.sprites[cx.ui.scenario_icon_bix].width);
		let b = cx.ui.windows.part_mut::<ListBox>(list_box);
		b.part.text_indent = ((icon as u32).wrapping_mul(3) as i32) / 2;
		b.part.unknown_4c = 0x1e;
		b.unknown_40 = 0;
		b.frame = Some(frame.0);
		b.unknown_18 = -1;
		// The colours are RGB555's: the original asks jgl's IsRGB565 (slot
		// 0xb4) for each, which answers 0.
		b.row_color = 0x80002507;
		b.unknown_20 = 0x24;
		let font = font_get(cx, 0x12, 0);
		list_part_set_fonts(cx, list_box, font, None, None);
		list_set_normal_text_style(cx, list_box, 0x80007fd9_u32 as i32, -1, 1, 1);
		for which in lists {
			list_mut(cx.ui, which).list.rewind();
			for _ in 0..list(cx.ui, which).list.count {
				let l = list(cx.ui, which);
				let (name, row_id) = if l.list.first.is_some() {
					(Some(cursor_item(cx, l).0), cursor_id(cx, l))
				} else {
					(None, 0)
				};
				ListBox::add(cx, list_box, name.as_deref(), row_id, 0);
				let l = list_mut(cx.ui, which);
				l.list.advance(&cx.es.name_nodes);
			}
		}
		dispatch::attach_to(cx, list_box, Some(id), 0x49, 0x73, 0x20);
		// lstrcpynA's: at most 0x103 bytes of it.
		let mut latest = civ3_game::prefs::read_string(
			&mut cx.rules(),
			str_latest_scenario.get(),
			civ3_base::literals::source::str_none.get(),
			0,
		);
		latest = cstr::view(&latest).to_vec();
		latest.truncate(0x103);
		// The file whose path, as the list box's choice makes it, is Latest
		// Scenario without case; every list's cursor goes back to its first.
		let mut found = -1;
		if !latest.is_empty() {
			for which in lists {
				list_mut(cx.ui, which).list.rewind();
				let mut i = 0;
				while found == -1 && i < list(cx.ui, which).list.count {
					let has_first = list(cx.ui, which).list.first.is_some();
					let mut path = Vec::new();
					let item = has_first.then(|| cursor_item(cx, list(cx.ui, which)));
					if let Some((_, tag)) = item {
						path = root(cx, tag);
					}
					path.extend_from_slice(&folder(scenarios));
					if let Some((name, _)) = &item {
						path.extend_from_slice(name);
					}
					cx.es.temp_str.assign(&path);
					if compare_ignoring_case(&path, &latest) == 0 {
						found = if has_first {
							cursor_id(cx, list(cx.ui, which))
						} else {
							0
						};
					}
					let l = list_mut(cx.ui, which);
					l.list.advance(&cx.es.name_nodes);
					i += 1;
				}
			}
		}
		cx.ui.windows.part_mut::<ScenarioScreen>(id).previewed = 0;
		cx.ui.windows.part_mut::<ListBox>(list_box).selecting = 1;
		if found != -1 {
			ListBox::select(cx, list_box, found);
		} else if cx.ui.windows.part::<ListBoxBase>(list_box).rows.list.count > 0 {
			ListBox::select(cx, list_box, 0);
		}
		cx.ui.windows.part_mut::<ListBox>(list_box).selecting = 0;
	}

	/// The list box's choice of the file `row_id` (0x0059ebc0): its path into
	/// the screen's `path`, and where the scenario loads for its description,
	/// the screen shows it.
	pub fn choose(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
		cx.ui.windows.part_mut::<ScenarioScreen>(id).path.data_mut()[0] = 0;
		let scenarios = cx.ui.windows.part::<ScenarioScreen>(id).scenarios;
		// Each list searched from its first node, its cursor left on the file
		// or back on the first, its index past the last.
		'lists: for which in lists {
			if list(cx.ui, which).list.first.is_none() {
				continue;
			}
			search_from_first(list_mut(cx.ui, which));
			for _ in 0..list(cx.ui, which).list.count {
				if cursor_id(cx, list(cx.ui, which)) == row_id {
					let (name, tag) = cursor_item(cx, list(cx.ui, which));
					let mut path = root(cx, tag);
					path.extend_from_slice(&folder(scenarios));
					path.extend_from_slice(&name);
					put_path(cx, id, &path);
					break 'lists;
				}
				search_next(&cx.es.name_nodes, list_mut(cx.ui, which));
			}
		}
		// The scenario loaded whole for its description: none of the request
		// mask's bits cleared.
		let mask = [0xffff_ffffu32; 5];
		cx.ui.windows.part_mut::<ScenarioScreen>(id).previewed = 0;
		let path = path_text(cx, id);
		if Scenario::reload(&mut cx.rules(), &path, &mask) as u32 != 0 {
			return;
		}
		cx.ui.windows.part_mut::<ScenarioScreen>(id).previewed = 1;
		dispatch::refresh(cx, id);
		dispatch::present(cx, id);
		ScenarioScreen::describe(cx, id);
		dispatch::refresh(cx, id);
	}
}

/// Whether `text` has `part` in it, as std::string_view::find finds it (an
/// empty part at once).
fn contains(text: &[u8], part: &[u8]) -> bool {
	part.is_empty() || text.windows(part.len()).any(|w| w == part)
}
