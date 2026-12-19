//! The tech tree (F6), also a spy's theft's chooser: its art and labels,
//! its buttons, its paint of the era's techs' boxes, its keys, clicks and
//! hovering, its research goals, its constructor and destructor and its
//! static's start-up.

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::Text;
use civ3_base::literals::source::{STR_PEDIA_ICONS, STR_PEDIA_ICONS_MISSING_ENTRY};
use civ3_base::text::cstr;
use civ3_core::timer::milliseconds;
use civ3_engine::files::{TextReader, text_open, text_read_line};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::biq::era::Era;
use civ3_game::interface::Network;
use civ3_game::net::message::{MessageHead, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Leader, TechQueue};
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, labels, player, player_mut, scenario};

use crate::advisor_base::AdvisorChild;
use crate::advisor_tree::{PlayerTechQueue, TechChooser, TechDisplay, TreeRows};
use crate::advisors::AdvisorAi;
use crate::advisors_form::AdvisorWindow;
use crate::art::interface_art::line_or_empty;
use crate::art_loader::{Art, cut_from, draw_sprite};
use crate::civilopedia::Civilopedia;
use crate::civilopedia::civilopedia_entry::small_picture;
use crate::controls::FlatButton;
use crate::controls::choice_grid::popup_picture_set;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_hide, window_redraw};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::surface_width;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::interface_art::BuildingIcon;
use crate::main::main_gui::clear_colour;
use crate::main_screen::GameInterface;
use crate::popup::popup::popup_form;
use crate::popup::{BasePopup, GamePopup};
use crate::state::UiCx;

mod source_literals {
	/// A name of a path's buffer of 260 bytes, NUL-padded.
	const fn padded(name: &[u8]) -> [u8; 260] {
		let mut out = [0u8; 260];
		let mut k = 0;
		while k < name.len() {
			out[k] = name[k];
			k += 1;
		}
		out
	}

	pub const STR_ART_NON_REQUIRED: [u8; 260] = padded(b"art\\Advisors\\non_required.pcx");
	pub const STR_ART_NON_REQUIRED_SHADOW: [u8; 260] =
		padded(b"art\\Advisors\\non_required_shadow.pcx");
	pub const STR_ART_SCIENCE_NAV: [u8; 260] = padded(b"art\\tech chooser\\scienceNAV.pcx");
	pub const STR_ART_TECH_BOXES: [u8; 260] = padded(b"art\\Advisors\\techboxes.pcx");
	pub const STR_TECH_ALREADY_LEARNED: &[u8] = b"TECH_ALREADY_LEARNED";
	pub const STR_TECH_ALREADY_LEARNED_STEALING: &[u8] = b"TECH_ALREADY_LEARNED_STEALING";
	pub const STR_TECH_BUTTON_LABELS: &[u8] = b"TECH_BUTTON_LABELS";
	pub const STR_TECH_DEBUG_PLAYER: &[u8] = b"%d:<%s> ";
	pub const STR_TECH_HAS_NOT_LEARNED: &[u8] = b"TECH_HAS_NOT_LEARNED";
	pub const STR_TECH_MUST_SELECT_FOR_RESEARCH: &[u8] = b"TECH_MUST_SELECT_FOR_RESEARCH";
	pub const STR_TECH_MUST_SELECT_FOR_STEALING: &[u8] = b"TECH_MUST_SELECT_FOR_STEALING";
	pub const STR_TECH_THEFT_CONFIRMATION: &[u8] = b"TECH_THEFT_CONFIRMATION";
}
use source_literals::*;

/// The tree's labels' file (the global tech_labels_file), which nothing
/// writes: Text\labels.txt.
const TECH_LABELS_FILE: Text = crate::art::interface_art::source_literals::STR_MAIN_GUI_LABELS;

/// The tree's fonts, by their places in `TechChooser::fonts`.
#[derive(Clone, Copy)]
enum TreeFont {
	Title,
	Era,
	Research,
	FlaggedResearch,
	Flagged,
	Tech,
	Heading,
}

fn tree<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a TechChooser {
	cx.ui.windows.part::<TechChooser>(id)
}

fn tree_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut TechChooser {
	cx.ui.windows.part_mut::<TechChooser>(id)
}

/// The rows, which the tree has while it is built.
fn rows<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a [TechDisplay] {
	tree(cx, id)
		.rows
		.as_deref()
		.expect("the tree's rows are made with its art")
}

fn rows_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut [TechDisplay] {
	tree_mut(cx, id)
		.rows
		.as_deref_mut()
		.expect("the tree's rows are made with its art")
}

/// The player the tree shows.
fn shown(cx: &UiCx<'_>, id: WindowId) -> i32 {
	tree(cx, id).player as i32
}

/// The debug bit, which a network game ignores.
fn debugging(cx: &UiCx<'_>) -> bool {
	!is_multiplayer(cx.gs) && cx.gs.game.debug_bits & 4 == 4
}

fn in_game(cx: &UiCx<'_>, player_slot: i32) -> bool {
	cx.gs.game.active_players & (1u32 << (player(cx.gs, player_slot as u32).id & 31)) != 0
}

fn surface(id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(id)
}

fn sprite_of(cx: &UiCx<'_>, sprite: SpriteRef) -> (i32, i32) {
	let s = &cx.es.sprites[sprite];
	(s.width, s.height)
}

/// The research goals' place of an item: C's remainder of 256, round the
/// ring where the count has gone below none.
fn ring_index(i: i32) -> usize {
	i.rem_euclid(256) as usize
}

fn tech_queue<'a>(cx: &'a UiCx<'_>, at: PlayerTechQueue) -> &'a TechQueue {
	&player(cx.gs, at.0 as u32).research_goals
}

fn tech_queue_mut<'a>(cx: &'a mut UiCx<'_>, at: PlayerTechQueue) -> &'a mut TechQueue {
	&mut player_mut(cx.gs, at.0 as u32).research_goals
}

fn tree_ring(cx: &UiCx<'_>, id: WindowId) -> PlayerTechQueue {
	tree(cx, id)
		.tech_queue
		.expect("the tree's ring is the shown player's from its showing")
}

/// A game's label, as the text buffer gives it, or none.
fn game_label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// The label of the era before or after the one shown: a label of the
/// game's, a space and the name.
fn label_button(cx: &mut UiCx<'_>, id: WindowId, button: WindowId, era_step: i32) {
	let label = game_label(cx, 0x318);
	let era = tree(cx, id).era as i32 + era_step;
	let name = era_name(cx, era);
	let temp = &mut cx.es.temp_str;
	temp.data_mut()[0] = 0;
	temp.append(&label);
	temp.append(b" ");
	temp.append(&name);
	let text = temp.view().to_vec();
	FlatButton::set_text(cx, button, Some(&text));
	dispatch::redraw(cx, button);
}

fn era_name(cx: &UiCx<'_>, era: i32) -> Vec<u8> {
	let eras: &[Era] = cx.gs.scenario.eras.as_deref().unwrap_or_default();
	eras[era as usize].name.view().to_vec()
}

/// The era buttons' labels: the previous era's, the next's.
fn step_labels(cx: &mut UiCx<'_>, id: WindowId) {
	let [back, next] = tree(cx, id).era_buttons.map(|button| button.id);
	if tree(cx, id).era != 0 {
		label_button(cx, id, back, -1);
	}
	if (tree(cx, id).era as i32) < 3 {
		label_button(cx, id, next, 1);
	}
}

/// A player's leader's title, by government and gender.
fn leader_title_param(cx: &mut UiCx<'_>, index: u32, player_slot: i32) {
	let gender = Leader::leader_gender(cx.gs, player_slot);
	let government = player(cx.gs, player_slot as u32).government;
	let title =
		civ3_game::player::player_names::leader_title(&mut cx.rules(), government, gender).to_vec();
	text_param_string(cx.es, index, &title, -1, -1);
}

/// The popup's picture: the tech's icon, which it also keeps where it has
/// no list [guess].
fn popup_icon(cx: &mut UiCx<'_>, popup: WindowId, icon: SpriteRef) {
	let grid = cx.ui.windows.part::<BasePopup>(popup).choices_id();
	let count = crate::choice_grid::SpriteBoxState::of(&cx.ui.windows, grid)
		.pictures
		.list
		.count;
	cx.ui.windows.part_mut::<BasePopup>(popup).inline_picture =
		if count != 0 { None } else { Some(icon) };
	popup_picture_set(cx, grid, Some(icon), None, 0);
}

