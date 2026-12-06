//! The Civilopedia's entries of the resources (vtable 0x0066b01c): each
//! requires its tech, shows its tile bonus, and lists what it allows by
//! kind in the text, the buildings that are spaceship parts as one link to
//! the spaceship's concept.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_game::labels;
use civ3_game::state::scenario;

use crate::civilopedia::{CivilopediaEntry, CivilopediaRecordEntry, Entry, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow_by, draw_file, draw_scaled, entry, form_surface, label, record_at,
	resource, resource_kind, small_ground, temp, the_civilopedia, window_surface,
};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::map::map_renderer::with_resource_sprite;
use crate::source_literals::str_plus_number;
use crate::state::UiCx;

/// The section's label that heads the entries of a kind in the list of
/// what a resource allows, for the kinds that have one.
fn allowed_heading(kind: i32) -> u32 {
	match kind {
		CivilopediaEntry::improvement => labels::city_improvements,
		CivilopediaEntry::worker_job => labels::worker_actions,
		CivilopediaEntry::unit => labels::units_section,
		CivilopediaEntry::great_wonder => labels::great_wonders,
		CivilopediaEntry::small_wonder => labels::small_wonders,
		_ => 0,
	}
}

/// The map's sprite of the resource, which stands for a picture it has no
/// file of, drawn to a square of `size`; none where the map has no cell of
/// its icon.
fn draw_map_sprite(
	cx: &mut UiCx<'_>,
	place: i32,
	target: crate::engine::form::SurfaceAt,
	x: i32,
	y: i32,
	size: u32,
) {
	let icon = resource(cx, entry(cx, place).record).icon;
	with_resource_sprite(cx, icon, false, |cx, sprite| {
		draw_scaled(cx, sprite, target, x, y, size);
	});
}

impl CivilopediaRecordEntry {
	/// Its constructor (0x004ce710), of the GOOD record's index: the kind is
	/// the record's (a luxury's 2, a strategic one's 3, else 1), the name and
	/// key its, cut to 0x3f bytes.
	pub fn good(cx: &mut UiCx<'_>, index: i32) -> Entry {
		let mut e = CivilopediaEntry {
			vtable: civ3_base::vtable!(civilopedia_good_vtable),
			..CivilopediaEntry::default()
		};
		e.allowed = None;
		e.allowed_count = 0;
		e.kind = resource_kind(resource(cx, index));
		let r = resource(cx, index);
		e.more_count = -1;
		e.line_count = -1;
		e.record = index;
		e.lines = None;
		e.more_lines = None;
		e.name.assign(r.name.view());
		e.name.chars[0x3f] = 0;
		e.key.assign(r.civilopedia_entry.view());
		e.key.chars[0x3f] = 0;
		Entry::CivilopediaGood(CivilopediaRecordEntry {
			entry: e,
			record_at: RecordAt::Scenario(index),
		})
	}
}

