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
