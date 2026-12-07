//! The Hall of Fame's screen (`crate::hall_of_fame_screen::HallOfFame`):
//! its set-up and show, its drawing (the title and check box, the
//! civilizations to show, the table of high scores and its heads), its
//! mouse, its button and its timer; the table's list of the scores shown,
//! made of copies of the scores of the civilizations checked and sorted by
//! a column; a high score's and a list's deleting destructors; and the
//! high scores' read.
//!
//! The set-up's text reader and surface and the title's rectangle are where
//! the original's frames have them.

use civ3_base::FixedString;
use civ3_base::crt::qsort::qsort;
use civ3_base::crt::scan;
use civ3_base::crt::streams::{at_eof, fopen};
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{str_mouseoverleft, str_space};
use civ3_base::text::{TextRead, cstr};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::files::TextReader;
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::state::scenario;

use crate::art::interface_art::line_or_empty;
use crate::art_loader::{Art, cut_from, draw_sprite};
use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_host::window_set_host;
use crate::hall_of_fame_screen::{HallOfFame, HallRect, HighScore, HighScoreList, HighScoreRef};
use crate::popup::popup_reset::close_popups;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_hall_of_fame_background = b"art\\Advisors\\hall_o_fame_background.pcx");
	civ3_base::string!(pub str_hall_of_fame_win = b"HALL_OF_FAME_WIN");
	civ3_base::string!(pub str_high_scores = b"HighScores.cv3");
	civ3_base::string!(pub str_read = b"r");
}
use source_literals::*;

/// The form's size and the places of its background's picture and button.
const width: i32 = 0x400;
const height: i32 = 0x300;
const button_x: i32 = 0x3de;
const button_y: i32 = 0x2da;
/// The civilizations' boxes: four to a column of 0x5f from x 0xda, rows of
/// 0x10 from y 0x7e.
const civilizations_x: i32 = 0xda;
const civilizations_column: i32 = 0x5f;
const civilizations_y: i32 = 0x7e;
const civilizations_row: i32 = 0x10;
fn civilization_x(k: i32) -> i32 {
	k / 4 * civilizations_column + civilizations_x
}
fn civilization_y(k: i32) -> i32 {
	k % 4 * civilizations_row + civilizations_y
}
/// The table: its heads' x (the rank's, then the five columns') and y, and
/// its rows' first y and step; ten rows at most.
const rank_x: i32 = 0xc4;
const heads_y: i32 = 0xe1;
const head_x: [i32; HallOfFame::head_count as usize] = [0x101, 0x13e, 0x216, 0x272, 0x2ce];
const first_row: i32 = 0x10a;
const row_step: i32 = 0x24;
const most_rows: i32 = 10;
const name_width: i32 = 0xd8;
/// The check box's sprites (check_box_sprites': unchecked, checked) and
/// label.
const check_x: i32 = 0x26e;
const check_y: i32 = 0x62;
const check_label_x: i32 = 0x282;
const check_label_y: i32 = 0x67;

/// The colours, RGB555's with a solid colour's top bit: the originals ask
/// jgl's IsRGB565 (slot 0xb4) before each and compose the 555 values, which
/// it answers for every surface; the last two heads take color_from_rgb's
/// instead.
const black: u32 = 0x80000000;
const white: u32 = 0x80007fff;
const hovered_color: u32 = 0x80005960;
const chosen_color: u32 = 0x800001d7;

fn hall<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a HallOfFame {
	cx.ui.windows.part::<HallOfFame>(id)
}

fn hall_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut HallOfFame {
	cx.ui.windows.part_mut::<HallOfFame>(id)
}

/// The label `k`'s text. A label past the 24 (a score's kind of end past
/// the labels, of an edited HighScores.cv3) is empty, where the original
/// reads the memory past them.
fn label(cx: &UiCx<'_>, id: WindowId, k: u32) -> Vec<u8> {
	hall(cx, id)
		.labels
		.get(k as usize)
		.map_or_else(Vec::new, |text| text.view().to_vec())
}

/// The RACE records the screen offers: the scenario's count.
fn civilization_count(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.civilization_count
}

/// Whether `race` is one of the scenario's RACE records.
fn is_civilization(cx: &UiCx<'_>, race: i32) -> bool {
	(0..civilization_count(cx)).contains(&race)
}

