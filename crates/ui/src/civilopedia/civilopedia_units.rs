//! The Civilopedia's entries of the unit types (vtable 0x0066afa4): each
//! requires its tech and resources (up to the first of the three that is
//! none), and shows its figures, its cost and the type it upgrades to: the
//! first of its upgrades that the screen's player's civilization may build,
//! or the barbarians' where it may not build this one.

use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitType;
use civ3_game::labels;
use civ3_game::player::Player;
use civ3_game::state::scenario;

use crate::civilopedia::{CivilopediaEntry, Entry, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow, allow_by, draw_file, draw_scaled_ref, entry, form_surface, label,
	record_at, resource, resource_kind, small_ground, temp, the_civilopedia, the_civilopedia_mut,
	window_surface,
};
use crate::main_screen::MainScreen;
use crate::state::UiCx;

/// The units' icon of the type, which stands for a picture it has no file
/// of; none where the units' icons have none of its index, which the
/// original reads past.
fn unit_icon(cx: &UiCx<'_>, place: i32) -> Option<SpriteRef> {
	let icon = scenario::unit_type(cx.gs, entry(cx, place).record).icon;
	cx.ui
		.unit_icons
		.as_ref()
		.and_then(|icons| icons.get(icon as u32 as usize))
		.copied()
}

