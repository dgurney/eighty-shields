//! The Civilopedia's entries of the techs (vtable 0x0066afbc), and a
//! tech's large picture (tech_picture), which the science advisor's tree
//! draws too.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::{str_ellipsis, str_pedia_icons, str_pedia_icons_missing_entry};
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::labels;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::advisor_tree::TechTree;
use crate::art_loader::draw_held;
use crate::civilopedia::{CivilopediaEntry, Entry, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow_by, entry, form_surface, label, record_at, small_ground, temp,
	the_civilopedia, the_civilopedia_mut, window_surface,
};
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::dispatch;
use crate::engine::form::Form;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::popup::error_message::error_message;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

civ3_base::string!(str_large = b"_LARGE");
civ3_base::string!(str_name_link = b"$LINK<%s=%d>");

/// The tops of one to four advances' boxes, by how many they are.
const advance_tops: [[i32; 4]; 5] = [
	[0; 4],
	[0x1c8, 0, 0, 0],
	[0x1ae, 0x1e2, 0, 0],
	[0x195, 0x1c8, 0x1fa, 0],
	[0x17b, 0x1ae, 0x1e2, 0x216],
];

/// The heading of a row of what a tech allows, by the kind of its entries;
/// none for the others'.
fn row_label(kind: i32) -> u32 {
	match kind {
		CivilopediaEntry::bonus_resource
		| CivilopediaEntry::luxury_resource
		| CivilopediaEntry::strategic_resource => labels::resources,
		CivilopediaEntry::government => labels::govts,
		CivilopediaEntry::improvement => labels::city_imps,
		CivilopediaEntry::worker_job => labels::actions,
		CivilopediaEntry::unit => labels::units_section,
		CivilopediaEntry::great_wonder => labels::gr_wonders,
		CivilopediaEntry::small_wonder => labels::sm_wonders,
		_ => 0,
	}
}

/// A tech's small picture, which the tech tree holds (tech_icons); none
/// where the tree's art has none of it, which the original reads past.
pub fn tech_icon(cx: &UiCx<'_>, tech: i32) -> Option<SpriteRef> {
	cx.ui
		.windows
		.part::<TechTree>(cx.ui.tech_tree.id)
		.icons
		.as_ref()
		.and_then(|icons| icons.get(tech as u32 as usize))
		.copied()
}

impl Entry {
	pub fn tech_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let page = Page::new(cx);
		let (rows_bar, columns_bar) = {
			let pedia = the_civilopedia(cx);
			(pedia.row_scroll.id, pedia.column_scroll.id)
		};
		let record = entry(cx, place).record;
		if let Some(at) = the_civilopedia_mut(cx).entry_mut(place).record_at_mut() {
			*at = RecordAt::Scenario(record);
		}
		page.head(cx, place, 0x80002108, 0x43);
		page.read_texts(cx, place);
		if Page::describes(cx, place) {
			dispatch::close(cx, rows_bar);
			dispatch::close(cx, columns_bar);
			the_civilopedia_mut(cx).page_scrolled = 0;
			page.more_paragraphs(cx, place, 0x36);
			return;
		}
		let tech = scenario::tech(cx.gs, record).clone();
		// What it allows, in its list's order, and each's kind.
		let mut allowed: Vec<(i32, i32)> = Vec::new();
		let mut at = entry(cx, place).allowed.as_deref();
		while let Some(node) = at {
			allowed.push((node.entry, entry(cx, node.entry).kind));
			at = node.next.as_deref();
		}
		let kind_of = |n: usize| allowed.get(n).map(|&(_, kind)| kind);

