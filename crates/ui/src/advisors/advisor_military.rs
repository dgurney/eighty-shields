//! The military advisor's screen (`crate::advisor_military`): its making
//! and ending, its rows' places, and the advisors' words' snippets.

use civ3_base::text::cstr;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{Spot, UiRect, WindowId};
use civ3_game::state::player;
use civ3_game::unit::UnitRef;

use crate::advisor_base::AdvisorChild;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisors::AdvisorAi;
use crate::advisors::advisor_base::set_class;
use crate::advisors::advisor_military_rows::unit_rows_reset;
use crate::controls::FlatButton;
use crate::engine::form::SurfaceAt;
use crate::engine::graphics::snippets::process_text_snippet;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

pub(crate) fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MilitaryAdvisor {
	cx.ui.windows.part::<MilitaryAdvisor>(id)
}

pub(crate) fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MilitaryAdvisor {
	cx.ui.windows.part_mut::<MilitaryAdvisor>(id)
}

impl AdvisorAi {
	/// The advisor's word made the snippet's text; nothing for advisor 6,
	/// which is none.
	pub fn set_message_no_key(cx: &mut UiCx<'_>, advisor: i32, snippet: &[u8]) {
		if advisor == 6 {
			return;
		}
		let mut word = cx.ui.advisor_ai.messages[advisor as usize];
		word[0] = 0;
		process_text_snippet(cx, snippet, word.data_mut());
		cx.ui.advisor_ai.messages[advisor as usize] = word;
	}
}

impl MilitaryAdvisor {
	/// The rows' scroll bars' places (x and y) and the two lists' edges.
	pub fn lay_out_rows(cx: &mut UiCx<'_>, id: WindowId) {
		let screen = screen_mut(cx, id);
		for k in 0..6 {
			let y = 0x190 + 0x2d * k as i32;
			screen.our_city_scrolls[k] = [0x1e8, y];
			screen.shown_city_scrolls[k] = [0x3bf, y];
			screen.our_type_scrolls[k] = [0xbc, y];
			screen.shown_type_scrolls[k] = [0x27f, y];
		}
		let edge = |rect: &mut UiRect, x: i32| {
			rect.left = x;
			rect.top = 0x162;
			rect.right = x;
			rect.bottom = 0x280;
		};
		edge(&mut screen.left_list_edge, 0x4a);
		edge(&mut screen.right_list_edge, 0x3cc);
	}

	/// Whether the unit is the player's, taken from another civilization.
	pub fn unit_captured(cx: &UiCx<'_>, player_slot: i32, unit: UnitRef) -> bool {
		let unit_data = &cx.gs.units[unit];
		unit_data.owner == player_slot && unit_data.race != player(cx.gs, player_slot as u32).race
	}

	/// Its constructor: its advisor's base, its two tables (a blank row per
	/// unit type), its buttons, its regions, its sprites and its scroll
	/// bars; then no leaders, and both tables emptied and made anew.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorChild::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(MILITARY_ADVISOR_VTABLE),
			civ3_base::vtable!(MILITARY_ADVISOR_PART_VTABLE),
		);
		let (buttons, bars) = screen(cx, id).held_windows();
		for button in buttons {
			FlatButton::construct(cx, button);
		}
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<MilitaryAdvisor>(id).hit_regions = Spot::new(graphics, calls);
		});
		for k in 0..2 {
			screen_mut(cx, id).sprites_before_navigation[k] = Sprite::new();
		}
		for k in 0..3 {
			let sprite = screen(cx, id).navigation[k].0;
			cx.es.sprites[sprite] = Sprite::new();
		}
		for bar in bars {
			ScrollBar::construct(cx, bar);
		}
		for shown in [false, true] {
			rows_reset(cx, id, shown);
		}
		let screen = screen_mut(cx, id);
		screen.leader_count = 0;
		screen.first_leader = None;
		for shown in [false, true] {
			rows_reset(cx, id, shown);
		}
	}

	/// Its destructor: its members', in the reverse of their construction,
	/// then its base's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(MILITARY_ADVISOR_VTABLE),
			civ3_base::vtable!(MILITARY_ADVISOR_PART_VTABLE),
		);
		let (buttons, bars) = screen(cx, id).held_windows();
		for bar in bars.into_iter().rev() {
			ScrollBar::destruct(cx, bar);
		}
		for k in (0..3).rev() {
			let sprite = screen(cx, id).navigation[k].0;
			let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
			s.destruct(cx.es);
			cx.es.sprites[sprite] = s;
		}
		for k in (0..2).rev() {
			let mut s = std::mem::take(&mut screen_mut(cx, id).sprites_before_navigation[k]);
			s.destruct(cx.es);
			screen_mut(cx, id).sprites_before_navigation[k] = s;
		}
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<MilitaryAdvisor>(id)
				.hit_regions
				.destruct(graphics, calls);
		});
		for button in buttons.into_iter().rev() {
			FlatButton::destruct(cx, button);
		}
		// The two tables' vectors freed.
		let screen = screen_mut(cx, id);
		screen.shown_rows.rows = Vec::new();
		screen.our_rows.rows = Vec::new();
		AdvisorChild::destruct(cx, id);
	}

	/// `int32_t advisor_type()`: the military advisor's, 2.
	pub fn advisor_type() -> i32 {
		2
	}

	/// `uint32_t frame_extent()`, slot 0x174: whether it is closing.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(screen(cx, id).closing != 0)
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		MilitaryAdvisor::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		MilitaryAdvisor::delete_instance(cx, id, free);
	}
}

/// One of the screen's two tables made anew (`unit_rows_reset`): the
/// player's, or the shown player's.
pub(crate) fn rows_reset(cx: &mut UiCx<'_>, id: WindowId, shown: bool) {
	let mut rows = {
		let screen = screen_mut(cx, id);
		std::mem::take(if shown {
			&mut screen.shown_rows
		} else {
			&mut screen.our_rows
		})
	};
	unit_rows_reset(cx.gs, &mut rows);
	let screen = screen_mut(cx, id);
	*(if shown {
		&mut screen.shown_rows
	} else {
		&mut screen.our_rows
	}) = rows;
}

/// `text` drawn in `rect` in `font`, where there is a text.
pub fn military_draw_text_in(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	font: Option<FontRef>,
	text: Option<&[u8]>,
	rect: &mut UiRect,
) {
	if let Some(text) = text {
		let length = cstr::len(text) as u32 as i32;
		Buffer::draw_text_rect_with_font(cx, surface, font, text, rect, length);
	}
}

#[cfg(test)]
mod military_checks;