impl Entry {
	pub fn unit_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let page = Page::new(cx);
		let record = entry(cx, place).record;
		if let Some(at) = the_civilopedia_mut(cx).entry_mut(place).record_at_mut() {
			*at = RecordAt::Scenario(record);
		}
		page.head(cx, place, 0x80000010, 0x43);
		page.blue_links(cx);
		page.read_texts(cx, place);
		if Page::describes(cx, place) {
			page.more_paragraphs(cx, place, 0x36);
			return;
		}
		let t: UnitType = scenario::unit_type(cx.gs, record).clone();
		let heading = page.font(cx, page::heading_font);
		let plain = page.font(cx, page::text_font);
		let requires = label(cx, labels::requires_heading);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x20a);
		let mut y = page.baseline(cx, page::heading_font) + 0x21c;
		let advances = label(cx, labels::advances);
		page.text(cx, advances.as_deref(), 0x35, y - 1);
		let mut requires_nothing = true;
		let tech = t.required_tech;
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
		page.text_in(cx, plain, resources.as_deref(), 0x35, y - 1);
		// Its resources, up to the first that is none; each one's kind is
		// asked again once it is known to have an entry.
		for k in 0..3 {
			let needed = t.required_resources[k as usize];
			if needed == -1 {
				break;
			}
			if link(cx, resource_kind(resource(cx, needed)), needed) == -1 {
				continue;
			}
			requires_nothing = false;
			let at = link(cx, resource_kind(resource(cx, needed)), needed);
			page.link_at(cx, at, k * 0x1a3 / 4 + 0x8a, y, 0);
		}
		page.blue_links(cx);
		// Its figures in two columns: attack, defence and movement (an air
		// unit's range), then those it has of the rest, which start higher
		// for more than three lines.
		let stats = label(cx, labels::stats);
		page.text_in(cx, heading, stats.as_deref(), 0x33, 0x1ab);
		y = page.baseline(cx, page::heading_font) + 0x1b7;
		let wrapped = |cx: &mut UiCx<'_>, x: i32, y: i32| {
			let text = temp(cx);
			page.wrapped(cx, &text, x, y, 0x96)
		};
		page.format_number(cx, labels::attack, t.attack);
		y = wrapped(cx, 0x33, y);
		page.format_number(cx, labels::defense, t.defence);
		y = wrapped(cx, 0x33, y);
		if t.unit_class == UnitType::air {
			page.format_number(cx, labels::operational_range, t.operational_range);
		} else {
			page.format_number(cx, labels::movement, t.movement);
		}
		wrapped(cx, 0x33, y);
		let lines = i32::from(t.population_cost != 0) * 1
			+ i32::from(t.bombard_strength != 0) * 3
			+ i32::from(t.air_defence > 0)
			+ i32::from(t.capacity != 0);
		y = 0x1c1 - if lines > 3 { (lines * 3 - 9) * 4 } else { 0 };
		let mut figure = |cx: &mut UiCx<'_>, label_offset: u32, v: i32| {
			page.format_number(cx, label_offset, v);
			y = wrapped(cx, 0xd5, y);
		};
		if t.population_cost != 0 {
			figure(cx, labels::population_cost, t.population_cost);
		}
		if t.bombard_strength != 0 {
			figure(cx, labels::bombard, t.bombard_strength);
			figure(cx, labels::bombard_range, t.bombard_range);
			figure(cx, labels::rate_of_fire, t.rate_of_fire);
		}
		if t.air_defence > 0 {
			figure(cx, labels::anti_air_defense, t.air_defence);
		}
		if t.capacity != 0 {
			figure(cx, labels::transport_capacity, t.capacity);
		}
		// What it upgrades to: the first up its chain that the screen's
		// player's civilization may build, or the barbarians', where it may
		// not build this one.
		let may_build = |cx: &mut UiCx<'_>, player: i32, r#type: i32| {
			Player::may_build_unit_type(cx.gs, player, r#type, 0) as u8 != 0
		};
		let screen_player = cx
			.ui
			.windows
			.part::<MainScreen>(cx.ui.main_screen.id)
			.screen_player;
		let mut upgrade = t.upgrade_to;
		while upgrade != -1 {
			let builder = if may_build(cx, screen_player, record) {
				screen_player
			} else {
				0
			};
			if may_build(cx, builder, upgrade) {
				break;
			}
			upgrade = scenario::unit_type(cx.gs, upgrade).upgrade_to;
		}
		let upgrades = upgrade != -1 && link(cx, CivilopediaEntry::unit, upgrade) != -1;
		let mut upgrade_width = 0;
		if upgrades {
			let at = link(cx, CivilopediaEntry::unit, upgrade);
			page.format_link(cx, labels::upgrades_to, at);
			let text = temp(cx);
			upgrade_width = page.text_width(cx, &text) + 0x28;
		}
		// Its cost and its upgrade side by side in the middle, the shield
		// after the cost.
		page.format_number(
			cx,
			labels::cost,
			((t.shield_cost as u32).wrapping_mul(10) as i32) / 10,
		);
		let shield = page::shield_icon(cx);
		let text = temp(cx);
		let cost_width = page.text_width(cx, &text) + cx.es.sprites[shield].width;
		let x = (0x1a3 - cost_width - upgrade_width) / 2 + 0x33;
		page.icon_after_text(cx, shield, x, 0x17b);
		let text = temp(cx);
		page.wrapped(cx, &text, x, 0x17b, 0x1a3);
		if upgrades {
			let at = link(cx, CivilopediaEntry::unit, upgrade);
			page.format_link(cx, labels::upgrades_to, at);
			let text = temp(cx);
			page.text(cx, Some(&text), cost_width + x + 0x28, 0x17b);
		}
		page.text_paragraphs(cx, place, false, 0x36);
		if requires_nothing {
			page.cover(cx, 6);
		}
	}

	pub fn unit_link_entry(cx: &mut UiCx<'_>, place: i32) {
		let t = scenario::unit_type(cx.gs, record_at(cx, place)).clone();
		allow_by(cx, place, CivilopediaEntry::tech, t.required_tech);
		// Its resources, up to the first that is none; each one's kind is
		// asked again once it is known to have an entry.
		for needed in t.required_resources {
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
	}

	pub fn unit_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let target = form_surface(cx);
		let e = entry(cx, place);
		if e.large_picture.is_empty() {
			if let Some(icon) = unit_icon(cx, place) {
				draw_scaled_ref(cx, icon, target, x - 7, y - 7, 0x80);
			}
		} else {
			let path = e.large_picture.view().to_vec();
			draw_file(cx, &path, target, x + 1, y + 1);
		}
	}

	pub fn unit_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, window: WindowId) {
		small_ground(cx, window, x, y, page::blue);
		let e = entry(cx, place);
		if e.small_picture.is_empty() {
			if let Some(icon) = unit_icon(cx, place) {
				draw_scaled_ref(cx, icon, window_surface(window), x + 2, y + 2, 0x20);
			}
		} else {
			let path = e.small_picture.view().to_vec();
			draw_file(cx, &path, window_surface(window), x + 2, y + 2);
		}
	}
}