/// The originals' strcpy into temp_str.
fn to_temp(cx: &mut UiCx<'_>, src: &[u8]) {
	cx.es.temp_str.assign(src);
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

fn style(cx: &mut UiCx<'_>, id: WindowId, color: u32) {
	SurfaceAt::Form(id)
		.get(cx)
		.set_style0(color, 0xffffffff, 2, 2);
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<DrawingFontRef>) {
	let es: &civ3_engine::state::EngineState = cx.es;
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_font(es, font, None, None, None);
}

fn font(cx: &UiCx<'_>, size: u32, style_bits: u32) -> Option<DrawingFontRef> {
	font_get(cx, size as i32, style_bits as i32)
}

/// temp_str drawn at (x, y), in the surface's font or in `with`.
fn draw_temp(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let text = temp(cx);
	Surface::draw_text(
		cx,
		SurfaceAt::Form(id),
		&text,
		x as u32,
		y as u32,
		text.len() as i32,
	);
}
fn draw_temp_with(cx: &mut UiCx<'_>, id: WindowId, with: Option<DrawingFontRef>, x: i32, y: i32) {
	let text = temp(cx);
	Surface::draw_text_at(
		cx,
		SurfaceAt::Form(id),
		with,
		&text,
		x as u32,
		y as u32,
		text.len() as i32,
	);
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::refresh(cx, id);
}

/// The form closed as its button, its key and its corner close it.
fn close(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::end_modal(cx, id);
	dispatch::close(cx, id);
}

/// A black form over the whole screen, made before the Hall of Fame's so it
/// lies under it, where the screen is larger than the form. The set-up
/// redraws the whole screen, which the form covers only at 1024 by 768, so
/// on a larger screen the main screen's map and controls would show around
/// it.
fn cover_screen(cx: &mut UiCx<'_>) -> Option<WindowId> {
	let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
	if sw == width && sh == height {
		return None;
	}
	let cover = cx.ui.windows.make::<Form>(cx.es).id;
	Form::construct(cx, cover);
	let main_screen = cx.ui.main_screen.id;
	Form::create(
		cx,
		cover,
		0,
		0,
		sw,
		sh,
		None,
		0x20,
		Some(main_screen),
		None,
		None,
	);
	Form::clear(cx, cover, black);
	window_open(cx, cover, 0);
	Some(cover)
}

fn sound(cx: &mut UiCx<'_>, effect: u32) {
	civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), effect);
}

/// Which of the Hall of Fame's two lists.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ListAt {
	/// `HallOfFame::scores`
	Scores,
	/// `HallOfFame::shown`
	Shown,
}

fn list(cx: &UiCx<'_>, id: WindowId, at: ListAt) -> HighScoreList {
	let h = hall(cx, id);
	match at {
		ListAt::Scores => h.scores,
		ListAt::Shown => h.shown,
	}
}

fn list_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId, at: ListAt) -> &'a mut HighScoreList {
	let h = hall_mut(cx, id);
	match at {
		ListAt::Scores => &mut h.scores,
		ListAt::Shown => &mut h.shown,
	}
}

/// The nodes of a list from its first, counted with its cursor, which ends
/// at none.
fn count_nodes(cx: &mut UiCx<'_>, id: WindowId, at: ListAt) -> i32 {
	let mut n = 0;
	let first = list(cx, id, at).first;
	list_mut(cx, id, at).cursor = first;
	while let Some(node) = list(cx, id, at).cursor {
		n += 1;
		let next = cx.ui.high_scores[node].next;
		list_mut(cx, id, at).cursor = next;
	}
	n
}

/// A list's nodes deleted, each through its vtable, from the first.
fn empty_list(cx: &mut UiCx<'_>, id: WindowId, at: ListAt) {
	let first = list(cx, id, at).first;
	list_mut(cx, id, at).cursor = first;
	while let Some(node) = list(cx, id, at).cursor {
		let next = cx.ui.high_scores[node].next;
		list_mut(cx, id, at).cursor = next;
		if let Some(first) = list(cx, id, at).first {
			HighScore::delete_with(cx, first, 1);
		}
		list_mut(cx, id, at).first = next;
	}
}

/// The text order of the comparisons: strcmp's, as -1, 0 or 1.
fn compare_text(a: &[u8], b: &[u8]) -> i32 {
	match cstr::view(a).cmp(cstr::view(b)) {
		std::cmp::Ordering::Less => -1,
		std::cmp::Ordering::Equal => 0,
		std::cmp::Ordering::Greater => 1,
	}
}

/// The comparisons' order of two numbers: 1 where `a` is the greater, -1
/// where it is the less (the originals' setge, after their test of
/// equality).
fn sign(a: i32, b: i32) -> i32 {
	if a == b {
		0
	} else if a >= b {
		1
	} else {
		-1
	}
}

/// The table's columns.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Column {
	Score,
	Name,
	Civilization,
	Difficulty,
	Victory,
}

/// A text of a score that a column orders by: its name, its civilization
/// (its RACE record's name; none for a race past the records, of an edited
/// HighScores.cv3, whose record the original reads past the table), or its
/// kind of end's label.
fn order_text(cx: &mut UiCx<'_>, column: Column, s: &HighScore) -> Vec<u8> {
	match column {
		Column::Name => s.name_text(),
		Column::Civilization => {
			let records = cx.gs.scenario.civilizations.as_ref().map_or(0, Vec::len);
			if (s.race as u32 as usize) < records {
				scenario::civilization(cx.gs, s.race)
					.get_name(cx.es)
					.to_vec()
			} else {
				Vec::new()
			}
		}
		Column::Victory => {
			let screen = cx.ui.hall_of_fame.id;
			label(
				cx,
				screen,
				HallOfFame::first_victory.wrapping_add(s.victory as u32),
			)
		}
		Column::Score | Column::Difficulty => Vec::new(),
	}
}

