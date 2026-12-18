//! Reference tests for `Hasher`: `walk.txt` is the expected dump of the
//! walk below, and `g17.txt` is glibc's `%.17g` of doubles by their bits.

use super::*;

const VALUE: u64 = 0x6de4_6fb1_af78_cf09;
const ELSEWHERE: u64 = 6;

struct Unit;
struct Citizen;
struct Tech;

fn walk(h: &mut Hasher<'_>) {
	let unit = Handle::<Unit>::from_parts(4, 1);
	let citizen = Handle::<Citizen>::from_parts(0, 0);
	let tech = ObjectKey::place::<Tech>(0);
	let freed = Handle::<Unit>::from_parts(4, 0);
	h.object(ObjectKey::of(unit), "unit", -1, 17);
	h.object(ObjectKey::of(citizen), "citizen", 3, 2);
	h.object(tech, "TECH", -1, 0);

	h.field("u8", &200u8);
	h.field("i8", &-5i8);
	h.field("u16", &65535u16);
	h.field("i16", &-300i16);
	h.field("u32_zero", &0u32);
	h.field("u32", &0xdead_beefu32);
	h.field("i32", &i32::MIN);
	h.field("u64", &0x1234_5678_9abc_def0u64);
	h.field("i64", &-1i64);
	h.field("flag", &true);
	h.field("flag_clear", &false);
	h.group("signed_enum", |h| h.signed_leaf(-3, 4));
	h.group("unsigned_enum", |h| h.signed_leaf(0xffff_ffff, 4));
	h.group("small_enum", |h| h.signed_leaf(7, 1));
	h.group("floats", |h| {
		for (i, bits) in [
			0x3fc0_0000u32,
			0x8000_0000,
			0xffc0_0000,
			0x7f80_0000,
			0x3dcc_cccd,
			0x7f7f_ffff,
			1,
			0x7fc0_0001,
		]
		.into_iter()
		.enumerate()
		{
			h.at(i as i64, &F32::from_stored(bits));
		}
	});
	h.group("doubles", |h| {
		for (i, bits) in [
			0x3fb9_9999_9999_999au64,
			0x7e37_e43c_8800_759c,
			0x3fd5_5555_5555_5555,
			0x800b_83f8_b1e6_ac93,
			0xfff8_0000_0000_0000,
			0x4378_b54f_22ae_b0a0,
			0xfff0_0000_0000_0000,
			0,
			0x4415_af1d_78b5_8c40,
			0x3ee4_f8b5_88e3_68f1,
		]
		.into_iter()
		.enumerate()
		{
			h.at(i as i64, &F64::from_stored(bits));
		}
	});
	h.field("name", &FixedString::<16>::from_text(b"Rome"));
	h.field(
		"escapes",
		&FixedString::<16>::from_text(b"q\"uote\\b\x01\xe9\x7f"),
	);
	h.field("empty", &FixedString::<8>::new());
	h.field("full", &FixedString::<4> { chars: *b"abcd" });
	let flat = [1i32, 2, 3];
	h.field("flat", &flat);
	h.field("nested", &[[-1i16, 0, 1], [300, -300, 7]]);
	h.group("outer", |h| {
		h.at(5, &9u8);
		h.group("inner", |h| {
			h.field("deep", &42i32);
			h.note("a note");
		});
	});
	h.group("vtables", |h| {
		Vtable::new(0x0066_bd60).visit(h);
		Vtable::NONE.visit(h);
	});
	h.reference("null", Target::Null);
	h.reference("game", Target::Symbol(0x00a5_2658));
	h.reference("game_date", Target::Symbol(0x00a5_2658 + 0x1c));
	h.reference("jgl_list", Target::Symbol(0x1007_0d34));
	h.reference("exe_base", Target::Symbol(0x0040_0000));
	h.reference("jgl_base", Target::Symbol(0x1000_0000));
	h.reference("unit", Some(unit).target());
	h.reference(
		"unit_field",
		Target::Object {
			key: ObjectKey::of(unit),
			offset: 0x1c,
		},
	);
	h.reference(
		"citizen",
		Target::Object {
			key: ObjectKey::of(citizen),
			offset: 0x20,
		},
	);
	h.reference(
		"tech",
		Target::Object {
			key: tech,
			offset: 0,
		},
	);
	h.reference("freed", freed.target());
	h.presence("present", Some(unit).present());
	h.presence("absent", None::<Handle<Unit>>.present());
	h.array::<i32>("empty_null", None, 0);
	h.array("empty", Some(&flat), 0);
	h.array("unreadable", Some(&flat), -1);
	h.array::<i32>("unreadable_null", None, 2);
	h.array("short", Some(&flat), 2);
	h.string("no_text", None);
	h.string("text", Some(b"Replay \"entry\""));
	h.group("items", |h| {
		h.item(0, Some(&flat[0]));
		h.item::<i32>(1, None);
	});
	h.host_dword("holdrand", 0x1234_5678);
	h.host_dword("zero", 0);
	h.group("rows", |h| {
		h.bytes(0, b"abcdef");
		h.bytes(1, b"");
	});
	h.group("path", |h| {
		h.exact_object(
			"key_unit",
			Some(ObjectKey::of(unit)),
			"unit",
			"no live unit",
		)
	});
	h.group("path_other", |h| {
		h.exact_object(
			"key_unit",
			Some(ObjectKey::of(citizen)),
			"unit",
			"no live unit",
		)
	});
	h.group("path_none", |h| {
		h.exact_object("key_unit", None, "unit", "no live unit")
	});
	h.group("path_inside", |h| {
		h.exact_object(
			"key_unit",
			Some(ObjectKey::of(freed)),
			"unit",
			"no live unit",
		)
	});
}

