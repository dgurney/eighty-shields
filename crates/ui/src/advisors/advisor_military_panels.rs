//! The military advisor's captured and lost panels and its scroll bars'
//! positions.

use civ3_base::text::cstr;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::player::Leader;
use civ3_game::state::{player, scenario};
use civ3_game::unit::UnitRef;

use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_military_text::{give_owner_palette, unit_icon};
use crate::advisor_text::{self, set_font, style_black, temp, temp_append, temp_clear};
use crate::advisors::advisor_military::{screen, screen_mut};
use crate::controls::button_input::draw_sprite;
use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

/// The race of player `player_slot`, none for a player outside the 32 (the shown
/// player's -1 before one is chosen), whose record the original reads
/// before the players.
pub(crate) fn race_of(cx: &UiCx<'_>, player_slot: i32) -> Option<i32> {
	(0..32)
		.contains(&player_slot)
		.then(|| player(cx.gs, player_slot as u32).race)
}

/// A scroll bar's position kept: a list's page (the rows' scrolls reset),
/// a row's scroll or a panel's.
fn set_position(cx: &mut UiCx<'_>, id: WindowId, bar: i32, v: u32) {
	let position = v as i32;
	if !(0..=0x17).contains(&bar) {
		return;
	}
	let screen = screen_mut(cx, id);
	if bar < 4 {
		if bar < 2 {
			screen.first_city_row[bar as usize] = position;
		} else {
			screen.first_type_row[(bar - 2) as usize] = position;
		}
		screen.row_columns = [[0; 6]; 4];
	} else if bar < 20 {
		// The notification IDs reserve eight per side, although each list
		// has only six scroll slots. Keep the adjacent slots they address.
		let index = if bar < 12 {
			(bar - 4) as u32 + if screen.our_cities != 0 { 0 } else { 12 }
		} else {
			(bar - 12) as u32 + if screen.shown_cities != 0 { 6 } else { 18 }
		};
		if index < 24 {
			screen.row_columns[(index / 6) as usize][(index % 6) as usize] = position;
		} else {
			screen.panel_columns[(index - 24) as usize] = position;
		}
	} else {
		screen.panel_columns[(bar - 20) as usize] = position;
	}
	dispatch::redraw(cx, id);
}

impl MilitaryAdvisor {
	/// A bar's thumb moved (0x005748f0).
	pub fn track_scroll(cx: &mut UiCx<'_>, id: WindowId, bar: i32, v: u32) {
		set_position(cx, id, bar, v);
	}

	/// A bar's position set (0x00574ae0).
	pub fn set_scroll(cx: &mut UiCx<'_>, id: WindowId, bar: i32, v: u32) {
		set_position(cx, id, bar, v);
	}

