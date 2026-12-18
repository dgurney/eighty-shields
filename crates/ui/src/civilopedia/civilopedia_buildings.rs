//! The Civilopedia's entries of the buildings (vtable 0x0066b034): each
//! requires its tech, building, resources (up to the first of the two that
//! is none) and government, and shows its government, cost, maintenance,
//! culture and the tech that makes it obsolete.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::regions::WindowId;
use civ3_game::biq::building::Building;
use civ3_game::labels;
use civ3_game::state::scenario;

use crate::city_form::CityManagementWindow;
use crate::civilopedia::{Entry, PediaItem, PediaRecordItem, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow, allow_by, draw_file, draw_scaled_ref, entry, form_surface, label,
	record_at, resource, resource_kind, small_ground, temp, the_civilopedia, window_surface,
};
use crate::interface_art::BuildingIcon;
use crate::state::UiCx;

const STR_LABEL_PER_NUMBER: &[u8] = b"%s %s: %d";

/// A building's kind, as its entry's.
fn building_kind(building: &Building) -> i32 {
	if building.characteristics & Building::WONDER != 0 {
		PediaItem::GREAT_WONDER
	} else if building.characteristics & Building::SMALL_WONDER != 0 {
		PediaItem::SMALL_WONDER
	} else {
		PediaItem::IMPROVEMENT
	}
}

/// The file of the building's picture among the improvements' art, large
/// or small, as the screen's player's civilization has it: empty for none.
fn art_path(cx: &mut UiCx<'_>, place: i32, large: bool) -> Vec<u8> {
	let record = entry(cx, place).record;
	let player = cx
		.ui
		.windows
		.part::<crate::main_screen::Console>(cx.ui.console.id)
		.screen_player;
	BuildingIcon::file_name(cx, record, player, large)
}

/// The city screen's icon of the building, which stands for a picture it
/// has no file of.
fn city_icon(cx: &mut UiCx<'_>, place: i32) -> civ3_engine::flc::SpriteRef {
	let record = entry(cx, place).record;
	let form = cx.ui.city_management.id;
	CityManagementWindow::sprite_for_improvement(cx, form, record, false)
}

impl PediaRecordItem {
	/// Its constructor (0x004d04e0), of the BLDG record's index: the kind is
	/// a great wonder's (0xa), a small wonder's (0xb) or an improvement's
	/// (5).
	pub fn building(cx: &mut UiCx<'_>, index: i32) -> Entry {
		let building = scenario::building(cx.gs, index);
		let mut e = PediaItem {
			vtable: civ3_base::vtable!(PEDIA_IMPROVEMENT_VTABLE),
			kind: building_kind(building),
			record: index,
			more_count: -1,
			line_count: -1,
			..PediaItem::default()
		};
		e.name.assign(building.name.view());
		e.name.chars[0x3f] = 0;
		e.key.assign(building.civilopedia.view());
		e.key.chars[0x3f] = 0;
		Entry::PediaImprovement(PediaRecordItem {
			entry: e,
			record_at: RecordAt::Scenario(index),
		})
	}
}