/// The orders of the table's columns, of the two scores: by score, the
/// higher first; by the name, the civilization (its RACE record's name) or
/// the kind of the end, each as spell_out_umlauts makes it into the two
/// texts on the frame, then by score; by difficulty, the higher first, then
/// by score; the end's, then a loss before a win, then by score. The other
/// way of each swaps the two scores' places. The original spells each text
/// into a 0x48-byte stack buffer, which an edited name or label can
/// overrun; the spelling here is as long as the whole expanded text.
fn order(cx: &mut UiCx<'_>, column: Column, a: HighScoreRef, b: HighScoreRef) -> i32 {
	let first = cx.ui.high_scores[a].clone();
	let second = cx.ui.high_scores[b].clone();
	let by_text = |cx: &mut UiCx<'_>| {
		let a_text = order_text(cx, column, &first);
		let b_text = order_text(cx, column, &second);
		let mut one = vec![0u8; a_text.len() * 2 + 1];
		let mut two = vec![0u8; b_text.len() * 2 + 1];
		spell_out_umlauts(&mut one, &a_text);
		spell_out_umlauts(&mut two, &b_text);
		compare_text(&one, &two)
	};
	match column {
		Column::Score => sign(second.score, first.score),
		Column::Difficulty => {
			let r = sign(second.difficulty, first.difficulty);
			if r != 0 {
				return r;
			}
			sign(second.score, first.score)
		}
		Column::Name | Column::Civilization => {
			let r = by_text(cx);
			if r != 0 {
				return r;
			}
			sign(second.score, first.score)
		}
		Column::Victory => {
			let r = by_text(cx);
			if r != 0 {
				return r;
			}
			let r = sign(first.won, second.won);
			if r != 0 {
				return r;
			}
			sign(second.score, first.score)
		}
	}
}

pub fn order_score(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Score, a, b)
}
pub fn order_score_reverse(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Score, b, a)
}
pub fn order_name(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Name, a, b)
}
pub fn order_name_reverse(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Name, b, a)
}
pub fn order_civilization(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Civilization, a, b)
}
pub fn order_civilization_reverse(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Civilization, b, a)
}
pub fn order_difficulty(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Difficulty, a, b)
}
pub fn order_difficulty_reverse(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Difficulty, b, a)
}
pub fn order_victory(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Victory, a, b)
}
pub fn order_victory_reverse(cx: &mut UiCx<'_>, a: HighScoreRef, b: HighScoreRef) -> i32 {
	order(cx, Column::Victory, b, a)
}

/// A comparison of the sort, by its original function.
type Order = fn(&mut UiCx<'_>, HighScoreRef, HighScoreRef) -> i32;

impl HighScore {
	/// A score of the heap made: its vtable, the rest zero.
	pub fn new() -> Self {
		Self {
			vtable: civ3_base::vtable!(high_score_vtable),
			..Self::default()
		}
	}

	/// The name read as a C string across the five numbers that follow it,
	/// up to the first zero byte (stopping at `won` rather than reading into
	/// `next`).
	pub fn name_text(&self) -> Vec<u8> {
		let mut r = TextRead::new();
		r.from_text(&self.name)
			.from_value(self.race)
			.from_value(self.score)
			.from_value(self.difficulty)
			.from_value(self.victory)
			.from_value(self.won);
		r.take()
	}

	/// The scalar deleting destructor of a high score (its vtable's slot
	/// 0): its vtable put back, and the node freed for bit 0.
	pub fn delete_with(cx: &mut UiCx<'_>, node: HighScoreRef, flags: u32) {
		cx.ui.high_scores[node].vtable = civ3_base::vtable!(high_score_vtable);
		if flags as u8 & 1 != 0 {
			cx.ui.high_scores.remove(node);
		}
	}
}

impl HighScoreList {
	/// Its constructor: its vtable, no first and no cursor.
	pub fn new() -> Self {
		Self {
			vtable: civ3_base::vtable!(high_score_list_vtable),
			first: None,
			cursor: None,
		}
	}

	/// Its destructor: each score deleted, from the first.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId, at: ListAt) {
		list_mut(cx, id, at).vtable = civ3_base::vtable!(high_score_list_vtable);
		empty_list(cx, id, at);
	}

	/// Its scalar deleting destructor. The lists are the Hall of Fame's
	/// members, which nothing deletes, so the block's freeing of bit 0 has
	/// nothing to free.
	pub fn delete_with(cx: &mut UiCx<'_>, id: WindowId, at: ListAt, _flags: u32) {
		HighScoreList::destruct(cx, id, at);
	}

	/// A copy of `from` put in the list before the first score not above
	/// its own.
	pub fn insert(cx: &mut UiCx<'_>, id: WindowId, at: ListAt, from: &HighScore) {
		let mut node = HighScore::new();
		// strcpy of the name. One of 0x100 bytes without a NUL, from an
		// edited file's name of 0x100 bytes or more (read_scores), runs the
		// original's on into the numbers after it to their first zero byte,
		// and the copies below write them again: the whole field stays.
		if from.name.size() < FixedString::<0x100>::CAPACITY {
			node.name.assign(from.name.view());
		} else {
			node.name = from.name;
		}
		node.race = from.race;
		node.victory = from.victory;
		node.score = from.score;
		node.difficulty = from.difficulty;
		node.won = from.won;
		node.next = None;
		let score = node.score;
		let node = cx.ui.high_scores.insert(node);
		let Some(first) = list(cx, id, at).first else {
			list_mut(cx, id, at).first = Some(node);
			return;
		};
		// The place before the first of a score not above the new one's.
		let mut before = None;
		list_mut(cx, id, at).cursor = Some(first);
		while let Some(cursor) = list(cx, id, at).cursor {
			if cx.ui.high_scores[cursor].score <= score {
				break;
			}
			before = Some(cursor);
			let next = cx.ui.high_scores[cursor].next;
			list_mut(cx, id, at).cursor = next;
		}
		let cursor = list(cx, id, at).cursor;
		let Some(before) = before else {
			cx.ui.high_scores[node].next = cursor;
			list_mut(cx, id, at).first = Some(node);
			return;
		};
		if cursor.is_some() {
			cx.ui.high_scores[node].next = cursor;
		}
		cx.ui.high_scores[before].next = Some(node);
	}

	/// The list sorted by a column (0 to 4, the heads'; none for another),
	/// the other way where `reversed`.
	pub fn sort(cx: &mut UiCx<'_>, id: WindowId, at: ListAt, column: i32, reversed: i32) {
		let Some(first) = list(cx, id, at).first else {
			return;
		};
		let mut nodes = Vec::new();
		let mut s = Some(first);
		while let Some(node) = s {
			nodes.push(node);
			s = cx.ui.high_scores[node].next;
		}
		const orders: [[Order; 2]; 5] = [
			[order_score, order_score_reverse],
			[order_name, order_name_reverse],
			[order_civilization, order_civilization_reverse],
			[order_difficulty, order_difficulty_reverse],
			[order_victory, order_victory_reverse],
		];
		if column as u32 <= 4 {
			let compare = orders[column as usize][usize::from(reversed != 0)];
			qsort(&mut nodes, |a, b| compare(cx, *a, *b));
		}
		let mut last = nodes[0];
		let l = list_mut(cx, id, at);
		l.first = Some(last);
		l.cursor = Some(last);
		for &node in &nodes[1..] {
			cx.ui.high_scores[last].next = Some(node);
			last = node;
		}
		cx.ui.high_scores[last].next = None;
	}
}