		// The techs it requires, in the box of as many.
		let mut required = 0;
		while required < 4 && tech.prerequisites[required] != -1 {
			required += 1;
		}
		let heading = page.font(cx, page::heading_font);
		let requires = label(cx, labels::requires_heading);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0xf3);
		if required != 0 {
			let box_ = the_civilopedia(cx).advance_boxes[(4 - required) * 2].0;
			page.draw_sprite(cx, box_, 0x6e, 0x108);
			for k in 0..required {
				let at = the_civilopedia(cx).link(CivilopediaEntry::tech, tech.prerequisites[k]);
				if at != -1 {
					page.link_at(cx, at, 0x7d, advance_tops[required][k] - 0x66, 3);
				}
			}
		}

		// The techs it allows, the first run of them in its list: in the box
		// of as many, or more than four as their names, each a link.
		if let Some(text) = label(cx, labels::allows_heading) {
			Surface::draw_text_right_with_font(
				cx,
				page.surface(),
				heading,
				&text,
				0x1d6,
				0xf3,
				text.len() as i32,
			);
		}
		let mut techs = 0;
		while kind_of(techs).is_some_and(|kind| kind != CivilopediaEntry::tech) {
			techs += 1;
		}
		let mut count = 0;
		while kind_of(techs + count) == Some(CivilopediaEntry::tech) {
			count += 1;
		}
		if count > 4 {
			let mut y = 0x108;
			for k in 0..count {
				let linked = allowed[techs + k].0;
				cx.es.temp_str.chars[0] = 0;
				let name = entry(cx, linked).name.view().to_vec();
				let text = sprintf(
					str_name_link.get(),
					&[Arg::Text(Some(&name)), Arg::Int(linked as u32)],
				);
				cx.es.temp_str.assign(&text);
				let text = temp(cx);
				y = Surface::draw_wrapped_right(cx, page.surface(), Some(&text), 0x1f4, y, 0x85)
					as i32;
			}
		} else if count != 0 {
			let box_ = the_civilopedia(cx).advance_boxes[(4 - count) * 2 + 1].0;
			page.draw_sprite(cx, box_, 0x11a, 0x108);
			for k in 0..count {
				let linked = allowed[techs + k].0;
				page.link_at(cx, linked, 0x16e, advance_tops[count][k] - 0x66, 4);
			}
		}
		CivilopediaEntry::tech_draw_link(cx, place, 0xf5, 0x162, 5);

		// The rest of what it allows: a row per run of a kind, three rows of
		// four at a time, which the two scroll bars move.
		let allows = label(cx, labels::allows_heading);
		page.text_in(cx, heading, allows.as_deref(), 0x33, 0x20e);
		let mut only_techs = true;
		let (mut rows, mut widest, mut run, mut last) = (0, 0, 0, -1);
		for &(_, kind) in &allowed {
			if kind == CivilopediaEntry::tech {
				continue;
			}
			only_techs = false;
			if kind != last {
				widest = widest.max(run);
				run = 0;
				rows += 1;
				last = kind;
			}
			run += 1;
		}
		widest = widest.max(run);
		if the_civilopedia(cx).page_scrolled == 0 {
			if rows > 3 {
				scroll_bar_defaults_large(cx);
				ScrollBar::set_range(cx, rows_bar, 0, rows - 3);
				dispatch::open(cx, rows_bar, 0);
				the_civilopedia_mut(cx).row = 0;
			}
			if widest > 4 {
				scroll_bar_defaults_large(cx);
				ScrollBar::set_range(cx, columns_bar, 0, widest - 4);
				dispatch::open(cx, columns_bar, 0);
				the_civilopedia_mut(cx).column = 0;
			}
			the_civilopedia_mut(cx).page_scrolled = 1;
		}
		// A run longer than the columns shown goes on as the next row.
		let mut n = 0;
		while kind_of(n) == Some(CivilopediaEntry::tech) {
			n += 1;
		}
		let mut y = 0x227;
		let mut row = 0;
		while row < rows && row < the_civilopedia(cx).row + 3 {
			page.plain_blue_links(cx);
			let Some(kind) = kind_of(n) else {
				break;
			};
			cx.es.temp_str.chars[0] = 0;
			let heading = row_label(kind);
			if heading != 0 {
				let text = label(cx, heading).unwrap_or_default();
				cx.es.temp_str.assign(&text);
			}
			let first_row = the_civilopedia(cx).row;
			if row >= first_row {
				let text = temp(cx);
				page.text(cx, Some(&text), 0x33, y + 3 + i32::from(row == first_row));
			}
			let mut x = 0x85;
			let mut at = 0;
			while at < the_civilopedia(cx).column + 4 && kind_of(n) == Some(kind) {
				if row >= the_civilopedia(cx).row && at >= the_civilopedia(cx).column {
					let linked = allowed[n].0;
					page.link_at(cx, linked, x, y, 6);
					x += 0x64;
				}
				n += 1;
				if n >= allowed.len() {
					break;
				}
				at += 1;
			}
			if row >= the_civilopedia(cx).row {
				y += 0x32;
			}
			row += 1;
		}

		page.plain_blue_links(cx);
		let blank = page.blank(cx, place);
		if !blank {
			page.text_paragraphs(cx, place, false, 0x36);
		}
		if only_techs {
			page.cover(cx, 0);
		}
		if blank {
			page.cover(cx, 1);
		}
	}

	pub fn tech_link_entry(cx: &mut UiCx<'_>, place: i32) {
		let prerequisites = scenario::tech(cx.gs, record_at(cx, place)).prerequisites;
		for required in prerequisites {
			if required == -1 {
				return;
			}
			allow_by(cx, place, CivilopediaEntry::tech, required);
		}
	}

	pub fn tech_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		// The picture's sprite, where the original's frame has it, an entry
		// of the engine's sprites while it is drawn.
		let picture = cx.es.sprites.insert(Sprite::new());
		let tree = cx.ui.tech_tree.id;
		let record = entry(cx, place).record;
		tech_picture(cx, tree, record, Some(picture));
		let target = form_surface(cx);
		let mut lent = std::mem::take(&mut cx.es.sprites[picture]);
		draw_held(cx, &mut lent, target, (x + 1) as u32, (y + 1) as u32, None);
		lent.release(cx.es);
		lent.destruct(cx.es);
		cx.es.sprites.remove(picture);
	}

	pub fn tech_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		small_ground(cx, form, x, y, 0x80004210);
		let record = entry(cx, place).record;
		if let Some(icon) = tech_icon(cx, record) {
			crate::art_loader::draw_sprite(
				cx,
				icon,
				window_surface(form),
				(x + 2) as u32,
				(y + 2) as u32,
				None,
			);
		}
	}

	/// Slot 0x14, its page left: the two scroll bars closed and the rows
	/// back at their start.
	pub fn tech_leave_page(cx: &mut UiCx<'_>) {
		let row_bar = the_civilopedia(cx).row_scroll.id;
		dispatch::close(cx, row_bar);
		the_civilopedia_mut(cx).row = 0;
		let column_bar = the_civilopedia(cx).column_scroll.id;
		dispatch::close(cx, column_bar);
		let pedia = the_civilopedia_mut(cx);
		pedia.column = 0;
		pedia.page_scrolled = 0;
	}
}

