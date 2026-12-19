//! The lobby's drawing (its texts, its games and its chat) and the
//! pointer's move over it.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::{STR_COLON_SPACE, STR_COMMA_SPACE, STR_ELLIPSIS};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;

use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::surface_clip;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::mp::mp_lobby::lobby;
use crate::mp::{
	draw_sprite, label, line_height, set_font, set_style, set_temp, temp, temp_append, text_width,
};
use crate::mp_lobby::NetLobbyWindow;
use crate::scroll_bar::ScrollBar;
use crate::source_literals::STR_COMMA;
use crate::state::UiCx;

const STR_PLAYERS_OF: &[u8] = b"%d / %d";

// RGB555's colours (`JGLSys::screen_mask` is always false).
const BLACK: u32 = 0x80000000;
const HOVER: u32 = 0x80005960;
const PLAIN: u32 = 0x80007ff9;
const CHAT_COLOUR: u32 = 0x80007fd9;
const GAMES_COLOUR: u32 = 0x80007fff;

/// The columns' headings' labels.
pub(crate) const HEADINGS: [u32; 6] = [0x11c, 0x120, 0x124, 0x128, 0x12c, 0x130];

/// temp_str cut to `most` pixels, a character at a time, with "..." after
/// it where it was wider.
fn fit_with_dots(cx: &mut UiCx<'_>, id: WindowId, most: i32) {
	let text = temp(cx);
	if text_width(cx, id, &text) <= most {
		return;
	}
	let ellipsis = STR_ELLIPSIS;
	let mut room = most - text_width(cx, id, ellipsis);
	while {
		let text = temp(cx);
		text_width(cx, id, &text) > room
	} {
		let last = cx.es.temp_str.size() - 1;
		cx.es.temp_str.data_mut()[last] = 0;
		room = most - text_width(cx, id, ellipsis);
	}
	temp_append(cx, ellipsis);
}

/// temp_str drawn in the rectangle (a copy of it).
fn temp_in_rect(cx: &mut UiCx<'_>, id: WindowId, mut rect: UiRect) {
	let text = temp(cx);
	Buffer::draw_text_in_rect(cx, SurfaceAt::Form(id), &text, &mut rect, text.len() as i32);
}

/// temp_str drawn from (x, y).
fn temp_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let text = temp(cx);
	Buffer::draw_text(
		cx,
		SurfaceAt::Form(id),
		&text,
		x as u32,
		y as u32,
		text.len() as i32,
	);
}

