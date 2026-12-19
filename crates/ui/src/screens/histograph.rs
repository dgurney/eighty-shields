//! The victory status screen's histograph
//! (`crate::victory_status::HistographView`): the graph of the
//! civilizations' shares of a value over the history's turns, a row of
//! pixels at a time, and the side of each page.

use civ3_base::F32;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::qsort::qsort;
use civ3_base::x86::{bit, ftol};
use civ3_engine::drawing::FontRef;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_game::dates::say_date;
use civ3_game::engine::dataio::BlockOwner;
use civ3_game::game::GameDate;
use civ3_game::player::Leader;
use civ3_game::player::score::compute_score;
use civ3_game::score::{HistographItem, HistographItemRef};
use civ3_game::state::game::player_in_game;
use civ3_window::input::{is_key_down, key};

use crate::controls::ui_styles::font_get;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::source_literals::{STR_COLON_SHORT, STR_NUMBER};
use crate::state::UiCx;
use crate::victory_status::{HistographRank, HistographView};
use crate::victory_status_text::{
	CAPTURE_POINTS, LOCATION_POINTS, alliance_name, alliance_of, alliances_win, label, label_text,
	shown,
};

mod source_literals {
	pub const STR_BRACED_NUMBER: &[u8] = b"{%d}";
	pub const STR_RANKING_ELLIPSIS: &[u8] = b"...:";
	pub const STR_SCORE_TENTHS: &[u8] = b"%5.1f";
}
use source_literals::*;

const BLACK: u32 = 0x80000000;
/// The widest a name of the ranking may be, its colon with it.
const NAME_WIDTH: i32 = 0x46;
/// The alliances' slots of a ranking, the four alliances' and none's.
const ALLIANCE_SLOTS: usize = 5;

fn centred(screen: i32, art: i32) -> i32 {
	screen / 2 - art / 2
}

fn status<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a HistographView {
	cx.ui.windows.part::<HistographView>(id)
}

fn temp_clear(cx: &mut UiCx<'_>) {
	cx.es.temp_str.data_mut()[0] = 0;
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// Whether Shift is held now.
fn shift_down(cx: &mut UiCx<'_>) -> bool {
	is_key_down(cx, key::SHIFT)
}

/// The score page's real scores (the T key's, with Shift): Shift is asked
/// first, every time, as the original's condition asks it.
fn real_scores(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	(cx.ui.phone.is_some() || shift_down(cx))
		&& status(cx, id).turn_scores != 0
		&& status(cx, id).page == HistographView::SCORE
}

fn set_font(cx: &mut UiCx<'_>, at: SurfaceAt, font: Option<FontRef>) {
	set_fonts(cx, at, font, None);
}

fn set_fonts(cx: &mut UiCx<'_>, at: SurfaceAt, font: Option<FontRef>, braces: Option<FontRef>) {
	let es: &civ3_engine::state::EngineState = cx.es;
	match at {
		SurfaceAt::Form(form) => {
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(form)
				.surface
				.set_font(es, font, braces, None, None);
		}
		SurfaceAt::Engine(surface) => {
			let mut lent = std::mem::take(&mut cx.es.surfaces[surface]);
			lent.set_font(cx.es, font, braces, None, None);
			cx.es.surfaces[surface] = lent;
		}
	}
}

fn font(cx: &UiCx<'_>, size: u32, style: u32) -> Option<FontRef> {
	font_get(cx, size as i32, style as i32)
}

/// A text wrapped at (x, y) to `width`, or right-aligned, or fitted; each
/// gives the y after it.
fn wrapped(
	cx: &mut UiCx<'_>,
	at: SurfaceAt,
	text: Option<&[u8]>,
	x: i32,
	y: i32,
	width: i32,
) -> i32 {
	Buffer::draw_wrapped_at(cx, at, text, x, y, width) as i32
}
fn fitted(cx: &mut UiCx<'_>, at: SurfaceAt, x: i32, y: i32, width: i32) -> i32 {
	let text = temp(cx);
	Buffer::draw_text_fit(cx, at, Some(&text), x, y, width) as i32
}
fn wrapped_right(cx: &mut UiCx<'_>, at: SurfaceAt, x: i32, y: i32, width: i32) -> i32 {
	let text = temp(cx);
	Buffer::draw_wrapped_right(cx, at, Some(&text), x, y, width) as i32
}

/// temp_str formatted as the original's own sprintf (0x005cdcb0) formats
/// it: the C runtime's vsprintf of its arguments. An int, or a double.
fn format_int(cx: &mut UiCx<'_>, fmt: &[u8], v: i32) {
	let text = sprintf(fmt, &[Arg::from(v)]);
	cx.es.temp_str.assign(&text);
}
fn format_double(cx: &mut UiCx<'_>, fmt: &[u8], v: f64) {
	let text = sprintf(fmt, &[Arg::from(v)]);
	cx.es.temp_str.assign(&text);
}
fn append_decimal(cx: &mut UiCx<'_>, v: i32) {
	cx.es.temp_str.append(v.to_string().as_bytes());
}

/// The ranking's 32 entries, cleared.
fn clear_ranks() -> [HistographRank; 32] {
	[HistographRank {
		player: -1,
		value: F32::from_stored(0xffffffff),
	}; 32]
}

fn sort_ranks(ranks: &mut [HistographRank; 32], count: i32) {
	qsort(&mut ranks[..count as usize], histograph_compare);
}

/// A ranked civilization's name into temp_str, with a colon, cut with
/// "...:" a letter at a time while it is wider than the ranking's column.
fn ranked_name(cx: &mut UiCx<'_>, at: SurfaceAt, name: &[u8]) {
	temp_clear(cx);
	cx.es.temp_str.append(civ3_base::text::cstr::view(name));
	cx.es.temp_append(STR_COLON_SHORT);
	let wide = |cx: &mut UiCx<'_>| {
		let text = temp(cx);
		Buffer::text_width(cx, at, Some(&text)) as i32 > NAME_WIDTH
	};
	if !wide(cx) {
		return;
	}
	let put = |cx: &mut UiCx<'_>, back: usize| {
		let size = cx.es.temp_str.size();
		civ3_base::text::cstr::copy(
			&mut cx.es.temp_str.data_mut()[size - back..],
			STR_RANKING_ELLIPSIS,
		);
	};
	put(cx, 1);
	while wide(cx) {
		put(cx, 5);
	}
}