fn tech_icon(cx: &UiCx<'_>, id: WindowId, tech: i32) -> SpriteRef {
	tree(cx, id)
		.icons
		.as_ref()
		.expect("the tree has its icons from its art")[tech as usize]
}

/// The goals emptied, and the rows' marks of them.
fn clear_goals(cx: &mut UiCx<'_>, id: WindowId) {
	let at = tree_ring(cx, id);
	tree_mut(cx, id).queued = 0;
	let ring = tech_queue_mut(cx, at);
	ring.start = 0;
	ring.count = 0;
	ring.changed = 1;
	let n = cx.gs.scenario.tech_count;
	for k in 0..n {
		rows_mut(cx, id)[k as usize].goal = 0;
	}
}

/// What its era's buttons need after the era changed.
fn era_changed(cx: &mut UiCx<'_>, id: WindowId) {
	TechChooser::init_techs(cx, id);
	let advisors = cx.ui.advisors.id;
	window_redraw(cx, advisors);
}

/// A picture's path, if it isn't the one read last into `last`.
fn changed_path(cx: &mut UiCx<'_>, id: WindowId, name: &[u8], last: usize) -> Option<Vec<u8>> {
	let path = Art::resolve(cx, name);
	let mut kept = tree(cx, id).art_paths[last];
	let changed = Art::changed(&path, &mut kept);
	tree_mut(cx, id).art_paths[last] = kept;
	changed.then_some(path)
}

/// The sprites of a new[] (its count before them), each destroyed from the
/// last and freed, as its vector deleting destructor (flags 3) does.
fn delete_sprites(cx: &mut UiCx<'_>, sprites: Vec<SpriteRef>) {
	for &sprite in sprites.iter().rev() {
		if let Some(mut s) = cx.es.sprites.remove(sprite) {
			s.destruct(cx.es);
		}
	}
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: TreeFont) {
	let (font, colour) = {
		let t = tree(cx, id);
		(t.fonts[font as usize], t.colours[0])
	};
	let window = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
	window.set_font(cx.es, font, None, None, None);
	window.set_text_color(colour, !0, 2, 2);
}

fn decimal(v: i32) -> Vec<u8> {
	v.to_string().into_bytes()
}