impl HallOfFame {
	/// The form's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(hall_of_fame_vtable);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(hall_of_fame_part_vtable),
			owner_window: Some(id),
		};
	}

	/// Its constructor, its members': its form, its background and its two
	/// unused sprites, its button, its lists of scores and its scroll bar.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		HallOfFame::set_class(cx, id);
		let h = hall(cx, id);
		let sprites = [h.background.0, h.unused_1e00.0, h.unused_1e2c.0];
		let (button, bar) = (h.button.id, h.scroll_bar.id);
		for sprite in sprites {
			cx.es.sprites[sprite] = Sprite::new();
		}
		Button::construct(cx, button);
		let h = hall_mut(cx, id);
		h.scores = HighScoreList::new();
		h.shown = HighScoreList::new();
		ScrollBar::construct(cx, bar);
	}

	/// Its destructor, its members' the last first, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		HallOfFame::set_class(cx, id);
		let h = hall(cx, id);
		let sprites = [h.background.0, h.unused_1e00.0, h.unused_1e2c.0];
		let (button, bar) = (h.button.id, h.scroll_bar.id);
		ScrollBar::destruct(cx, bar);
		HighScoreList::destruct(cx, id, ListAt::Shown);
		HighScoreList::destruct(cx, id, ListAt::Scores);
		Button::destruct(cx, button);
		for sprite in sprites.into_iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite] = lent;
		}
		Form::destruct(cx, id);
	}

	/// The Hall of Fame's set-up: the background, the form made in the
	/// middle of the screen and shown over the main screen, its labels, its
	/// button, the boxes of the civilizations' names and of the heads, the
	/// order by score and the scores read; 1.
	pub fn set_up(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		let art = Art::resolve(cx, str_hall_of_fame_background.get());
		surface.read_pcx(cx, &art, None, 0, 0x100, 2);
		let background = hall(cx, id).background.0;
		cut_from(cx, background, &surface, 0, 0, width, height, 1, 1);
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let (left, top) = ((sw - width) / 2, (sh - height) / 2);
		let main_screen = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			left,
			top,
			width,
			height,
			None,
			0x20,
			Some(main_screen),
			None,
			None,
		);
		window_set_host(cx, Some(id));
		Window::show(cx, id);
		window_set_host(cx, Some(main_screen));
		Window::show(cx, main_screen);
		// Becoming the host moved the form to the screen's corner, which is
		// only its middle on a screen of the form's size.
		Window::r#move(cx, id, left as u32, top as u32);
		for label in hall_mut(cx, id).labels.iter_mut() {
			label.data_mut()[0] = 0;
		}
		reader.init(HallOfFame::label_size);
		let labels_file = cx.es.labels_file.get();
		let labels = Art::resolve(cx, labels_file);
		if !reader.open(cx.es, Some(&labels), Some(str_hall_of_fame_win.get())) {
			for k in 0..HallOfFame::label_count as usize {
				let line = line_or_empty(reader.read_line());
				civ3_io::cp1252::copy_bounded(hall_mut(cx, id).labels[k].data_mut(), &line);
			}
		}
		reader.close();
		surface.release_surface(cx.es);
		let h = hall_mut(cx, id);
		h.all_checked = 0;
		h.cleared = 0;
		let button = h.button.id;
		let close_sprites = cx.ui.close_button_sprites;
		let (w, ht) = {
			let s = &cx.es.sprites[close_sprites[0]];
			(s.width, s.height)
		};
		Button::create_button(cx, button, None, 0, button_x, button_y, w, ht, Some(id), 0);
		let b = cx.ui.windows.part_mut::<Button>(button);
		for k in 0..3 {
			b.images[k] = Some(close_sprites[k]);
		}
		let part = SurfaceAt::Form(id);
		for k in 0..civilization_count(cx) - 1 {
			let left = civilization_x(k);
			let name = scenario::civilization(cx.gs, k + 1)
				.get_noun(cx.es)
				.to_vec();
			let right = Surface::text_width(cx, part, Some(&name)) as i32 + left;
			// The boxes past the 32 of an edited scenario's records, which
			// the original writes over the fields after them, are kept
			// nowhere.
			if let Some(box_) = hall_mut(cx, id).civilizations.get_mut(k as usize) {
				box_.left = left;
				box_.right = right;
				box_.top = civilization_y(k);
				box_.bottom = civilization_y(k) + civilizations_row;
			}
		}
		for k in 0..HallOfFame::head_count {
			let h = Surface::baseline_height(cx, part) as i32;
			let text = label(cx, id, HallOfFame::first_head + k);
			let w = Surface::text_width(cx, part, Some(&text)) as i32;
			let head = &mut hall_mut(cx, id).heads[k as usize];
			head.left = head_x[k as usize];
			head.top = heads_y;
			head.right = w + head_x[k as usize];
			head.bottom = h + heads_y;
		}
		let set = |r: &mut HallRect, left: i32, top: i32, right: i32, bottom: i32| {
			r.left = left;
			r.right = right;
			r.top = top;
			r.bottom = bottom;
		};
		let h = hall_mut(cx, id);
		set(&mut h.check_box, check_x, check_y, 0x27e, 0x72);
		set(&mut h.close_box, 0x2da, 0x16, 0x34c, 0x66);
		h.column = 0;
		h.reversed = 0;
		HallOfFame::read_scores(cx, id);
		reader.destruct();
		surface.destruct(cx);
		true
	}

	/// Its show (game_end's and the Campaigns screen's): set up, opened
	/// over the popups closed, and run, over black where the screen is
	/// larger than the form.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		let cover = cover_screen(cx);
		HallOfFame::set_up(cx, id);
		window_open(cx, id, 0);
		close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
		if let Some(cover) = cover {
			Form::destruct(cx, cover);
			cx.ui.windows.free(cx.es, cover);
		}
	}

	/// `void paint()`, slot 0x58: white, the background, the title and the
	/// check box, the civilizations, the table and the button.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
		cx.with_surface(SurfaceAt::Form(id), |calls, surface| {
			lines.init(civ3_engine::pcx::SurfaceOwner::es(calls), Some(surface));
		});
		cx.es.opengl_renderer = lines;
		Form::clear(cx, id, white);
		let background = hall(cx, id).background.0;
		draw_sprite(cx, background, SurfaceAt::Form(id), 0, 0, None);
		HallOfFame::draw_title(cx, id);
		HallOfFame::draw_civilizations(cx, id);
		HallOfFame::draw_table(cx, id);
		// The original's tail jump to the button's draw.
		let button = hall(cx, id).button.id;
		dispatch::refresh(cx, button);
	}

	/// The title with the check box (checked where all_checked) and its
	/// label.
	pub fn draw_title(cx: &mut UiCx<'_>, id: WindowId) {
		let f = font(cx, 0x18, 0);
		set_font(cx, id, f);
		style(cx, id, black);
		let title = label(cx, id, HallOfFame::title);
		to_temp(cx, &title);
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x1a,
			right: 0x309,
			bottom: 0x34,
		};
		text_spread(cx.es.temp_str.data_mut(), HallOfFame::label_size, 0x20, 2);
		let text = temp(cx);
		Surface::draw_text_in_rect(cx, SurfaceAt::Form(id), &text, &mut rect, text.len() as i32);
		let check = cx.ui.check_box_sprites[if hall(cx, id).all_checked != 0 { 2 } else { 0 }];
		draw_sprite(
			cx,
			check,
			SurfaceAt::Form(id),
			check_x as u32,
			check_y as u32,
			None,
		);
		style(cx, id, black);
		let text = label(cx, id, HallOfFame::check_box_label);
		to_temp(cx, &text);
		let f = font(cx, 0xc, 0);
		draw_temp_with(cx, id, f, check_label_x, check_label_y);
	}

	/// The civilizations' names, the one under the mouse and those checked
	/// in their colours.
	pub fn draw_civilizations(cx: &mut UiCx<'_>, id: WindowId) {
		let head = label(cx, id, HallOfFame::civilizations_head);
		to_temp(cx, &head);
		cx.es.temp_append(str_space.get());
		style(cx, id, black);
		let f = font(cx, 0xe, 0);
		set_font(cx, id, f);
		draw_temp(cx, id, 0xc5, 0x64);
		style(cx, id, black);
		let f = font(cx, 0xc, 0);
		set_font(cx, id, f);
		for k in 0..civilization_count(cx) - 1 {
			let h = hall(cx, id);
			// A box past the 32 (an edited scenario's) is checked by none.
			let checked = h.shown_civilizations.get(k as usize).copied().unwrap_or(0);
			let color = if h.hovered == k {
				hovered_color
			} else if checked != 0 {
				chosen_color
			} else {
				black
			};
			style(cx, id, color);
			cx.es.temp_str.data_mut()[0] = 0;
			let noun = scenario::civilization(cx.gs, k + 1)
				.get_noun(cx.es)
				.to_vec();
			cx.es.temp_append(&noun);
			draw_temp(cx, id, civilization_x(k), civilization_y(k));
		}
	}

	/// The table: its heads, then a row of the shown list for each of its
	/// first ten scores of a civilization of the scenario's (the others'
	/// rows left empty), its lines in the civilization's colour, its rank,
	/// score, name, civilization, difficulty and kind of end, with "(Won)"
	/// or "(Lost)".
	pub fn draw_table(cx: &mut UiCx<'_>, id: WindowId) {
		HallOfFame::draw_heads(cx, id);
		let rows_font = font(cx, 0xc, 0);
		HallOfFame::fill_shown(cx, id);
		let mut rows = count_nodes(cx, id, ListAt::Shown);
		if rows < most_rows {
			rows = count_nodes(cx, id, ListAt::Shown);
		} else {
			rows = most_rows;
		}
		set_font(cx, id, rows_font);
		let first = hall(cx, id).shown.first;
		hall_mut(cx, id).shown.cursor = first;
		let mut y = first_row;
		let mut rank = 1;
		while rank < rows + 1 {
			let node = hall(cx, id)
				.shown
				.cursor
				.expect("the shown list has its rows");
			let s = cx.ui.high_scores[node].clone();
			// A score of a race past the scenario's records, as an edited
			// HighScores.cv3 can give, is skipped as one of a race past its
			// count is, where the original reads a record past the table.
			if is_civilization(cx, s.race) {
				HallOfFame::draw_row(cx, id, &s, rank, y, rows_font);
			}
			rank += 1;
			y += row_step;
			let next = cx.ui.high_scores[node].next;
			hall_mut(cx, id).shown.cursor = next;
		}
	}

	fn draw_row(
		cx: &mut UiCx<'_>,
		id: WindowId,
		s: &HighScore,
		rank: i32,
		y: i32,
		rows_font: Option<DrawingFontRef>,
	) {
		let gl = &mut cx.es.opengl_renderer;
		gl.set_opacity(0x80);
		gl.set_line_width(6);
		let civ = scenario::civilization(cx.gs, s.race);
		let colour = civ.civ_color(cx.gs, cx.es, civ.unique_colour);
		let gl = &mut cx.es.opengl_renderer;
		gl.set_color(colour);
		for below in [-6, 0, 6, 0xc] {
			gl.draw_line(0xb2, y + below, 0x34a, y + below);
		}
		let text_y = y - 3;
		write_decimal(cx.es.temp_str.data_mut(), rank);
		let suffix = label(cx, id, HallOfFame::rank_suffix);
		cx.es.temp_append(&suffix);
		draw_temp_with(cx, id, rows_font, rank_x, text_y);
		write_decimal(cx.es.temp_str.data_mut(), s.score);
		draw_temp_with(cx, id, rows_font, head_x[0], text_y);
		to_temp(cx, &s.name_text());
		let text = temp(cx);
		Surface::draw_wrapped_at(
			cx,
			SurfaceAt::Form(id),
			Some(&text),
			head_x[1],
			text_y,
			name_width,
		);
		cx.es.temp_str.data_mut()[0] = 0;
		let noun = scenario::civilization(cx.gs, s.race)
			.get_noun(cx.es)
			.to_vec();
		cx.es.temp_append(&noun);
		draw_temp_with(cx, id, rows_font, head_x[2], text_y);
		// A difficulty past the scenario's records, of an edited
		// HighScores.cv3, is shown without a name, where the original reads
		// a record past the table.
		let records = cx.gs.scenario.difficulties.as_ref().map_or(0, Vec::len);
		let difficulty = if (s.difficulty as u32 as usize) < records {
			scenario::difficulty(cx.gs, s.difficulty)
				.name
				.view()
				.to_vec()
		} else {
			Vec::new()
		};
		to_temp(cx, &difficulty);
		draw_temp_with(cx, id, rows_font, head_x[3], text_y);
		let end = label(
			cx,
			id,
			HallOfFame::first_victory.wrapping_add(s.victory as u32),
		);
		to_temp(cx, &end);
		if s.won == 0 || s.won == 1 {
			cx.es.temp_append(str_space.get());
			let result = label(
				cx,
				id,
				if s.won != 0 {
					HallOfFame::win
				} else {
					HallOfFame::loss
				},
			);
			cx.es.temp_append(&result);
		}
		draw_temp_with(cx, id, rows_font, head_x[4], text_y);
	}

	/// The heads, the one under the mouse and the column's in their
	/// colours.
	pub fn draw_heads(cx: &mut UiCx<'_>, id: WindowId) {
		// A font asked for and not used.
		let _ = font(cx, 0xc, 4);
		style(cx, id, chosen_color);
		let head = label(cx, id, HallOfFame::rank_head);
		to_temp(cx, &head);
		draw_temp(cx, id, rank_x, heads_y);
		for k in 0..HallOfFame::head_count {
			let h = hall(cx, id);
			let hovered = h.hovered == HallOfFame::head(k as i32);
			let chosen = h.column == k as i32;
			let color = if k < 3 {
				if hovered {
					hovered_color
				} else if chosen {
					chosen_color
				} else {
					black
				}
			} else if hovered {
				color_from_rgb(0xb4, 0x5e, 0)
			} else if chosen {
				color_from_rgb(0, 0x73, 0xb9)
			} else {
				color_from_rgb(0, 0, 0)
			};
			style(cx, id, color);
			let text = label(cx, id, HallOfFame::first_head + k);
			to_temp(cx, &text);
			if k < 3 {
				draw_temp(cx, id, head_x[k as usize], heads_y);
			} else {
				let text = temp(cx);
				surface_draw_string(
					cx,
					SurfaceAt::Form(id),
					Some(&text),
					head_x[k as usize],
					heads_y,
				);
			}
		}
		style(cx, id, color_from_rgb(0, 0, 0));
	}

	/// The shown list made again: a copy of each score of a civilization
	/// checked (of all where none or all are), sorted by the column.
	pub fn fill_shown(cx: &mut UiCx<'_>, id: WindowId) {
		let mut n = count_nodes(cx, id, ListAt::Scores);
		let first = hall(cx, id).scores.first;
		hall_mut(cx, id).scores.cursor = first;
		empty_list(cx, id, ListAt::Shown);
		let checked = hall(cx, id)
			.shown_civilizations
			.iter()
			.filter(|&&checked| checked != 0)
			.count();
		let next_of = |cx: &mut UiCx<'_>, node: HighScoreRef| {
			let next = cx.ui.high_scores[node].next;
			hall_mut(cx, id).scores.cursor = next;
		};
		if checked != 0 && checked != 32 {
			// Each score of a civilization checked: box k is RACE record
			// k + 1's.
			while n > 0 {
				let node = hall(cx, id)
					.scores
					.cursor
					.expect("the scores have their count");
				let score = cx.ui.high_scores[node].clone();
				for k in 0..32 {
					if k + 1 == score.race && hall(cx, id).shown_civilizations[k as usize] != 0 {
						HighScoreList::insert(cx, id, ListAt::Shown, &score);
					}
				}
				next_of(cx, node);
				n -= 1;
			}
		} else {
			while n > 0 {
				let node = hall(cx, id)
					.scores
					.cursor
					.expect("the scores have their count");
				let score = cx.ui.high_scores[node].clone();
				HighScoreList::insert(cx, id, ListAt::Shown, &score);
				next_of(cx, node);
				n -= 1;
			}
		}
		let (column, reversed) = (hall(cx, id).column, hall(cx, id).reversed);
		HighScoreList::sort(cx, id, ListAt::Shown, column, reversed);
	}

	/// Its timer (slot 0x118): refreshed while the check box is checked or
	/// after it cleared them all; 1.
	pub fn tick(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let h = hall(cx, id);
		if h.all_checked != 0 || h.cleared != 0 {
			refresh(cx, id);
		}
		1
	}

	/// Its button (slot 0xd4): any closes it.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, _button: i32) {
		close(cx, id);
	}

	/// The mouse (slot 0x6c): what it is over, refreshed with the
	/// feedback's sound where that is new.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let mut over = false;
		// The mouse over `what`: whether that is new.
		let hover = |cx: &mut UiCx<'_>, what: i32, over: &mut bool| {
			let h = hall_mut(cx, id);
			h.hovered = what;
			*over = true;
			if h.last_hovered == what {
				return false;
			}
			h.last_hovered = what;
			true
		};
		let feedback = |cx: &mut UiCx<'_>| {
			if feedback_on(cx.es) != 0 {
				feedback_play(str_mouseoverleft.get());
			}
			refresh(cx, id);
		};
		for k in 0..32 {
			if hall(cx, id).civilizations[k as usize].contains(x, y) && hover(cx, k, &mut over) {
				feedback(cx);
			}
			let head = HallOfFame::head(k);
			if head > HallOfFame::head(5)
				&& hall(cx, id).heads[k as usize].contains(x, y)
				&& hover(cx, head, &mut over)
			{
				feedback(cx);
			}
		}
		if !over {
			let h = hall_mut(cx, id);
			h.hovered = HallOfFame::nothing;
			if h.last_hovered != HallOfFame::nothing {
				h.last_hovered = HallOfFame::nothing;
				refresh(cx, id);
			}
		}
	}

	/// The left button (slot 0x74): a civilization's box checked or not, a
	/// head's column chosen or its order reversed, the corner's box closing
	/// the form, the check box checking all or none.
	pub fn left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		for k in 0..32usize {
			if hall(cx, id).civilizations[k].contains(x, y) {
				sound(cx, 0x19);
				let count = civilization_count(cx);
				let h = hall_mut(cx, id);
				h.shown_civilizations[k] = u8::from(h.shown_civilizations[k] == 0);
				// The check box's state, meant to say whether every box is
				// checked: the original tests the box clicked, once for each
				// civilization (0x0053fe30 to 0x0053fe49), so it ends as
				// that box's.
				h.all_checked = 1;
				for _ in 0..count {
					if h.shown_civilizations[k] == 0 {
						h.all_checked = 0;
					}
				}
				refresh(cx, id);
			} else if k < 5 && hall(cx, id).heads[k].contains(x, y) {
				let h = hall_mut(cx, id);
				if h.column == k as i32 {
					h.reversed = i32::from(h.reversed == 0);
				} else {
					h.column = k as i32;
					h.reversed = 0;
				}
				sound(cx, 0x19);
				refresh(cx, id);
			}
		}
		if hall(cx, id).close_box.contains(x, y) {
			sound(cx, 1);
			close(cx, id);
			Form::reset_form(cx, id);
			return;
		}
		if !hall(cx, id).check_box.contains(x, y) {
			return;
		}
		sound(cx, 0xd);
		let all = hall(cx, id).all_checked != 0;
		let now = civ3_core::timer::milliseconds();
		let h = hall_mut(cx, id);
		h.shown_civilizations = [if all { 0 } else { 1 }; 32];
		h.cleared = u8::from(all);
		h.all_checked = u8::from(!all);
		h.checked_at = now;
		refresh(cx, id);
	}

	/// The Hall of Fame's lists emptied, and the file's lines read into the
	/// first, by score, up to the end of the file (which stays open, as the
	/// original never closes it).
	pub fn read_scores(cx: &mut UiCx<'_>, id: WindowId) {
		let mut entry = HighScore::new();
		let mut name_storage = FixedString::<0x104>::new();
		let mut race = 0i32;
		let mut score = 0i32;
		let mut difficulty = 0i32;
		let mut victory = 0i32;
		let mut won = 0i32;
		entry.name.data_mut()[0] = 0;
		entry.race = -1;
		entry.score = -1;
		entry.difficulty = -1;
		entry.victory = -1;
		entry.won = -1;
		entry.next = None;
		// Both lists emptied, each node deleted through its vtable.
		empty_list(cx, id, ListAt::Scores);
		empty_list(cx, id, ListAt::Shown);
		let Some(mut f) = fopen(str_high_scores.get(), str_read.get()) else {
			return;
		};
		if at_eof(&f) {
			leave_open(f);
			return;
		}
		loop {
			read_score(
				&mut f,
				&mut name_storage,
				[
					&mut race,
					&mut score,
					&mut difficulty,
					&mut victory,
					&mut won,
				],
			);
			let mut decoded = name_storage.view().to_vec();
			for ch in decoded.iter_mut() {
				if *ch == b'_' {
					*ch = b' ';
				}
			}
			name_storage.assign(&decoded);
			// strcpy of the name's up to 0x103 bytes into the entry's 0x100:
			// a longer name's last bytes and NUL fall on race, which is set
			// next.
			if decoded.len() < FixedString::<0x100>::CAPACITY {
				entry.name.assign(&decoded);
			} else {
				entry.name.data_mut().copy_from_slice(&decoded[..0x100]);
			}
			entry.race = race;
			entry.score = score;
			entry.difficulty = difficulty;
			entry.victory = victory;
			entry.won = won;
			HighScoreList::insert(cx, id, ListAt::Scores, &entry);
			if at_eof(&f) {
				break;
			}
		}
		leave_open(f);
	}
}