/// The value of a turn's entry that the page draws, as a double from the
/// int (fild): the turn's power, score, culture or victory points.
fn page_value(page: i32, turn: &HistographItem, k: usize) -> Option<f64> {
	let values = match page {
		HistographView::POWER => &turn.power,
		HistographView::SCORE => &turn.scores,
		HistographView::CULTURE => &turn.cultures,
		HistographView::VICTORY_POINTS => &turn.victory_points,
		_ => return None,
	};
	Some(f64::from(values.as_ref().expect("a turn's values")[k]))
}

/// A turn's entry's player. One outside the 32 players, as an edited
/// save's history can give, counts nowhere, where the original writes and
/// reads its column past the row's.
fn entry_player(turn: &HistographItem, k: usize) -> Option<usize> {
	let p = turn.players.as_ref().expect("a turn's players")[k];
	(0..32).contains(&p).then_some(p as usize)
}

/// The ranking's order (qsort's comparator): of (civilization, value)
/// pairs, the larger value first; equal (or unordered) ones as they are.
pub fn histograph_compare(a: &HistographRank, b: &HistographRank) -> i32 {
	let (x, y) = (f64::from(a.value.get()), f64::from(b.value.get()));
	if x > y {
		return -1;
	}
	i32::from(x < y)
}

impl HistographView {
	/// (0x00547fb0) A row of the graph: the shares of `turn`'s values by
	/// `weight`, and of the next turn's by `next_weight` where `next_key`
	/// is not `turn`'s own (the weights are floats, passed as their bits).
	#[allow(clippy::too_many_arguments)]
	pub fn draw_row(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		width: i32,
		turn: HistographItemRef,
		next_key: i32,
		weight_bits: u32,
		next_weight_bits: u32,
		surface: SurfaceAt,
		plain: bool,
	) {
		let weight = f64::from(f32::from_bits(weight_bits));
		let next_weight = f64::from(f32::from_bits(next_weight_bits));
		let mut columns = [0f32; 32];
		let mut colours = [0xffffffffu32; 32];
		// The page's sum of the civilizations counted, and their shares by
		// the weight; a turn whose sum is 0 shares the weight evenly among
		// them.
		let mut total = 0f32;
		let mut shares = 0f32;
		let page = status(cx, id).page;
		let mut add = |cx: &mut UiCx<'_>, t: HistographItemRef, w: f64| {
			let count = cx.gs.history.turns[t].count;
			for k in 0..count as usize {
				let Some(p) = entry_player(&cx.gs.history.turns[t], k) else {
					continue;
				};
				let counted = shown(cx, id, p as i32) || plain;
				if counted && let Some(v) = page_value(page, &cx.gs.history.turns[t], k) {
					total = (v + f64::from(total)) as f32;
				}
			}
			for k in 0..count as usize {
				let Some(p) = entry_player(&cx.gs.history.turns[t], k) else {
					continue;
				};
				if !(shown(cx, id, p as i32) || plain) {
					continue;
				}
				let share = if total == 0.0 {
					w / f64::from(count)
				} else {
					// Only the histograph's pages add to the sum, so the
					// value is one of theirs.
					let v = page_value(page, &cx.gs.history.turns[t], k).unwrap_or(0.0);
					(v / f64::from(total)) * w
				};
				let s = share as f32;
				columns[p] = (f64::from(s) + f64::from(columns[p])) as f32;
				if colours[p] == 0xffffffff {
					colours[p] = Leader::color(&mut cx.rules(), p as i32);
				}
				shares = (f64::from(s) + f64::from(shares)) as f32;
			}
		};
		add(cx, turn, weight);
		// The next turn's shares, where the row lies between two (their sum
		// goes on from the first's).
		let axis = status(cx, id).axis;
		let t = &cx.gs.history.turns[turn];
		if (axis == HistographView::TURNS && t.turn != next_key)
			|| (axis == HistographView::YEARS && t.year != next_key)
		{
			let next = t.next.expect("a row between two turns has the next");
			add(cx, next, next_weight);
		}
		// Each civilization's span of the row, in the order of the players,
		// its end the running sum's share of the width, rounded.
		let mut done = 0f32;
		let mut from = 0i32;
		for p in 0..32 {
			if columns[p] <= 0.0 || columns[p].is_nan() {
				continue;
			}
			let sum = f64::from(done) + f64::from(columns[p]);
			done = sum as f32;
			let v = (sum / f64::from(shares)) * f64::from(width);
			let to = ftol(v + 0.5);
			let colour = colours[p];
			cx.with_surface(surface, |calls, s| {
				s.fill(
					BufferOwner::es(calls),
					(from + x) as u32,
					y as u32,
					(to - from) as u32,
					1,
					colour,
				)
			});
			from = to;
		}
	}

	/// (0x005479f0) The graph, which the replay's screen shares: the
	/// history's turns from `from` to `to` (turns or years by the axis),
	/// `rows` rows of a pixel down from (x, y) on `surface`, `width` wide,
	/// each row the shares of the page's value of the civilizations shown
	/// (the replay's: `plain`, all, without the dates and the axis's
	/// numbers, at the surface's origin).
	#[allow(clippy::too_many_arguments)]
	pub fn draw_graph(
		cx: &mut UiCx<'_>,
		id: WindowId,
		from: i32,
		to: i32,
		surface: SurfaceAt,
		x: i32,
		y: i32,
		width: i32,
		rows: i32,
		plain: bool,
	) {
		let own = SurfaceAt::Form(id);
		// The rows' step through the span: the span over the rows less one.
		let step = (f64::from(to - from) / f64::from(rows - 1)) as f32;
		let art = status(cx, id).histograph_art.0;
		let (art_width, art_height) = (cx.es.sprites[art].width, cx.es.sprites[art].height);
		let mut left = centred(cx.gs.scenario.screen_width, art_width);
		let mut top = centred(cx.gs.scenario.screen_height, art_height);
		let graph_font = status(cx, id).graph_font;
		set_font(cx, own, graph_font);
		if plain {
			left = 0;
			top = 0;
		}
		// The first turn of the span.
		let Some(mut turn_node) = cx.gs.history.first else {
			return;
		};
		let axis = status(cx, id).axis;
		loop {
			let turn = &cx.gs.history.turns[turn_node];
			if axis == HistographView::TURNS {
				if turn.turn >= from {
					break;
				}
			} else if axis == HistographView::YEARS {
				if turn.year >= from {
					break;
				}
			} else {
				break;
			}
			let Some(next) = turn.next else {
				return;
			};
			turn_node = next;
		}
		// A date of the span's frame at `turn`, as text in temp_str. The
		// first date is made here and the last after the rows, as the
		// original makes them.
		let date_of = |cx: &mut UiCx<'_>, date: &mut GameDate, turn: i32| {
			temp_clear(cx);
			date.set_turn(cx.gs, turn);
			let mut out = *cx.es.temp_str.data();
			say_date(&mut cx.rules(), &mut out, date);
			*cx.es.temp_str.data_mut() = out;
		};
		let mut first_date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
		let first_turn = cx.gs.history.turns[turn_node].turn;
		date_of(cx, &mut first_date, first_turn);
		if !plain {
			let text = temp(cx);
			if let Some(p) = &mut cx.ui.phone {
				p.victory.dates.push((0, crate::labels::text(&text)));
			}
			Buffer::draw_text_right(
				cx,
				surface,
				&text,
				(left + x - 10) as u32,
				(top + y + 6) as u32,
				text.len() as i32,
			);
		}

		// Each row: its place in the span, the turn it starts in
		// (`row_turn`), and how much of it is that turn's and how much the
		// next's.
		let mut row_turn = turn_node;
		let origin = from as f32;
		let row_x = left + x;
		for k in 0..rows {
			let row_y = top + y + k;
			row_turn = turn_node;
			let at = (f64::from(k) * f64::from(step) + f64::from(origin)) as f32;
			let next_at = (f64::from(k + 1) * f64::from(step) + f64::from(origin)) as f32;
			let mut weight = 1.0f32;
			let mut next_share = 0.0f32;
			let key;
			let next = cx.gs.history.turns[turn_node].next;
			if axis == HistographView::TURNS {
				match next {
					None => key = cx.gs.history.turns[turn_node].turn,
					Some(next) => {
						// By turns: the next turn's share the place's
						// fraction, the turn the last whose turn is not
						// past the next row's.
						let fraction = f64::from(at) - f64::from(at).floor();
						next_share = fraction as f32;
						weight = (1.0 - fraction) as f32;
						key = cx.gs.history.turns[next].turn;
						let last = ftol(f64::from(next_at));
						while let Some(n) = cx.gs.history.turns[turn_node].next {
							if cx.gs.history.turns[n].turn > last {
								break;
							}
							turn_node = n;
						}
					}
				}
			} else {
				match next {
					None => key = cx.gs.history.turns[turn_node].year,
					Some(next) => {
						// By years: the share the place's way from the
						// turn's year to the next's, and the turn on while
						// the next row's floor is not below the next turn's
						// year.
						let (year, next_year) = (
							cx.gs.history.turns[turn_node].year,
							cx.gs.history.turns[next].year,
						);
						key = next_year;
						let fraction =
							(f64::from(at) - f64::from(year)) / f64::from(next_year - year);
						next_share = fraction as f32;
						weight = (1.0 - fraction) as f32;
						while let Some(n) = cx.gs.history.turns[turn_node].next {
							// False for NaN (fcom sets C0|C2|C3), advancing
							// as the original did.
							if f64::from(next_at).floor() < f64::from(cx.gs.history.turns[n].year) {
								break;
							}
							turn_node = n;
						}
					}
				}
			}
			// The axis's mark every 64 rows: a line across, and the row's
			// year (BC or AD), where the scenario counts its time in years.
			if cx.gs.scenario.game_setup.base_time_unit == 0 && !plain && (k & 0x3f) == 0x3f {
				// Black: the original asks `JGLSys::screen_mask` (slot 0xb4) first
				// and takes the same colour whatever it answers.
				GraphicWindow::fill_rect(
					cx,
					id,
					row_x as u32,
					row_y as u32,
					width as u32,
					1,
					BLACK,
				);
				temp_clear(cx);
				let year = if axis == HistographView::YEARS {
					ftol(f64::from(at))
				} else {
					// The row's turn's year and its fraction's share of the
					// years to the next turn.
					let r = &cx.gs.history.turns[row_turn];
					let part = match r.next {
						Some(n) => {
							f64::from(cx.gs.history.turns[n].year - r.year) * f64::from(next_share)
						}
						None => 0.0,
					};
					ftol(f64::from(r.year) + part)
				};
				// _itoa of its magnitude (cdq, xor, sub: INT_MIN stays
				// itself).
				append_decimal(
					cx,
					if year < 0 {
						0u32.wrapping_sub(year as u32) as i32
					} else {
						year
					},
				);
				let era = label_text(cx, if year > 0 { label::AD } else { label::BC })
					.unwrap_or_default();
				cx.es.temp_append(&era);
				let mid = graph_font.map_or(0, |f| cx.es.fonts[f].baseline_height) / 2;
				let text = temp(cx);
				if let Some(p) = &mut cx.ui.phone {
					p.victory.dates.push((k, crate::labels::text(&text)));
				}
				Buffer::draw_text_right(
					cx,
					own,
					&text,
					(row_x - 10) as u32,
					(k - mid + top + y) as u32,
					text.len() as i32,
				);
			}
			HistographView::draw_row(
				cx,
				id,
				row_x,
				row_y,
				width,
				row_turn,
				key,
				weight.to_bits(),
				next_share.to_bits(),
				surface,
				plain,
			);
		}
		let mut last_date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
		let last_turn = cx.gs.history.turns[row_turn].turn;
		date_of(cx, &mut last_date, last_turn);
		if !plain {
			let h = graph_font.map_or(0, |f| cx.es.fonts[f].baseline_height);
			let text = temp(cx);
			if let Some(p) = &mut cx.ui.phone {
				p.victory.dates.push((0x23b, crate::labels::text(&text)));
			}
			Buffer::draw_text_right(
				cx,
				own,
				&text,
				(left + x - 10) as u32,
				(top - h + y + 0x237) as u32,
				text.len() as i32,
			);
		}
	}

	/// (0x00546cb0) The histograph's side for the power, score and culture
	/// pages: the screen's player's parts of the score, then the ranking of
	/// the civilizations shown.
	pub fn draw_score_summary(cx: &mut UiCx<'_>, id: WindowId) {
		// The score's parts that game_turn_score fills, and the ranking,
		// above the calls in the original's aligned frame.
		let s = SurfaceAt::Form(id);
		let screen_player = cx.ui.screen_player();
		let alliances = alliances_win(cx);
		let own_alliance = if alliances {
			alliance_of(cx, cx.gs.players[screen_player as usize].race)
		} else {
			0
		};
		let art = status(cx, id).histograph_art.0;
		let (art_width, art_height) = (cx.es.sprites[art].width, cx.es.sprites[art].height);
		let top = centred(cx.gs.scenario.screen_height, art_height);
		let left = centred(cx.gs.scenario.screen_width, art_width);
		let x = left + 0x32a;
		let (score_now, [happy, content, territory, future]) = compute_score(cx.gs, screen_player);
		// A value of the screen player's, or the sum of its alliance's
		// members'.
		let own = |cx: &UiCx<'_>, of: &dyn Fn(&Leader) -> f32| -> f32 {
			if !(alliances && own_alliance != 0) {
				return of(&cx.gs.players[screen_player as usize]);
			}
			let mut sum = 0f32;
			for p in 1..Leader::COUNT as i32 {
				let pl = &cx.gs.players[p as usize];
				if player_in_game(cx.gs, pl.id) && alliance_of(cx, pl.race) == own_alliance {
					sum = (f64::from(of(pl)) + f64::from(sum)) as f32;
				}
			}
			sum
		};
		let score = own(cx, &|pl| pl.score.get());
		let f = font(cx, 0x12, 0);
		set_font(cx, s, f);
		let heading = if real_scores(cx, id) {
			label::CURRENT_TURN_SCORE
		} else {
			label::YOUR_SCORE
		};
		let heading = label_text(cx, heading);
		let mut at_y = wrapped(cx, s, heading.as_deref(), x, top + 0x177, 0x96);
		temp_clear(cx);
		if real_scores(cx, id) {
			append_decimal(cx, score_now);
		} else {
			append_decimal(cx, ftol((f64::from(score) + 0.5).floor()));
		}
		if let Some(p) = &mut cx.ui.phone {
			p.victory.value(heading.as_deref(), cx.es.temp_str.view());
		}
		at_y = fitted(cx, s, x, at_y, 0x96);
		let f = font(cx, 0xe, 0);
		set_font(cx, s, f);
		let summary = label_text(cx, label::SUMMARY);
		at_y = wrapped(cx, s, summary.as_deref(), x, at_y, 0x96);
		let bold = font(cx, 0xc, 1);
		let f = font(cx, 0xc, 0);
		set_fonts(cx, s, f, bold);
		let part_x = x + 0xf;
		// The parts of the score: each its label, then its average (times
		// the difficulty's factor, the happy citizens twice), or its real
		// value braced with Shift held on the score page.
		let factor = cx.gs.game.difficulty + 1;
		let part = |cx: &mut UiCx<'_>,
		            what: u32,
		            width: i32,
		            y0: i32,
		            index: usize,
		            real: i32,
		            times: i32| {
			let text = label_text(cx, what);
			let y1 = wrapped(cx, s, text.as_deref(), part_x, y0, width);
			temp_clear(cx);
			let average = own(cx, &|pl| pl.score_parts[index].get());
			if real_scores(cx, id) {
				format_int(cx, STR_BRACED_NUMBER, factor * real * times);
			} else {
				let mut v = f64::from(factor) * f64::from(average);
				if times == 2 {
					v += v;
				}
				format_double(cx, STR_SCORE_TENTHS, v);
			}
			if let Some(p) = &mut cx.ui.phone {
				p.victory.value(text.as_deref(), cx.es.temp_str.view());
			}
			fitted(cx, s, x, y1, 0x96)
		};
		let mut y_next = part(cx, label::HAPPY, 0x96, at_y, 0, happy, 2);
		y_next = part(cx, label::CONTENT, 0x78, y_next, 1, content, 1);
		y_next = part(cx, label::TERRITORY, 0x96, y_next, 2, territory, 1);
		part(cx, label::FUTURE_TECHS, 0x96, y_next, 3, future, 1);

		// The ranking: the civilizations shown (an alliance in its first
		// member's place, its members' values summed), by their averaged
		// scores or real ones, the largest first, 16 of them from the
		// scroll bar's.
		let f = font(cx, 0x12, 0);
		set_font(cx, s, f);
		let ranking = label_text(cx, label::RANKING);
		let mut rank_y = wrapped(cx, s, ranking.as_deref(), x, top + 0x5f, 0x96);
		let bold2 = font(cx, 0xc, 1);
		let f = font(cx, 0xc, 0);
		set_fonts(cx, s, f, bold2);
		let mut ranks = clear_ranks();
		let mut slots = [-1i32; ALLIANCE_SLOTS];
		let mut count = 0i32;
		// An entry's value: its real score with Shift held, else its
		// averaged one.
		let value_of = |cx: &mut UiCx<'_>, player: i32| -> f64 {
			if !real_scores(cx, id) {
				return f64::from(cx.gs.players[player as usize].score.get());
			}
			f64::from(compute_score(cx.gs, player).0)
		};
		for p in 1..Leader::COUNT as i32 {
			let a = alliance_index(cx, alliances, p);
			if a != 0 {
				let slot = slots[a as usize];
				if slot == -1 {
					slots[a as usize] = count;
					let v = value_of(cx, p);
					ranks[count as usize] = HistographRank {
						player: p,
						value: F32::new(v as f32),
					};
					count += 1;
				} else {
					let v = value_of(cx, p);
					let r = &mut ranks[slot as usize];
					r.value = F32::new((v + f64::from(r.value.get())) as f32);
				}
				continue;
			}
			if cx.gs.history.players & bit(p) == 0 || !shown(cx, id, p) {
				continue;
			}
			let v = value_of(cx, p);
			ranks[count as usize] = HistographRank {
				player: p,
				value: F32::new(v as f32),
			};
			count += 1;
		}
		sort_ranks(&mut ranks, count);
		if let Some(p) = &mut cx.ui.phone {
			p.victory.total = count;
		}
		let scroll = status(cx, id).scroll;
		let mut k = 0;
		while k < count.min(16) && scroll + k < count {
			let r = ranks[(scroll + k) as usize];
			let a = alliance_index(cx, alliances, r.player);
			let name = if a != 0 {
				alliance_name(cx, a)
			} else {
				Leader::civ_formal_name(&mut cx.rules(), r.player)
			};
			ranked_name(cx, s, &name);
			let text = temp(cx);
			Buffer::draw_text(
				cx,
				s,
				&text,
				part_x as u32,
				rank_y as u32,
				text.len() as i32,
			);
			temp_clear(cx);
			let value = ftol((f64::from(ranks[(scroll + k) as usize].value.get()) + 0.5).floor());
			format_int(cx, STR_NUMBER, value);
			if let Some(p) = &mut cx.ui.phone {
				p.victory.ranks.push((
					r.player,
					crate::labels::text(&name),
					crate::labels::text(cx.es.temp_str.view()),
				));
			}
			rank_y = wrapped_right(cx, s, x + 0x82, rank_y, 0x1e);
			k += 1;
		}
		// What the page's value is.
		temp_clear(cx);
		let page = status(cx, id).page;
		let help = if page == HistographView::SCORE {
			if real_scores(cx, id) {
				label::ABOUT_TURN_SCORE
			} else {
				label::ABOUT_SCORE
			}
		} else if page == HistographView::POWER {
			label::ABOUT_POWER
		} else {
			label::ABOUT_CULTURE
		};
		let text = label_text(cx, help).unwrap_or_default();
		cx.es.temp_append(&text);
		let text = temp(cx);
		if let Some(p) = &mut cx.ui.phone {
			p.victory.help = crate::labels::text(&text);
		}
		wrapped(cx, s, Some(&text), x, top + 0x24e, 0x96);
	}

	/// (0x00546000) The histograph's side for the victory points' page:
	/// the ranking of those in the game the screen player has met, then the
	/// screen player's points and those of each source the game gives them.
	pub fn draw_victory_points_summary(cx: &mut UiCx<'_>, id: WindowId) {
		let s = SurfaceAt::Form(id);
		let alliances = alliances_win(cx);
		let art = status(cx, id).histograph_art.0;
		let (art_width, art_height) = (cx.es.sprites[art].width, cx.es.sprites[art].height);
		let top = centred(cx.gs.scenario.screen_height, art_height);
		let left = centred(cx.gs.scenario.screen_width, art_width);
		let x = left + 0x320;
		let f = font(cx, 0xf, 1);
		set_font(cx, s, f);
		let world = label_text(cx, label::WORLD_POINTS);
		let mut rank_y = wrapped(cx, s, world.as_deref(), x, top + 0x51, 0xaa);
		let f = font(cx, 0xc, 0);
		set_font(cx, s, f);

		// The ranking: those in the game the screen player has met, an
		// alliance in its first member's place with its members' points
		// summed.
		let mut ranks = clear_ranks();
		let mut slots = [-1i32; ALLIANCE_SLOTS];
		let mut count = 0i32;
		for p in 1..Leader::COUNT as i32 {
			let pl = &cx.gs.players[p as usize];
			let sp = cx.ui.screen_player();
			if !player_in_game(cx.gs, pl.id)
				|| (p != sp && cx.gs.players[sp as usize].contact[p as usize] & 1 == 0)
			{
				continue;
			}
			let points = pl.victory_points[0];
			if alliances {
				let a = alliance_index(cx, true, p);
				if a != 0 && slots[a as usize] != -1 {
					let r = &mut ranks[slots[a as usize] as usize];
					r.value = F32::new((f64::from(points) + f64::from(r.value.get())) as f32);
					continue;
				}
				if a != 0 {
					slots[a as usize] = count;
				}
			}
			ranks[count as usize] = HistographRank {
				player: p,
				value: F32::new(points as f32),
			};
			count += 1;
		}
		sort_ranks(&mut ranks, count);
		if let Some(p) = &mut cx.ui.phone {
			p.victory.total = count;
		}
		let scroll = status(cx, id).scroll;
		for k in 0..count.min(16) {
			let r = ranks[(scroll + k) as usize];
			if r.player < 0 {
				continue;
			}
			temp_clear(cx);
			let a = alliance_index(cx, alliances, r.player);
			let name = if a != 0 {
				alliance_name(cx, a)
			} else {
				Leader::civ_formal_name(&mut cx.rules(), r.player)
			};
			ranked_name(cx, s, &name);
			let text = temp(cx);
			Buffer::draw_text(
				cx,
				s,
				&text,
				(x + 0xf) as u32,
				rank_y as u32,
				text.len() as i32,
			);
			temp_clear(cx);
			format_int(cx, STR_NUMBER, ftol(f64::from(r.value.get())));
			if let Some(p) = &mut cx.ui.phone {
				p.victory.ranks.push((
					r.player,
					crate::labels::text(&name),
					crate::labels::text(cx.es.temp_str.view()),
				));
			}
			rank_y = wrapped_right(cx, s, x + 0x82, rank_y, 0x1e);
		}

		// The screen player's points, then those of each source the game
		// gives them: its own, or its alliance's members' summed.
		let f = font(cx, 0xe, 1);
		set_font(cx, s, f);
		let yours = label_text(cx, label::YOUR_POINTS);
		let mut at_y = wrapped(cx, s, yours.as_deref(), x, top + 0x172, 0x96) + 5;
		temp_clear(cx);
		let f = font(cx, 0x10, 1);
		set_font(cx, s, f);
		let sp = cx.ui.screen_player();
		append_decimal(cx, cx.gs.players[sp as usize].victory_points[0]);
		if let Some(p) = &mut cx.ui.phone {
			p.victory.value(yours.as_deref(), cx.es.temp_str.view());
		}
		at_y = fitted(cx, s, x, at_y, 0x96);
		temp_clear(cx);
		let mut source = |cx: &mut UiCx<'_>, what: u32, of: fn(&Leader) -> i32| {
			let f = font(cx, 0xe, 0);
			set_font(cx, s, f);
			let text = label_text(cx, what);
			let y1 = wrapped(cx, s, text.as_deref(), x, at_y + 5, 0x96) + 1;
			let screen_player = cx.ui.screen_player();
			let a = if alliances {
				alliance_of(cx, cx.gs.players[screen_player as usize].race)
			} else {
				0
			};
			let mut v = 0i32;
			if a != 0 {
				for p in 1..Leader::COUNT as i32 {
					let pl = &cx.gs.players[p as usize];
					if player_in_game(cx.gs, pl.id) && alliance_of(cx, pl.race) == a {
						v = (v as u32).wrapping_add(of(pl) as u32) as i32;
					}
				}
			} else {
				v = of(&cx.gs.players[screen_player as usize]);
			}
			append_decimal(cx, v);
			if let Some(p) = &mut cx.ui.phone {
				p.victory.value(text.as_deref(), cx.es.temp_str.view());
			}
			at_y = fitted(cx, s, x, y1, 0x96);
			temp_clear(cx);
		};
		// The sources: the victory locations (Game::flags 0x2000) and the
		// captured units' (0x24000), Leader::victory_points' [2] and [3],
		// and those that the setup's conditions 5 to 8 give points for, the
		// wonders, the kills, the advances and the conquests, of
		// victory_points_by_source.
		let flags = cx.gs.game.flags;
		if flags & LOCATION_POINTS != 0 {
			source(cx, label::BY_LOCATION, |pl| pl.victory_points[2]);
		}
		if flags & CAPTURE_POINTS != 0 {
			source(cx, label::BY_CAPTURE, |pl| pl.victory_points[3]);
		}
		let conditions = cx.gs.game.victory_conditions;
		if conditions[5] > 0 {
			source(cx, label::BY_WONDER, |pl| pl.victory_points_by_source[0]);
		}
		if conditions[6] > 0 {
			source(cx, label::BY_KILL, |pl| pl.victory_points_by_source[1]);
		}
		if conditions[7] > 0 {
			source(cx, label::BY_ADVANCE, |pl| pl.victory_points_by_source[2]);
		}
		if conditions[8] > 0 {
			source(cx, label::BY_CONQUEST, |pl| pl.victory_points_by_source[3]);
		}
		let f = font(cx, 0xc, 0);
		set_font(cx, s, f);
		temp_clear(cx);
	}
}

/// A player's alliance where the scenario's alliances win together, else
/// none. An alliance past the four, of an edited scenario, is none, where
/// the original indexes its slots and names past them.
fn alliance_index(cx: &UiCx<'_>, alliances: bool, player: i32) -> i32 {
	if !alliances {
		return 0;
	}
	let a = alliance_of(cx, cx.gs.players[player as usize].race);
	if (a as u32 as usize) < ALLIANCE_SLOTS {
		a
	} else {
		0
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn the_ranking_puts_the_larger_first() {
		let rank = |player, value: f32| HistographRank {
			player,
			value: F32::new(value),
		};
		let mut ranks = [rank(1, 2.0), rank(2, 5.0), rank(3, 2.0), rank(4, -1.0)];
		qsort(&mut ranks, histograph_compare);
		let order: Vec<i32> = ranks.iter().map(|r| r.player).collect();
		assert_eq!(order[0], 2);
		assert_eq!(order[3], 4);
	}
}
