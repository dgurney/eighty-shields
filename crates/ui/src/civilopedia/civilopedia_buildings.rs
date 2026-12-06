//! The Civilopedia's entries of the buildings (vtable 0x0066b034): each
//! requires its tech, building, resources (up to the first of the two that
//! is none) and government, and shows its government, cost, maintenance,
//! culture and the tech that makes it obsolete.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::regions::WindowId;
use civ3_game::biq::building::Building;
use civ3_game::labels;
use civ3_game::state::scenario;

use crate::city_form::CityForm;
use crate::civilopedia::{CivilopediaEntry, CivilopediaRecordEntry, Entry, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow, allow_by, draw_file, draw_scaled_ref, entry, form_surface, label,
	record_at, resource, resource_kind, small_ground, temp, the_civilopedia, window_surface,
};
use crate::interface_art::ImprovementArt;
use crate::state::UiCx;

civ3_base::string!(str_label_per_number = b"%s %s: %d");

/// A building's kind, as its entry's.
fn building_kind(b: &Building) -> i32 {
	if b.characteristics & Building::wonder != 0 {
		return CivilopediaEntry::great_wonder;
	}
	if b.characteristics & Building::small_wonder != 0 {
		CivilopediaEntry::small_wonder
	} else {
		CivilopediaEntry::improvement
	}
}

/// The file of the building's picture among the improvements' art, large
/// or small, as the screen's player's civilization has it: empty for none.
fn art_path(cx: &mut UiCx<'_>, place: i32, large: bool) -> Vec<u8> {
	let record = entry(cx, place).record;
	let player = cx
		.ui
		.windows
		.part::<crate::main_screen::MainScreen>(cx.ui.main_screen.id)
		.screen_player;
	ImprovementArt::path(cx, record, player, large)
}

/// The city screen's icon of the building, which stands for a picture it
/// has no file of.
fn city_icon(cx: &mut UiCx<'_>, place: i32) -> civ3_engine::flc::SpriteRef {
	let record = entry(cx, place).record;
	let form = cx.ui.city_form.id;
	CityForm::building_icon(cx, form, record, false)
}

impl CivilopediaRecordEntry {
	/// Its constructor (0x004d04e0), of the BLDG record's index: the kind is
	/// a great wonder's (0xa), a small wonder's (0xb) or an improvement's
	/// (5).
	pub fn building(cx: &mut UiCx<'_>, index: i32) -> Entry {
		let b = scenario::building(cx.gs, index);
		let mut e = CivilopediaEntry {
			vtable: civ3_base::vtable!(civilopedia_building_vtable),
			..CivilopediaEntry::default()
		};
		e.allowed = None;
		e.allowed_count = 0;
		e.kind = building_kind(b);
		e.record = index;
		e.more_count = -1;
		e.line_count = -1;
		e.lines = None;
		e.more_lines = None;
		e.name.assign(b.name.view());
		e.name.chars[0x3f] = 0;
		e.key.assign(b.civilopedia.view());
		e.key.chars[0x3f] = 0;
		Entry::CivilopediaBuilding(CivilopediaRecordEntry {
			entry: e,
			record_at: RecordAt::Scenario(index),
		})
	}
}

