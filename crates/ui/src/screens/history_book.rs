//! The Great History Book (`crate::history_book::HistoryBook`): its
//! texts' and picture's load at each game's start, its start, its showing
//! and its five pages.
//!
//! The load's text reader and surface, the show's eight texts and its date,
//! the start's date and each page's ranking are where the original's frames
//! have them.

use civ3_base::crt::qsort::qsort;
use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::literals::source::str_space;
use civ3_base::text::cstr;
use civ3_engine::files::TextReader;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::city::city_queries::count_bits;
use civ3_game::engine::dataio::BlockOwner;
use civ3_game::game::Date;
use civ3_game::player::Player;

use crate::art_loader::{Art, cut_from};
use crate::history_book::{HistoryBook, HistoryRank};
use crate::popup::Popup;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_book_title = b"BOOK_TITLE");
	civ3_base::string!(pub str_great_books_path = b"Text\\Great Books.txt");
	civ3_base::string!(pub str_great_books_script = b"text\\Great Books.txt");
	civ3_base::string!(pub str_great_history_book = b"GREAT_HISTORY_BOOK");
	civ3_base::string!(pub str_historian = b"HISTORIAN");
	civ3_base::string!(pub str_history_book_art = b"art\\interface\\menuPedia.pcx");
	civ3_base::string!(pub str_history_rank = b"HISTORY_RANK");
}
use source_literals::*;

const none: i32 = -1;

/// The lines a text reader gives are at most this long (TextReader::init's).
const line_size: u32 = 0x104;
/// The picture: menuPedia.pcx's part of 0x32 by 0x26 at (0x33, 1), read as
/// 8-bit with its palette (pcx_read's 0x100 and 2).
const picture_x: i32 = 0x33;
const picture_y: i32 = 1;
const picture_width: i32 = 0x32;
const picture_height: i32 = 0x26;

fn book<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a HistoryBook {
	cx.ui.windows.part::<HistoryBook>(id)
}

fn book_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut HistoryBook {
	cx.ui.windows.part_mut::<HistoryBook>(id)
}

/// A line's text copied into a new block (strlen + 1) in its slot, where
/// the reader gave one, the old block freed first.
fn take_line(reader: &mut TextReader, slot: &mut Option<Vec<u8>>) {
	let Some(line) = reader.read_line() else {
		return;
	};
	*slot = Some(cstr::view(line).to_vec());
}

/// Which of the book's texts.
#[derive(Clone, Copy)]
enum Texts {
	Historians,
	Titles,
}

/// Each of a kind's texts' blocks freed, its pointer cleared.
fn free_texts(cx: &mut UiCx<'_>, id: WindowId, texts: Texts) {
	let b = book_mut(cx, id);
	let entries = match texts {
		Texts::Historians => &mut b.historians[..],
		Texts::Titles => &mut b.titles[..],
	};
	for entry in entries {
		entry.text = None;
	}
}

/// An unused entry of `n` from a draw, the next ones round from it in
/// turn, marked used; where all are used, the draw's own, unmarked.
fn draw_entry(cx: &mut UiCx<'_>, id: WindowId, texts: Texts, n: i32) -> i32 {
	let mut k = (cx.es.rand.rand() as i32 % n) & 0xffff;
	for _ in 0..n {
		let b = book_mut(cx, id);
		let entry = match texts {
			Texts::Titles => &mut b.titles[k as usize],
			Texts::Historians => &mut b.historians[k as usize],
		};
		if entry.used == 0 {
			entry.used = 1;
			break;
		}
		k = (k + 1) % n;
	}
	k
}

/// The players that count in the game but for its last one, at most
/// eight: the lines the script's text has for them. count_bits is asked
/// again where the first answer is within eight, as the original's min
/// does.
fn ranked(cx: &UiCx<'_>) -> i32 {
	let players = || count_bits(cx.gs.game.player_bits) as i32;
	if players() - 1 > 8 {
		return 8;
	}
	players() - 1
}

/// A date of the frame brought to the game's turn: its year, 1 for the
/// year 0.
fn year_now(cx: &UiCx<'_>) -> i32 {
	let mut now = Date::new(cx.gs, BlockOwner::Frame, 0);
	now.set_turn(cx.gs, cx.gs.game.turn);
	if now.year != 0 { now.year } else { 1 }
}

