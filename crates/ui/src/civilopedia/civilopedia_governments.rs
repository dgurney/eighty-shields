//! The Civilopedia's entries of the governments (vtable 0x0066af8c): each
//! requires its tech, and shows what it allows as links in a row. Without
//! picture files it shows its tech's pictures, and without a tech the
//! concepts'.

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::labels;
use civ3_game::state::scenario;

use crate::art_loader::draw_held;
use crate::civilopedia::civilopedia_techs::tech_picture;
use crate::civilopedia::{CivilopediaEntry, Entry, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow_by, cut_whole, entry, form_surface, label, record_at, small_ground,
	the_civilopedia, window_surface,
};
use crate::engine::form::SurfaceAt;
use crate::source_literals::{str_concepts_large, str_concepts_small};
use crate::state::UiCx;

fn required_tech(cx: &UiCx<'_>, place: i32) -> i32 {
	scenario::government(cx.gs, entry(cx, place).record).required_tech
}

impl Entry {
	pub fn government_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let page = Page::new(cx);
		let record = entry(cx, place).record;
		if let Some(at) = page::the_civilopedia_mut(cx)
			.entry_mut(place)
			.record_at_mut()
		{
			*at = RecordAt::Scenario(record);
		}
		page.head(cx, place, 0x80002ceb, 0x43);
		page.read_texts(cx, place);
		if Page::describes(cx, place) {
			page.plain_blue_links(cx);
			page.more_paragraphs(cx, place, 0x36);
			return;
		}
		let heading = page.font(cx, page::heading_font);
		let requires = label(cx, labels::requires_heading);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x1ed);
		let tech_y = page.baseline(cx, page::heading_font) + 0x1fe;
		let advances = label(cx, labels::advances);
		page.text(cx, advances.as_deref(), 0x35, tech_y);
		let mut no_tech = true;
		let mut allows_nothing = true;
		let tech = required_tech(cx, place);
		let link = |cx: &UiCx<'_>| the_civilopedia(cx).link(CivilopediaEntry::tech, tech);
		if tech != -1 && link(cx) != -1 {
			no_tech = false;
			let at = link(cx);
			page.draw_link(cx, at, 0xf2, tech_y, 0);
			let at = link(cx);
			page.add_link(cx, at, 0xf2, tech_y);
		}
		page.plain_blue_links(cx);
		// Its paragraphs that start with '^' keep it here, unlike the other
		// pages'.
		page.text_paragraphs(cx, place, true, 0x36);
		let allows = label(cx, labels::allows_heading);
		page.text_in(cx, heading, allows.as_deref(), 0x33, 0x25f);
		// What it allows, in a row: one in the middle, more spread from end
		// to end.
		let count = entry(cx, place).allowed_count;
		if count != 0 {
			allows_nothing = false;
			let mut allowed = Vec::new();
			let mut at = entry(cx, place).allowed.as_deref();
			while let Some(node) = at {
				allowed.push(node.entry);
				at = node.next.as_deref();
			}
			let y = page.baseline(cx, page::heading_font) + 0x263;
			if count == 1 {
				let first = allowed[0];
				page.draw_link(cx, first, 0xf2, y, 0);
				page.add_link(cx, first, 0xf2, y);
			} else {
				for (i, &linked) in allowed.iter().take(count as usize).enumerate() {
					let x = 0x17f / (count - 1) * i as i32 + 0x21;
					page.draw_link(cx, linked, x, y, 0);
					page.add_link(cx, linked, x, y);
				}
			}
		}
		if no_tech {
			page.cover(cx, 7);
		}
		if allows_nothing {
			page.cover(cx, 5);
		}
	}

	pub fn government_link_entry(cx: &mut UiCx<'_>, place: i32) {
		let tech = scenario::government(cx.gs, record_at(cx, place)).required_tech;
		allow_by(cx, place, CivilopediaEntry::tech, tech);
	}

	pub fn government_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		// The surface and sprite of the entry's own file, and below them
		// those of the picture that stands for it, where the original's frame
		// has them. Each ends at the end of its block, a sprite before its
		// surface.
		let target = form_surface(cx);
		let draw = |cx: &mut UiCx<'_>, picture: &mut Sprite| {
			draw_held(cx, picture, target, (x + 1) as u32, (y + 1) as u32, None);
		};
		let mut surface = Surface::new(cx);
		let mut sprite = Sprite::new();
		surface.init(cx, 0x80, 0x80, 0, 1, 0, 0);
		let large = entry(cx, place).large_picture;
		let tech = required_tech(cx, place);
		if !large.is_empty() {
			cut_whole(cx, &mut surface, &mut sprite, large.view());
			draw(cx, &mut sprite);
		} else if tech != -1 {
			// Its tech's picture.
			let other = cx.es.sprites.insert(Sprite::new());
			let tree = cx.ui.tech_tree.id;
			tech_picture(cx, tree, tech, Some(other));
			let mut lent = std::mem::take(&mut cx.es.sprites[other]);
			draw(cx, &mut lent);
			lent.release(cx.es);
			lent.destruct(cx.es);
			cx.es.sprites.remove(other);
		} else {
			// The concepts'.
			let mut other_surface = Surface::new(cx);
			let mut other_sprite = Sprite::new();
			other_surface.init(cx, 0x80, 0x80, 0, 1, 0, 0);
			cut_whole(
				cx,
				&mut other_surface,
				&mut other_sprite,
				str_concepts_large.get(),
			);
			draw(cx, &mut other_sprite);
			other_surface.release_surface(cx.es);
			other_sprite.release(cx.es);
			other_sprite.destruct(cx.es);
			other_surface.destruct(cx);
		}
		sprite.destruct(cx.es);
		surface.destruct(cx);
	}

	pub fn government_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, window: WindowId) {
		// The surface and sprite of a file's picture, where the original's
		// frame has them.
		let target: SurfaceAt = window_surface(window);
		let draw = |cx: &mut UiCx<'_>, picture: &mut Sprite| {
			draw_held(cx, picture, target, (x + 2) as u32, (y + 2) as u32, None);
		};
		small_ground(cx, window, x, y, 0x80005dd7);
		let mut surface = Surface::new(cx);
		let mut sprite = Sprite::new();
		surface.init(cx, 0x80, 0x80, 0, 1, 0, 0);
		let small = entry(cx, place).small_picture;
		let tech = required_tech(cx, place);
		if !small.is_empty() {
			cut_whole(cx, &mut surface, &mut sprite, small.view());
			draw(cx, &mut sprite);
		} else if tech != -1 {
			// Its tech's small picture, which the game holds.
			let icon = crate::civilopedia::civilopedia_techs::tech_icon(cx, tech);
			if let Some(icon) = icon {
				let mut lent = std::mem::take(&mut cx.es.sprites[icon]);
				draw(cx, &mut lent);
				cx.es.sprites[icon] = lent;
			}
		} else {
			cut_whole(cx, &mut surface, &mut sprite, str_concepts_small.get());
			draw(cx, &mut sprite);
			surface.release_surface(cx.es);
			sprite.release(cx.es);
		}
		sprite.destruct(cx.es);
		surface.destruct(cx);
	}
}