/// The high scores' file left open, as the original's read never closes
/// it.
fn leave_open(f: civ3_base::crt::streams::CrtFile) {
	std::mem::forget(f);
}

/// fscanf(f, "%s %d %d %d %d %d\n", name,...) (0x00540820's call): the
/// name's bytes as they are read, its terminator, and each number into its
/// target, up to the first that does not convert or the stream's end; what
/// is not read keeps what it held. The scores' writer puts a leader's name
/// of at most 0x27 bytes, so a word that does not fit the name's 0x104
/// bytes is no file the game wrote: the original reads the rest on over its
/// frame, and the rewrite keeps the word's first 0x103 bytes and reads the
/// rest of it without keeping it.
fn read_score(
	f: &mut civ3_base::crt::streams::CrtFile,
	name: &mut FixedString<0x104>,
	targets: [&mut i32; 5],
) {
	let mut at = 0usize;
	let word = scan::word(f, |b| {
		if at + 1 < FixedString::<0x104>::CAPACITY {
			name.data_mut()[at] = b;
			at += 1;
		}
	});
	if !word.converted {
		return;
	}
	name.data_mut()[at] = 0;
	if word.ended {
		return;
	}
	for target in targets {
		scan::white(f);
		let mut v = 0;
		let r = scan::decimal(f, &mut v);
		if !r.converted {
			return;
		}
		*target = v;
		if r.ended {
			return;
		}
	}
	scan::white_at_end(f);
}