/// A page: the civilizations in the game but the barbarians (players 1 to
/// 31, their bits in the game's) by `value_of`, sorted most first into the
/// ranking on the page's frame; then the first eight ranks' texts, "<the
/// rank's word> <the civilization's noun>", each a new block in `lines`.
/// The ranking's slots past the players' (the original fills all 32 with
/// -1) are read by nothing. A rank's word that the book's texts lack (an
/// edited Great Books.txt's HISTORY_RANK of fewer lines, or none) is
/// empty, where the original measures the null as a string.
fn rank_page(
	cx: &mut UiCx<'_>,
	id: WindowId,
	lines: &mut [Option<Vec<u8>>; 8],
	value_of: impl Fn(&mut UiCx<'_>, i32) -> i32,
) {
	let mut ranking = Vec::new();
	for k in 1..Player::count as i32 {
		let p = &cx.gs.players[k as usize];
		if cx.gs.game.player_bits & 1u32 << (p.id as u32 & 31) == 0 {
			continue;
		}
		let value = value_of(cx, k);
		ranking.push(HistoryRank { player: k, value });
	}
	qsort(&mut ranking, history_book_compare_ranks);
	let n = ranking.len().min(8);
	for i in 0..n {
		let r = ranking[i];
		if r.player <= 0 {
			continue;
		}
		let noun = Player::civ_noun(&mut cx.rules(), r.player);
		let rank = book(cx, id).ranks[i].clone().unwrap_or_default();
		let mut text = Vec::with_capacity(noun.len() + rank.len() + 2);
		text.extend_from_slice(cstr::view(&rank));
		text.extend_from_slice(str_space.get());
		let noun = Player::civ_noun(&mut cx.rules(), r.player);
		text.extend_from_slice(cstr::view(&noun));
		lines[i] = Some(text);
	}
}

impl HistoryBook {
	/// Great Books.txt (resolved through the scenario) read where it is not
	/// the file last read: its three sections into the historians, titles
	/// and ranks (each line's text a new block, the old one freed). 3 where
	/// a section is missing: HISTORIAN, with nothing freed; BOOK_TITLE or
	/// HISTORY_RANK, with the historians' and titles' texts freed. Else the
	/// picture read where its file is not the one last read, and 0.
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		reader.init(line_size);
		let result = 'load: {
			let text = Art::resolve(cx, str_great_books_path.get());
			if !same_ignoring_case(cstr::view(&text), book(cx, id).text_path.view()) {
				book_mut(cx, id).text_path.assign(cstr::view(&text));
				if reader.open(cx.es, Some(&text), Some(str_historian.get())) {
					break 'load 3;
				}
				for k in 0..HistoryBook::historian_count as usize {
					take_line(&mut reader, &mut book_mut(cx, id).historians[k].text);
				}
				if reader.open(cx.es, Some(&text), Some(str_book_title.get())) {
					free_texts(cx, id, Texts::Historians);
					free_texts(cx, id, Texts::Titles);
					break 'load 3;
				}
				for k in 0..HistoryBook::title_count as usize {
					take_line(&mut reader, &mut book_mut(cx, id).titles[k].text);
				}
				if reader.open(cx.es, Some(&text), Some(str_history_rank.get())) {
					free_texts(cx, id, Texts::Historians);
					free_texts(cx, id, Texts::Titles);
					break 'load 3;
				}
				for k in 0..HistoryBook::rank_count as usize {
					take_line(&mut reader, &mut book_mut(cx, id).ranks[k]);
				}
				reader.close();
			}
			let art = Art::resolve(cx, str_history_book_art.get());
			if !same_ignoring_case(cstr::view(&art), book(cx, id).picture_path.view()) {
				book_mut(cx, id).picture_path.assign(cstr::view(&art));
				surface.read_pcx(cx, &art, None, 0, 0x100, 2);
				let picture = book(cx, id).picture.0;
				cut_from(
					cx,
					picture,
					&surface,
					picture_x,
					picture_y,
					picture_width,
					picture_height,
					1,
					1,
				);
				surface.release_surface(cx.es);
			}
			0
		};
		reader.destruct();
		surface.destruct(cx);
		result
	}

	/// The years from the book's last showing (HistoryBook::year) to now's
	/// date's (0 is 1).
	pub fn years(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let year = year_now(cx);
		(year as u32).wrapping_sub(book(cx, id).year as u32) as i32
	}

	/// The book of a turn: every 1000 years before the screen player's era
	/// 2, every 500 from it.
	pub fn turn(cx: &mut UiCx<'_>, id: WindowId, era: i32) {
		if era < 2 && HistoryBook::years(cx, id) >= 1000 {
			HistoryBook::show(cx, id);
		}
		if era >= 2 && HistoryBook::years(cx, id) >= 500 {
			HistoryBook::show(cx, id);
		}
	}

	/// At a game's start (game_loop): the year of the turn's date (1 for
	/// the year 0), from which the book's years count, and the book's start
	/// bit.
	pub fn start(cx: &mut UiCx<'_>, id: WindowId) {
		let year = year_now(cx);
		let b = book_mut(cx, id);
		b.year = year;
		b.started |= 1;
	}

	/// The book shown, once a game has started (else 4): a historian and a
	/// page (a draw each, the next one unused from it), the page's ranks of
	/// the civilizations as texts 2 up of the script's GREAT_HISTORY_BOOK,
	/// its lines past the players' (as many as are in the game less one, at
	/// most eight) dropped, the picture beside it, and the year of now. 0.
	/// A historian's or a title's text that the book's texts lack is left
	/// out of the parameters, as the original's null leaves them.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let mut lines: [Option<Vec<u8>>; 8] = Default::default();
		if book(cx, id).started & 1 == 0 {
			return 4;
		}
		let historian = draw_entry(
			cx,
			id,
			Texts::Historians,
			HistoryBook::historian_count as i32,
		);
		let title = draw_entry(cx, id, Texts::Titles, HistoryBook::title_count as i32);
		if let Some(text) = book(cx, id).historians[historian as usize].text.clone() {
			text_param_string(cx.es, 0, &text, none, none);
		}
		if let Some(text) = book(cx, id).titles[title as usize].text.clone() {
			text_param_string(cx.es, 1, &text, none, none);
		}
		match title {
			0 => HistoryBook::rank_wealth(cx, id, &mut lines),
			1 => HistoryBook::rank_power(cx, id, &mut lines),
			2 => HistoryBook::rank_techs(cx, id, &mut lines),
			3 => HistoryBook::rank_happiness(cx, id, &mut lines),
			4 => HistoryBook::rank_cities(cx, id, &mut lines),
			_ => {}
		}
		let mut shown = 0;
		while shown < ranked(cx) {
			if let Some(text) = &lines[shown as usize] {
				text_param_string(cx.es, (shown + 2) as u32, text, none, none);
			}
			shown += 1;
		}
		let script = Art::resolve(cx, str_great_books_script.get());
		Popup::form_set_text(
			cx,
			id,
			&script,
			str_great_history_book.get(),
			-1,
			None,
			0,
			None,
		);
		// The script's lines of the ranks past those shown dropped: its
		// text's ten lines after the title and the book's are the eight
		// ranks', from the line of the first one not shown. Where the text
		// has fewer lines, the cursor stays where it was.
		let es: &civ3_engine::state::EngineState = cx.es;
		cx.ui
			.windows
			.part_mut::<Popup>(id)
			.texts
			.seek(es, shown + 2);
		for _ in 0..8 - shown {
			let popup = cx.ui.windows.part_mut::<Popup>(id);
			if popup.texts.list.first.is_some() {
				popup.texts.remove_cursor(cx.es);
			}
		}
		let picture = book(cx, id).picture.0;
		cx.ui.windows.part_mut::<Popup>(id).picture = Some(picture);
		cx.ui.windows.window_mut(id).title_indent = cx.es.sprites[picture].width;
		Popup::show(cx, id, 0, None);
		HistoryBook::free_lines(&mut lines);
		let year = year_now(cx);
		book_mut(cx, id).year = year;
		0
	}

	/// The pages' texts in `lines` (eight) freed.
	pub fn free_lines(lines: &mut [Option<Vec<u8>>; 8]) {
		for line in lines.iter_mut() {
			*line = None;
		}
	}

	/// The pages: the civilizations in the game (but the barbarians)
	/// ranked by the page's measure, by treasury, by power
	/// (Player::unknown_24), by techs known, by happiness and by cities.
	pub fn rank_wealth(cx: &mut UiCx<'_>, id: WindowId, lines: &mut [Option<Vec<u8>>; 8]) {
		rank_page(cx, id, lines, |cx, k| {
			let p = &cx.gs.players[k as usize];
			(p.gold_rest as u32).wrapping_add(p.gold_key as u32) as i32
		});
	}

	pub fn rank_power(cx: &mut UiCx<'_>, id: WindowId, lines: &mut [Option<Vec<u8>>; 8]) {
		rank_page(cx, id, lines, |cx, k| cx.gs.players[k as usize].unknown_24);
	}

	pub fn rank_techs(cx: &mut UiCx<'_>, id: WindowId, lines: &mut [Option<Vec<u8>>; 8]) {
		rank_page(cx, id, lines, |cx, k| cx.gs.players[k as usize].tech_count);
	}

	pub fn rank_happiness(cx: &mut UiCx<'_>, id: WindowId, lines: &mut [Option<Vec<u8>>; 8]) {
		rank_page(cx, id, lines, |cx, k| Player::happiness(cx.gs, k));
	}

	pub fn rank_cities(cx: &mut UiCx<'_>, id: WindowId, lines: &mut [Option<Vec<u8>>; 8]) {
		rank_page(cx, id, lines, |cx, k| cx.gs.players[k as usize].city_count);
	}
}

/// qsort's order of the ranks (cdecl): the greater value first.
pub fn history_book_compare_ranks(a: &HistoryRank, b: &HistoryRank) -> i32 {
	if a.value > b.value {
		return -1;
	}
	if a.value < b.value { 1 } else { 0 }
}