impl Entry {
	pub fn building_display(cx: &mut UiCx<'_>, place: i32) {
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
		let building = scenario::building(cx.gs, record).clone();
		let heading = page.font(cx, page::HEADING_FONT);
		let plain = page.font(cx, page::TEXT_FONT);
		let requires = label(cx, labels::REQUIRES_HEADING);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x20a);
		let mut y = page.baseline(cx, page::HEADING_FONT) + 0x21d;
		let advances = label(cx, labels::ADVANCES);
		page.text_in(cx, plain, advances.as_deref(), 0x33, y - 2);
		let link = |cx: &UiCx<'_>, kind: i32, index: i32| the_civilopedia(cx).link(kind, index);
		let tech = link(cx, PediaItem::TECH, building.required_tech);
		if let Some(at) = tech {
			page.draw_link(cx, at, 0xf2, y, 0);
			page.add_link(cx, at, 0xf2, y);
		}
		let mut requires_nothing = tech.is_none();
		y += 0x4e;
		let resources = label(cx, labels::RESOURCES);
		page.text_in(cx, plain, resources.as_deref(), 0x35, y - 2);
		// Its resources, up to the first that is none.
		for (k, &needed) in building.required_resources.iter().enumerate() {
			if needed == -1 {
				break;
			}
			let Some(at) = link(cx, resource_kind(resource(cx, needed)), needed) else {
				continue;
			};
			requires_nothing = false;
			page.link_at(cx, at, if k == 0 { 0xae } else { 0x136 }, y, 0);
		}
		page.blue_links(cx);
		// Its figures, a line each.
		y = 0x18d;
		let line = |cx: &mut UiCx<'_>, y: i32| {
			let text = temp(cx);
			page.wrapped(cx, &text, 0xb7, y, 0x1a3) + 6
		};
		if let Some(at) = link(cx, PediaItem::GOVERNMENT, building.required_government) {
			page.format_link(cx, labels::REQUIRED_GOVERNMENT, at);
			y = line(cx, y);
		}
		page.format_number(cx, labels::COST, building.cost.wrapping_mul(10));
		let shield = page::shield_icon(cx);
		page.icon_after_text(cx, shield, 0xb7, y);
		y = line(cx, y);
		page.format_number(cx, labels::MAINTENANCE, building.maintenance);
		let commerce = page::commerce_icon(cx);
		page.icon_after_text(cx, commerce, 0xb7, y);
		y = line(cx, y);
		if building.culture != 0 {
			let per_turn = label(cx, labels::PER_TURN);
			let culture = label(cx, labels::CULTURE);
			let text = sprintf(
				STR_LABEL_PER_NUMBER,
				&[
					Arg::Text(culture.as_deref()),
					Arg::Text(per_turn.as_deref()),
					Arg::Int(building.culture as u32),
				],
			);
			cx.es.temp_str.assign(&text);
			let icon = page::culture_icon(cx);
			page.icon_after_text(cx, icon, 0xb7, y);
			y = line(cx, y);
		}
		if let Some(at) = link(cx, PediaItem::TECH, building.obsolete_by) {
			page.format_link(cx, labels::MADE_OBSOLETE_BY, at);
			let text = temp(cx);
			page.wrapped(cx, &text, 0xb7, y, 0x1a3);
		}
		page.text_paragraphs(cx, place, false, 0x36);
		if requires_nothing {
			page.cover(cx, 6);
		}
	}

	pub fn building_process_prerequisites(cx: &mut UiCx<'_>, place: i32) {
		let building = scenario::building(cx.gs, record_at(cx, place)).clone();
		allow_by(cx, place, PediaItem::TECH, building.required_tech);
		let needed = building.required_building;
		if needed != -1 {
			let kind = building_kind(scenario::building(cx.gs, needed));
			allow_by(cx, place, kind, needed);
		}
		// Its resources, up to the first that is none.
		for needed in building.required_resources {
			if needed == -1 {
				break;
			}
			if let Some(at) = the_civilopedia(cx).link(resource_kind(resource(cx, needed)), needed)
			{
				allow(cx, place, at);
			}
		}
		allow_by(
			cx,
			place,
			PediaItem::GOVERNMENT,
			building.required_government,
		);
	}

	pub fn building_display_large_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let path = art_path(cx, place, true);
		let target = form_surface(cx);
		if path.is_empty() {
			let icon = city_icon(cx, place);
			draw_scaled_ref(cx, icon, target, x - 7, y - 7, 0x80);
		} else {
			draw_file(cx, &path, target, x + 1, y + 1);
		}
	}

	pub fn building_display_small_icon(
		cx: &mut UiCx<'_>,
		place: i32,
		x: i32,
		y: i32,
		window: WindowId,
	) {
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
