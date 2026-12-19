//! The Civilopedia's entries of the unit types (vtable 0x0066afa4): each
//! requires its tech and resources (up to the first of the three that is
//! none), and shows its figures, its cost and the type it upgrades to: the
//! first of its upgrades that the screen's player's civilization may build,
//! or the barbarians' where it may not build this one.

use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::labels;
use civ3_game::player::Leader;
use civ3_game::state::scenario;

use crate::civilopedia::{Entry, PediaItem, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, allow, allow_by, draw_file, draw_scaled_ref, entry, form_surface, label,
	record_at, resource, resource_kind, small_ground, temp, the_civilopedia, the_civilopedia_mut,
	window_surface,
};
use crate::main_screen::Console;
use crate::state::UiCx;

/// The units' icon of the type, which stands for a picture it has no file
/// of; none where the units' icons have none of its index, which the
/// original reads past.
pub(crate) fn unit_icon(cx: &UiCx<'_>, place: i32) -> Option<SpriteRef> {
	let icon = scenario::unit_type(cx.gs, entry(cx, place).record).icon;
	cx.ui
		.unit_icons
		.as_ref()
		.and_then(|icons| icons.get(icon as u32 as usize))
		.copied()
}

/// The first upgrade that the screen player's civilization can build,
/// or the barbarians' civilization for units the player cannot build.
pub(crate) fn upgrade_to(cx: &UiCx<'_>, record: i32) -> Option<i32> {
	let player = cx
		.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player;
	let mut upgrade = scenario::unit_type(cx.gs, record).upgrade_to;
	while upgrade != -1 {
		let builder = if Leader::may_build_unit_type(cx.gs, player, record) {
			player
		} else {
			0
		};
		if Leader::may_build_unit_type(cx.gs, builder, upgrade) {
			break;
		}
		upgrade = scenario::unit_type(cx.gs, upgrade).upgrade_to;
	}
	the_civilopedia(cx).link(PediaItem::UNIT, upgrade)
}