impl TechChooser {
	/// The tree's art, each picture read where its path changed: the era
	/// buttons' and their arrows' (scienceNAV), the boxes of four eras, four
	/// kinds and four states (techboxes), and the marker and its shadow.
	pub fn load_tree_art(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		let read = |cx: &mut UiCx<'_>, surface: &mut Buffer, path: &[u8]| {
			surface.load_pcx(cx, path, None, 0, 0x100, 2);
		};
		let cut = |cx: &mut UiCx<'_>,
		           surface: &Buffer,
		           sprite: SpriteRef,
		           x: u32,
		           y: u32,
		           w: u32,
		           h: u32,
		           a: u32| {
			cut_from(
				cx, sprite, surface, x as i32, y as i32, w as i32, h as i32, 1, a,
			);
		};
		let nav = tree(cx, id).nav_sprites.map(|sprite| sprite.0);
		let boxes = tree(cx, id).boxes.map(|sprite| sprite.0);
		if let Some(path) = changed_path(cx, id, cstr::view(&STR_ART_SCIENCE_NAV), 0) {
			read(cx, &mut surface, &path);
			for (k, &sprite) in nav[..3].iter().enumerate() {
				cut(cx, &surface, sprite, 1, 1 + k as u32 * 0x22, 0x80, 0x21, 1);
			}
			cut(cx, &surface, nav[3], 1, 0x67, 0x2c, 9, 1);
			cut(cx, &surface, nav[4], 0x2e, 0x67, 0x2c, 9, 1);
			surface.close(cx.es);
		}
		if let Some(path) = changed_path(cx, id, cstr::view(&STR_ART_TECH_BOXES), 1) {
			read(cx, &mut surface, &path);
			// Four eras, of four kinds of box, each in four states.
			for era in 0..4u32 {
				let y = 0x54 + era * 0x165;
				for kind in 0..4u32 {
					let (at, x) = ((era + kind * 4) as usize, 1 + kind * 0xbd);
					cut(cx, &surface, boxes[at], x, y - 0x53, 0xbd, 0x53, 1);
					cut(cx, &surface, boxes[at + 16], x, y, 0xbd, 0x53, 1);
					cut(cx, &surface, boxes[at + 32], x, y + 0x53, 0xbd, 0x6b, 1);
					cut(cx, &surface, boxes[at + 48], x, y + 0xbe, 0xbd, 0x53, 1);
				}
			}
			surface.close(cx.es);
		}
		if let Some(path) = changed_path(cx, id, cstr::view(&STR_ART_NON_REQUIRED), 2) {
			read(cx, &mut surface, &path);
			cut(cx, &surface, nav[5], 1, 1, 0x1a, 0x1a, 0);
			surface.close(cx.es);
		}
		if let Some(path) = changed_path(cx, id, cstr::view(&STR_ART_NON_REQUIRED_SHADOW), 3) {
			read(cx, &mut surface, &path);
			let (w, h) = match surface.jgl_buffer {
				Some(jgl) => {
					let s = &cx.es.jgl_state.surfaces[jgl];
					(s.width(), s.height())
				}
				None => (0, 0),
			};
			cut(
				cx,
				&surface,
				nav[6],
				1,
				1,
				w.wrapping_sub(1),
				h.wrapping_sub(1),
				0,
			);
			surface.close(cx.es);
		}
		surface.destruct(cx);
	}

	/// `void load_art()`: its rows made anew and counted, each tech's icon
	/// read from the file its PediaIcons entry names (an error where it has
	/// none), then its art.
	pub fn build(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		tree_mut(cx, id).rows = None;
		let techs = cx.gs.scenario.tech_count;
		if techs != 0 {
			let row = TechDisplay {
				off_chart: 1,
				hovered: 0,
				goal: 0,
				units: 0,
				order: -1,
				player: !0,
				rows: None,
				tech: !0,
			};
			tree_mut(cx, id).rows = Some(vec![row; techs.max(0) as usize]);
		}
		TechChooser::count_rows(cx, id);
		if let Some(icons) = tree_mut(cx, id).icons.take() {
			delete_sprites(cx, icons);
		}
		// new[] of a sprite per tech.
		if techs != 0 {
			let icons = (0..techs.max(0))
				.map(|_| cx.es.sprites.insert(Sprite::new()))
				.collect();
			tree_mut(cx, id).icons = Some(icons);
		}
		if tree(cx, id).icons.is_some() {
			// Each tech's icon, from the file its PediaIcons entry names.
			for k in 0..cx.gs.scenario.tech_count {
				let list = Art::resolve(cx, STR_PEDIA_ICONS);
				let entry = scenario::tech(cx.gs, k).civilopedia;
				if !text_open(cx.es, Some(&list), Some(entry.view())) {
					let line = line_or_empty(text_read_line(cx.es));
					let path = Art::resolve(cx, &line);
					surface.load_pcx(cx, &path, None, 0, 0x100, 2);
					let icon = tech_icon(cx, id, k);
					cut_from(cx, icon, &surface, 0, 0, 0x20, 0x20, 1, 1);
				} else {
					let file = Art::resolve(cx, STR_PEDIA_ICONS);
					text_param_string(cx.es, 0, &file, -1, -1);
					text_param_string(cx.es, 1, entry.view(), -1, -1);
					crate::popup::error_message::error_message(
						cx,
						STR_PEDIA_ICONS_MISSING_ENTRY,
						1,
					);
				}
			}
			surface.close(cx.es);
		}
		TechChooser::load_tree_art(cx, id);
		surface.destruct(cx);
	}

	/// The era buttons' texts and tooltips (TECH_BUTTON_LABELS), read where
	/// the labels' path changed.
	pub fn read_labels(cx: &mut UiCx<'_>, id: WindowId) {
		let mut reader = TextReader::new();
		if let Some(path) = changed_path(cx, id, TECH_LABELS_FILE.get(), 4) {
			reader.init(0x104);
			reader.open(cx.es, Some(&path), Some(STR_TECH_BUTTON_LABELS));
			for k in 0..4 {
				let line = line_or_empty(reader.read_line());
				let label = &mut tree_mut(cx, id).labels[k];
				label.assign_padded(&line);
			}
			reader.close();
		}
		reader.destruct();
	}

	/// Its two era buttons, with their labels and tooltips, and its close
	/// button, made and hidden.
	pub fn make_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		const PLACES: [(i32, i32); 2] = [(0xe5, 0x2d8), (0x2a0, 0x2d8)];
		let nav = tree(cx, id).nav_sprites.map(|sprite| sprite.0);
		for k in 0..2 {
			let button = tree(cx, id).era_buttons[k].id;
			let (width, height) = sprite_of(cx, nav[k]);
			let text = tree(cx, id).labels[k * 2];
			FlatButton::create_button(
				cx,
				button,
				Some(text.view()),
				k as i32,
				PLACES[k].0,
				PLACES[k].1,
				width,
				height,
				Some(id),
				0,
			);
			for (dest, sprite) in cx
				.ui
				.windows
				.part_mut::<FlatButton>(button)
				.images
				.iter_mut()
				.zip(nav)
			{
				*dest = Some(sprite);
			}
			let font = tree(cx, id).fonts[TreeFont::Title as usize];
			let s = &mut cx.ui.windows.part_mut::<GraphicWindow>(button).surface;
			s.set_font(cx.es, font, None, None, None);
			dispatch::redraw(cx, button);
			let tip = tree(cx, id).labels[k * 2 + 1];
			FlatButton::set_bubble_text(cx, button, Some(tip.view()));
			dispatch::hide(cx, button);
		}
		let close = tree(cx, id).close.id;
		FlatButton::create_button(cx, close, None, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let pictures = cx.ui.advisor_close_sprites;
		cx.ui.windows.part_mut::<FlatButton>(close).images = pictures.map(Some);
		let label = game_label(cx, 0x6f0);
		cx.es.temp_str.data_mut()[0] = 0;
		cx.es.temp_str.append(&label);
		let tip = cx.es.temp_str.view().to_vec();
		FlatButton::set_bubble_text(cx, close, Some(&tip));
		dispatch::hide(cx, close);
	}

	/// Whether it may close: not where the player must choose a tech to
	/// research (or, for a spy, to steal), which a popup says; a spy's tree
	/// forgets its spy; the goals that are known are dropped, the first
	/// researched, and sent in a network game where they changed.
	pub fn can_close(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let popup = popup_form(cx);
		tooltip_hide(cx);
		let thief = tree(cx, id).thief;
		let all_known = |cx: &UiCx<'_>, player_slot: i32| {
			player(cx.gs, player_slot as u32).tech_count >= cx.gs.scenario.dated_tech_count
		};
		let mut ask = false;
		if !is_multiplayer(cx.gs) {
			if thief != -1 {
				ask = tree(cx, id).stole == 0 && !all_known(cx, thief);
			} else if tech_queue(cx, tree_ring(cx, id)).count == 0 && !all_known(cx, shown(cx, id))
			{
				let me = shown(cx, id);
				ask = Leader::total_science(cx.gs, me) as u32 != 0;
			}
		}
		if ask {
			let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
			let key = if thief == -1 {
				let me = shown(cx, id);
				leader_title_param(cx, 0, me);
				let era = player(cx.gs, me as u32).era as u32;
				let researcher = Scenario::wise_men_name(&mut cx.rules(), era).to_vec();
				text_param_string(cx.es, 1, &researcher, -1, -1);
				STR_TECH_MUST_SELECT_FOR_RESEARCH
			} else {
				leader_title_param(cx, 0, thief);
				// The spy's target city (`advisor_city`), or empty if gone.
				let name = cx
					.gs
					.advisor_city
					.and_then(|city| cx.gs.cities.get(city))
					.map(|city| city.name)
					.unwrap_or_default();
				text_param_string(cx.es, 1, name.view(), -1, -1);
				STR_TECH_MUST_SELECT_FOR_STEALING
			};
			let script = cx.ui.script_path;
			BasePopup::form_set_text(cx, popup, script.view(), key, -1, None, flags, None);
			BasePopup::exec(cx, popup, 0, None);
			return false;
		}
		if thief != -1 {
			let t = tree_mut(cx, id);
			t.shown_player = !0;
			t.thief = -1;
			t.target_city = None;
			return true;
		}
		// Goals it has come to know are dropped.
		let at = tree_ring(cx, id);
		let me = shown(cx, id);
		let mut k = 0;
		while k < tech_queue(cx, at).count {
			let r = tech_queue(cx, at);
			let tech = r.items[ring_index(r.start + k)];
			if Leader::has_tech(cx.gs, me, tech) {
				tech_queue_remove_cell(tech_queue_mut(cx, at), k);
				k -= 1;
			}
			k += 1;
		}
		if tech_queue(cx, at).count != 0 {
			let r = tech_queue(cx, at);
			let first = r.items[ring_index(r.start)];
			if first != player(cx.gs, me as u32).research {
				player_mut(cx.gs, me as u32).set_researching(first);
			}
		}
		if tech_queue(cx, at).changed == 0 {
			return true;
		}
		if is_multiplayer(cx.gs) {
			let p = tree(cx, id).player as i32;
			mp_send_tech_queue_change(cx, p);
		}
		tech_queue_mut(cx, at).changed = 0;
		true
	}

	/// Its showing: its player (the shown player's, else the screen's), its
	/// rows counted, its ring and era the player's, its labels and buttons,
	/// its rows for the era; the advisor's sound and word where it is one.
	/// Whether it is an advisor's.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		tree_mut(cx, id).stole = 0;
		let wanted = tree(cx, id).shown_player;
		let me = cx.ui.screen_player();
		tree_mut(cx, id).player = if wanted == !0 { me as u32 } else { wanted };
		TechChooser::count_rows(cx, id);
		let p = shown(cx, id);
		tree_mut(cx, id).tech_queue = Some(player_ring_of(p));
		player_mut(cx.gs, p as u32).research_goals.changed = 0;
		tree_mut(cx, id).era = player(cx.gs, p as u32).era as u32;
		TechChooser::read_labels(cx, id);
		TechChooser::make_buttons(cx, id);
		step_labels(cx, id);
		TechChooser::init_techs(cx, id);
		if dispatch::advisor_type(cx, id) != 6 {
			play_civ_sound(&mut cx.rules(), 0x15);
			let t = tree_mut(cx, id);
			t.advisor.said_at = milliseconds();
			t.advisor.fading = 0;
			let kind = dispatch::advisor_type(cx, id);
			AdvisorAi::next_message(cx, kind);
		}
		dispatch::advisor_type(cx, id) != 6
	}

	/// `void on_redraw()`, slot 0x58: its era's boxes, its heading (its name in
	/// the language's order, upper case and spread out), in debug mode the
	/// players in the game, the era's name, its buttons and their arrows,
	/// then the advisor's word box.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let colour = clear_colour(cx, surface(id));
		GraphicWindow::fill(cx, id, colour);
		for k in 0..cx.gs.scenario.tech_count {
			if rows(cx, id)[k as usize].off_chart == 0 {
				TechChooser::redraw_tech(cx, id, k);
			}
		}
		set_font(cx, id, TreeFont::Heading);
		// The heading, its two names in the language's order, upper case
		// and spread out. Texts past its buffer are cut to it, where the
		// original writes on past it.
		let mut text = FixedString::<0x104>::new();
		let (name, country) = {
			let advisors = cx.ui.windows.part::<AdvisorWindow>(cx.ui.advisors.id);
			(advisors.tab_names[5], advisors.tab_names[6])
		};
		if cx.es.language == 4 {
			text.append_truncated(b" ");
			text.append_truncated(country.view());
			text.append_truncated(b":  ");
			text.append_truncated(name.view());
		} else {
			text.append_truncated(name.view());
			text.append_truncated(b" ");
			text.append_truncated(country.view());
		}
		for ch in text.data_mut().iter_mut() {
			if *ch == 0 {
				break;
			}
			if ch.is_ascii_lowercase() {
				*ch -= 0x20;
			}
		}
		text_spread(text.data_mut(), 0x20, 2);
		let mut heading = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		let back = SurfaceAt::Form(cx.ui.advisors.id);
		let back_width = surface_width(cx, back);
		copy_background(cx, id, 0, 0x15, back_width, 0x1a);
		let shown_text = text.view().to_vec();
		Buffer::draw_text_in_rect(
			cx,
			surface(id),
			&shown_text,
			&mut heading,
			shown_text.len() as i32,
		);
		// With the debug bit, the players in the game, eight to a line.
		if debugging(cx) {
			let mut p = 1;
			let mut top = 0x33;
			loop {
				let mut line = UiRect {
					left: 0xf7,
					top,
					right: 0x309,
					bottom: top + 0x1a,
				};
				text.data_mut()[0] = 0;
				text.append_truncated(b"Players:");
				let mut listed = 0;
				while p < 32 {
					if !in_game(cx, p) {
						p += 1;
						continue;
					}
					listed += 1;
					if listed > 8 {
						break;
					}
					let race = player(cx.gs, p as u32).race;
					let noun = scenario::civilization(cx.gs, race).noun(cx.es).to_vec();
					let entry = sprintf(
						STR_TECH_DEBUG_PLAYER,
						&[Arg::Int(p as u32), Arg::Text(Some(&noun))],
					);
					text.append_truncated(&entry);
					p += 1;
				}
				set_font(cx, id, TreeFont::Title);
				let shown_text = text.view().to_vec();
				Buffer::draw_text_in_rect(
					cx,
					surface(id),
					&shown_text,
					&mut line,
					shown_text.len() as i32,
				);
				top += 0x1e;
				if p >= 32 {
					break;
				}
			}
		}
		// The era's name, centred on its background.
		set_font(cx, id, TreeFont::Era);
		let era = tree(cx, id).era as i32;
		let era_name = era_name(cx, era);
		let width = surface_width(cx, surface(id)) as i32;
		let height = Buffer::baseline_height(cx, surface(id));
		let text_width = Buffer::text_width(cx, surface(id), Some(&era_name));
		let half = (width - Buffer::text_width(cx, surface(id), Some(&era_name)) as i32) / 2;
		copy_background(
			cx,
			id,
			half as u32,
			0x2d8,
			text_width,
			height.wrapping_mul(2),
		);
		Buffer::draw_text_centered(
			cx,
			surface(id),
			&era_name,
			0,
			0x2d8,
			0x400,
			era_name.len() as i32,
		);
		let ([back_button, next_button], close) = {
			let t = tree(cx, id);
			(t.era_buttons.map(|button| button.id), t.close.id)
		};
		let show = |cx: &mut UiCx<'_>, button: WindowId, on: bool| {
			if on {
				dispatch::show(cx, button, 0);
			} else {
				dispatch::hide(cx, button);
			}
		};
		show(cx, next_button, (tree(cx, id).era as i32) < 3);
		show(cx, back_button, (tree(cx, id).era as i32) > 0);
		show(cx, close, true);
		let nav = tree(cx, id).nav_sprites.map(|sprite| sprite.0);
		if Window::shown(cx, back_button) != 0 {
			let x = 0xe5u32.wrapping_sub(sprite_of(cx, nav[3]).0 as u32);
			draw_sprite(cx, nav[3], surface(id), x, 0x2e4, None);
		}
		if Window::shown(cx, next_button) != 0 {
			let x = (sprite_of(cx, nav[0]).0 as u32).wrapping_add(0x2a0);
			draw_sprite(cx, nav[4], surface(id), x, 0x2e4, None);
		}
		AdvisorChild::on_redraw(cx, id);
	}

	/// A key: in debug mode, + or = makes every tech of the era known; the
	/// arrows, where their buttons are shown, step the era. 1 where taken.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> i32 {
		if debugging(cx) && (character == i32::from(b'+') || character == i32::from(b'=')) {
			if tree(cx, id).thief as u32 != !0 {
				return 1;
			}
			clear_goals(cx, id);
			let me = shown(cx, id);
			player_mut(cx.gs, me as u32).set_researching(-1);
			for k in 0..cx.gs.scenario.tech_count {
				if rows(cx, id)[k as usize].off_chart != 0 {
					continue;
				}
				if Leader::has_tech(cx.gs, me, k) {
					continue;
				}
				Leader::tech_achieved(&mut cx.rules(), me, k, false, 1, true);
			}
			era_changed(cx, id);
			return 1;
		}
		let [back, next] = tree(cx, id).era_buttons.map(|button| button.id);
		match key {
			// VK_LEFT, VK_NUMPAD4
			0x25 | 100 => {
				if Window::shown(cx, back) == 0 {
					return 1;
				}
				if tree(cx, id).era == 0 {
					return 1;
				}
			}
			// VK_RIGHT, VK_NUMPAD6
			0x27 | 0x66 => {
				if Window::shown(cx, next) == 0 {
					return 1;
				}
				if tree(cx, id).era == cx.gs.scenario.era_count as u32 {
					return 1;
				}
			}
			_ => return 0,
		}
		let step = if key == 0x25 || key == 100 { !0u32 } else { 1 };
		let t = tree_mut(cx, id);
		t.era = t.era.wrapping_add(step);
		step_labels(cx, id);
		era_changed(cx, id);
		1
	}

	/// A left click on a tech's box: a goal (with the shift key, added to
	/// the others) where the player may research it, or a popup why not; a
	/// spy's tree asks whether to steal it, and does.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		AdvisorChild::word_box_click(cx, id, x, y);
		let hit = TechChooser::hit(cx, id, x, y);
		if hit == -1 {
			return;
		}
		Self::select_tech(cx, id, hit, false);
	}

	pub(crate) fn select_tech(cx: &mut UiCx<'_>, id: WindowId, hit: i32, append: bool) {
		let popup = popup_form(cx);
		tooltip_hide(cx);
		play_civ_sound(&mut cx.rules(), 0x1e);
		let tech = hit as u32;
		let thief_at = tree(cx, id).thief as u32;
		let has = |cx: &UiCx<'_>| Leader::has_tech(cx.gs, shown(cx, id), tech as i32);
		let flags = |cx: &UiCx<'_>| if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
		let refuse = |cx: &mut UiCx<'_>, key: &[u8], directly: bool| {
			let f = flags(cx);
			let script = cx.ui.script_path;
			if directly {
				BasePopup::form_set_text(cx, popup, script.view(), key, -1, None, f, None);
			} else {
				BasePopup::set_text_key(cx, popup, script.view(), key, -1, None, f);
			}
			let icon = tech_icon(cx, id, hit);
			popup_icon(cx, popup, icon);
			BasePopup::exec(cx, popup, 0, None);
		};
		if thief_at == !0 {
			if has(cx) {
				let me = shown(cx, id);
				leader_title_param(cx, 0, me);
				refuse(cx, STR_TECH_ALREADY_LEARNED, true);
				return;
			}
			if tree(cx, id).era as i32 > player(cx.gs, shown(cx, id) as u32).era {
				return;
			}
			if !append && !civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT) {
				clear_goals(cx, id);
			}
			let at = tree_ring(cx, id);
			let mut rows = tree_mut(cx, id)
				.rows
				.take()
				.expect("the tree's rows are made with its art");
			let mut queued = tree(cx, id).queued;
			tech_display_select(cx.gs, &mut rows, tech as usize, &mut queued, at);
			let t = tree_mut(cx, id);
			t.rows = Some(rows);
			t.queued = queued;
			let advisors = cx.ui.advisors.id;
			window_redraw(cx, advisors);
			return;
		}
		let can = |cx: &UiCx<'_>| Leader::tech_available(cx.gs, thief_at as i32, tech as i32);
		if !(can(cx) && has(cx)) {
			let known = has(cx);
			leader_title_param(cx, 0, thief_at as i32);
			if known {
				refuse(cx, STR_TECH_ALREADY_LEARNED_STEALING, false);
				return;
			}
			let victim = shown(cx, id);
			let title = Leader::leader_title(&mut cx.rules(), victim);
			text_param_string(cx.es, 1, &title, -1, -1);
			let name = Leader::leader_name(&mut cx.rules(), victim);
			text_param_string(cx.es, 2, &name, -1, -1);
			refuse(cx, STR_TECH_HAS_NOT_LEARNED, false);
			return;
		}
		// The theft's confirmation, a popup of the frame.
		let ask = cx.ui.windows.make::<GamePopup>(cx.es).id;
		GamePopup::construct(cx, ask);
		let civilopedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, civilopedia, tech as i32, 6) as u32;
		let name = scenario::tech(cx.gs, tech as i32).name;
		text_param_link(cx.es, 0, name.view(), link as i32);
		leader_title_param(cx, 0, thief_at as i32);
		let script = cx.ui.script_path;
		BasePopup::set_text_key(
			cx,
			ask,
			script.view(),
			STR_TECH_THEFT_CONFIRMATION,
			-1,
			None,
			0x40,
		);
		let icon = tech_icon(cx, id, hit);
		popup_icon(cx, ask, icon);
		if BasePopup::exec(cx, ask, 0, None) >= 0 {
			let index = thief_at as i32;
			tree_mut(cx, id).stole = 1;
			let advisors = cx.ui.advisors.id;
			if Window::shown(cx, advisors) != 0 && AdvisorWindow::can_close_shown(cx, advisors) {
				dispatch::release_modal(cx, advisors);
				window_hide(cx, advisors);
			}
			if player(cx.gs, index as u32).research as u32 == tech {
				// The TECH_ACQUIRED popup (0x005625d0) names the civilization
				// from which it stole the advance it was researching.
				player_mut(cx.gs, index as u32).tech_acquired_pending = 1;
				let victim = shown(cx, id);
				let noun = Leader::civ_noun(&mut cx.rules(), victim);
				let thief = player_mut(cx.gs, index as u32);
				thief.copy_tech_source(false, &noun);
				thief.tech_acquired_second_source.data_mut()[0] = 0;
				thief.acquired_tech = tech as i32;
			}
			if is_multiplayer(cx.gs) {
				Network::send_tech_achieved(cx.ui, cx.gs, cx.es, index, tech as i32, 0, 1, 1);
			} else {
				Leader::tech_achieved(&mut cx.rules(), index, tech as i32, false, 1, true);
			}
		}
		GamePopup::destruct(cx, ask);
		cx.ui.windows.free(cx.es, ask);
	}

	/// A right click on a tech's box: its Civilopedia entry, or in debug
	/// mode with the shift key, the tech made known.
	pub fn right_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		tooltip_hide(cx);
		let hit = TechChooser::hit(cx, id, x, y);
		if hit == -1 {
			return;
		}
		let tech = hit;
		if civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT) && debugging(cx) {
			let me = shown(cx, id);
			if Leader::has_tech(cx.gs, me, tech) {
				return;
			}
			Leader::tech_achieved(&mut cx.rules(), me, tech, false, 1, true);
			let advisors = cx.ui.advisors.id;
			window_redraw(cx, advisors);
			return;
		}
		let civilopedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, civilopedia, tech, 6) as u32;
		Civilopedia::view_entry(cx, civilopedia, link as i32, true);
	}

	/// A tech's tooltip, where its text is wider than its box's room: its
	/// goal's number, its name and its turns where the player may research
	/// it, over its box.
	pub fn describe(cx: &mut UiCx<'_>, id: WindowId, tech: i32) {
		let index = tech as u32;
		let mut tip = tree(cx, id).tip;
		tip.data_mut()[0] = 0;
		let row = rows(cx, id)[index as usize];
		if row.goal != 0 {
			cstr::append(tip.data_mut(), &decimal(row.order));
			cstr::append(tip.data_mut(), b".");
		}
		let record = scenario::tech(cx.gs, index as i32);
		let (name, rx, ry) = (record.name, record.x, record.y);
		cstr::append(tip.data_mut(), name.view());
		let me = shown(cx, id);
		if tree(cx, id).thief as u32 == !0 && Leader::tech_available(cx.gs, me, index as i32) {
			let now = rows(cx, id)[index as usize];
			if now.goal == 0 || now.order == 1 {
				cstr::append(tip.data_mut(), b" ");
				cstr::append(tip.data_mut(), b"(");
				Leader::tech_turns_left_string(
					&mut cx.rules(),
					me,
					tip.data_mut(),
					index as i32,
					true,
				);
				cstr::append(tip.data_mut(), b")");
			}
		}
		tree_mut(cx, id).tip = tip;
		// The box's style, by how many things the tech gives.
		let things = rows(cx, id)[index as usize].units;
		let style: u32 = if things <= 1 {
			0
		} else if things <= 3 {
			1
		} else if things == 4 {
			3
		} else {
			2
		};
		const ROOM: [i32; 4] = [0x58, 0x8a, 0x8c, 0xae];
		let wide = Buffer::text_width(cx, surface(id), Some(tip.view())) as i32;
		if wide + 10 <= ROOM[style as usize] {
			return;
		}
		let b = ((style << 4) + tree(cx, id).era) as usize;
		let (w, h) = sprite_of(cx, tree(cx, id).boxes[b].0);
		let top = (cx.gs.scenario.screen_height - 0x300) / 2 + ry;
		let left = (cx.gs.scenario.screen_width - 0x400) / 2 + rx;
		let rect = UiRect {
			left,
			top,
			right: left + w,
			bottom: top + h,
		};
		Window::show_tip(cx, id, Some(tip.view()), Some(&rect));
	}

	/// The mouse's move: the word box's; the box under it lit and described,
	/// with the science advisor's word on it where the player may research
	/// it (or in debug mode), the last one put back; the tabs lit.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		AdvisorChild::word_box_move(cx, x, y);
		let hit = TechChooser::hit(cx, id, x, y);
		let mark = |cx: &mut UiCx<'_>, tech: i32, on: u8| {
			rows_mut(cx, id)[tech as usize].hovered = on;
			TechChooser::redraw_tech(cx, id, tech);
			GraphicWindow::blit(cx, id);
		};
		if hit != tree(cx, id).hovered {
			tooltip_hide(cx);
			let old = tree(cx, id).hovered;
			if old != -1 {
				mark(cx, old, 0);
			}
			if hit != -1 {
				let me = shown(cx, id);
				if Leader::tech_available(cx.gs, me, hit) || debugging(cx) {
					let temp = &mut cx.es.temp_str;
					temp.data_mut()[0] = 0;
					temp.append(b"SCIENCEADVICETECH");
					temp.append(&decimal(hit));
					let key = temp.view().to_vec();
					let t = tree_mut(cx, id);
					t.advisor.said_at = milliseconds();
					t.advisor.fading = 0;
					let kind = dispatch::advisor_type(cx, id);
					AdvisorAi::set_message(cx, kind, &key);
					window_redraw(cx, id);
				}
				TechChooser::describe(cx, id, hit);
				play_civ_sound(&mut cx.rules(), 0xf);
				mark(cx, hit, 1);
			}
			tree_mut(cx, id).hovered = hit;
		}
		let advisors = cx.ui.advisors.id;
		AdvisorWindow::hover_tabs(cx, advisors, x, y);
	}

	/// Its buttons: the close passed to its parent's button 0; the era
	/// buttons step the era within the scenario's.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0x17 {
			let parent = cx
				.ui
				.windows
				.window(id)
				.parent
				.expect("the tech tree is the advisors' form's");
			dispatch::on_button_clicked(cx, parent, 0);
			return;
		}
		if button != 0 && button != 1 {
			return;
		}
		play_civ_sound(&mut cx.rules(), 0xc);
		let era = tree(cx, id).era;
		let limit = if button == 0 {
			0
		} else {
			cx.gs.scenario.era_count as u32
		};
		if era != limit {
			tree_mut(cx, id).era = if button == 0 {
				era.wrapping_sub(1)
			} else {
				era + 1
			};
			step_labels(cx, id);
			era_changed(cx, id);
		}
		dispatch::redraw(cx, id);
	}

	/// Its icons and rows freed.
	pub fn free_tree_art(cx: &mut UiCx<'_>, id: WindowId) {
		if let Some(icons) = tree_mut(cx, id).icons.take() {
			delete_sprites(cx, icons);
		}
		tree_mut(cx, id).rows = None;
	}

	/// The screen made ready for a new game: its fade reset, its colours
	/// and its fonts.
	pub fn reset_tree(cx: &mut UiCx<'_>, id: WindowId) {
		let tree = tree_mut(cx, id);
		tree.advisor.said_at = 0;
		tree.advisor.faded_at = 0;
		tree.advisor.fade = 0;
		tree.advisor.fading = 0;
		// RGB555's colours: the original asks `JGLSys::screen_mask` (slot 0xb4) for
		// each, even black, which answers 0 (jgl's surface format).
		tree.hover_colour = 0x80005960;
		tree.colours[0] = 0x80000000;
		tree.colours[1] = 0x800018a5;
		tree.colours[3] = 0x800014d2;
		tree.colours[2] = color_from_rgb(0x82, 0x7b, 0);
		tree.colours[4] = color_from_rgb(0, 0x73, 0xb9);
		const FONTS: [(TreeFont, i32, i32); 7] = [
			(TreeFont::Title, 0xc, 0),
			(TreeFont::Era, 0x18, 0),
			(TreeFont::Research, 0xa, 1),
			(TreeFont::FlaggedResearch, 0xa, 3),
			(TreeFont::Flagged, 0xa, 2),
			(TreeFont::Tech, 0xa, 0),
			(TreeFont::Heading, 0x18, 0),
		];
		for (index, size, style) in FONTS {
			let font = font_get(cx, size, style);
			tree_mut(cx, id).fonts[index as usize] = font;
		}
	}

	/// The advisor it is: the science advisor's.
	pub const ADVISOR_INDEX: i32 = 5;

	/// (0x005a71a0) Its rows for the era shown: each tech's row cleared, on
	/// the chart where it is of the era and the player may reach it; then
	/// the goals marked by their order in the player's ring.
	pub fn init_techs(cx: &mut UiCx<'_>, id: WindowId) {
		let count = cx.gs.scenario.tech_count;
		let (player_shown, era) = (tree(cx, id).player, tree(cx, id).era);
		for t in 0..count {
			let row = &mut rows_mut(cx, id)[t as usize];
			row.off_chart = 1;
			row.hovered = 0;
			row.goal = 0;
			row.order = -1;
			row.tech = t as u32;
			row.player = player_shown;
			row.rows = Some(TreeRows);
			let tech_era = scenario::tech(cx.gs, t).era;
			if tech_era == era as i32 && Leader::can_get_tech(cx.gs, player_shown as i32, t) {
				rows_mut(cx, id)[t as usize].off_chart = 0;
			}
		}
		// The goals, by their order in the player's ring.
		let at = tree_ring(cx, id);
		if tech_queue(cx, at).count == 0 {
			return;
		}
		let mut k = 0;
		while k < tech_queue(cx, at).count {
			let r = tech_queue(cx, at);
			let tech = r.items[ring_index(r.start + k)];
			if tech >= 0 && tech < count {
				let row = &mut rows_mut(cx, id)[tech as usize];
				row.order = (k + 1) as u32 as i32;
				row.goal = 1;
			}
			k += 1;
		}
		tree_mut(cx, id).queued = k as u32;
	}

	/// (0x005a72f0) What each tech brings: the unit types of their own that
	/// the shown player may build, the buildings it allows, the thirteen
	/// worker jobs it allows and the buildings it makes obsolete.
	pub fn count_rows(cx: &mut UiCx<'_>, id: WindowId) {
		for tech in 0..cx.gs.scenario.tech_count {
			let mut n = 0;
			// A tree built before it has a player (load_art's build, player
			// none) counts no unit types. The original reads the race of the
			// record before the players array there; show() counts again for
			// its player before describe and draw_icons read the counts.
			let shown_player = tree(cx, id).player;
			if shown_player != !0 {
				for unit_type in 0..cx.gs.scenario.unit_type_count {
					if scenario::unit_type(cx.gs, unit_type).base_type != -1 {
						continue;
					}
					if Leader::may_build_unit_type(cx.gs, shown_player as i32, unit_type)
						&& scenario::unit_type(cx.gs, unit_type).required_tech == tech
					{
						n += 1;
					}
				}
			}
			let built = cx.gs.scenario.building_count;
			for b in 0..built {
				if scenario::building(cx.gs, b).required_tech == tech {
					n += 1;
				}
			}
			for j in 0..13 {
				if worker_job_tech(cx.gs, j) == tech {
					n += 1;
				}
			}
			for b in 0..built {
				if scenario::building(cx.gs, b).obsolete_by == tech {
					n += 1;
				}
			}
			rows_mut(cx, id)[tech as usize].units = n as u32 as i32;
		}
	}

	/// (0x005a91f0) The tech whose box is under (x, y), where its picture is
	/// not transparent (0xff), or -1.
	pub fn hit(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
		for tech in 0..cx.gs.scenario.tech_count {
			let row = rows(cx, id)[tech as usize];
			if row.off_chart != 0 {
				continue;
			}
			// The box's sprite: by how much the tech brings and the era.
			let units = row.units;
			let style = if units < 2 {
				0
			} else if units < 4 {
				1
			} else {
				i32::from(units == 4) + 2
			};
			let b = tree(cx, id).boxes[(style * 16 + tree(cx, id).era as i32) as usize].0;
			let record = scenario::tech(cx.gs, tech);
			let (left, top) = (record.x, record.y);
			let sprite = &cx.es.sprites[b];
			if x < left || x > sprite.width + left || y > sprite.height + top || y < top {
				continue;
			}
			// A box without its jgl sprite (its art not read) has no
			// pixels, where the original reads the null sprite's.
			let Some(jgl) = sprite.jgl_sprite else {
				continue;
			};
			let (origin_x, origin_y) = (sprite.origin_x, sprite.origin_y);
			let j = &cx.es.jgl_state.sprites[jgl];
			let Some(pixels) = j.heap_pixels() else {
				continue;
			};
			// Over the box where its picture is not transparent (0xff).
			let px = x - left - origin_x;
			let py = y - top - origin_y;
			let over = px >= 0
				&& px < j.width() as i32
				&& py >= 0
				&& py < j.height() as i32
				&& pixels[(j.pitch() * py as u32 + px as u32) as usize] != 0xff;
			cx.es.jgl_state.sprites[jgl].release_data(1);
			if over {
				return tech;
			}
		}
		-1
	}

	/// (0x005a8350) An icon in a box's place: four to a line in a box of
	/// four, else three; crossed out in red where `crossed`.
	pub fn draw_icon(
		cx: &mut UiCx<'_>,
		id: WindowId,
		sprite: Option<SpriteRef>,
		place: &UiRect,
		slot: i32,
		tech: i32,
		crossed: bool,
	) {
		let per_line = if rows(cx, id)[tech as usize].units == 4 {
			4
		} else {
			3
		};
		let x = (slot % per_line) * 0x20 + place.left + slot + 0x32;
		let y = (slot / per_line + 1) * 0x20 + place.top;
		// A null icon (a worker job's without its art) draws nothing, where
		// the original's draw reads the null sprite.
		if let Some(sprite) = sprite {
			draw_sprite(cx, sprite, surface(id), x as u32, y as u32, None);
		}
		if !crossed {
			return;
		}
		// Red, RGB555's: the original asks `JGLSys::screen_mask` (slot 0xb4) for each
		// line, which answers 0 (jgl's surface format).
		const RED: u32 = 0x80007c00;
		let window = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
		window.line(
			cx.es,
			x as u32,
			y as u32,
			(x + 0x1f) as u32,
			(y + 0x1f) as u32,
			RED,
		);
		window.line(
			cx.es,
			x as u32,
			(y + 0x1f) as u32,
			(x + 0x1f) as u32,
			y as u32,
			RED,
		);
	}

	/// (0x005a7f20) A box's icons: the tech's, then what it brings, as many
	/// as the box has room for, six at most.
	pub fn redraw_icons(cx: &mut UiCx<'_>, id: WindowId, tech: i32, place: &UiRect) {
		// The surface a unit's own picture is read into, where the original's
		// frame has it.
		let mut picture_surface = Buffer::new(cx);
		let icon = tech_icon(cx, id, tech);
		draw_sprite(
			cx,
			icon,
			surface(id),
			(place.left + 0xc) as u32,
			(place.top + 0x20) as u32,
			None,
		);
		let mut slot = 0;
		let room = |cx: &UiCx<'_>, slot: i32| slot < rows(cx, id)[tech as usize].units && slot < 6;
		let icon = |cx: &mut UiCx<'_>, slot: &mut i32, sprite: Option<SpriteRef>, crossed: bool| {
			TechChooser::draw_icon(cx, id, sprite, place, *slot, tech, crossed);
			*slot += 1;
		};
		// The units of their own that the shown player may build: their
		// Civilopedia entry's own picture, else their icon.
		for type_id in 0..cx.gs.scenario.unit_type_count {
			if !room(cx, slot) {
				break;
			}
			let unit_type = scenario::unit_type(cx.gs, type_id);
			if unit_type.base_type != -1 {
				continue;
			}
			let shown_player = shown(cx, id);
			if !Leader::may_build_unit_type(cx.gs, shown_player, type_id) {
				continue;
			}
			let unit_type = scenario::unit_type(cx.gs, type_id);
			if unit_type.required_tech != tech {
				continue;
			}
			let unit_icon = unit_type.icon;
			let picture = |cx: &mut UiCx<'_>| {
				let civilopedia = cx.ui.civilopedia.id;
				let link = Civilopedia::entry_index(cx.ui, civilopedia, type_id, 9) as u32;
				small_picture(cx, civilopedia, link as i32)
			};
			if picture(cx).first().copied().unwrap_or(0) == 0 {
				let sprite = cx
					.ui
					.unit_icons
					.as_ref()
					.expect("the units' icons are loaded with the interface's art")
					[unit_icon as usize];
				icon(cx, &mut slot, Some(sprite), false);
				continue;
			}
			let sprite = cx.es.sprites.insert(Sprite::new());
			let name = picture(cx);
			let path = Art::resolve(cx, &name);
			picture_surface.load_pcx(cx, &path, None, 0, 0x100, 1);
			let height = surface_height_of(cx, &picture_surface);
			let width = surface_width_of(cx, &picture_surface);
			crate::art_loader::copy_from(
				cx,
				sprite,
				&mut picture_surface,
				0,
				0,
				width as i32,
				height as i32,
				1,
				1,
			);
			icon(cx, &mut slot, Some(sprite), false);
			if let Some(mut s) = cx.es.sprites.remove(sprite) {
				s.destruct(cx.es);
			}
		}
		// The buildings it allows, in the colours of the thief or the player.
		let owner = {
			let t = tree(cx, id);
			if t.thief != -1 {
				t.thief
			} else {
				t.player as i32
			}
		};
		let built = cx.gs.scenario.building_count;
		for b in 0..built {
			if !room(cx, slot) {
				break;
			}
			if scenario::building(cx.gs, b).required_tech == tech {
				let sprite = BuildingIcon::get_sprite(cx, b, owner, false);
				icon(cx, &mut slot, Some(sprite), false);
			}
		}
		// The worker jobs it allows, and the buildings it makes obsolete,
		// crossed out, past the room their first one finds.
		if room(cx, slot) {
			for j in 0..13 {
				if worker_job_tech(cx.gs, j) == tech {
					let gui = cx.ui.game_interface();
					let sprite = cx.ui.windows.part::<GameInterface>(gui).terraform_icon(j);
					icon(cx, &mut slot, sprite, false);
				}
			}
		}
		if room(cx, slot) {
			for b in 0..built {
				if scenario::building(cx.gs, b).obsolete_by == tech {
					let sprite = BuildingIcon::get_sprite(cx, b, owner, false);
					icon(cx, &mut slot, Some(sprite), true);
				}
			}
		}
		picture_surface.destruct(cx);
	}

	/// (0x005a8410) A tech's box: by what the player knows of it (known, a
	/// goal, researchable or out of reach; a spy's tree shows what the spy
	/// may research that the player knows as known), its icons, its marker
	/// where it is flagged 0x20000, and its text: its goal's number, its
	/// name, in debug mode the players that know it, and its turns; cut
	/// with an ellipsis to its room but in debug mode.
	pub fn redraw_tech(cx: &mut UiCx<'_>, id: WindowId, tech: i32) {
		let row = rows(cx, id)[tech as usize];
		if row.off_chart != 0 {
			return;
		}
		let units = row.units;
		let style = if units < 2 {
			0
		} else if units < 4 {
			1
		} else {
			i32::from(units == 4) + 2
		};
		// The width its text may take, by its style.
		const TEXT_ROOM: [i32; 4] = [0x58, 0x8a, 0x8c, 0xae];
		let room = TEXT_ROOM[style as usize];
		let b = (style * 16 + tree(cx, id).era as i32) as u32;
		let record = scenario::tech(cx.gs, tech);
		let (left, top, flags) = (record.x, record.y, record.flags);
		let boxes = tree(cx, id).boxes.map(|sprite| sprite.0);
		let (w, h) = sprite_of(cx, boxes[b as usize]);
		let place = UiRect {
			left,
			top,
			right: left + w,
			bottom: top + h,
		};
		let me = tree(cx, id).player as i32;
		let has = |cx: &UiCx<'_>, player_slot: i32| Leader::has_tech(cx.gs, player_slot, tech);
		let researchable =
			|cx: &UiCx<'_>, player_slot: i32| Leader::tech_available(cx.gs, player_slot, tech);
		// Its box by what the player knows of it, in the colour its text
		// takes.
		#[derive(PartialEq)]
		enum Kind {
			Known,
			Goal,
			Open,
			Closed,
		}
		let thief = tree(cx, id).thief;
		let kind = if thief == -1 {
			if has(cx, me) {
				Kind::Known
			} else if row.goal != 0 {
				Kind::Goal
			} else if researchable(cx, me) {
				Kind::Open
			} else {
				Kind::Closed
			}
		} else if researchable(cx, thief) && has(cx, me) {
			Kind::Known
		} else {
			Kind::Closed
		};
		let (sprite, colour) = match kind {
			Kind::Known => (0, 3),
			Kind::Goal => (4, 4),
			Kind::Open => (8, 2),
			Kind::Closed => (12, 1),
		};
		draw_sprite(
			cx,
			boxes[(sprite + b) as usize],
			surface(id),
			left as u32,
			top as u32,
			None,
		);
		let colour = tree(cx, id).colours[colour];
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_text_color(colour, !0, 2, 2);
		TechChooser::redraw_icons(cx, id, tech, &place);
		// The font: the one researched, and the marker of a tech flagged
		// 0x20000.
		let flagged = flags & 0x20000 == 0x20000;
		let researched = player(cx.gs, me as u32).research == tech;
		let font = match (flagged, researched) {
			(true, true) => TreeFont::FlaggedResearch,
			(true, false) => TreeFont::Flagged,
			(false, true) => TreeFont::Research,
			(false, false) => TreeFont::Tech,
		};
		let font = tree(cx, id).fonts[font as usize];
		let s = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
		s.set_font(cx.es, font, None, None, None);
		if flagged {
			const MARKER_X: [i32; 4] = [0x58, 0x91, 0x91, 0xac];
			const MARKER_Y: [i32; 4] = [0, -4, -4, -4];
			let mx = (left + MARKER_X[style as usize]) as u32;
			let my = (top + MARKER_Y[style as usize]) as u32;
			let nav = tree(cx, id).nav_sprites.map(|sprite| sprite.0);
			draw_sprite(cx, nav[5], surface(id), mx, my, None);
			let shade = cx.gs.scenario.explosion_palette.clone().unwrap_or_default();
			crate::main::main_gui::sprite_onto(cx, nav[6], surface(id), |calls, s, d| {
				s.draw_16_shadows(
					civ3_engine::pcx::BufferOwner::es(calls),
					Some(d),
					mx,
					my,
					&shade,
					None,
				)
			});
		}
		// Its text: its goal's number, its name, in debug mode the players in
		// the game that know it, and where the player may research it, its
		// turns.
		let mut temp = *cx.es.temp_str;
		temp.data_mut()[0] = 0;
		if row.goal != 0 {
			temp.append(&decimal(row.order));
			temp.append(b".");
		}
		temp.append(record_name(cx, tech).view());
		if debugging(cx) {
			temp.append(b" ");
			for other in 1..32 {
				if !in_game(cx, other) || !has(cx, other) {
					continue;
				}
				temp.append(&decimal(other));
				temp.append(b",");
			}
		}
		if thief == -1 && researchable(cx, me) && (row.goal == 0 || row.order == 1) {
			temp.append(b" ");
			temp.append(b"(");
			Leader::tech_turns_left_string(&mut cx.rules(), me, temp.data_mut(), tech, true);
			temp.append(b")");
		}
		if row.hovered != 0 {
			let colour = tree(cx, id).hover_colour;
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(id)
				.surface
				.set_text_color(colour, !0, 2, 2);
		}
		// Cut to the room with an ellipsis, but in debug mode.
		let width =
			|cx: &mut UiCx<'_>, text: &[u8]| Buffer::text_width(cx, surface(id), Some(text)) as i32;
		let text = temp.view().to_vec();
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone
				.advisors
				.tech_names
				.insert(tech, crate::labels::text(&text));
		}
		if !debugging(cx) && width(cx, &text) + 0xa > room {
			let mut cut_text = FixedString::<0x100>::new();
			let mut kept_text = FixedString::<0x100>::new();
			let mut cut = false;
			let mut k = 0;
			while !cut {
				let n = k + 1;
				if text.len() < n {
					kept_text.assign(&text);
					break;
				}
				cut_text.data_mut()[..n].copy_from_slice(&text[..n]);
				cut_text.data_mut()[n] = 0;
				if width(cx, cut_text.view()) + 0xa > room {
					cut = true;
				} else {
					kept_text.data_mut()[..n].copy_from_slice(&cut_text.data()[..n]);
					kept_text.data_mut()[n] = 0;
				}
				k += 1;
			}
			temp.data_mut()[0] = 0;
			temp.append(kept_text.view());
			if cut {
				temp.append(b"...");
			}
		}
		*cx.es.temp_str = temp;
		let text = temp.view().to_vec();
		Buffer::draw_text(
			cx,
			surface(id),
			&text,
			(left + 0xf) as u32,
			(top + 0x12) as u32,
			text.len() as i32,
		);
	}

	/// The tree's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(TECH_CHOOSER_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(TECH_CHOOSER_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its constructor: the advisors' base, two arrows (0x12e8), a button
	/// (0x2090) and two arrays of sprites (7 at 0x27b0 and the techs' 64 at
	/// 0x28e4), and its vtables; its texts empty, its rows' dwords none, its
	/// pointers null.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorChild::construct(cx, id);
		TechChooser::set_class(cx, id);
		let (buttons, sprites) = {
			let t = tree(cx, id);
			let buttons = [t.era_buttons[0].id, t.era_buttons[1].id, t.close.id];
			let sprites: Vec<_> = t.nav_sprites.iter().chain(&t.boxes).map(|s| s.0).collect();
			(buttons, sprites)
		};
		for button in buttons {
			FlatButton::construct(cx, button);
		}
		for sprite in sprites {
			cx.es.sprites[sprite] = Sprite::new();
		}
		let t = tree_mut(cx, id);
		t.stole = 0;
		for label in &mut t.labels {
			label.data_mut()[0] = 0;
		}
		for path in &mut t.art_paths {
			path.data_mut()[0] = 0;
		}
		t.shown_player = !0;
		t.hover_colour = !0;
		t.hovered = -1;
		t.colours = [!0; 5];
		t.thief = -1;
		t.player = !0;
		t.target_city = None;
		t.queued = 0;
		t.rows = None;
		t.tech_queue = None;
		t.icons = None;
	}

	/// Its destructor: its icons and rows freed, then its members'
	/// destructors and the advisors' base's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		TechChooser::set_class(cx, id);
		if let Some(icons) = tree_mut(cx, id).icons.take() {
			delete_sprites(cx, icons);
		}
		tree_mut(cx, id).rows = None;
		let (buttons, sprites) = {
			let t = tree(cx, id);
			let buttons = [t.era_buttons[0].id, t.era_buttons[1].id, t.close.id];
			let sprites: Vec<_> = t.nav_sprites.iter().chain(&t.boxes).map(|s| s.0).collect();
			(buttons, sprites)
		};
		for &sprite in sprites.iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite] = lent;
		}
		for &button in buttons.iter().rev() {
			FlatButton::destruct(cx, button);
		}
		AdvisorChild::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		TechChooser::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same through its surface's
	/// vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		TechChooser::delete_instance(cx, id, free);
	}
}