impl Entry {
	pub fn building_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let page = Page::new(cx);
		let record = entry(cx, place).record;
		if let Some(at) = page::the_civilopedia_mut(cx)
			.entry_mut(place)
			.record_at_mut()
		{
			*at = RecordAt::Scenario(record);
		}
		page.head(cx, place, 0x80004200, 0x43);
		page.blue_links(cx);
		page.read_texts(cx, place);
		if Page::describes(cx, place) {
			page.more_paragraphs(cx, place, 0x36);
			return;
		}
		let b = scenario::building(cx.gs, record).clone();
		let heading = page.font(cx, page::heading_font);
		let plain = page.font(cx, page::text_font);
		let requires = label(cx, labels::requires_heading);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x20a);
		let mut y = page.baseline(cx, page::heading_font) + 0x21d;
		let advances = label(cx, labels::advances);
		page.text_in(cx, plain, advances.as_deref(), 0x33, y - 2);
		let mut requires_nothing = true;
		let tech = b.required_tech;
		let link = |cx: &UiCx<'_>, kind: i32, index: i32| the_civilopedia(cx).link(kind, index);
		if tech != -1 && link(cx, CivilopediaEntry::tech, tech) != -1 {
			requires_nothing = false;
			let at = link(cx, CivilopediaEntry::tech, tech);
			page.draw_link(cx, at, 0xf2, y, 0);
			let at = link(cx, CivilopediaEntry::tech, tech);
			page.add_link(cx, at, 0xf2, y);
		}
		y += 0x4e;
		let resources = label(cx, labels::resources);
		page.text_in(cx, plain, resources.as_deref(), 0x35, y - 2);
		// Its resources, up to the first that is none; each one's kind is
		// asked again once it is known to have an entry.
		for k in 0..2 {
			let needed = b.required_resources[k];
			if needed == -1 {
				break;
			}
			if link(cx, resource_kind(resource(cx, needed)), needed) == -1 {
				continue;
			}
			requires_nothing = false;
			let at = link(cx, resource_kind(resource(cx, needed)), needed);
			page.link_at(cx, at, if k != 0 { 0x136 } else { 0xae }, y, 0);
		}
		page.blue_links(cx);
		// Its figures, a line each.
		y = 0x18d;
		let line = |cx: &mut UiCx<'_>, y: &mut i32| {
			let text = temp(cx);
			*y = page.wrapped(cx, &text, 0xb7, *y, 0x1a3) + 6;
		};
		if b.required_government != -1
			&& link(cx, CivilopediaEntry::government, b.required_government) != -1
		{
			let at = link(cx, CivilopediaEntry::government, b.required_government);
			page.format_link(cx, labels::required_government, at);
			line(cx, &mut y);
		}
		page.format_number(cx, labels::cost, (b.cost as u32).wrapping_mul(10) as i32);
		let shield = page::shield_icon(cx);
		page.icon_after_text(cx, shield, 0xb7, y);
		line(cx, &mut y);
		page.format_number(cx, labels::maintenance, b.maintenance);
		let commerce = page::commerce_icon(cx);
		page.icon_after_text(cx, commerce, 0xb7, y);
		line(cx, &mut y);
		if b.culture != 0 {
			cx.es.temp_str.chars[0] = 0;
			let per_turn = label(cx, labels::per_turn);
			let culture = label(cx, labels::culture);
			let text = sprintf(
				str_label_per_number.get(),
				&[
					Arg::Text(culture.as_deref()),
					Arg::Text(per_turn.as_deref()),
					Arg::Int(b.culture as u32),
				],
			);
			cx.es.temp_str.assign(&text);
			let icon = page::culture_icon(cx);
			page.icon_after_text(cx, icon, 0xb7, y);
			line(cx, &mut y);
		}
		if b.obsolete_by != -1 && link(cx, CivilopediaEntry::tech, b.obsolete_by) != -1 {
			let at = link(cx, CivilopediaEntry::tech, b.obsolete_by);
			page.format_link(cx, labels::made_obsolete_by, at);
			let text = temp(cx);
			page.wrapped(cx, &text, 0xb7, y, 0x1a3);
		}
		page.text_paragraphs(cx, place, false, 0x36);
		if requires_nothing {
			page.cover(cx, 6);
		}
	}

	pub fn building_link_entry(cx: &mut UiCx<'_>, place: i32) {
		let b = scenario::building(cx.gs, record_at(cx, place)).clone();
		allow_by(cx, place, CivilopediaEntry::tech, b.required_tech);
		let needed = b.required_building;
		if needed != -1 {
			let kind = building_kind(scenario::building(cx.gs, needed));
			allow_by(cx, place, kind, needed);
		}
		// Its resources, up to the first that is none; each one's kind is
		// asked again once it is known to have an entry.
		for k in 0..2 {
			let needed = b.required_resources[k];
			if needed == -1 {
				break;
			}
			let link = |cx: &UiCx<'_>| {
				the_civilopedia(cx).link(resource_kind(resource(cx, needed)), needed)
			};
			if link(cx) == -1 {
				continue;
			}
			let at = link(cx);
			allow(cx, place, at);
		}
		allow_by(
			cx,
			place,
			CivilopediaEntry::government,
			b.required_government,
		);
	}

	pub fn building_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let path = art_path(cx, place, true);
		let target = form_surface(cx);
		if path.is_empty() {
			let icon = city_icon(cx, place);
			draw_scaled_ref(cx, icon, target, x - 7, y - 7, 0x80);
		} else {
			draw_file(cx, &path, target, x + 1, y + 1);
		}
	}

	pub fn building_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, window: WindowId) {
		small_ground(cx, window, x, y, 0x80007fe0);
		let path = art_path(cx, place, false);
		if path.is_empty() {
			let icon = city_icon(cx, place);
			draw_scaled_ref(cx, icon, window_surface(window), x + 2, y + 2, 0x20);
		} else {
			draw_file(cx, &path, window_surface(window), x + 2, y + 2);
		}
	}
}
