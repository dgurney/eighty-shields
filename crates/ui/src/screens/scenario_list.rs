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
	STR_SCENARIO_EXTENSIONS_0, STR_SCENARIO_EXTENSIONS_1, STR_SCENARIO_EXTENSIONS_2,
};
use civ3_game::scenario::Scenario;
use civ3_game::source_literals::{STR_ANY_EXTENSION, STR_CONQUESTS_FOLDER, STR_LATEST_SCENARIO};

use crate::controls::list_box::{list_part_set_fonts, list_set_normal_text_style};
use crate::controls::list_part::{list_part_set_bounds, name_list_construct};
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::list_box::{ListBox, ListBoxBase, ListRowDraw};
use crate::scenario_list::{ScenarioScreen, TAG_CIV3, TAG_CONQUESTS, TAG_PTW};
use crate::screens::screen_statics::ScreenStatic;
use crate::state::{InterfaceState, UiCx};

mod source_literals {
	pub const STR_SCENARIOS: &[u8] = b"Scenarios\\";
}

/// The three lists, in the order the originals go through them: the
/// current folder's BIQ files, the BIX files and the other folders' BIQs,
/// and the BIC files.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum ScenarioList {
	Biq,
	Bix,
	Bic,
}

pub(crate) const LISTS: [ScenarioList; 3] =
	[ScenarioList::Biq, ScenarioList::Bix, ScenarioList::Bic];

pub(crate) fn list_mut(ui: &mut InterfaceState, which: ScenarioList) -> &mut NameList {
	match which {
		ScenarioList::Biq => &mut ui.scenario_list_biq,
		ScenarioList::Bix => &mut ui.scenario_list_bix,
		ScenarioList::Bic => &mut ui.scenario_list_bic,
	}
}