// ARM's NaNs have the other sign in arithmetic, so a dump made there prints
// the stored NaNs with the other sign too.
fn expected_dump() -> String {
	let dump = include_str!("walk.txt");
	if !cfg!(target_arch = "aarch64") {
		return dump.to_string();
	}
	dump.lines()
		.map(|line| match line.rsplit_once(" = ") {
			Some((path, "nan")) => format!("{path} = -nan\n"),
			Some((path, "-nan")) => format!("{path} = nan\n"),
			_ => format!("{line}\n"),
		})
		.collect()
}

#[test]
fn walk_hashes_and_dumps_match_expected() {
	let mut h = Hasher::new();
	walk(&mut h);
	assert_eq!((h.value(), h.elsewhere()), (VALUE, ELSEWHERE));

	let mut dump = Vec::new();
	let mut h = Hasher::with_dump(&mut dump);
	walk(&mut h);
	assert_eq!((h.value(), h.elsewhere()), (VALUE, ELSEWHERE));
	let dump = String::from_utf8(dump).unwrap();
	let expected = expected_dump();
	for (got, want) in dump.lines().zip(expected.lines()) {
		assert_eq!(got, want);
	}
	assert_eq!(dump, expected);
}

#[test]
fn g17_as_glibc() {
	for line in include_str!("g17.txt").lines() {
		let (bits, text) = line[2..].split_once(' ').unwrap();
		let mut out = String::new();
		g17(
			&mut out,
			f64::from_bits(u64::from_str_radix(bits, 16).unwrap()),
		);
		assert_eq!(out, text, "{bits}");
	}
}

#[test]
fn overrides_are_checked() {
	let fields = ["a", "b"];
	Overrides {
		skip: &["a"],
		presence: &["b"],
	}
	.check(&fields);
	assert_eq!(Overrides::NONE.class("a", Class::Value), Class::Value);
	let overrides = Overrides {
		skip: &["a"],
		presence: &["b"],
	};
	assert_eq!(overrides.class("a", Class::Reference), Class::Skip);
	assert_eq!(overrides.class("b", Class::Reference), Class::Presence);
	for bad in [
		Overrides {
			skip: &["c"],
			presence: &[],
		},
		Overrides {
			skip: &["a", "a"],
			presence: &[],
		},
		Overrides {
			skip: &["a"],
			presence: &["a"],
		},
	] {
		assert!(std::panic::catch_unwind(|| bad.check(&fields)).is_err());
	}
	assert!(std::panic::catch_unwind(|| overrides.class("b", Class::Value)).is_err());
}

#[test]
fn context_is_by_type() {
	struct Counts(i64);
	let mut h = Hasher::new();
	h.set_context(Counts(5));
	assert_eq!(h.context::<Counts>().0, 5);
	assert!(std::panic::catch_unwind(|| Hasher::new().context::<Counts>().0).is_err());
}
