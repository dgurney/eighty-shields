use civ3_window::Rect;

use crate::screens::main_menu::shown_items;
use crate::state::UiCx;

use super::paint::{Align, Art, BLACK, GOLD, INK, WHITE};
use super::{Action, Layout, Panel, guide};

const VAULT: Art = Art("Conquests/Art/civ3complete_TITLE_bkgrnd.pcx", "");
const STUD: Art = Art(
	"Conquests/Art/civ3complete_TITLE_buttons.pcx",
	"Conquests/Art/x_title buttons alpha.PCX",
);

pub fn draw(cx: &UiCx<'_>, page: &mut Layout) {
	let d = page.device;
	let safe = d.safe;
	let items = shown_items(cx.gs, cx.es, cx.ui);
	// Play Last World only appears after playing. Put it on the
	// brass plate so the other ten buttons stay in their places.
	let separate = items.first().is_some_and(|item| item.item == 0);
	let (seed, items) = items.split_at(usize::from(separate));
	let rows = (items.len() as i32 + 1) / 2;
	let h = (safe.height() - 44 * rows - 10).clamp(48, (safe.height() * 31 / 100).max(48));
	let mid = (safe.left + safe.right) / 2;
	let top = safe.top + h;
	let base = safe.bottom - 3;
	let scale = |v: i32| (v * (d.height - top) + 244) / 488;
	let rail = scale(38);
	let trim = scale(32);
	let room = (d.width - scale(294) - 2 * trim - 306) / 2 - rail;
	let side = scale(110).min(room.max(scale(70)));
	let start = safe.left.max(rail + side);
	let end = safe.right.min(d.width - rail - side);
	let dial = (end - start - 2 * trim - 340)
		.clamp(scale(294), scale(350))
		.min(end - start - 2 * trim - 236);
	let lo = mid - dial / 2;
	let hi = lo + dial;

	// The vault has a separate hinge and a publisher's mark on each
	// side. Extend its plain metal panels, keeping the lettering, bolts,
	// and central wheel at their original proportions.
	page.fill(d.bounds(), BLACK);
	let panel = d.height - top;
	page.image(
		Rect::sized(rail, top, side, panel),
		VAULT,
		40,
		280,
		140,
		488,
	);
	page.image(
		Rect::sized(d.width - rail - side, top, side, panel),
		VAULT,
		884,
		280,
		103,
		488,
	);
	page.image(
		Rect::sized(rail + side, top, d.width - 2 * (rail + side), panel),
		VAULT,
		181,
		280,
		241,
		488,
	);
	let plate = (top * 778 / 280).min(d.width - 2 * rail - 80);
	let left = mid - plate / 2;
	let right = left + plate;
	let flank = (top * 108 / 280).min(left - rail);
	page.image(Rect::sized(rail, 0, flank, top), VAULT, 40, 0, 108, 280);
	page.image(
		Rect::sized(rail, top * 57 / 280, flank, top * 151 / 280),
		VAULT,
		40,
		57,
		58,
		151,
	);
	page.image(
		Rect::sized(rail + flank, 0, left - rail - flank, top),
		VAULT,
		44,
		0,
		28,
		280,
	);
	page.image(
		Rect::sized(right, 0, d.width - right - rail - flank, top),
		VAULT,
		954,
		0,
		29,
		280,
	);
	page.image(
		Rect::sized(d.width - rail - flank, 0, flank, top),
		VAULT,
		879,
		0,
		108,
		280,
	);
	page.image(Rect::sized(left, 0, plate, top), VAULT, 105, 0, 778, 280);
	// The initial C reaches into the same strip as the two rivets.
	for (y, v) in [(0, 0), (top * 207 / 280, 207)] {
		page.image(
			Rect::sized(left, y, plate * 22 / 778, top * 57 / 280),
			VAULT,
			44,
			v,
			22,
			57,
		);
	}
	for (x, u) in [(0, 0), (d.width - rail, 987)] {
		page.image(Rect::sized(x, 0, rail, d.height), VAULT, u, 0, 37, 768);
	}
	let crop = (dial * 488 / panel).clamp(288, 350);
	page.image(
		Rect::sized(lo, top, hi - lo, panel),
		VAULT,
		888 - crop,
		280,
		crop,
		488,
	);
	for (x, u) in [(lo - trim, 422), (hi, 148)] {
		page.image(Rect::sized(x, top, trim, panel), VAULT, u, 280, 33, 488);
	}
	// Keep the build stamp on the steel below the wheel. The home
	// indicator can cover the bottom of the vault in either orientation.
	let suffix = civ3_core::version::title_suffix();
	let line = crate::labels::text(cx.ui.version_line.view());
	let game = line.trim_end_matches(suffix).trim();
	let (app, build) = suffix
		.trim_matches([' ', '(', ')'])
		.split_once(", ")
		.unwrap_or_default();
	let base_y = (top + scale(351) + base) / 2;
	let stamp = |row| Rect::sized(lo - 2, base_y + row * 8 - 8, dial + 4, 16);
	if app.is_empty() {
		page.shadow(stamp(0), game, 12, 0xffdfdcca, Align::Center);
	} else if dial < 166
		&& let Some((name, version)) = app.rsplit_once(' ')
	{
		page.shadow(stamp(-2), name, 13, 0xfffcf6e5, Align::Center);
		page.shadow(
			stamp(0),
			&format!("{game} · {version}"),
			12,
			0xffdfdcca,
			Align::Center,
		);
		page.shadow(stamp(2), build, 12, 0xffdfdcca, Align::Center);
	} else {
		page.shadow(stamp(-1), app, 13, 0xfffcf6e5, Align::Center);
		page.shadow(
			stamp(1),
			&format!("{game} · {build}"),
			12,
			0xffdfdcca,
			Align::Center,
		);
	}
	let plaque_area = |l: i32, r: i32| {
		let width = (r - l - 9).min(186);
		Rect::sized((l + r - width) / 2, safe.top + (h - 44) / 2, width, 44)
	};
	if let Some(seed) = seed.first() {
		plaque(
			page,
			plaque_area(safe.left.max(rail + flank), left),
			&crate::labels::text(&seed.label),
			Action::Title(seed.item),
		);
	}
	let controls = plaque_area(right, safe.right.min(d.width - rail - flank));
	plaque(
		page,
		controls,
		if controls.width() < 146 {
			"Controls"
		} else {
			"Touch controls"
		},
		Action::Panel(Panel::Guide(guide::Chapter::Map)),
	);
	for (i, item) in items.iter().enumerate() {
		let row = i as i32 % rows;
		let (x, col) = if i < rows as usize {
			(start, lo - trim - start)
		} else {
			(hi + trim, end - hi - trim)
		};
		let y = |r: i32| top + 3 + (base - top - 3) * r / rows;
		let area = Rect::sized(x, y(row), col, y(row + 1) - y(row));
		let pressed = page.hit(area, Action::Title(item.item));
		if pressed {
			page.fill(area, 0x65140f06);
			page.bevel(area, 0xff29251e, 0xff969895);
		}
		let offset = if pressed { 78 } else { 0 };
		let cy = (area.top + area.bottom) / 2;
		let stud = if col < 135 {
			26
		} else if col < 149 {
			31
		} else {
			38
		};
		page.image(
			Rect::sized(x + 3, cy - stud / 2, stud, stud),
			STUD,
			offset,
			0,
			38,
			38,
		);
		let size = if col < 135 {
			14
		} else if col < 149 {
			16
		} else {
			18
		};
		page.shadow(
			Rect::sized(x + stud + 6, cy - 15, col - stud - 9, 30),
			&crate::labels::text(&item.label),
			size,
			if pressed { GOLD } else { WHITE },
			Align::Left,
		);
	}
}

fn plaque(page: &mut Layout, a: Rect, label: &str, action: Action) {
	let down = page.hit(a, action);
	page.fill(a, if down { 0x664b361a } else { 0x3cfff0ac });
	let (light, dark) = (0xfff9edbd, 0xff796840);
	if down {
		page.bevel(a, dark, light);
	} else {
		page.bevel(a, light, dark);
	}
	let stud = if a.width() >= 124 { 30 } else { 0 };
	if stud != 0 {
		page.image(
			Rect::sized(a.left + 4, a.top + 8, 28, 28),
			STUD,
			if down { 78 } else { 0 },
			0,
			38,
			38,
		);
	}
	page.label(
		Rect::sized(a.left + 4 + stud, a.top, a.width() - 8 - stud, a.height()),
		label,
		15,
		true,
		INK,
		Align::Center,
	);
}
