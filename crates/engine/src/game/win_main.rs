//! The engine's part of WinMain's set-up: what WinMain sets up of the units'
//! art before the game's run, its tables, lists and dimmed colour tables,
//! which touch only the engine's state. The rest of WinMain is the
//! application's (`civ3-app`'s `game::win_main`); the rules' harness of saves
//! and the interface's tests call these as the start-up does.

/// `civ3::unit_art`'s functions that WinMain calls.
pub mod unit_art {
	use civ3_base::F32;

	use crate::animation::{UnitArtPalettes, UnitArtSheets};
	use crate::regions::UiRect;
	use crate::state::EngineState;

	/// The colours of one table of dimmed RGB555 values, one per colour.
	const shade_table_size: u32 = 0x8000;

	/// The dimmed colour tables: four of an RGB555 colour each, 7/8 to 4/8
	/// of it.
	const dim_tables: u32 = 4;

	/// The units' art (globals::unit_art, 0x00405f90) cleared, its 0x88 set
	/// to the float 0.033 [guess: a frame's time, a 30th of a second], and
	/// its tables, lists and dimmed colours made. The rectangle of the
	/// screen that WinMain passes is not read. 0.
	pub fn set_up(es: &mut EngineState, screen: &UiRect) -> u32 {
		es.unit_art.default_step = F32::from_stored(0x3d07_2b02);
		for palette in es.unit_art.palettes.iter_mut() {
			*palette = None;
		}
		init_tables(es);
		init_lists(es);
		build_dim_tables(es);
		0
	}

	/// By action and direction, the action whose animation plays and the
	/// direction it is drawn facing, and the directions mirrored
	/// (0x00406cf0).
	pub fn init_tables(es: &mut EngineState) {
		// By action (19) and direction (9): the action whose animation it
		// plays, none (0) but for those listed, and the direction it is
		// drawn facing.
		es.unit_art_actions = [0; 19 * 9];
		for action in 0..19u32 {
			for d in 0..9u32 {
				es.unit_art_directions[(action * 9 + d) as usize] = d as i32;
			}
		}
		const played: [(u32, u32); 15] = [
			(2, 2),
			(6, 0),
			(3, 4),
			(4, 5),
			(5, 3),
			(7, 0),
			(10, 0),
			(12, 0),
			(13, 0xd),
			(14, 0xe),
			(15, 0xf),
			(16, 0x10),
			(17, 0x11),
			(11, 0xb),
			(18, 0x12),
		];
		for d in 0..9u32 {
			for (row, action) in played {
				es.unit_art_actions[(row * 9 + d) as usize] = action as i32;
			}
		}
		// The directions mirrored: 0 to 7 drawn as 4, 3, 2, 1, 0, 7, 6, 5.
		es.unit_art_mirror = [4, 3, 2, 1, 0, 7, 6, 5];
	}

	/// The palettes' list and the sheets' list [guess], where there are none
	/// yet, and six empty sheets (0x00403730).
	pub fn init_lists(es: &mut EngineState) {
		// Nothing reads these two.
		es.unit_art_unread[0] = 30;
		es.unit_art_unread[1] = 5;
		// The palettes' list has room for 0xaf entries, and the sheets'
		// starts empty.
		if es.unit_art_palettes.is_none() {
			let mut list = UnitArtPalettes {
				vtable: civ3_base::vtable!(unit_art_palettes_vtable),
				..Default::default()
			};
			list.array = Some(Vec::with_capacity(0xaf));
			list.capacity = 0xaf;
			list.count = 0;
			es.unit_art_palettes = Some(Box::new(list));
		}
		if es.unit_art_sheets.is_none() {
			es.unit_art_sheets = Some(Box::new(UnitArtSheets {
				vtable: civ3_base::vtable!(unit_art_sheets_vtable),
				..Default::default()
			}));
		}
		// Six empty sheets: the first three pushes inlined, the others the
		// list's push.
		let sheets = es
			.unit_art_sheets
			.as_mut()
			.expect("the sheets' list is made above");
		for _ in 0..6 {
			sheets.push_dword(None);
		}
	}

	/// The four dimmed colour tables (globals::resource_shade, 0x00403d10):
	/// every colour of the screen's format at 4/8 to 7/8 of its brightness.
	pub fn build_dim_tables(es: &mut EngineState) {
		let mut shade = vec![0u16; (dim_tables * shade_table_size) as usize];
		for t in 0..dim_tables {
			// Each step of 8 of a component scaled by (4 + t) / 8. The
			// original asks jgl's IsRGB565 (slot 0xb4) for each index and
			// value, which answers 0 (civ3_jgl::graphsy::is_rgb565).
			let step = 0x400 + 0x100 * t;
			let (mut r, mut rs) = (0u32, 0u32);
			while r < 0x100 {
				let (mut g, mut gs) = (0u32, 0u32);
				while g < 0x100 {
					let (mut b, mut bs) = (0u32, 0u32);
					while b < 0x100 {
						let index = (r >> 3) << 10 | (g >> 3) << 5 | b >> 3;
						let (dr, dg, db) = (rs >> 8 & 0xff, gs >> 8 & 0xff, bs >> 8 & 0xff);
						let value = (dr >> 3) << 10 | (dg >> 3) << 5 | db >> 3;
						shade[(t * shade_table_size + index) as usize] = value as u16;
						b += 8;
						bs += step;
					}
					g += 8;
					gs += step;
				}
				r += 8;
				rs += step;
			}
		}
		es.resource_shade = Some(shade);
	}

	#[cfg(test)]
	mod tests {
		use super::*;

		#[test]
		fn the_tables_lists_and_shades() {
			let mut es = Box::new(EngineState::new());
			assert_eq!(set_up(&mut es, &UiRect::default()), 0);
			assert_eq!(es.unit_art.default_step.stored(), 0x3d07_2b02);
			assert_eq!(es.unit_art_mirror, [4, 3, 2, 1, 0, 7, 6, 5]);
			// A move (2) plays its own animation in every direction; a
			// fidget (8) none; a death (6) the default.
			assert_eq!(es.unit_art_actions[2 * 9 + 5], 2);
			assert_eq!(es.unit_art_actions[8 * 9 + 5], 0);
			assert_eq!(es.unit_art_actions[3 * 9], 4);
			assert_eq!(es.unit_art_directions[7 * 9 + 6], 6);
			assert_eq!(es.unit_art_unread, [30, 5]);
			let palettes = es.unit_art_palettes.as_ref().unwrap();
			assert_eq!((palettes.capacity, palettes.count), (0xaf, 0));
			let sheets = es.unit_art_sheets.as_ref().unwrap();
			assert_eq!((sheets.capacity, sheets.count), (20, 6));
			assert_eq!(sheets.vtable, civ3_base::vtable!(unit_art_sheets_vtable));
			let shade = es.resource_shade.as_ref().unwrap();
			assert_eq!(shade.len(), 4 * 0x8000);
			// White at 4/8 and 7/8: each component 0x1f scaled down.
			assert_eq!(shade[0x7fff], 0x3def);
			assert_eq!(shade[3 * 0x8000 + 0x7fff], 0x6f7b);
			// A second set-up keeps the lists it made and adds six sheets.
			set_up(&mut es, &UiRect::default());
			assert_eq!(es.unit_art_sheets.as_ref().unwrap().count, 12);
		}
	}
}
