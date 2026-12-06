//! The original's x86 arithmetic where Rust's differs: float to integer
//! conversion, division's traps, 64-bit division, masked shifts and abs.
//!
//! Callbacks stored in game data are enums with their original function's
//! address as identity (`symbols::functions`), so no table of function
//! identities is needed here.

use civ3_core::log::fatal;

/// MSVC 6 _ftol: truncate the double toward zero to 64 bits and give the
/// low 32 bits (0 for NaN or out of range, the low half of the x87 integer
/// indefinite, on x86-64 and ARM64 alike).
pub fn ftol(v: f64) -> i32 {
	let r = v.trunc();
	const LO: f64 = i64::MIN as f64;
	if !(LO..-LO).contains(&r) {
		return 0;
	}
	r as i64 as i32
}

/// Where the original returns to a non-code address, end the game.
pub fn trap_at_return(reason: &str) -> ! {
	fatal(format_args!("{reason}"))
}

/// Where the original faults at `location`.
pub fn trap_at_address(location: u32, reason: &str) -> ! {
	fatal(format_args!("{reason} at {location:#x}"))
}

/// x86's divide error in `function`.
pub fn divide_error(function: &str) -> ! {
	fatal(format_args!("divide error in {function}"))
}

/// idiv: traps on division by zero and on i32::MIN / -1.
pub fn checked_div(a: i32, b: i32, function: &str) -> i32 {
	if b == 0 || (a == i32::MIN && b == -1) {
		divide_error(function);
	}
	a / b
}

/// idiv's remainder, with its traps.
pub fn checked_rem(a: i32, b: i32, function: &str) -> i32 {
	if b == 0 || (a == i32::MIN && b == -1) {
		divide_error(function);
	}
	a % b
}

/// The C runtime's signed 64-bit division (__alldiv, 0x0064b920): the
/// quotient of the magnitudes, negated where the signs differ, wrapping as
/// it does for the least value by -1, and its divide error for 0.
pub fn alldiv(a: i64, b: i64) -> i64 {
	if b == 0 {
		divide_error("__alldiv");
	}
	let ua = a.unsigned_abs();
	let ub = b.unsigned_abs();
	let q = ua / ub;
	(if (a < 0) != (b < 0) {
		0u64.wrapping_sub(q)
	} else {
		q
	}) as i64
}

/// x86's single-bit mask with its shift count masked to 5 bits.
pub const fn bit(i: i32) -> u32 {
	1u32 << (i as u32 & 31)
}

/// x86's cdq/xor/sub abs, which leaves i32::MIN unchanged.
pub const fn wrapping_abs(v: i32) -> i32 {
	v.wrapping_abs()
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::testing::fatal_test;

	#[test]
	fn ftol_truncates_and_gives_the_indefinites_low_half() {
		assert_eq!(ftol(1.9), 1);
		assert_eq!(ftol(-1.9), -1);
		assert_eq!(ftol(-0.5), 0);
		assert_eq!(ftol(f64::NAN), 0);
		assert_eq!(ftol(f64::INFINITY), 0);
		assert_eq!(ftol(-f64::INFINITY), 0);
		assert_eq!(ftol(9.3e18), 0);
		// Out of 32 bits but within 64: the low half.
		assert_eq!(ftol(4294967297.0), 1);
		assert_eq!(ftol(2147483648.0), i32::MIN);
		assert_eq!(ftol(-9.2e18), (-9.2e18f64 as i64) as i32);
	}

	#[test]
	fn arithmetic() {
		assert_eq!(checked_div(-7, 2, "t"), -3);
		assert_eq!(checked_rem(-7, 2, "t"), -1);
		assert_eq!(alldiv(i64::MIN, -1), i64::MIN);
		assert_eq!(alldiv(-7, 2), -3);
		assert_eq!(alldiv(7, -2), -3);
		assert_eq!(bit(33), 2);
		assert_eq!(bit(-1), 0x8000_0000);
		assert_eq!(wrapping_abs(i32::MIN), i32::MIN);
		assert_eq!(wrapping_abs(-5), 5);
	}

	fatal_test!(division_by_zero_is_fatal, "divide error in city_growth", {
		checked_div(
			std::hint::black_box(1),
			std::hint::black_box(0),
			"city_growth",
		);
	});

	fatal_test!(least_by_minus_one_is_fatal, "divide error in f", {
		checked_rem(std::hint::black_box(i32::MIN), -1, "f");
	});

	fatal_test!(alldiv_by_zero_is_fatal, "divide error in __alldiv", {
		alldiv(1, std::hint::black_box(0));
	});

	fatal_test!(trap_names_its_address, "bad jump at 0x401000", {
		trap_at_address(0x401000, "bad jump");
	});
}