impl CivilopediaEntry {
	/// A tech's small picture at (x, y) of the page and its name, by style:
	/// beside the picture with its cost under it (1) or alone (2), under the
	/// picture to its right (3) or its left (4), cut with an ellipsis where
	/// it is wider than 0x82, on one line of that width (5), which is all
	/// its page asks for, or centred.
	pub fn tech_draw_link(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, style: i32) {
		let page = Page::new(cx);
		let name = entry(cx, place).name.view().to_vec();
		let set_font = |cx: &mut UiCx<'_>| {
			let font = page.font(cx, page::heading_font);
			let es = &*cx.es;
			cx.ui
				.windows
				.part_mut::<Form>(page.pedia)
				.surface
				.set_font(es, font, None, None, None);
		};
		// The name in temp_str, cut until it fits with an ellipsis after it.
		let cut = |cx: &mut UiCx<'_>| -> Vec<u8> {
			let mut keep = name.len().saturating_sub(1);
			loop {
				cx.es.temp_str.assign(&name);
				cx.es.temp_str.chars[keep] = 0;
				cx.es.temp_str.append(str_ellipsis.get());
				let text = temp(cx);
				if page.text_width(cx, &text) <= 0x82 || keep == 0 {
					return text;
				}
				keep -= 1;
			}
		};
		let pedia = page.pedia;
		Entry::draw_icon(cx, place, x, y, pedia);
		match style {
			1 => {
				let default = cx.ui.windows.part::<Form>(pedia).surface.fonts[0]
					.expect("a surface has its default font");
				let top = (0x21
					- cx.es.fonts[default].baseline_height
					- page.baseline(cx, page::heading_font))
					/ 2;
				let heading = page.font(cx, page::heading_font);
				page.text_in(cx, heading, Some(&name), x + 0x25, top + y);
				let cost = scenario::tech(cx.gs, record_at(cx, place)).cost;
				page.format_number(cx, labels::cost, (cost as u32).wrapping_mul(10) as i32);
				let text = temp(cx);
				let at = y + page.baseline(cx, page::heading_font) + top + 3;
				page.text(cx, Some(&text), x + 0x25, at);
			}
			2 => {
				let heading = page.font(cx, page::heading_font);
				let at = (0x24 - page.baseline(cx, page::heading_font)) / 2 + y;
				page.text_in(cx, heading, Some(&name), x + 0x25, at);
			}
			3 => {
				set_font(cx);
				if page.text_width(cx, &name) > 0x82 {
					let text = cut(cx);
					page.text_right(cx, &text, x + 0x24, y + 0x26);
				} else {
					page.text_right(cx, &name, x + 0x24, y + 0x26);
				}
			}
			4 => {
				set_font(cx);
				if page.text_width(cx, &name) >= 0x82 {
					let text = cut(cx);
					page.text(cx, Some(&text), x, y + 0x26);
				} else {
					page.text(cx, Some(&name), x, y + 0x26);
				}
			}
			5 => {
				set_font(cx);
				page.fitted(cx, &name, x - 0x2e, y + 0x26, 0x82);
			}
			_ => {
				set_font(cx);
				let width = page.text_width(cx, &name);
				page.text(cx, Some(&name), x - width / 2 + 0x13, y + 0x26);
			}
		}
	}
}