/// A text drawn at (x, y) in the surface's font (Surface::draw_text): its
/// result, or x for none.
pub fn surface_draw_string(
	cx: &mut UiCx<'_>,
	at: SurfaceAt,
	text: Option<&[u8]>,
	x: i32,
	y: i32,
) -> u32 {
	let Some(text) = text else {
		return x as u32;
	};
	let length = cstr::len(text) as i32;
	Surface::draw_text(cx, at, text, x as u32, y as u32, length)
}

/// `from` copied to `to` (cdecl) with the German letters spelt out (ß, ä, ö
/// and ü as ss, ae, oe and ue): the place of its terminator.
pub fn spell_out_umlauts(to: &mut [u8], from: &[u8]) -> usize {
	let mut at = 0;
	for &ch in cstr::view(from) {
		let spelt: Option<&[u8; 2]> = match ch {
			0xdf => Some(b"ss"),
			0xe4 => Some(b"ae"),
			0xf6 => Some(b"oe"),
			0xfc => Some(b"ue"),
			_ => None,
		};
		if let Some(spelt) = spelt {
			to[at] = spelt[0];
			at += 1;
			to[at] = spelt[1];
		} else {
			to[at] = ch;
		}
		at += 1;
	}
	to[at] = 0;
	at
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn umlauts_are_spelt_out() {
		let mut to = [0xaau8; 16];
		let end = spell_out_umlauts(&mut to, b"M\xfcller\xdf\0x");
		assert_eq!(&to[..end], b"Muellerss");
		assert_eq!(to[end], 0);
	}

	#[test]
	fn the_sign_of_two_numbers() {
		assert_eq!(sign(3, 3), 0);
		assert_eq!(sign(4, 3), 1);
		assert_eq!(sign(2, 3), -1);
	}
}
