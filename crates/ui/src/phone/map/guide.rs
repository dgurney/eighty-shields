//! Touch actions that otherwise need a tooltip, a keyboard shortcut,
//! or a right click. Keep the examples tied to the current game.
use civ3_window::Rect;

use crate::city::city_form_methods::unit_icon;
use crate::state::UiCx;

use super::super::paint::{Align, Art, INK, UMBER};
use super::super::pieces::{ACCEPT, centered, inset};
use super::super::prose::Paragraphs;
use super::super::{Phone, city};
use super::{Action, Layout, MENU, ORDER, PUSHED, Panel, SHELL, console, hud, snapshot};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Chapter {
	Map,
	Units,
	Cities,
	Empire,
	About,
}

enum Icon {
	Menu(i32),
	Order(i32),
	City(i32),
	Unit,
	Map,
	Label,
	Confirm,
	End,
}

pub(super) fn button(page: &mut Layout, r: Rect) {
	let down = page.hit(r, Action::Panel(Panel::Guide(Chapter::Map)));
	let circle = centered(r, 38, 38);
	page.image(circle, if down { PUSHED } else { ORDER }, 224, 224, 32, 32);
	page.center(circle, "?", 22, INK);
}

fn illustration(cx: &UiCx<'_>, page: &mut Layout, area: Rect, symbol: Icon) {
	let icon = centered(area, 36, 36);
	match symbol {
		Icon::Menu(i) => page.image(icon, MENU, i * 37, 0, 33, 31),
		Icon::Order(i) => {
			page.image(icon, ORDER, i % 8 * 32, i / 8 * 32, 32, 32);
			if i == 63 {
				page.center(icon, "•••", 15, INK);
			}
		}
		Icon::City(k) => city::icon(page, icon, k),
		Icon::Unit if cx.ui.main_menu_shown != 0 => {
			page.image(
				icon,
				Art("Art/Civilopedia/Icons/unitsmall.pcx", ""),
				0,
				0,
				32,
				32,
			);
		}
		Icon::Map if cx.ui.main_menu_shown != 0 => {
			page.image(
				icon,
				Art("Art/Tech Chooser/Icons/39-Mapmaking-small.pcx", ""),
				0,
				0,
				32,
				32,
			);
		}
		Icon::Unit => {
			let selected = console(cx)
				.current_unit_holder
				.current_unit
				.and_then(|k| cx.gs.units.get(k));
			let index = selected.map_or(0, |u| {
				civ3_game::state::scenario::unit_type(cx.gs, u.r#type).icon
			});
			if let Some(sprite) = unit_icon(cx, index) {
				page.sprite(cx, icon, sprite);
			}
		}
		Icon::Map => {
			let [l, t, r, b] = hud(cx).navigator_rect;
			if r > l && b > t {
				let target = centered(area, 48, 29);
				snapshot(cx, page, Rect::sized(l, t, r - l, b - t), target);
				page.bevel(inset(target, -1, -1), UMBER, INK);
			}
		}
		Icon::Label => {
			let r = centered(area, 31, 31);
			page.fill(r, 0xff26427e);
			page.bevel(r, 0xff86acf2, INK);
			page.center(r, "12", 16, 0xffffffff);
		}
		Icon::Confirm => page.image(icon, ACCEPT, 1, 1, 17, 18),
		Icon::End => page.image(centered(area, 46, 28), SHELL, 47, 0, 46, 28),
	}
}

pub(in crate::phone) fn draw(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout, topic: Chapter) {
	use Chapter::*;
	let title = cx.ui.main_menu_shown != 0;
	let r = page.dialog(
		if title {
			civ3_core::version::APP_NAME
		} else {
			"Touch controls"
		},
		714,
		365,
	);
	let count = if title { 5 } else { 4 };
	for (i, (chapter, label)) in [
		(Map, "Map"),
		(Units, "Units"),
		(Cities, "Cities"),
		(Empire, "Empire"),
		(About, "About"),
	]
	.into_iter()
	.take(count as usize)
	.enumerate()
	{
		let tab = Rect::sized(
			r.left + i as i32 * r.width() / count,
			r.top,
			r.width() / count,
			46,
		);
		page.tab(
			tab,
			label,
			chapter == topic,
			Action::Panel(Panel::Guide(chapter)),
		);
	}
	let examples = match topic {
		About => {
			let body = Rect::sized(r.left, r.top + 52, r.width(), r.height() - 52);
			about(cx, phone, page, body);
			return;
		}
		Map => [
			(
				Icon::Order(5),
				"Explore",
				"Drag to pan. Pinch or spread two fingers to zoom.",
			),
			(
				Icon::City(6),
				"Inspect",
				"Hold a tile for its terrain, yields, units, and orders.",
			),
			(
				Icon::Map,
				"World Map",
				"Tap the minimap to find cities and units. Hold it to hide or show city labels.",
			),
			(
				Icon::Label,
				"City Labels",
				"The top line shows turns to growth. The bottom line shows turns to completion.",
			),
		],
		Units => [
			(
				Icon::Unit,
				"Unit Stack",
				"Tap a unit’s name to center the map. Tap its portrait to see your units on that tile.",
			),
			(
				Icon::Order(63),
				"Orders",
				"Tap Orders to see all commands for the selected unit. Scroll for more.",
			),
			(
				Icon::Order(4),
				"Go to",
				"Tap Go to, then a tile. Pan or zoom to check the route.",
			),
			(
				Icon::Confirm,
				"Move",
				"Tap Confirm order to move, another tile to change course, or X to cancel.",
			),
		],
		Cities => [
			(
				Icon::Label,
				"City Display",
				"Tap a city name to open it. Hold the name on the map for more options.",
			),
			(
				Icon::City(6),
				"Work tiles",
				"Spread two fingers on the city map to enlarge it. Tap a tile to work it.",
			),
			(
				Icon::City(4),
				"Production",
				"Tap the current project to change production or add to the queue.",
			),
			(
				Icon::City(12),
				"Citizens",
				"Tap a face to change a specialist’s job. Tap the city name to rename it.",
			),
		],
		Empire => [
			(
				Icon::Menu(0),
				"Main Menu",
				"Save, load, or change preferences.",
			),
			(
				Icon::Menu(1),
				"Civilopedia",
				"Look up rules and units. Tap blue links to follow a topic.",
			),
			(
				Icon::Menu(2),
				"Advisors",
				"Tap a portrait to switch advisors. Tap Advice for a recommendation.",
			),
			(
				Icon::End,
				"End Turn",
				"Tap End Turn when ready, or tap the date to end early or open reports.",
			),
		],
	};
	let title = (r.width() / 5).clamp(91, 140);
	let h = (r.height() - 46) / 4;
	for (i, (icon, heading, tip)) in examples.into_iter().enumerate() {
		let y = r.top + 46 + i as i32 * h;
		let x = r.left + 60 + title;
		if i != 0 {
			page.divider(Rect::sized(r.left, y, r.width(), 2));
		}
		illustration(cx, page, Rect::sized(r.left + 1, y, 55, h), icon);
		page.label(
			Rect::sized(r.left + 57, y, title - 3, h),
			heading,
			16,
			true,
			UMBER,
			Align::Left,
		);
		page.label(
			Rect::sized(x, y, r.right - x - 2, h),
			tip,
			16,
			false,
			INK,
			Align::Left,
		);
	}
}
fn about(cx: &UiCx<'_>, phone: &mut Phone, page: &mut Layout, body: Rect) {
	use civ3_game::labels;

	// The vault no longer has room for the four lines below the wheel.
	let notice = [
		labels::COPYRIGHT_1,
		labels::COPYRIGHT_2,
		labels::COPYRIGHT_3,
		labels::COPYRIGHT_4,
	]
	.into_iter()
	.filter_map(|id| civ3_game::state::labels::get(cx.gs, cx.es, id))
	.map(crate::labels::text)
	.collect::<Vec<_>>()
	.join(" ");
	let version = crate::labels::text(cx.ui.version_line.view());
	let lines = [format!("{{{version}}}"), String::new(), notice];
	let mut flow = |w| {
		Paragraphs::layout(&mut phone.assets, lines.iter().cloned(), w, |_| {
			Action::None
		})
	};
	let mut text = flow(body.width());
	if text.height > body.height() {
		text = flow(body.width() - 46);
	}
	let (list, y) = page.list(body, phone.offset, text.height);
	let mut area = centered(list, list.width(), text.height.min(list.height()));
	area.top -= y;
	page.clip = list;
	text.draw(page, area, true);
}