/// tech_picture(tech, sprite): the tech's large picture in `sprite`, 128 by
/// 128, from the PediaIcons entry of its Civilopedia key and _LARGE, which
/// the key's temp_str holds; a missing entry is the fatal
/// PEDIAICONS_MISSING_ENTRY. Its `this` (the tech tree) is unread. A read
/// past the file's end is an empty line, where the original resolves the
/// null line.
pub fn tech_picture(cx: &mut UiCx<'_>, tree: WindowId, tech: i32, sprite: Option<SpriteRef>) {
	let mut surface = Surface::new(cx);
	let key = scenario::tech(cx.gs, tech).civilopedia.view().to_vec();
	cx.es.temp_str.assign(&key);
	cx.es.temp_str.append(str_large.get());
	let resolve =
		|cx: &mut UiCx<'_>, name: &[u8]| Scenario::resolve(&mut cx.rules(), name, true).to_vec();
	let icons = resolve(cx, str_pedia_icons.get());
	let section = temp(cx);
	if !text_open(cx.es, Some(&icons), Some(&section)) {
		let line = text_read_line(cx.es)
			.map(<[u8]>::to_vec)
			.unwrap_or_default();
		let path = resolve(cx, &line);
		surface.read_pcx(cx, &path, None, 0, 0x100, 1);
		let sprite = sprite.expect("a sprite to cut the picture into");
		let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
		lent.copy_surface(cx.es, Some(&mut surface), 0, 0, 0x80, 0x80, 1, 1);
		cx.es.sprites[sprite] = lent;
		surface.release_surface(cx.es);
	} else {
		const none: u32 = 0xffffffff;
		let icons = resolve(cx, str_pedia_icons.get());
		text_param_string(cx.es, 0, &icons, none as i32, none as i32);
		let section = temp(cx);
		text_param_string(cx.es, 1, &section, none as i32, none as i32);
		error_message(cx, str_pedia_icons_missing_entry.get(), 1);
	}
	surface.destruct(cx);
}
