#[derive(Clone, Copy, Default)]
pub struct Seen {
	pub same_loop: bool,
	pub readings: u32,
	pub first: u32,
	pub last: u32,
	pub untimed: bool,
	pub game_code_ran: bool,
}

pub fn before(a: u32, b: u32) -> bool {
	(a.wrapping_sub(b) as i32) < 0
}

pub fn would_sleep(round: Seen, until: Option<u32>, now: u32, pending: bool) -> bool {
	round.same_loop
		&& round.readings != 0
		&& !round.untimed
		&& !round.game_code_ran
		&& !pending
		&& until.is_some_and(|until| before(round.last, until) && before(now, until))
}

pub fn dropped(round: Seen, until: u32) -> bool {
	round.same_loop && !round.game_code_ran && (round.readings == 0 || before(round.first, until))
}

pub fn slot_end(deadline: u64, now: u64, slot: u64) -> u64 {
	(deadline + slot).max(now)
}

pub fn slot_us(update_rate: u32) -> u64 {
	1_000_000 / u64::from(update_rate)
}

#[cfg(test)]
mod tests {
	use super::*;

	// A round of the loop that read the clock once, at `t`.
	fn read_at(t: u32) -> Seen {
		Seen {
			same_loop: true,
			readings: 1,
			first: t,
			last: t,
			..Seen::default()
		}
	}

	#[test]
	fn sleeps_only_inside_a_still_with_nothing_else_to_do() {
		let r = read_at(1000);
		assert!(would_sleep(r, Some(1100), 1010, false));
		// Still animating, or the still's end at the reading or before it.
		assert!(!would_sleep(r, None, 1010, false));
		assert!(!would_sleep(r, Some(1000), 1000, false));
		assert!(!would_sleep(r, Some(999), 990, false));
		// Now at or past the end.
		assert!(!would_sleep(r, Some(1100), 1100, false));
		assert!(!would_sleep(r, Some(1100), 1200, false));
		// The last reading at or past the end, though the first is before it.
		let two = Seen {
			readings: 2,
			last: 1100,
			..r
		};
		assert!(!would_sleep(two, Some(1100), 1050, false));
		assert!(would_sleep(
			Seen { last: 1099, ..two },
			Some(1100),
			1099,
			false
		));
		// Input waits, game code ran, another clock read, no reading, not the loop's.
		assert!(!would_sleep(r, Some(1100), 1010, true));
		assert!(!would_sleep(
			Seen {
				game_code_ran: true,
				..r
			},
			Some(1100),
			1010,
			false
		));
		assert!(!would_sleep(
			Seen { untimed: true, ..r },
			Some(1100),
			1010,
			false
		));
		assert!(!would_sleep(
			Seen { readings: 0, ..r },
			Some(1100),
			1010,
			false
		));
		assert!(!would_sleep(
			Seen {
				same_loop: false,
				..r
			},
			Some(1100),
			1010,
			false
		));
	}

	#[test]
	fn the_clock_wraps() {
		let r = read_at(0xffff_fff0);
		assert!(before(0xffff_fff0, 0x10));
		assert!(!before(0x10, 0xffff_fff0));
		assert!(would_sleep(r, Some(0x10), 0xffff_fffa, false));
		assert!(would_sleep(r, Some(0x10), 0x0f, false));
		assert!(!would_sleep(r, Some(0x10), 0x10, false));
		assert!(!would_sleep(r, Some(0xffff_ffe0), 0xffff_fff8, false));
		// Ahead by less than half the clock's range; more than half ahead is
		// behind (the stills end at most i32::MAX ahead).
		assert!(before(0, 0x7fff_ffff));
		assert!(!before(0, 0x8000_0001));
		assert!(!would_sleep(read_at(0), Some(0x8000_0001), 1, false));
		assert!(dropped(read_at(0xffff_ffff), 5));
		assert!(!dropped(read_at(5), 5));
	}

	#[test]
	fn drops_rounds_that_begin_inside_the_still() {
		assert!(dropped(read_at(1099), 1100));
		assert!(!dropped(read_at(1100), 1100));
		assert!(!dropped(read_at(1101), 1100));
		// A round that read nothing is inside.
		assert!(dropped(
			Seen {
				same_loop: true,
				..Seen::default()
			},
			1100
		));
		// Game code ran: the input it handled is the round's.
		assert!(!dropped(
			Seen {
				game_code_ran: true,
				..read_at(1050)
			},
			1100
		));
		// Another loop's, or the first of the loop.
		assert!(!dropped(
			Seen {
				same_loop: false,
				..read_at(1050)
			},
			1100
		));
		// Begun before the end and gone past it: its first reading decides.
		let straddles = Seen {
			readings: 2,
			last: 1110,
			..read_at(1090)
		};
		assert!(dropped(straddles, 1100));
		assert!(!dropped(
			Seen {
				first: 1100,
				..straddles
			},
			1100
		));
		// Another clock read: still dropped, so its changes show.
		assert!(dropped(
			Seen {
				untimed: true,
				..read_at(1050)
			},
			1100
		));
	}

	#[test]
	fn slots_keep_their_pace() {
		let slot = slot_us(60);
		assert_eq!(slot, 16666);
		assert_eq!(slot_us(120), 8333);
		// The next slot after the last, or now where the round took longer.
		assert_eq!(slot_end(1_000_000, 1_005_000, slot), 1_016_666);
		assert_eq!(slot_end(1_000_000, 1_016_666, slot), 1_016_666);
		assert_eq!(slot_end(1_000_000, 1_020_000, slot), 1_020_000);
		// A first round, or one after a sleep: its slot from now.
		assert_eq!(slot_end(0, 5_000_000, slot), 5_000_000);
		// Slots in a row keep their pace without drifting.
		let (mut end, mut now) = (0, 1_000_000);
		for _ in 0..60 {
			end = slot_end(end, now, slot);
			now = end + 100;
		}
		assert_eq!(end, 1_000_000 + 59 * slot);
	}

	#[test]
	fn decisions_respect_wrapping_clock_first_read_and_wakeups() {
		let seen = Seen {
			same_loop: true,
			readings: 2,
			first: u32::MAX - 2,
			last: 1,
			..Seen::default()
		};
		assert!(would_sleep(seen, Some(2), 1, false));
		assert!(!would_sleep(seen, Some(2), 2, false));
		assert!(!would_sleep(seen, Some(2), 1, true));
		assert!(!would_sleep(
			Seen {
				untimed: true,
				..seen
			},
			Some(2),
			1,
			false
		));
		assert!(!would_sleep(seen, None, 1, false));
		assert!(dropped(seen, 0));
		assert!(!dropped(
			Seen {
				game_code_ran: true,
				..seen
			},
			0
		));
		assert!(!dropped(
			Seen {
				same_loop: false,
				..seen
			},
			0
		));
		assert!(dropped(
			Seen {
				readings: 0,
				..seen
			},
			0
		));
		assert_eq!(slot_end(20_000, 30_000, slot_us(60)), 36_666);
		assert_eq!(slot_end(20_000, 48_000, slot_us(120)), 48_000);
	}
}