impl Entry {
	pub fn unit_display(cx: &mut UiCx<'_>, place: i32) {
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
		let prototype: UnitPrototype = scenario::unit_type(cx.gs, record).clone();
		let heading = page.font(cx, page::HEADING_FONT);
		let plain = page.font(cx, page::TEXT_FONT);
		let requires = label(cx, labels::REQUIRES_HEADING);
		page.text_in(cx, heading, requires.as_deref(), 0x33, 0x20a);
		let mut y = page.baseline(cx, page::HEADING_FONT) + 0x21c;
		let advances = label(cx, labels::ADVANCES);
		page.text(cx, advances.as_deref(), 0x35, y - 1);
		let link = |cx: &UiCx<'_>, kind: i32, index: i32| the_civilopedia(cx).link(kind, index);
		let tech = link(cx, PediaItem::TECH, prototype.required_tech);
		if let Some(at) = tech {
			page.draw_link(cx, at, 0xf2, y, 0);
			page.add_link(cx, at, 0xf2, y);
		}
		let mut requires_nothing = tech.is_none();
		y += 0x4e;
		let resources = label(cx, labels::RESOURCES);
		page.text_in(cx, plain, resources.as_deref(), 0x35, y - 1);
		// Its resources, up to the first that is none.
		for (k, &needed) in (0..).zip(&prototype.required_resources) {
			if needed == -1 {
				break;
			}
			let Some(at) = link(cx, resource_kind(resource(cx, needed)), needed) else {
				continue;
			};
			requires_nothing = false;
			page.link_at(cx, at, k * 0x1a3 / 4 + 0x8a, y, 0);
		}
		page.blue_links(cx);
		// Its figures in two columns: attack, defence and movement (an air
		// unit's range), then those it has of the rest, which start higher
		// for more than three lines.
		let stats = label(cx, labels::STATS);
		page.text_in(cx, heading, stats.as_deref(), 0x33, 0x1ab);
		y = page.baseline(cx, page::HEADING_FONT) + 0x1b7;
		let wrapped = |cx: &mut UiCx<'_>, x: i32, y: i32| {
			let text = temp(cx);
			page.wrapped(cx, &text, x, y, 0x96)
		};
		page.format_number(cx, labels::ATTACK, prototype.attack);
		y = wrapped(cx, 0x33, y);
		page.format_number(cx, labels::DEFENSE, prototype.defence);
		y = wrapped(cx, 0x33, y);
		if prototype.unit_class == UnitPrototype::AIR {
			page.format_number(cx, labels::OPERATIONAL_RANGE, prototype.operational_range);
		} else {
			page.format_number(cx, labels::MOVEMENT, prototype.movement);
		}
		wrapped(cx, 0x33, y);
		let lines = i32::from(prototype.population_cost != 0)
			+ i32::from(prototype.bombard_strength != 0) * 3
			+ i32::from(prototype.air_defence > 0)
			+ i32::from(prototype.capacity != 0);
		y = 0x1c1 - if lines > 3 { (lines * 3 - 9) * 4 } else { 0 };
		let mut figure = |cx: &mut UiCx<'_>, label_offset: u32, v: i32| {
			page.format_number(cx, label_offset, v);
			y = wrapped(cx, 0xd5, y);
		};
		if prototype.population_cost != 0 {
			figure(cx, labels::POPULATION_COST, prototype.population_cost);
		}
		if prototype.bombard_strength != 0 {
			figure(cx, labels::BOMBARD, prototype.bombard_strength);
			figure(cx, labels::BOMBARD_RANGE, prototype.bombard_range);
			figure(cx, labels::RATE_OF_FIRE, prototype.rate_of_fire);
		}
		if prototype.air_defence > 0 {
			figure(cx, labels::ANTI_AIR_DEFENSE, prototype.air_defence);
		}
		if prototype.capacity != 0 {
			figure(cx, labels::TRANSPORT_CAPACITY, prototype.capacity);
		}
		let upgrade_link = upgrade_to(cx, record);
		let upgrade_width = match upgrade_link {
			Some(at) => {
				page.format_link(cx, labels::UPGRADES_TO, at);
				let text = temp(cx);
				page.text_width(cx, &text) + 0x28
			}
			None => 0,
		};
		// Its cost and its upgrade side by side in the middle, the shield
		// after the cost.
		page.format_number(
			cx,
			labels::COST,
			prototype.shield_cost.wrapping_mul(10) / 10,
		);
		let shield = page::shield_icon(cx);
		let text = temp(cx);
		let cost_width = page.text_width(cx, &text) + cx.es.sprites[shield].width;
		let x = (0x1a3 - cost_width - upgrade_width) / 2 + 0x33;
		page.icon_after_text(cx, shield, x, 0x17b);
		let text = temp(cx);
		page.wrapped(cx, &text, x, 0x17b, 0x1a3);
		if let Some(at) = upgrade_link {
			page.format_link(cx, labels::UPGRADES_TO, at);
			let text = temp(cx);
			page.text(cx, Some(&text), cost_width + x + 0x28, 0x17b);
		}
		page.text_paragraphs(cx, place, false, 0x36);
		if requires_nothing {
			page.cover(cx, 6);
		}
	}

	pub fn unit_process_prerequisites(cx: &mut UiCx<'_>, place: i32) {
		let prototype = scenario::unit_type(cx.gs, record_at(cx, place)).clone();
		allow_by(cx, place, PediaItem::TECH, prototype.required_tech);
		// Its resources, up to the first that is none.
		for needed in prototype.required_resources {
			if needed == -1 {
				break;
			}
			if let Some(at) = the_civilopedia(cx).link(resource_kind(resource(cx, needed)), needed)
			{
				allow(cx, place, at);
			}
		}
	}

	pub fn unit_display_large_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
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

	pub fn unit_display_small_icon(
		cx: &mut UiCx<'_>,
		place: i32,
		x: i32,
		y: i32,
		window: WindowId,
	) {
		small_ground(cx, window, x, y, page::BLUE);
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