impl Entry {
	pub fn good_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let page = Page::new(cx);
		let record = entry(cx, place).record;
		if let Some(at) = page::the_civilopedia_mut(cx)
			.entry_mut(place)
			.record_at_mut()
		{
			*at = RecordAt::Scenario(record);
		}
		page.head(cx, place, 0x80004163, 0x43);
		page.blue_links(cx);
		page.read_texts(cx, place);
		if Page::describes(cx, place) {
			page.more_paragraphs(cx, place, 0x36);
			return;
		}
		let r = resource(cx, record).clone();
		let heading = page.font(cx, page::heading_font);
		let requires = label(cx, labels::requires_heading);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x1b8);
		let tech_y = page.baseline(cx, page::heading_font) + 0x1c9;
		let advances = label(cx, labels::advances);
		page.text(cx, advances.as_deref(), 0x35, tech_y);
		let tech = r.required_tech;
		let link = |cx: &UiCx<'_>| the_civilopedia(cx).link(CivilopediaEntry::tech, tech);
		if tech != -1 && link(cx) != -1 {
			let at = link(cx);
			page.draw_link(cx, at, 0xf2, tech_y, 0);
			let at = link(cx);
			page.add_link(cx, at, 0xf2, tech_y);
		}
		page.blue_links(cx);
		let tile_bonus = label(cx, labels::tile_bonus);
		page.text_in(cx, heading, tile_bonus.as_deref(), 0x33, 0x160);
		// The tile's bonus of each yield, right of its icon; a bonus but 1 a
		// little further left.
		let bonus = |cx: &mut UiCx<'_>, amount: i32, icon: SpriteRef, x: i32| {
			cx.es.temp_str.chars[0] = 0;
			let text = sprintf(str_plus_number.get(), &[Arg::Int(amount as u32)]);
			cx.es.temp_str.assign(&text);
			let height = cx.es.sprites[icon].height;
			let at = page.baseline(cx, page::text_font) / 2 - height / 2 + 0x179;
			page.draw_sprite(cx, icon, x, at);
			let text = temp(cx);
			let x = x - if amount != 1 { 3 } else { 1 };
			civ3_engine::pcx::Surface::draw_text_right(
				cx,
				page.surface(),
				&text,
				x as u32,
				0x179,
				text.len() as i32,
			);
		};
		let food = page::food_icon(cx);
		bonus(cx, r.food, food, 0xc9);
		let shield = page::shield_icon(cx);
		bonus(cx, r.shields, shield, 0xfb);
		let commerce = page::commerce_icon(cx);
		bonus(cx, r.commerce, commerce, 0x12d);
		page.text_paragraphs(cx, place, false, 0x36);
		let allows = label(cx, labels::allows_heading);
		page.text_in(cx, heading, allows.as_deref(), 0x33, 0x229);
		let allowed_count = entry(cx, place).allowed_count;
		if allowed_count == 0 {
			page.cover(cx, 3);
			return;
		}
		// What it allows, a paragraph per kind: "{<kind>:} " and a link per
		// entry. The buildings that are parts of the spaceship are one link
		// to the spaceship's concept, where the first of them stands.
		let mut y = page.baseline(cx, page::heading_font) + 0x237;
		let mut group = -1;
		let mut spaceship = false;
		let mut allowed: Vec<i32> = Vec::new();
		let mut at = entry(cx, place).allowed.as_deref();
		while let Some(node) = at {
			allowed.push(node.entry);
			at = node.next.as_deref();
		}
		let mut node = 0;
		for i in 0..allowed_count {
			let Some(&linked) = allowed.get(node) else {
				break;
			};
			let (kind, linked_record, name) = {
				let e = entry(cx, linked);
				(e.kind, e.record, e.name.view().to_vec())
			};
			if kind != group {
				cx.es.temp_str.chars[0] = 0;
				cx.es.temp_str.append(b"{");
				let heading = allowed_heading(kind);
				if heading != 0 {
					let text = label(cx, heading).unwrap_or_default();
					cx.es.temp_str.append(&text);
				}
				cx.es.temp_str.append(b":} ");
				group = kind;
			}
			let last = i >= allowed_count - 1;
			if kind == CivilopediaEntry::improvement
				&& scenario::building(cx.gs, linked_record).spaceship_part != -1
			{
				if !spaceship {
					cx.es.temp_str.append(b"$LINK<");
					let text = label(cx, labels::spaceship_components).unwrap_or_default();
					cx.es.temp_str.append(&text);
					cx.es.temp_str.append(b"=");
					cx.es.temp_str.append(b"GCON_Spaceship");
					cx.es.temp_str.append(b">");
					if !last {
						cx.es.temp_str.append(b", ");
					}
					spaceship = true;
				}
			} else {
				cx.es.temp_str.append(b"$LINK<");
				cx.es.temp_str.append(&name);
				cx.es.temp_str.append(b"=");
				// _itoa in decimal.
				cx.es.temp_str.append(linked.to_string().as_bytes());
				cx.es.temp_str.append(b">");
				if !last {
					cx.es.temp_str.append(b", ");
				}
			}
			node += 1;
			if let Some(&next) = allowed.get(node)
				&& group != entry(cx, next).kind
			{
				let text = temp(cx);
				y = page.wrapped(cx, &text, 0x36, y, 0x1a3);
			}
		}
		let text = temp(cx);
		page.wrapped(cx, &text, 0x36, y, 0x1a3);
	}

	pub fn good_link_entry(cx: &mut UiCx<'_>, place: i32) {
		let tech = resource(cx, record_at(cx, place)).required_tech;
		allow_by(cx, place, CivilopediaEntry::tech, tech);
	}

	pub fn good_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let target = form_surface(cx);
		let e = entry(cx, place);
		if e.large_picture.is_empty() {
			draw_map_sprite(cx, place, target, x - 7, y - 7, 0x80);
		} else {
			let path = e.large_picture.view().to_vec();
			draw_file(cx, &path, target, x + 1, y + 1);
		}
	}

	pub fn good_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, window: WindowId) {
		small_ground(cx, window, x, y, 0x80007ee7);
		let e = entry(cx, place);
		if e.small_picture.is_empty() {
			draw_map_sprite(cx, place, window_surface(window), x + 2, y + 2, 0x20);
		} else {
			let path = e.small_picture.view().to_vec();
			draw_file(cx, &path, window_surface(window), x + 2, y + 2);
		}
	}
}

/// The Civilopedia's section of a resource (0x004c9820), which its links
/// name: 2 for a luxury, 3 for a strategic one, else 1.
pub fn resource_pedia_section(cx: &UiCx<'_>, good: i32) -> i32 {
	let r = scenario::resource(cx.gs, good);
	if r.is_luxury() {
		return 2;
	}
	if r.is_strategic() { 3 } else { 1 }
}
