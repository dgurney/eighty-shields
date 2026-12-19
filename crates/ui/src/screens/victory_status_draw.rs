//! The victory status screen's drawing and its first page, the victory
//! conditions (`crate::victory_status`).

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::{FLOAT_100, STR_CLOSE_PAREN, STR_OPEN_PAREN};
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_engine::drawing::FontRef;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::biq::building::Building;
use civ3_game::player::Leader;
use civ3_game::state::game::player_in_game;

use crate::art_loader::draw_sprite;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::screens::victory_status::count_kings;
use crate::source_literals::STR_NUMBER;
use crate::state::UiCx;
use crate::victory_status::HistographView;
use crate::victory_status_text::*;

mod source_literals {
	pub const STR_CITY_OF_CIV: &[u8] = b"%s(%s)";
}

/// The colour of the text, black, with no shadow (Buffer::set_text_color's).
const BLACK: u32 = 0x8000_0000;

/// The background's place: the screen's middle less the art's, each
/// halved on its own as the drawings do (the set-up halves the
/// difference).
fn centred(screen: i32, art: i32) -> i32 {
	screen / 2 - art / 2
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a HistographView {
	cx.ui.windows.part::<HistographView>(id)
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

/// The id of the player at index `k`, read where `players_id` has it, as the
/// counts' loops read it for each of the 37 entries (0x005441d1,
/// 0x00543560, 0x00543c3d): for the alliances' entries, past the players'
/// 32, it is a dword of what follows them, bytes 0x14 to 0x17 of
/// `saved_search_folder` (0x00a94b20) and four of the governor (0x00a95910),
/// which the file dialogs and the governor set. Whether its bit is among
/// the players in the game decides whether an alliance can be the leading
/// rival, so those trailing bytes are read the same way. The bit test uses
/// only the low five bits of each original dword.
fn rival_player_bit(cx: &UiCx<'_>, k: i32) -> i32 {
	if k < Leader::COUNT as i32 {
		return cx.gs.players[k as usize].id;
	}
	let g = cx
		.ui
		.windows
		.part::<crate::governor::Governor>(cx.ui.governor.id);
	match k - Leader::COUNT as i32 {
		0 => i32::from(cx.gs.saved_search_folder.data()[0x14]),
		1 => i32::from(g.texts[6].data()[0xa4]),
		2 => {
			let popup = cx.ui.windows.pickers[g.general_pickers[0].picker]
				.picker
				.popup
				.id;
			cx.ui.windows.window(popup).clip_area.right
		}
		3 => {
			let field = cx.ui.windows.pickers[g.general_pickers[0].picker]
				.picker
				.top_bar
				.id;
			cx.ui.windows.window(field).frame_dark as i32
		}
		// The popup's cancel button's first input callback, which nothing
		// sets.
		_ => 0,
	}
}

/// Whether the leaders' loops count entry k: in the game by its id, not
/// the screen player's own nor its entry, and the screen player has met it
/// (an alliance's always).
fn rival(cx: &UiCx<'_>, k: i32, mine: i32) -> bool {
	let sp = screen_player(cx);
	if !player_in_game(cx.gs, rival_player_bit(cx, k)) || k == mine || k == sp {
		return false;
	}
	k >= ALLIANCE_BASE as i32 || cx.gs.players[sp as usize].contact[k as usize] & 1 != 0
}

/// The texts of a row, on the screen's surface, each with its length.
fn at(cx: &mut UiCx<'_>, id: WindowId, font: Option<FontRef>, t: &[u8], x: i32, y: i32) {
	let view = cstr::view(t);
	if let Some(p) = &mut cx.ui.phone {
		p.victory.cell(x, y, view);
	}
	Buffer::draw_text_at(
		cx,
		SurfaceAt::Form(id),
		font,
		view,
		x as u32,
		y as u32,
		view.len() as i32,
	);
}

fn centred_in(
	cx: &mut UiCx<'_>,
	id: WindowId,
	font: Option<FontRef>,
	t: &[u8],
	x: i32,
	y: i32,
	width: i32,
) {
	let view = cstr::view(t);
	Buffer::draw_text_centered_in(
		cx,
		SurfaceAt::Form(id),
		font,
		view,
		x as u32,
		y as u32,
		width as u32,
		view.len() as i32,
	);
}

fn right_with(cx: &mut UiCx<'_>, id: WindowId, font: Option<FontRef>, t: &[u8], x: i32, y: i32) {
	let view = cstr::view(t);
	Buffer::draw_text_right_with_font(
		cx,
		SurfaceAt::Form(id),
		font,
		view,
		x as u32,
		y as u32,
		view.len() as i32,
	);
}

fn right(cx: &mut UiCx<'_>, id: WindowId, t: &[u8], x: i32, y: i32) {
	let view = cstr::view(t);
	if let Some(p) = &mut cx.ui.phone {
		p.victory.cell(x, y, view);
	}
	Buffer::draw_text_right(
		cx,
		SurfaceAt::Form(id),
		view,
		x as u32,
		y as u32,
		view.len() as i32,
	);
}

fn plain(cx: &mut UiCx<'_>, id: WindowId, t: &[u8], x: i32, y: i32) {
	let view = cstr::view(t);
	if let Some(p) = &mut cx.ui.phone {
		p.victory.cell(x, y, view);
	}
	Buffer::draw_text(
		cx,
		SurfaceAt::Form(id),
		view,
		x as u32,
		y as u32,
		view.len() as i32,
	);
}

/// A label, where the text buffer has its text.
fn label_at(cx: &mut UiCx<'_>, id: WindowId, font: Option<FontRef>, offset: u32, x: i32, y: i32) {
	if let Some(t) = label_text(cx, offset) {
		at(cx, id, font, &t, x, y);
	}
}

fn label_right(cx: &mut UiCx<'_>, id: WindowId, offset: u32, x: i32, y: i32) {
	if let Some(t) = label_text(cx, offset) {
		right(cx, id, &t, x, y);
	}
}

fn label_plain(cx: &mut UiCx<'_>, id: WindowId, offset: u32, x: i32, y: i32) {
	if let Some(t) = label_text(cx, offset) {
		plain(cx, id, &t, x, y);
	}
}

/// A number, sprintf's "%d", at the right.
fn number(cx: &mut UiCx<'_>, id: WindowId, v: i32, x: i32, y: i32) {
	let text = sprintf(STR_NUMBER, &[Arg::Int(v as u32)]);
	right(cx, id, &text, x, y);
}

/// An entry's name: its alliance's (from 32) or its player's.
fn entry_name(cx: &mut UiCx<'_>, k: i32) -> Vec<u8> {
	if k >= ALLIANCE_BASE as i32 {
		return alliance_name(cx, k - ALLIANCE_BASE as i32);
	}
	Leader::civ_formal_name(&mut cx.rules(), k)
}

/// The leading rival's name and value, where there is one.
fn rival_columns(cx: &mut UiCx<'_>, id: WindowId, values: &[i32], best: i32, y: i32, left: i32) {
	if best <= 0 {
		return;
	}
	let name = entry_name(cx, best);
	plain(cx, id, &name, left + 0x2b9, y);
	number(cx, id, values[best as usize], left + 0x3a4, y);
}

/// The percentage of `part` in `whole` (a float of the count): the
/// quotient times 100.0f, truncated.
fn percent(part: i32, whole: f32) -> i32 {
	let v = (f64::from(part) / f64::from(whole)) * f64::from(FLOAT_100);
	ftol(v)
}

/// The count's entry of a territory or a city's owner: the players' and
/// then the alliances' entries; an owner past the 37 entries, from an
/// edited save, has none, where the original counts it past its frame's
/// arrays.
fn entry(owner: usize) -> Option<usize> {
	(owner < ENTRY_COUNT).then_some(owner)
}

impl HistographView {
	/// Of a value of each player (`values`, 37 of them: the players, then
	/// from 32 the alliances), the entry the screen's player's counts in
	/// (`mine`: its own, or its alliance's, whose values the members' are
	/// added to where `alliances` and the scenario's alliances win
	/// together) and its leading rival's (`best`: the largest above 0 of
	/// the others it has met, or -1).
	pub fn leaders(
		cx: &mut UiCx<'_>,
		values: &mut [i32],
		mine: &mut i32,
		best: &mut i32,
		alliances: bool,
	) {
		let local_player = screen_player(cx);
		*mine = -1;
		*best = -1;
		if alliances && alliances_win(cx) {
			for player in 1..Leader::COUNT as i32 {
				let pl = &cx.gs.players[player as usize];
				if !player_in_game(cx.gs, pl.id) {
					continue;
				}
				let a = alliance_of(cx, pl.race);
				if a != 0 {
					if player == local_player {
						*mine = a + ALLIANCE_BASE as i32;
					}
					let to = (a as u32 + ALLIANCE_BASE as u32) as usize;
					values[to] += values[player as usize];
					values[player as usize] = -1;
				} else if player == local_player {
					*mine = player;
				}
			}
		} else {
			*mine = local_player;
		}
		for k in 1..ENTRY_COUNT as i32 {
			if !rival(cx, k, *mine) {
				continue;
			}
			let value = values[k as usize];
			if value > 0 && (*best == -1 || values[*best as usize] < value) {
				*best = k;
			}
		}
	}

	/// Its domination rows (0x00543350): drawn from the row at `*y`, which
	/// they move past their rows; `line` is the text font's height, `left`
	/// the background's place.
	pub fn draw_domination(cx: &mut UiCx<'_>, id: WindowId, y: &mut i32, line: i32, left: i32) {
		let local_player = screen_player(cx);
		let mut people = [0i32; ENTRY_COUNT];
		let mut land = [0i32; ENTRY_COUNT];
		let (mut all_people, mut all_land, mut mine) = (0, 0, 0);
		let alliances = alliances_win(cx);
		// The land of each territory, a lake counting as land.
		let map = &cx.gs.scenario.map;
		for t in 0..i32::from(map.tile_count) {
			let tile = &cx.gs.tiles[map.tile(cx.gs, t)];
			if tile.is_water() && tile.terrain_type() != LAKE {
				continue;
			}
			let owner = usize::from(tile.territory());
			if let Some(k) = entry(owner) {
				land[k] += 1;
			}
			all_land += 1;
		}
		let mut k = 0;
		while k <= cx.gs.city_list.last {
			if let Some(city) = cx.gs.city_list.object(k) {
				let city_data = &cx.gs.cities[city];
				let size = city_data.population.size;
				if let Some(owner) = entry(usize::from(city_data.owner)) {
					people[owner] += size;
				}
				all_people += size;
			}
			k += 1;
		}
		if alliances {
			for player in 0..Leader::COUNT as usize {
				let pl = &cx.gs.players[player];
				if player == 0 || !player_in_game(cx.gs, pl.id) {
					people[player] = -1;
					land[player] = -1;
					continue;
				}
				let a = alliance_of(cx, pl.race);
				if a == 0 {
					if player as i32 == local_player {
						mine = player as i32;
					}
					continue;
				}
				let to = a as usize + ALLIANCE_BASE;
				if player as i32 == local_player {
					mine = to as i32;
				}
				people[to] += people[player];
				land[to] += land[player];
				people[player] = -1;
				land[player] = -1;
			}
		} else {
			mine = local_player;
		}
		let (mut most_people, mut most_land) = (-1i32, -1i32);
		for k in 1..ENTRY_COUNT as i32 {
			if !rival(cx, k, mine) {
				continue;
			}
			let i = k as usize;
			if people[i] > 0 && (most_people == -1 || people[most_people as usize] < people[i]) {
				most_people = k;
			}
			if land[i] > 0 && (most_land == -1 || land[most_land as usize] < land[i]) {
				most_land = k;
			}
		}

		let label_font = screen(cx, id).label_font;
		label_at(cx, id, label_font, label::DOMINATION, left + 0xa7, *y);
		*y += line;
		// Each row: its label, the game's percentage to win, the screen
		// player's own, and the leading rival's.
		let row = |cx: &mut UiCx<'_>,
		           y: i32,
		           what: u32,
		           own: u32,
		           condition: usize,
		           counts: &[i32; ENTRY_COUNT],
		           total: i32,
		           most: i32| {
			label_plain(cx, id, what, left + 0xb1, y);
			let to_win = cx.gs.game.victory_conditions[condition];
			number(cx, id, to_win, left + 0x1a6, y);
			label_plain(cx, id, own, left + 0x1c4, y);
			let whole = total as f32;
			number(
				cx,
				id,
				percent(counts[mine as usize], whole),
				left + 0x29b,
				y,
			);
			if most <= 0 {
				return;
			}
			let name = entry_name(cx, most);
			plain(cx, id, &name, left + 0x2b9, y);
			number(
				cx,
				id,
				percent(counts[most as usize], whole),
				left + 0x3a4,
				y,
			);
		};
		row(
			cx,
			*y,
			label::WORLD_AREA,
			label::OWN_AREA,
			DOMINATION_LAND,
			&land,
			all_land,
			most_land,
		);
		*y += line;
		row(
			cx,
			*y,
			label::WORLD_POPULATION,
			label::OWN_POPULATION,
			DOMINATION_POPULATION,
			&people,
			all_people,
			most_people,
		);
		*y += 2 * line;
	}

	/// Its culture rows (0x00543aa0), as the domination's.
	pub fn draw_culture(cx: &mut UiCx<'_>, id: WindowId, y: &mut i32, line: i32, left: i32) {
		let local_player = screen_player(cx);
		let alliances = alliances_win(cx);
		let mut culture = [0i32; ENTRY_COUNT];
		// The screen player's city of the most culture, and its rivals' that
		// it has met: the first of the list where every one has none. A city
		// whose owner is past the players, from an edited save, has none of
		// their culture and no contact, where the original reads past their
		// arrays.
		let (mut own_most, mut rival_most) = (0, 0);
		let (mut own_city, mut rival_city) = (None, None);
		let mut k = 0;
		while k <= cx.gs.city_list.last {
			if let Some(city) = cx.gs.city_list.object(k) {
				let city_data = &cx.gs.cities[city];
				let owner = i32::from(city_data.owner);
				let v = city_data.culture.get(owner as usize).copied().unwrap_or(0);
				if owner == local_player {
					if v > own_most || own_city.is_none() {
						own_most = v;
						own_city = Some(city);
					}
				} else {
					let met = cx.gs.players[local_player as usize]
						.contact
						.get(owner as usize)
						.is_some_and(|contact| contact & 1 != 0);
					if (v > rival_most || rival_city.is_none()) && met {
						rival_most = v;
						rival_city = Some(city);
					}
				}
			}
			k += 1;
		}
		// The civilizations' culture, an alliance's its members' summed; the
		// screen player's entry even where it is out of the game.
		let mut mine = 0;
		for player in 1..Leader::COUNT as i32 {
			let pl = &cx.gs.players[player as usize];
			if !player_in_game(cx.gs, pl.id) && player != local_player {
				continue;
			}
			if player == local_player {
				mine = player;
			}
			let total = pl.culture.total;
			let a = if alliances {
				alliance_of(cx, pl.race)
			} else {
				0
			};
			if a == 0 {
				culture[player as usize] = total;
				continue;
			}
			culture[a as usize + ALLIANCE_BASE] += total;
			if player == local_player {
				mine = a + ALLIANCE_BASE as i32;
			}
		}
		let mut best = -1i32;
		for k in 1..ENTRY_COUNT as i32 {
			if !rival(cx, k, mine) {
				continue;
			}
			let i = k as usize;
			if culture[i] > 0 && (best == -1 || culture[best as usize] < culture[i]) {
				best = k;
			}
		}

		let label_font = screen(cx, id).label_font;
		label_at(cx, id, label_font, label::CULTURAL, left + 0xa7, *y);
		*y += line;
		label_plain(cx, id, label::ONE_CITY, left + 0xb1, *y);
		let to_win = cx.gs.game.victory_conditions[CITY_CULTURE_TO_WIN];
		number(cx, id, to_win, left + 0x1a6, *y);
		if let Some(city) = own_city {
			let name = cx.gs.cities[city].name.view().to_vec();
			plain(cx, id, &name, left + 0x1c4, *y);
			number(cx, id, own_most, left + 0x29b, *y);
		}
		if let Some(city) = rival_city {
			let city_data = &cx.gs.cities[city];
			let (name, owner) = (city_data.name.view().to_vec(), i32::from(city_data.owner));
			let civ = Leader::civ_formal_name(&mut cx.rules(), owner);
			let text = sprintf(
				source_literals::STR_CITY_OF_CIV,
				&[Arg::Text(Some(&name)), Arg::Text(Some(&civ))],
			);
			// The original's buffer is 0x100 bytes, which a city's name and a
			// civilization's fit with room to spare.
			plain(cx, id, &text, left + 0x2b9, *y);
			number(cx, id, rival_most, left + 0x3a4, *y);
		}
		*y += line;
		label_plain(cx, id, label::ENTIRE_CIVILIZATION, left + 0xb1, *y);
		let to_win = civ3_game::game::Game::civ_culture_limit_for_map(cx.gs);
		number(cx, id, to_win, left + 0x1a6, *y);
		label_plain(cx, id, label::ENTIRE_CIVILIZATION, left + 0x1c4, *y);
		number(cx, id, culture[mine as usize], left + 0x29b, *y);
		if best > 0 {
			let name = entry_name(cx, best);
			plain(cx, id, &name, left + 0x2b9, *y);
			number(cx, id, culture[best as usize], left + 0x3a4, *y);
		}
		*y += 2 * line;
	}

	/// `void on_redraw()`, slot 0x58: the first page, the victory conditions
	/// (which the original's tail jump reaches, 0x00544250), else the
	/// histograph, its legend of the civilizations shown and its side.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let at = SurfaceAt::Form(id);
		let bar = screen(cx, id).scroll_bar.id;
		let scrolls = cx.ui.victory_status_scrolls != 0;
		if let Some(p) = &mut cx.ui.phone {
			p.victory = Default::default();
		}
		if screen(cx, id).page == HistographView::STATUS {
			if scrolls {
				dispatch::hide(cx, bar);
			}
			draw_conditions(cx, id);
			return;
		}
		if scrolls {
			dispatch::show(cx, bar, 0);
		}
		let art = screen(cx, id).histograph_art;
		let (art_width, art_height) = {
			let s = &cx.es.sprites[art.0];
			(s.width, s.height)
		};
		let left = centred(cx.gs.scenario.screen_width, art_width);
		let top = centred(cx.gs.scenario.screen_height, art_height);
		draw_sprite(cx, art.0, at, left as u32, top as u32, None);
		let title_font = screen(cx, id).title_font;
		if let Some(t) = label_text(cx, label::HISTOGRAPH) {
			centred_in(cx, id, title_font, &t, left + 0x8e, top + 0x15, 0x258);
		}
		if let Some(t) = label_text(cx, label::HISTOGRAPH_SCORE) {
			Buffer::draw_text_centered_at_with_font(
				cx,
				at,
				title_font,
				&t,
				(left + 0x369) as u32,
				(top + 0x15) as u32,
				t.len() as i32,
			);
		}
		let (from, to) = (screen(cx, id).range_from, screen(cx, id).range_to);
		HistographView::draw_graph(cx, id, from, to, at, 0x8e, 0x5f, 0x25b, 0x23b, false);
		let text_font = screen(cx, id).text_font;
		crate::advisor_text::set_font(cx, at, text_font);

		// The legend: a box of each civilization shown in its colour, with
		// its name (its alliance's where the alliances win together), spread
		// across the graph's width; its rows go up from the first.
		let height = cx.es.fonts[text_font.expect("the text font")].baseline_height + 6;
		let alliances = alliances_win(cx);
		let name_of = |cx: &mut UiCx<'_>, k: i32, a: i32| {
			if alliances && a != 0 {
				alliance_name(cx, a)
			} else {
				Leader::civ_formal_name(&mut cx.rules(), k)
			}
		};
		let width_of =
			|cx: &mut UiCx<'_>, name: &[u8]| Buffer::text_width(cx, at, Some(name)) as i32;
		let (mut widths, mut count) = (0, 0);
		for k in 0..Leader::COUNT as i32 {
			if !shown(cx, id, k) || cx.gs.history.players & civ3_base::x86::bit(k) == 0 {
				continue;
			}
			count += 1;
			let a = if alliances {
				alliance_of(cx, cx.gs.players[k as usize].race)
			} else {
				0
			};
			let name = name_of(cx, k, a);
			widths += width_of(cx, &name) + 6;
		}
		let gap = if count <= 1 {
			0
		} else if widths < 0x251 {
			(0x251 - widths) / (count - 1)
		} else {
			5
		};
		let (mut x, mut y) = (0x96, 0x50);
		for k in 0..Leader::COUNT as i32 {
			if !shown(cx, id, k) || cx.gs.history.players & civ3_base::x86::bit(k) == 0 {
				continue;
			}
			let a = if alliances {
				alliance_of(cx, cx.gs.players[k as usize].race)
			} else {
				0
			};
			let name = name_of(cx, k, a);
			let r#box = width_of(cx, &name) + 6;
			if x + r#box > 0x2e7 {
				y -= height;
				x = 0x96;
			}
			let colour = Leader::color(&mut cx.rules(), k);
			if let Some(p) = &mut cx.ui.phone {
				p.victory
					.legend
					.push((k, colour as u16, crate::labels::text(&name)));
			}
			GraphicWindow::fill_rect(
				cx,
				id,
				(x + left) as u32,
				(y + top) as u32,
				r#box as u32,
				height as u32,
				colour,
			);
			// The original asks the colour again and leaves it.
			Leader::color(&mut cx.rules(), k);
			let text_colour = Leader::text_contrast_color(&mut cx.rules(), k);
			at.get(cx).set_text_color(text_colour, !0, 2, 2);
			let name = name_of(cx, k, a);
			plain(cx, id, &name, x + left + 3, y + top + 3);
			x += gap + r#box;
		}
		at.get(cx).set_text_color(BLACK, !0, 2, 2);
		if screen(cx, id).page == HistographView::VICTORY_POINTS {
			HistographView::draw_victory_points_summary(cx, id);
		} else {
			HistographView::draw_score_summary(cx, id);
		}
		label_plain(cx, id, label::SHOW, left + 0x96, top + 0x2a2);
		if Window::shown(cx, bar) != 0 {
			dispatch::redraw(cx, bar);
		}
	}
}