fn record_name(cx: &UiCx<'_>, tech: i32) -> FixedString<32> {
	scenario::tech(cx.gs, tech).name
}

fn worker_job_tech(gs: &GameState, job: i32) -> i32 {
	let jobs = gs.scenario.worker_jobs.as_deref().unwrap_or_default();
	jobs[job as usize].required_tech
}

fn surface_width_of(cx: &UiCx<'_>, surface: &Buffer) -> u32 {
	surface
		.jgl_buffer
		.map_or(0, |jgl| cx.es.jgl_state.surfaces[jgl].width())
}

fn surface_height_of(cx: &UiCx<'_>, surface: &Buffer) -> u32 {
	surface
		.jgl_buffer
		.map_or(0, |jgl| cx.es.jgl_state.surfaces[jgl].height())
}

/// `width` by `height` of the advisors' background at (x, y) copied onto
/// the tree.
fn copy_background(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, width: u32, height: u32) {
	let back = SurfaceAt::Form(cx.ui.advisors.id);
	cx.with_surfaces(back, surface(id), |calls, from, onto| {
		from.copy_same_area(
			civ3_engine::pcx::BufferOwner::es(calls),
			Some(onto),
			x,
			y,
			width,
			height,
		)
	});
}

/// `Queue_1K<int>::removeCell` shifts the following goals, including the
/// cell after the last goal, before decrementing the count.
pub fn tech_queue_remove_cell(ring: &mut TechQueue, index: i32) {
	let mut k = index;
	while k < ring.count {
		ring.items[ring_index(ring.start + k)] = ring.items[ring_index(ring.start + k + 1)];
		k += 1;
	}
	ring.changed = 1;
	ring.count -= 1;
}