pub(crate) fn list(ui: &InterfaceState, which: ScenarioList) -> &NameList {
	match which {
		ScenarioList::Biq => &ui.scenario_list_biq,
		ScenarioList::Bix => &ui.scenario_list_bix,
		ScenarioList::Bic => &ui.scenario_list_bic,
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
pub(crate) fn featured_scenario_path(scenarios: i32) -> Vec<u8> {
	if scenarios != 0 {
		source_literals::STR_SCENARIOS.to_vec()
	} else {
		cstr::view(&STR_CONQUESTS_FOLDER).to_vec()
	}
}

/// The scenario files' extensions, by the pointers to "BIC", "BIX" and
/// "BIQ" (image_strings::scenario_extensions, a table no code writes).
#[derive(Clone, Copy)]
enum Extension {
	Bic,
	Bix,
	Biq,
}

fn extension(e: Extension) -> &'static [u8] {
	match e {
		Extension::Bic => STR_SCENARIO_EXTENSIONS_0,
		Extension::Bix => STR_SCENARIO_EXTENSIONS_1,
		Extension::Biq => STR_SCENARIO_EXTENSIONS_2,
	}
}

/// The folder of the game a tag names, which the scenario keeps:
/// Civilization III's for "BIC ", Play the World's for "BICX", none for
/// the current folder's.
pub(crate) fn root(cx: &mut UiCx<'_>, tag: u32) -> Vec<u8> {
	if tag == TAG_CIV3 {
		return Scenario::civ3_folder(&mut cx.rules()).to_vec();
	}
	if tag == TAG_PTW {
		return Scenario::ptw_folder(&mut cx.rules()).to_vec();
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
	List(ScenarioList),
	Conquests,
}

fn into_mut(ui: &mut InterfaceState, into: Into) -> &mut NameList {
	match into {
		Into::List(which) => list_mut(ui, which),
		Into::Conquests => &mut ui.conquests_scenario_list,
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
		list.pending_metadata = Word::Integer(0);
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
	pub fn load_scenarios(cx: &mut UiCx<'_>, id: WindowId) {
		let scenarios = cx.ui.windows.part::<ScenarioScreen>(id).scenarios;
		let any = STR_ANY_EXTENSION;
		let mut next = 0;
		// Each folder's root asked for before the folder is listed.
		let mut search = |cx: &mut UiCx<'_>, tag: u32, e: Extension, list: ScenarioList| {
			let mut pattern = root(cx, tag);
			pattern.extend_from_slice(&featured_scenario_path(scenarios));
			pattern.extend_from_slice(any);
			pattern.extend_from_slice(extension(e));
			list_files(cx, Into::List(list), &pattern, tag, &mut next);
		};
		use Extension::*;
		use ScenarioList as L;
		if scenarios == 0 {
			search(cx, TAG_CONQUESTS, Biq, L::Biq);
		} else {
			search(cx, TAG_CONQUESTS, Biq, L::Biq);
			search(cx, TAG_PTW, Biq, L::Bix);
			search(cx, TAG_CIV3, Biq, L::Bix);
			search(cx, TAG_PTW, Bix, L::Bix);
			search(cx, TAG_CIV3, Bix, L::Bix);
			search(cx, TAG_CONQUESTS, Bix, L::Bix);
			search(cx, TAG_CIV3, Bic, L::Bic);
			search(cx, TAG_PTW, Bic, L::Bic);
			search(cx, TAG_CONQUESTS, Bic, L::Bic);
		}
		// By name without case (1; 0 sorts with strcmp).
		for which in [L::Bic, L::Bix, L::Biq] {
			list_mut(cx.ui, which).sort(cx.es, 1);
		}
	}

	/// The first BIQ file of Conquests!' folder whose name has `name` in it
	/// (0x0059e840), listed into a static list of its own: the path into
	/// the screen's `path` and true; else the list emptied and false. The
	/// list keeps what it found, and a later search lists the folder after
	/// it again.
	pub fn find_scenario_by_substring(cx: &mut UiCx<'_>, id: WindowId, name: &[u8]) -> bool {
		// The list is a static of the original's, made at its first call.
		let made = cx.ui.conquests_scenario_list_made;
		if made & 1 == 0 {
			cx.ui.conquests_scenario_list_made = made | 1;
			name_list_construct(cx.es, &mut cx.ui.conquests_scenario_list);
			at_exit(
				cx,
				ExitDestroyer::Screen(ScreenStatic::ConquestsScenarioListDestroy),
			);
		}
		cx.ui.windows.part_mut::<ScenarioScreen>(id).path.data_mut()[..0x104].fill(0);
		let scenarios = cx.ui.windows.part::<ScenarioScreen>(id).scenarios;
		let mut pattern = featured_scenario_path(scenarios);
		pattern.extend_from_slice(STR_ANY_EXTENSION);
		pattern.extend_from_slice(extension(Extension::Biq));
		let mut next = 0;
		list_files(cx, Into::Conquests, &pattern, TAG_CONQUESTS, &mut next);
		cx.ui.conquests_scenario_list.list.rewind();
		let name = cstr::view(name);
		for _ in 0..cx.ui.conquests_scenario_list.list.count {
			let (file, _) = cursor_item(cx, &cx.ui.conquests_scenario_list);
			if contains(&file, name) {
				let mut path = featured_scenario_path(scenarios);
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
	pub fn init_list(cx: &mut UiCx<'_>, id: WindowId) {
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
		ListBox::close(cx, list_box);
		list_part_set_bounds(cx, list_box, 0x49, 0x73, 0x190, 0x21c, 0);
		cx.ui.windows.part_mut::<ListBox>(list_box).row_draw = Some(ListRowDraw::ScenarioRowDraw);
		// The rows 1.5 times as high as the wider of the BIC and BIX icons is
		// wide, truncated.
		let icon = cx.es.sprites[cx.ui.scenario_icon_bic]
			.width
			.max(cx.es.sprites[cx.ui.scenario_icon_bix].width);
		let b = cx.ui.windows.part_mut::<ListBox>(list_box);
		b.part.text_indent = ((icon as u32).wrapping_mul(3) as i32) / 2;
		b.part.fixed_row_height = 0x1e;
		b.selected_frame_width = 0;
		b.frame = Some(frame.0);
		b.selected_text = -1;
		// The colours are RGB555's: the original asks `JGLSys::screen_mask` (slot
		// 0xb4) for each, which answers 0.
		b.row_color = 0x80002507;
		b.selected_tint_percent = 0x24;
		let font = font_get(cx, 0x12, 0);
		list_part_set_fonts(cx, list_box, font, None, None);
		list_set_normal_text_style(cx, list_box, 0x80007fd9_u32 as i32, -1, 1, 1);
		for which in LISTS {
			list_mut(cx.ui, which).list.rewind();
			for _ in 0..list(cx.ui, which).list.count {
				let l = list(cx.ui, which);
				let (name, row_id) = if l.list.first.is_some() {
					(Some(cursor_item(cx, l).0), cursor_id(cx, l))
				} else {
					(None, 0)
				};
				ListBox::add_item(cx, list_box, name.as_deref(), row_id, 0);
				let l = list_mut(cx.ui, which);
				l.list.advance(&cx.es.name_nodes);
			}
		}
		dispatch::attach_to(cx, list_box, Some(id), 0x49, 0x73, 0x20);
		// lstrcpynA's: at most 0x103 bytes of it.
		let mut latest = civ3_game::prefs::read_string(
			&mut cx.rules(),
			STR_LATEST_SCENARIO,
			civ3_base::literals::source::STR_NONE,
			0,
		);
		latest = cstr::view(&latest).to_vec();
		latest.truncate(0x103);
		// The file whose path, as the list box's choice makes it, is Latest
		// Scenario without case; every list's cursor goes back to its first.
		let mut found = -1;
		if !latest.is_empty() {
			for which in LISTS {
				list_mut(cx.ui, which).list.rewind();
				let mut i = 0;
				while found == -1 && i < list(cx.ui, which).list.count {
					let has_first = list(cx.ui, which).list.first.is_some();
					let mut path = Vec::new();
					let item = has_first.then(|| cursor_item(cx, list(cx.ui, which)));
					if let Some((_, tag)) = item {
						path = root(cx, tag);
					}
					path.extend_from_slice(&featured_scenario_path(scenarios));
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
			ListBox::set_selected_id(cx, list_box, found);
		} else if cx.ui.windows.part::<ListBoxBase>(list_box).rows.list.count > 0 {
			ListBox::set_selected_id(cx, list_box, 0);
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
		'lists: for which in LISTS {
			if list(cx.ui, which).list.first.is_none() {
				continue;
			}
			search_from_first(list_mut(cx.ui, which));
			for _ in 0..list(cx.ui, which).list.count {
				if cursor_id(cx, list(cx.ui, which)) == row_id {
					let (name, tag) = cursor_item(cx, list(cx.ui, which));
					let mut path = root(cx, tag);
					path.extend_from_slice(&featured_scenario_path(scenarios));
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
		if Scenario::preview(&mut cx.rules(), &path, &mask) as u32 != 0 {
			return;
		}
		cx.ui.windows.part_mut::<ScenarioScreen>(id).previewed = 1;
		dispatch::redraw(cx, id);
		dispatch::update(cx, id);
		ScenarioScreen::generate_preview(cx, id);
		dispatch::redraw(cx, id);
	}
}

/// Whether `text` has `part` in it, as std::string_view::find finds it (an
/// empty part at once).
fn contains(text: &[u8], part: &[u8]) -> bool {
	part.is_empty() || text.windows(part.len()).any(|w| w == part)
}