	/// The bottom panels' headings (0x00574ce0): the player's taken and
	/// lost, and the shown player's.
	pub fn draw_panel_headings(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let font = advisor_text::font(cx, 0xa);
		let centered = |cx: &mut UiCx<'_>, x: u32, w: u32| {
			let text = temp(cx);
			let length = cstr::len(&text) as u32 as i32;
			Buffer::draw_text_centered_in(cx, surface, font, &text, x, 0x294, w, length);
		};
		style_black(cx, surface);
		temp_clear(cx);
		let label = screen(cx, id).capture_text(0).view().to_vec();
		temp_append(cx, &label);
		centered(cx, 0x86, 0xb8);
		temp_clear(cx);
		let label = screen(cx, id).capture_text(1).view().to_vec();
		temp_append(cx, &label);
		centered(cx, 0x13e, 0xa8);
		let shown = screen(cx, id).shown_player;
		if shown < 1 {
			return;
		}
		let heading = |cx: &mut UiCx<'_>, label: usize| {
			temp_clear(cx);
			let first = screen(cx, id).capture_text(2).view().to_vec();
			temp_append(cx, &first);
			temp_append(cx, civ3_base::literals::source::STR_SPACE.get());
			let shown = screen(cx, id).shown_player;
			let noun = Leader::civ_noun(&mut cx.rules(), shown);
			temp_append(cx, &noun);
			temp_append(cx, civ3_base::literals::source::STR_SPACE.get());
			let last = screen(cx, id).capture_text(label).view().to_vec();
			temp_append(cx, &last);
		};
		heading(cx, 3);
		centered(cx, 0x24c, 0xb8);
		heading(cx, 4);
		centered(cx, 0x304, 0xa8);
	}

	/// The units taken and lost (0x00575000): each panel's rows from its
	/// page, a unit's picture under what it says, and its bar shown where
	/// more than fit.
	pub fn draw_captured_units(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let font = advisor_text::font(cx, 0xa);
		set_font(cx, surface, font);
		// A panel's three rows or two, and whether more than fit (with the
		// count); its palette is the original frame's.
		struct Panel {
			k: usize,
			palette: [u8; 0x300],
			shows: i32,
			left: i32,
			count: i32,
			more: bool,
		}
		let panel = |k: usize, shows: i32, left: i32| Panel {
			k,
			palette: [0; 0x300],
			shows,
			left,
			count: 0,
			more: false,
		};
		let mut panels = [
			panel(0, 3, 0x95),
			panel(1, 2, 0x14d),
			panel(2, 3, 0x25b),
			panel(3, 2, 0x313),
		];
		let race_owner = |cx: &UiCx<'_>, unit: UnitRef| {
			scenario::civilization(cx.gs, cx.gs.units[unit].race).player(cx.gs)
		};
		let row = |cx: &mut UiCx<'_>, panel: &mut Panel, unit: UnitRef, adjective: bool| {
			let page = screen(cx, id).panel_columns[panel.k];
			if panel.count < page || panel.count >= page + panel.shows {
				panel.more = true;
				panel.count += 1;
				return;
			}
			temp_clear(cx);
			let said = if adjective {
				// A race that no player of the game plays has no adjective.
				let owner = race_owner(cx, unit);
				if (0..32).contains(&owner) {
					Leader::civ_adjective(cx.gs, owner)
				} else {
					Vec::new()
				}
			} else {
				let owner = cx.gs.units[unit].owner;
				Leader::civ_noun(&mut cx.rules(), owner)
			};
			temp_append(cx, &said);
			let width = |cx: &mut UiCx<'_>| {
				let text = temp(cx);
				Buffer::text_width(cx, surface, Some(&text)) as i32
			};
			if width(cx) > 0x3a {
				loop {
					let length = cx.es.temp_str.size();
					cx.es.temp_str[length - 1] = 0;
					if width(cx) <= 0x3a {
						break;
					}
				}
				cx.es
					.temp_str
					.append(civ3_base::literals::source::STR_ELLIPSIS);
			}
			let x = ((panel.count - page) * 62 + panel.left) as u32;
			let text = temp(cx);
			let length = cstr::len(&text) as u32 as i32;
			Buffer::draw_text_at(cx, surface, font, &text, x, 0x2ce, length);
			let scheme_of = race_owner(cx, unit);
			let (r#type, owner) = (cx.gs.units[unit].r#type, cx.gs.units[unit].owner);
			let icon = unit_icon(cx, r#type, owner);
			// Nor its colours.
			if (0..32).contains(&scheme_of) {
				give_owner_palette(cx, scheme_of, icon, &mut panel.palette);
			}
			if let Some(icon) = icon {
				draw_sprite(cx, icon, surface, x as i32, 0x2a8);
			}
			panel.count += 1;
		};
		let mut unit_id = 0;
		while unit_id <= cx.gs.unit_list.last {
			if let Some(unit) = cx.gs.unit_list.object(unit_id) {
				let (owner, race) = (cx.gs.units[unit].owner, cx.gs.units[unit].race);
				if race != player(cx.gs, owner as u32).race {
					let shown = screen(cx, id).shown_player;
					let me = crate::advisors::advisor_base::screen_player(cx);
					if owner == me {
						row(cx, &mut panels[0], unit, true);
					}
					if Some(race) == race_of(cx, me) {
						row(cx, &mut panels[1], unit, false);
					}
					if owner == shown {
						row(cx, &mut panels[2], unit, true);
					}
					if Some(race) == race_of(cx, shown) {
						row(cx, &mut panels[3], unit, false);
					}
				}
			}
			unit_id += 1;
		}
		for panel in &panels {
			let bar = screen(cx, id).capture_bars[panel.k].id;
			if panel.more {
				let range = panel.count - panel.shows;
				ScrollBar::set_range(cx, bar, 0, range);
				screen_mut(cx, id).capture_ranges[panel.k] = range;
				let page = screen(cx, id).panel_columns[panel.k];
				ScrollBar::set_position(cx, bar, page);
				if Window::shown(cx, bar) == 0 {
					dispatch::show(cx, bar, 0);
				}
			} else {
				dispatch::hide(cx, bar);
				screen_mut(cx, id).capture_ranges[panel.k] = 0;
			}
		}
	}
}