/// The first page (0x00544250), the victory conditions.
fn draw_conditions(cx: &mut UiCx<'_>, id: WindowId) {
	let at = SurfaceAt::Form(id);
	let mut best = 0;
	let mut mine = 0;
	let mut values = [0i32; ENTRY_COUNT];
	let local_player = screen_player(cx);
	let alliances = alliances_win(cx);
	let own_race = cx.gs.players[local_player as usize].race;
	let own_alliance = if alliances {
		alliance_of(cx, own_race)
	} else {
		0
	};
	let art = screen(cx, id).status_art;
	let (art_width, art_height) = {
		let s = &cx.es.sprites[art.0];
		(s.width, s.height)
	};
	let left = centred(cx.gs.scenario.screen_width, art_width);
	let top = centred(cx.gs.scenario.screen_height, art_height);
	let (label_font, title_font, heading_font, text_font) = {
		let screen_data = screen(cx, id);
		(
			screen_data.label_font,
			screen_data.title_font,
			screen_data.heading_font,
			screen_data.text_font,
		)
	};
	draw_sprite(cx, art.0, at, left as u32, top as u32, None);
	if let Some(t) = label_text(cx, label::TITLE) {
		centred_in(cx, id, title_font, &t, left + 0x8e, top + 0x15, 0x258);
	}
	at.get(cx).set_text_color(BLACK, !0, 2, 2);
	crate::advisor_text::set_font(cx, at, text_font);
	let line = Buffer::line_height(cx, at) as i32;

	// The header: the columns' titles, and the screen player's civilization
	// (with its alliance where the alliances win together).
	let mut at_y = top + 0x82;
	label_at(cx, id, label_font, label::CONDITION, left + 0xa7, at_y);
	if let Some(t) = label_text(cx, label::TO_WIN) {
		right_with(cx, id, label_font, &t, left + 0x1a6, at_y);
	}
	let mut header = Leader::civ_formal_name(&mut cx.rules(), local_player);
	if alliances && own_alliance != 0 {
		header.extend_from_slice(STR_OPEN_PAREN.get());
		header.extend_from_slice(&alliance_name(cx, own_alliance));
		header.extend_from_slice(STR_CLOSE_PAREN.get());
	}
	centred_in(cx, id, label_font, &header, left + 0x1c4, at_y, 0xd7);
	if let Some(t) = label_text(cx, label::RIVALS) {
		centred_in(cx, id, label_font, &t, left + 0x2b9, at_y, 0xeb);
	}
	at_y += line;
	label_at(cx, id, heading_font, label::TOP_RIVAL, left + 0x2b9, at_y);
	at_y += line;
	let mut y = at_y;
	if let Some(p) = &mut cx.ui.phone {
		p.victory.begin(left, at_y, &header);
	}

	let flags = cx.gs.game.flags;
	if flags & ALLOWS_DOMINATION != 0 {
		HistographView::draw_domination(cx, id, &mut y, line, left);
	}
	if flags & ALLOWS_CULTURE != 0 {
		HistographView::draw_culture(cx, id, &mut y, line, left);
	}
	at_y = y;
	// Each player's value of a victory into `values`, by `of` for those in
	// the game, from player `first`; then the leaders.
	let fill = |cx: &mut UiCx<'_>,
	            values: &mut [i32; ENTRY_COUNT],
	            mine: &mut i32,
	            best: &mut i32,
	            first: i32,
	            of: &dyn Fn(&mut UiCx<'_>, i32) -> i32,
	            with_alliances: bool| {
		values.fill(0);
		for player in first..Leader::COUNT as i32 {
			if player_in_game(cx.gs, cx.gs.players[player as usize].id) {
				values[player as usize] = of(cx, player);
			}
		}
		HistographView::leaders(cx, values, mine, best, with_alliances);
	};
	// The screen player's value: none where it has no entry (-1, out of the
	// game while the alliances win together), where the original reads out
	// of bounds below the values array.
	let own_value = |values: &[i32; ENTRY_COUNT], mine: i32| {
		if mine < 0 { 0 } else { values[mine as usize] }
	};
	// A victory's row: its name, the condition's label and value, the
	// screen player's label and value, and the leading rival's.
	let row = |cx: &mut UiCx<'_>,
	           values: &[i32; ENTRY_COUNT],
	           mine: i32,
	           best: i32,
	           at_y: i32,
	           what: u32,
	           condition: u32,
	           limit: i32,
	           own_label: u32| {
		label_at(cx, id, label_font, what, left + 0xa7, at_y);
		label_right(cx, id, condition, left + 0x174, at_y);
		number(cx, id, limit, left + 0x1a6, at_y);
		label_plain(cx, id, own_label, left + 0x1c4, at_y);
		number(cx, id, own_value(values, mine), left + 0x29b, at_y);
		rival_columns(cx, id, values, best, at_y, left);
	};

	if flags & POINT_GAMES == 0 {
		fill(
			cx,
			&mut values,
			&mut mine,
			&mut best,
			1,
			&|cx, p| ftol(f64::from(cx.gs.players[p as usize].score.get())),
			true,
		);
		label_at(cx, id, label_font, label::SCORE_ROW, left + 0xa7, at_y);
		label_right(cx, id, label::TIE_BREAKER, left + 0x1a6, at_y);
		label_plain(cx, id, label::CURRENT_SCORE, left + 0x1c4, at_y);
		number(cx, id, own_value(&values, mine), left + 0x29b, at_y);
		rival_columns(cx, id, &values, best, at_y, left);
	} else {
		fill(
			cx,
			&mut values,
			&mut mine,
			&mut best,
			1,
			&|cx, p| cx.gs.players[p as usize].victory_points[0],
			true,
		);
		let limit = cx.gs.game.victory_point_limit;
		row(
			cx,
			&values,
			mine,
			best,
			at_y,
			label::POINTS_ROW,
			label::LIMIT,
			limit,
			label::CURRENT_POINTS,
		);
	}
	at_y += 2 * line;

	if flags & ALLOWS_SPACE_RACE != 0 {
		let parts = cx.gs.scenario.rules.spaceship_part_count;
		fill(
			cx,
			&mut values,
			&mut mine,
			&mut best,
			0,
			&|cx, p| {
				let needed = cx
					.gs
					.scenario
					.rules
					.spaceship_parts
					.as_ref()
					.expect("the rules' spaceship parts, of their count");
				let have = cx.gs.players[p as usize]
					.spaceship_parts
					.as_ref()
					.expect("a player's spaceship parts, of the rules' count");
				let mut built = 0;
				for k in 0..cx.gs.scenario.rules.spaceship_part_count as usize {
					if i32::from(have[k]) >= needed[k] {
						built += 1;
					}
				}
				built
			},
			false,
		);
		row(
			cx,
			&values,
			mine,
			best,
			at_y,
			label::SPACE_RACE,
			label::PARTS_BUILT,
			parts,
			label::PARTS_BUILT,
		);
		at_y += 2 * line;
	}

	if flags & ALLOWS_DIPLOMATIC != 0 {
		label_at(cx, id, label_font, label::DIPLOMATIC, left + 0xa7, at_y);
		label_right(cx, id, label::ELECTED, left + 0x1a6, at_y);
		label_plain(cx, id, label::UNITED_NATIONS_BUILT_BY, left + 0x2b9, at_y);
		// The first player in the game with the United Nations, or no one.
		best = -1;
		let mut name = None;
		for player in 1..Leader::COUNT as i32 {
			if !player_in_game(cx.gs, cx.gs.players[player as usize].id) {
				continue;
			}
			if Leader::count_wonders_with_flag(cx.gs, player, UNITED_NATIONS, None) == 0 {
				continue;
			}
			best = player;
			name = Some(Leader::civ_formal_name(&mut cx.rules(), player));
			break;
		}
		if best == -1 {
			name = label_text(cx, label::NO_ONE);
		}
		if let Some(name) = name {
			right(cx, id, &name, left + 0x3a4, at_y);
		}
		at_y += 2 * line;
	}

	if flags & ALLOWS_CONQUEST != 0 {
		label_at(cx, id, label_font, label::CONQUEST, left + 0xa7, at_y);
		label_right(cx, id, label::ELIMINATE, left + 0x1a6, at_y);
		label_plain(cx, id, label::RIVALS_ALIVE, left + 0x2b9, at_y);
		// The rivals in the game, but the screen player's allies where the
		// scenario has alliances (whatever their victory).
		cx.ui.victory_status_count = 0;
		let has_alliances = cx.gs.scenario.game_setup.has_alliances();
		let ally = if has_alliances {
			alliance_of(cx, own_race)
		} else {
			0
		};
		for player in 1..Leader::COUNT as i32 {
			let pl = &cx.gs.players[player as usize];
			if !player_in_game(cx.gs, pl.id) || player == local_player {
				continue;
			}
			if has_alliances && ally != 0 && alliance_of(cx, pl.race) == ally {
				continue;
			}
			cx.ui.victory_status_count += 1;
		}
		let alive = cx.ui.victory_status_count;
		number(cx, id, alive, left + 0x3a4, at_y);
		at_y += 2 * line;
	}

	label_at(cx, id, label_font, label::TIME_LIMITS, left + 0xa7, at_y);
	at_y += 2 * line;

	if flags & ALLOWS_WONDERS != 0 {
		// The great wonders, those built by the screen player and by others
		// (each owner counted, the barbarians too).
		cx.ui.victory_status_count = 0;
		let (mut own_built, mut others_built) = (0, 0);
		for building_id in 0..cx.gs.scenario.building_count {
			let characteristics =
				civ3_game::state::scenario::building(cx.gs, building_id).characteristics;
			if characteristics & Building::WONDER != Building::WONDER {
				continue;
			}
			cx.ui.victory_status_count += 1;
			if cx.gs.game.has_wonder_been_built(building_id) == 0 {
				continue;
			}
			for other in 0..Leader::COUNT as i32 {
				let pl = &cx.gs.players[other as usize];
				if !player_in_game(cx.gs, pl.id) || !Leader::has_wonder(cx.gs, other, building_id) {
					continue;
				}
				if other == local_player {
					own_built += 1;
				} else {
					others_built += 1;
				}
			}
		}
		let wonders = cx.ui.victory_status_count;
		label_at(cx, id, label_font, label::WONDER, left + 0xa7, at_y);
		label_right(cx, id, label::TOTAL_TO_BUILD, left + 0x174, at_y);
		number(cx, id, wonders, left + 0x1a6, at_y);
		label_plain(cx, id, label::WONDERS_BUILT, left + 0x1c4, at_y);
		number(cx, id, own_built, left + 0x29b, at_y);
		label_plain(cx, id, label::BUILT_BY_RIVALS, left + 0x2b9, at_y);
		number(cx, id, others_built, left + 0x3a4, at_y);
		at_y += line;
	}

	label_at(cx, id, label_font, label::TURNS, left + 0xa7, at_y);
	label_right(cx, id, label::TURNS_IN_GAME, left + 0x174, at_y);
	let (turn_limit, turn) = (cx.gs.game.turn_limit, cx.gs.game.turn);
	number(cx, id, turn_limit, left + 0x1a6, at_y);
	label_plain(cx, id, label::CURRENT_TURN, left + 0x2b9, at_y);
	number(cx, id, turn, left + 0x3a4, at_y);
	at_y += 2 * line;

	if flags & INSTANT_LOSSES != 0 {
		label_at(
			cx,
			id,
			label_font,
			label::INSTANT_ELIMINATION,
			left + 0xa7,
			at_y,
		);
		at_y += 2 * line;
	}

	if flags & ELIMINATION_GAMES != 0 {
		fill(
			cx,
			&mut values,
			&mut mine,
			&mut best,
			0,
			&|cx, p| cx.gs.players[p as usize].cities_lost,
			false,
		);
		let to_lose = cx.gs.game.victory_conditions[CITIES_TO_LOSE];
		row(
			cx,
			&values,
			mine,
			best,
			at_y,
			label::ELIMINATION,
			label::LOSE_CITIES,
			to_lose,
			label::CITIES_LOST,
		);
		at_y += line;
	}

	if flags & REGICIDE_GAMES != 0 {
		fill(
			cx,
			&mut values,
			&mut mine,
			&mut best,
			0,
			&|cx, p| count_kings(cx.gs, p),
			false,
		);
		label_at(cx, id, label_font, label::REGICIDE, left + 0xa7, at_y);
		let rule = if flags & ALL_KINGS_GAMES != 0 {
			label::LOSE_ALL_KINGS
		} else {
			label::LOSE_ONE_KING
		};
		label_right(cx, id, rule, left + 0x174, at_y);
		label_plain(cx, id, label::KINGS_LEFT, left + 0x1c4, at_y);
		number(cx, id, own_value(&values, mine), left + 0x29b, at_y);
		rival_columns(cx, id, &values, best, at_y, left);
	}

	label_plain(cx, id, label::SHOW, left + 0x96, top + 0x2a2);
}