impl NetLobbyWindow {
	/// The lobby drawn (slot 0x58): the background, its texts, the games
	/// and the chat.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let background = lobby(cx, id).background;
		draw_sprite(cx, background.0, id, 0, 0);
		NetLobbyWindow::draw_standard(cx, id);
		NetLobbyWindow::draw_games(cx, id);
		NetLobbyWindow::draw_chat(cx, id);
	}

	/// Its texts and buttons (0x0047f560): the title, the nick, the
	/// columns' headings with the sort's arrow, the buttons' labels, the
	/// filters' summary.
	pub fn draw_standard(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		set_style(cx, id, BLACK);
		set_font(cx, id, 0x18);
		// "MULTIPLAYER"
		set_temp(cx, 0x118);
		text_spread(cx.es.temp_str.data_mut(), 0x20, 2);
		let text = temp(cx);
		Buffer::draw_text_centered(cx, surface, &text, 0, 0x19, 0x400, text.len() as i32);
		if lobby(cx, id).location == 1 {
			set_font(cx, id, 0xe);
			let (hovered, password) = {
				let lobby_data = lobby(cx, id);
				(lobby_data.hovered, lobby_data.password)
			};
			let check = cx.ui.check_box_sprites;
			let sprite = if hovered == NetLobbyWindow::PASSWORD_SPOT {
				check[1]
			} else if password != 0 {
				check[2]
			} else {
				check[0]
			};
			draw_sprite(cx, sprite, id, 0x1a, 0x48);
			set_temp(cx, 0x9c);
			temp_at(cx, id, 0x2c, 0x4a);
			let text = temp(cx);
			let w = text_width(cx, id, &text);
			lobby(cx, id).spots[NetLobbyWindow::PASSWORD_SPOT as usize] = UiRect {
				left: 0x1a,
				top: 0x48,
				right: w + 0x46,
				bottom: 0x58,
			};
		}
		set_font(cx, id, 0x10);
		for column in 0..6 {
			let spot_k = NetLobbyWindow::SORT_NAME + column;
			let hovered = lobby(cx, id).hovered;
			set_style(cx, id, if hovered == spot_k { HOVER } else { BLACK });
			set_temp(cx, HEADINGS[column as usize]);
			let spot = lobby(cx, id).spots[spot_k as usize];
			let heading = UiRect {
				left: spot.left,
				top: spot.top - 2,
				right: spot.right,
				bottom: spot.bottom - 2,
			};
			temp_in_rect(cx, id, heading);
			let (sort_column, ascending, up, down) = {
				let lobby_data = lobby(cx, id);
				(
					lobby_data.sort_column,
					lobby_data.ascending,
					lobby_data.arrow_ascending,
					lobby_data.arrow_descending,
				)
			};
			if sort_column == column {
				let arrow = if ascending != 0 { up } else { down };
				let x = (spot.right + spot.left) / 2 - 0xf;
				draw_sprite(cx, arrow.0, id, x as u32, 0x6a);
			}
		}
		set_font(cx, id, 0x10);
		let hovered = lobby(cx, id).hovered;
		set_style(
			cx,
			id,
			if hovered == NetLobbyWindow::NICK_SPOT {
				HOVER
			} else {
				BLACK
			},
		);
		let nick = lobby(cx, id).nick;
		cx.es.temp_str.assign(nick.view());
		fit_with_dots(cx, id, 0xb4);
		let spot = lobby(cx, id).spots[NetLobbyWindow::NICK_SPOT as usize];
		temp_in_rect(cx, id, spot);
		// Host, Join, Refresh/Cancel Refresh, Location, LAN/Internet,
		// Filters.
		let (refreshing, location) = {
			let lobby_data = lobby(cx, id);
			(lobby_data.refreshing, lobby_data.location)
		};
		let buttons = [
			0x134,
			0x138,
			if refreshing != 0 { 0xd4 } else { 0x13c },
			0x140,
			if location == 0 { 0x114 } else { 0x144 },
			0x148,
		];
		for (k, button) in buttons.into_iter().enumerate() {
			let hovered = lobby(cx, id).hovered;
			set_style(cx, id, if hovered == k as i32 { HOVER } else { PLAIN });
			set_temp(cx, button);
			let spot = lobby(cx, id).spots[k];
			temp_in_rect(cx, id, spot);
		}
		set_style(cx, id, BLACK);
		set_temp(cx, 0x130);
		temp_append(cx, STR_COLON_SPACE);
		let ping = lobby(cx, id).ping_filter;
		let shown = label(
			cx,
			match ping {
				0 => 0xe8,
				1 => 0xec,
				_ => 0xf0,
			},
		);
		temp_append(cx, &shown);
		temp_at(cx, id, 0x19, 0x156);
		set_font(cx, id, 0xe);
		// The states' filters leave out the space after ",", as the
		// original does.
		cx.es.temp_str.data_mut()[0] = 0;
		let mut first = true;
		let mut add = |cx: &mut UiCx<'_>, on: bool, separator: &[u8], text: u32| {
			if !on {
				return;
			}
			if !first {
				temp_append(cx, separator);
			}
			let text = label(cx, text);
			temp_append(cx, &text);
			first = false;
		};
		let (players, states, types, rules) = {
			let lobby_data = lobby(cx, id);
			(
				lobby_data.player_filters,
				lobby_data.state_filters,
				lobby_data.type_filters,
				lobby_data.rules_filters,
			)
		};
		let comma_space = STR_COMMA_SPACE;
		let comma = STR_COMMA.get();
		add(cx, players & 1 != 0, comma_space, 0xf4);
		add(cx, players & 2 != 0, comma_space, 0xf8);
		add(cx, states & 1 != 0, comma, 0x18c);
		add(cx, states & 2 != 0, comma, 0xe0);
		add(cx, states & 4 != 0, comma, 0xe4);
		add(cx, types & 1 != 0, comma_space, 0xfc);
		add(cx, types & 2 != 0, comma_space, 0x100);
		add(cx, types & 4 != 0, comma_space, 0x1ec);
		add(cx, rules & 0x10 != 0, comma_space, 0x1b4);
		add(cx, rules & 2 != 0, comma_space, 0x1a8);
		add(cx, rules & 4 != 0, comma_space, 0x1ac);
		add(cx, rules & 8 != 0, comma_space, 0x1b0);
		add(cx, rules & 0x20 != 0, comma_space, 0x1b8);
		add(cx, rules & 1 != 0, comma_space, 0x194);
		add(cx, rules & 0x40 != 0, comma_space, 0x19c);
		let text = temp(cx);
		Buffer::draw_wrapped_at(cx, surface, Some(&text), 0x19, 0x177, 0xb4);
	}

	/// The chat drawn (0x00480b80), from its last line up.
	pub fn draw_chat(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let kept = surface_clip(cx, surface).unwrap_or_default();
		let field = lobby(cx, id).chat_field.id;
		dispatch::redraw(cx, field);
		let f2 = font_get(cx, 0x10, 2);
		let f1 = font_get(cx, 0x10, 1);
		let f0 = font_get(cx, 0x10, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<crate::engine::form::GraphicWindow>(id)
			.surface
			.set_font(es, f0, f1, f2, None);
		set_style(cx, id, CHAT_COLOUR);
		let ring = |v: i32| v % 0x100;
		let (first, last, scrolled) = {
			let lobby_data = lobby(cx, id);
			(
				lobby_data.chat_first,
				lobby_data.chat_last,
				lobby_data.chat_scrolled,
			)
		};
		let count = ring(last - first + 0x100);
		let mut line = ring(scrolled - count + 0xff + last);
		if lobby(cx, id).chat[line as usize].is_empty() {
			return;
		}
		let lh1 = line_height(cx, id);
		let lh2 = line_height(cx, id);
		let top = lh2 * -5 + 0x2c0;
		let chat_box = UiRect {
			left: 0x2a,
			top,
			right: 0x3d4,
			bottom: top + lh1 * 5,
		};
		set_clip(cx, id, &chat_box);
		let text = |cx: &mut UiCx<'_>, line: i32| lobby(cx, id).chat[line as usize].view().to_vec();
		let lines = lobby(cx, id).chat_lines[line as usize];
		if lines == -1 {
			let t = text(cx, line);
			let y = 0x2c0 - line_height(cx, id);
			let bottom = Buffer::draw_wrapped_at(cx, surface, Some(&t), 0x2a, y, 0x3aa) as i32;
			if bottom > 0x2c0 {
				let lh = line_height(cx, id);
				let n = (lh - 0x2c0 + bottom) / line_height(cx, id);
				let lobby_data = lobby(cx, id);
				lobby_data.chat_lines[line as usize] = n;
				lobby_data.chat_overflowed = 1;
				set_clip(cx, id, &kept);
				return;
			}
			lobby(cx, id).chat_lines[line as usize] = 1;
		} else {
			let t = text(cx, line);
			let y = 0x2c0 - line_height(cx, id) * lines;
			Buffer::draw_wrapped_at(cx, surface, Some(&t), 0x2a, y, 0x3aa);
		}
		let mut y = 0x2c0 - line_height(cx, id) * lobby(cx, id).chat_lines[line as usize];
		if y > 0x266 {
			loop {
				line = if line - 1 == -1 { 0xff } else { line - 1 };
				let n = lobby(cx, id).chat_lines[line as usize];
				if n == -1 {
					break;
				}
				let t = text(cx, line);
				let at = y - line_height(cx, id) * n;
				Buffer::draw_wrapped_at(cx, surface, Some(&t), 0x2a, at, 0x3aa);
				y -= line_height(cx, id) * lobby(cx, id).chat_lines[line as usize];
				if y < 0x267 {
					break;
				}
			}
		}
		set_clip(cx, id, &kept);
	}

	/// The games drawn (0x00480ec0): the rows shown, counted, and the
	/// scroll bar's range.
	pub fn draw_games(cx: &mut UiCx<'_>, id: WindowId) {
		set_font(cx, id, 0xe);
		set_style(cx, id, GAMES_COLOUR);
		let (mut shown, mut row) = (0, 0);
		for k in 0..NetLobbyWindow::GAMES_MAX as i32 {
			let (empty, scrolled) = {
				let lobby_data = lobby(cx, id);
				(
					lobby_data.games[k as usize].name.is_empty(),
					lobby_data.games_scrolled,
				)
			};
			if empty {
				continue;
			}
			if scrolled <= shown && shown < scrolled + NetLobbyWindow::ROWS {
				NetLobbyWindow::draw_game(cx, id, k, row, shown);
				row += 1;
			}
			shown += 1;
		}
		lobby(cx, id).games_count = shown;
		let (bar, scrolled) = {
			let lobby_data = lobby(cx, id);
			(lobby_data.games_scroll.id, lobby_data.games_scrolled)
		};
		if shown > NetLobbyWindow::ROWS {
			ScrollBar::set_range(cx, bar, 0, shown - NetLobbyWindow::ROWS);
			ScrollBar::set_position(cx, bar, scrolled);
			dispatch::show(cx, bar, 0);
			return;
		}
		dispatch::hide(cx, bar);
	}

	/// A game's row (0x00480ff0): the game of index `game` in row `row`, of
	/// its place `shown` among the games, highlighted where it is the
	/// selected one. The original compares the selection with the place
	/// shown, not the slot (0x00480ff8).
	pub fn draw_game(cx: &mut UiCx<'_>, id: WindowId, game: i32, row: i32, shown: i32) {
		let g = lobby(cx, id).games[game as usize];
		let y = row * NetLobbyWindow::ROW_HEIGHT;
		if lobby(cx, id).selected == shown {
			let bar = lobby(cx, id).bar;
			cx.engine(|calls, ui| {
				calls.with_sprite(bar.0, |calls, s| {
					let dest = &ui
						.windows
						.part::<crate::engine::form::GraphicWindow>(id)
						.surface;
					s.draw_translucent(
						civ3_engine::pcx::BufferOwner::es(calls),
						Some(dest),
						0xe4,
						(y + 0x81) as u32,
						0x3e99999a,
						None,
						0,
					)
				})
			});
		}
		cx.es.temp_str.data_mut()[0] = 0;
		temp_append(cx, g.name.view());
		let wide = |cx: &mut UiCx<'_>| {
			let text = temp(cx);
			text_width(cx, id, &text) > 0xaa
		};
		if wide(cx) {
			while wide(cx) {
				let last = cx.es.temp_str.size() - 1;
				cx.es.temp_str.data_mut()[last] = 0;
			}
			temp_append(cx, STR_ELLIPSIS);
		}
		let draw = |cx: &mut UiCx<'_>, x: i32| temp_at(cx, id, x, y + 0x84);
		draw(cx, 0xec);
		let clamp = |v: i32, most: i32| v.clamp(0, most) as u32;
		set_temp(cx, 0x1e8 + 4 * clamp(g.turns, 5));
		draw(cx, 0x1ab);
		set_temp(
			cx,
			if g.rules == 0 {
				0x194
			} else {
				0x198 + 4 * clamp(g.rules, 10)
			},
		);
		draw(cx, 0x241);
		set_temp(cx, 0x14c + 4 * clamp(g.state, 4));
		draw(cx, 0x2d0);
		let players = sprintf(
			STR_PLAYERS_OF,
			&[Arg::Int(g.players as u32), Arg::Int(g.most_players as u32)],
		);
		cx.es.temp_str.assign(&players);
		draw(cx, 0x32f);
		let ping = g.ping;
		let small = if ping < 200 {
			0
		} else if ping < 400 {
			1
		} else {
			2
		};
		let sprite = lobby(cx, id).small_boxes[small];
		draw_sprite(cx, sprite.0, id, 0x391, (y + 0x82) as u32);
		let number = sprintf(crate::source_literals::STR_NUMBER, &[Arg::Int(ping as u32)]);
		cx.es.temp_str.assign(&number);
		set_style(cx, id, BLACK);
		let text = temp(cx);
		Buffer::draw_text_in(
			cx,
			SurfaceAt::Form(id),
			&text,
			0x38f,
			(y + 0x82) as u32,
			0x2b,
			0x10,
			text.len() as i32,
		);
		set_style(cx, id, GAMES_COLOUR);
	}

	/// The pointer's move (slot 0x6c): the spot or game under it, with its
	/// tooltip.
	pub fn handle_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let was = lobby(cx, id).hovered;
		let spots = lobby(cx, id).spots;
		let at = |k: i32| {
			let r = &spots[k as usize];
			x >= r.left && x <= r.right && y <= r.bottom && y >= r.top
		};
		// The spots in the order they are tested; the Location's label
		// takes the pointer without a spot.
		const ORDER: [i32; 14] = [0, 1, 2, 3, 4, 5, 12, 6, 7, 8, 9, 10, 11, 13];
		let mut found = -2;
		for k in ORDER {
			if at(k) {
				found = if k == NetLobbyWindow::LOCATION_LABEL {
					-1
				} else {
					k
				};
				break;
			}
		}
		// The tooltip of a game's name at the pointer, where it is not the
		// one up.
		let tip = |cx: &mut UiCx<'_>, game: usize| {
			let lobby_data = lobby(cx, id);
			if lobby_data.tip_shown == lobby_data.hovered {
				return;
			}
			let name = lobby_data.games[game].name;
			lobby_data.tip.data_mut()[0] = 0;
			lobby_data.tip.append(name.view());
			lobby_data.tip_rect = UiRect {
				left: x,
				top: y,
				right: x + 0x14,
				bottom: y + 0xa,
			};
			let mut rect = lobby_data.tip_rect;
			Window::invalidate(cx, id, &mut rect);
			lobby(cx, id).tip_rect = rect;
			let text = lobby(cx, id).tip.view().to_vec();
			Window::show_tip(cx, id, Some(&text), Some(&rect));
		};
		if found != -2 {
			lobby(cx, id).hovered = found;
		} else if x > 0xec && x < 0x3c2 && y > 0x84 && y < 0x232 {
			let k = crate::mp::mp_lobby::game_at(lobby(cx, id), y);
			let spot = k + NetLobbyWindow::GAME_SPOT;
			let (selected, empty) = {
				let lobby_data = lobby(cx, id);
				(
					lobby_data.selected,
					lobby_data.games[k as usize].name.is_empty(),
				)
			};
			if k == selected {
				if lobby(cx, id).hovered != spot {
					lobby(cx, id).hovered = spot;
					tip(cx, k as usize);
					let lobby_data = lobby(cx, id);
					lobby_data.tip_shown = lobby_data.hovered;
				}
			} else if !empty {
				lobby(cx, id).hovered = spot;
				tip(cx, k as usize);
				let lobby_data = lobby(cx, id);
				lobby_data.tip_shown = lobby_data.hovered;
			} else {
				lobby(cx, id).hovered = -1;
			}
		} else {
			lobby(cx, id).hovered = -1;
		}
		let hovered = lobby(cx, id).hovered;
		if hovered == was {
			return;
		}
		if hovered < NetLobbyWindow::GAME_SPOT {
			lobby(cx, id).tip_shown = -1;
			tooltip_hide(cx);
		}
		dispatch::redraw(cx, id);
	}
}

/// The form's surface's clip set to `rect`.
fn set_clip(cx: &mut UiCx<'_>, id: WindowId, rect: &UiRect) {
	let rect = *rect;
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		s.set_clip(civ3_engine::pcx::BufferOwner::es(calls), Some(&rect))
	});
}