/// A tech's row made a goal, after its prerequisites' rows (which the
/// rows' own `rows` names, the tree's), where its player does not know it:
/// the tech added to the ring and its order the count of goals made.
pub fn tech_display_select(
	gs: &mut GameState,
	rows: &mut [TechDisplay],
	row: usize,
	order: &mut u32,
	ring: PlayerTechQueue,
) {
	if rows[row].goal != 0 {
		return;
	}
	let tech = rows[row].tech;
	let p = rows[row].player as i32;
	if Leader::has_tech(gs, p, tech as i32) {
		return;
	}
	rows[row].goal = 1;
	for k in 0..4 {
		let need = scenario::tech(gs, tech as i32).prerequisites[k];
		if need != -1 {
			tech_display_select(gs, rows, need as usize, order, ring);
		}
	}
	let leader = &mut player_mut(gs, ring.0 as u32).research_goals;
	leader.items[ring_index(leader.start + leader.count)] = tech as i32;
	leader.count += 1;
	leader.changed = 1;
	*order += 1;
	rows[row].order = *order as i32;
}

/// The player's research goals sent to the others (mp_send_tech_queue_change,
/// 0x00471790), where the session has others to tell: the message of kind
/// 0x14, with the player, the ring's type word (its original vtable), its
/// start, count and items.
pub fn mp_send_tech_queue_change(cx: &mut UiCx<'_>, player_slot: i32) {
	let goals = player(cx.gs, player_slot as u32).research_goals.clone();
	let mut head = MessageHead::default();
	crate::net::message::make(
		cx,
		&mut head,
		MessageKind::TechQueueChange,
		0x444,
		0,
		TO_ALL,
	);
	// The message's body past its head: the player (0x30), the ring's type
	// (0x34), its changed byte and padding (0x38), its start (0x3c), its
	// count (0x40) and its items (0x44).
	let mut body = Vec::with_capacity(0x414);
	body.extend_from_slice(&player_slot.to_le_bytes());
	body.extend_from_slice(&civ3_base::symbols::globals::TECH_QUEUE_VTABLE.to_le_bytes());
	body.extend_from_slice(&[1, 0, 0, 0]);
	body.extend_from_slice(&goals.start.to_le_bytes());
	body.extend_from_slice(&goals.count.to_le_bytes());
	for item in goals.items.iter() {
		body.extend_from_slice(&item.to_le_bytes());
	}
	if cx.gs.mp_peer.started() {
		crate::net::layer_state::message_send(cx, 0, &mut head, &body, 8);
	}
}

/// A player's research goals (`Leader::research_goals`).
pub fn player_ring_of(player: i32) -> PlayerTechQueue {
	PlayerTechQueue(player)
}

/// The static tree's constructor, and its exit destructor registered.
pub fn tech_tree_static_init(cx: &mut UiCx<'_>) {
	let tree = cx.ui.tech_chooser.id;
	TechChooser::construct(cx, tree);
	at_exit(cx, ExitDestroyer::TechChooserStaticDestruct);
}
