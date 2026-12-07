//! Checks `Surface` text layout and rendering against `text_layout_tests.txt`
//! for plain and marked-up strings (styles, links, drop-downs, doubled marks,
//! line breaks, and words wider than the box): widths, wraps, line starts,
//! recorded links and drop-downs, returned rectangles, drawn pixel counts, and
//! FNV-1a 64 digests of the 16-bit surface pixels. Uses `font-test-data` Ahem
//! (styles 0, 2, 3) and Tinos subset (style 1) loaded from the game's working
//! directory.

use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::state::{InterfaceState, UiCx};
use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_engine::drawing::{DrawingFont, DrawingFontRef};
use civ3_engine::pcx::{Surface, SurfaceRef, with_surface_pixels};
use civ3_engine::regions::UiRect;
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use civ3_jgl::graphsy::Graphsy;

const WIDTH: u32 = 200;
const HEIGHT: u32 = 120;

const TEXTS: [&[u8]; 8] = [
	b"Plain text without marks",
	b"The {bold} part and [the italic] part, $LINK<Rome=12> and $LINK<Athens=Greece> end.",
	b"A long line of words that will need to wrap across several lines in a narrow box, with more words to fill it out",
	b"{{Doubled}} [[brackets]] and $$ dollars, }} and ]] too",
	b"Choose $DROPDOWN0Spears~ now, then {more} text after it",
	b"Line one\nLine two {bold\nstill} after",
	b"",
	b"Averyveryverylongwordthatcannotwrapanywhereatall and more",
];

struct Run<'a> {
	cx: UiCx<'a>,
	at: SurfaceAt,
	surface: SurfaceRef,
	fonts: [DrawingFontRef; 4],
	markup: u32,
	out: Vec<String>,
}

impl Run<'_> {
	/// A new surface for each operation, with the fonts and colours.
	fn clear(&mut self) {
		let (fonts, markup) = (self.fonts, self.markup);
		self.cx.with_surface(self.at, |calls, s| {
			assert_eq!(s.init(calls, WIDTH, HEIGHT, 16, 0, 0, 0), 0);
			for k in 0..4 {
				s.fonts[k] = Some(fonts[k]);
				// RGB colours (the sign bit set), as a 16-bit surface draws them.
				s.text_colors[k] =
					(0x8000_0000u32 | (0x1f << (5 * (k % 3))) | ((k as u32) << 3)) as i32;
				s.shadow_colors[k] = if k == 1 { 0x8000_1234u32 as i32 } else { -1 };
				s.shadow_dx[k] = 1;
				s.shadow_dy[k] = 1;
			}
			s.markup = markup;
		});
	}

	fn surface(&mut self) -> &mut Surface {
		&mut self.cx.es.surfaces[self.surface]
	}

	fn digest(&mut self) -> String {
		let graphics = self.surface().jgl_surface.unwrap();
		let j = &mut self.cx.es.jgl_state.surfaces[graphics];
		let at = j.bits8().unwrap().0 as usize;
		let n = (j.get_pitch() * j.get_height() * 2) as usize;
		j.unlock(1);
		with_surface_pixels(&mut self.cx.es.jgl_state, graphics, |p| {
			let bytes = &p[at..at + n];
			let drawn = bytes
				.chunks(2)
				.filter(|px| px[0] != 0 || px[1] != 0)
				.count();
			format!("{}/{drawn}", fnv1a64(bytes, FNV_BASIS))
		})
		.unwrap()
	}

	fn links(&mut self) -> String {
		let s = self.surface();
		let mut out = format!(" links={}", s.link_count);
		for k in 0..(s.link_count as usize).min(0x28) {
			out += &format!(",{}", s.link_targets[k]);
			if let Some(name) = &s.link_names[k] {
				out += &format!(
					":{}",
					String::from_utf8_lossy(civ3_base::text::cstr::view(name))
				);
			}
		}
		out += &format!(
			" spots={} drops={}/{}",
			s.link_spots.count, s.dropdown_spots.count, s.dropdown_count
		);
		out
	}

	fn print(&mut self, t: usize, op: &str, rest: String) {
		self.out.push(format!("m{} t{t} {op}:{rest}", self.markup));
	}
}

fn rect(r: &UiRect) -> String {
	format!("{},{},{},{}", r.left, r.top, r.right, r.bottom)
}

fn starts(lines: &[usize], count: u32) -> String {
	lines
		.iter()
		.take(count as usize)
		.map(|k| format!(",{k}"))
		.collect()
}

#[test]
fn text_layout_matches_the_cpp_engine() {
	// Place the test fonts in the game's current folder, by its guest path
	// (below Z:\ on Unix, the host's own on Windows).
	let folder = std::env::temp_dir().join(format!("civ3-ui-text-layout-{}", std::process::id()));
	std::fs::create_dir_all(&folder).unwrap();
	std::fs::write(folder.join("ahem.ttf"), font_test_data::AHEM).unwrap();
	std::fs::write(folder.join("tinos.ttf"), font_test_data::TINOS_SUBSET).unwrap();
	let cwd = civ3_io::vfs::to_guest(&folder);
	let _files = crate::testing::files("/nonexistent-civ3-install".into(), &cwd, None);

	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	Graphsy::initialize_fonts(&mut es.jgl_state);
	let mut out = Vec::new();
	let fonts: [_; 4] = std::array::from_fn(|_| es.fonts.insert(DrawingFont::default()));
	for (k, (file, face, size, style)) in [
		(&b"ahem.ttf"[..], &b"Ahem"[..], 13, 0),
		(b"tinos.ttf", b"Tinos", 16, 1),
		(b"ahem.ttf", b"Ahem", 11, 0),
		(b"ahem.ttf", b"Ahem", 10, 0),
	]
	.into_iter()
	.enumerate()
	{
		let r = DrawingFont::create_file(&mut es, fonts[k], file, face, size, style);
		out.push(format!("font{k} {r}"));
	}
	for &font in &fonts {
		let f = &es.fonts[font];
		out.push(format!(
			"metrics {} {} {} {}",
			f.line_height, f.baseline_height, f.extra_height, f.descent
		));
	}
	es.default_font = Some(fonts[0]);

	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
	let made = Surface::new(&mut cx);
	let surface = cx.es.surfaces.insert(made);
	let mut run = Run {
		cx,
		at: SurfaceAt::Engine(surface),
		surface,
		fonts,
		markup: 0,
		out,
	};
	run.clear();
	for markup in 0..2 {
		run.markup = markup;
		run.clear();
		for (t, &text) in TEXTS.iter().enumerate() {
			let mut owned = text.to_vec();
			owned.push(0);
			let text = &owned[..];
			let at = run.at;
			let cx = &mut run.cx;
			let w = Surface::text_width(cx, at, Some(text));
			run.print(t, "width", format!(" {w}"));
			let cx = &mut run.cx;
			let (a, b) = (
				Surface::text_width_n(cx, at, text, 7),
				Surface::text_width_n(cx, at, text, 1000),
			);
			run.print(t, "width_n", format!(" {a} {b}"));
			{
				let mut lines = Vec::new();
				let mut count = 0;
				let r = Surface::wrap(
					&mut run.cx,
					at,
					Some(text),
					90,
					Some(&mut lines),
					Some(&mut count),
				);
				run.print(t, "wrap", format!(" {r} {count}{}", starts(&lines, count)));
			}
			{
				let mut available = 100;
				let length = civ3_base::text::cstr::len(text) as u32;
				let next = Surface::wrap_text(&mut run.cx, at, text, &mut available, length);
				let next = next.map_or(-1, |k| k as i64);
				run.print(t, "wrap_text", format!(" {next} {available}"));
			}
			run.clear();
			{
				let r = Surface::draw_text(&mut run.cx, at, text, 2, 3, 1000);
				let rest = format!(" {r}{} {}", run.links(), run.digest());
				run.print(t, "draw_text", rest);
			}
			run.clear();
			{
				let mut r = UiRect {
					left: 4,
					top: 4,
					right: 120,
					bottom: 100,
				};
				let mut lines = Vec::new();
				let mut count = 0;
				let ret = Surface::draw_wrapped_text(
					&mut run.cx,
					at,
					Some(text),
					&mut r,
					Some(&mut lines),
					Some(&mut count),
				);
				let rest = format!(
					" {ret} {} {count}{}{} {}",
					rect(&r),
					starts(&lines, count),
					run.links(),
					run.digest()
				);
				run.print(t, "draw_wrapped_text", rest);
			}
			run.clear();
			{
				let r = Surface::draw_text(&mut run.cx, at, text, 2, 3, 12);
				let rest = format!(" {r}{} {}", run.links(), run.digest());
				run.print(t, "draw_text_12", rest);
			}
			run.clear();
			let r = Surface::draw_text_right(&mut run.cx, at, text, 190, 30, 1000);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "right", rest);
			run.clear();
			let r = Surface::draw_text_centered_at(&mut run.cx, at, text, 100, 30, 1000);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "centered_at", rest);
			run.clear();
			{
				let mut r = UiRect {
					left: 10,
					top: 10,
					right: 190,
					bottom: 50,
				};
				let a = Surface::draw_text_left_in_rect(&mut run.cx, at, text, &mut r, 1000);
				let b = Surface::draw_text_right_in_rect(&mut run.cx, at, text, &mut r, 1000);
				let rest = format!(" {a} {b} {}", run.digest());
				run.print(t, "in_rect_lr", rest);
			}
			run.clear();
			let font3 = Some(run.fonts[3]);
			let r = Surface::draw_text_at(&mut run.cx, at, font3, text, 4, 40, 1000);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "at_font", rest);
			run.clear();
			let r = Surface::draw_text_centered(&mut run.cx, at, text, 0, 10, 200, 1000);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "centered", rest);
			run.clear();
			let r = Surface::draw_text_right_in_width(&mut run.cx, at, text, 0, 10, 150, 1000);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "right_in_width", rest);
			run.clear();
			let r = Surface::draw_text_fit(&mut run.cx, at, Some(text), 5, 5, 60);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "fit", rest);
			run.clear();
			let r = Surface::draw_wrapped_right(&mut run.cx, at, Some(text), 5, 5, 100);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "wrapped_right", rest);
			run.clear();
			{
				let mut r = UiRect {
					left: 6,
					top: 8,
					right: 150,
					bottom: 60,
				};
				let ret = Surface::draw_text_in_rect(&mut run.cx, at, text, &mut r, 1000);
				let rest = format!(" {ret} {} {}", rect(&r), run.digest());
				run.print(t, "in_rect", rest);
			}
			run.clear();
			let font1 = Some(run.fonts[1]);
			let r = Surface::draw_text_lines(&mut run.cx, at, font1, text, 3, 3, 110);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "lines", rest);
			run.clear();
			{
				let mut r = UiRect {
					left: 2,
					top: 2,
					right: 70,
					bottom: 40,
				};
				let font2 = Some(run.fonts[2]);
				let ret =
					Surface::draw_text_fit_rect_with_font(&mut run.cx, at, font2, text, &mut r);
				let rest = format!(" {ret} {} {}", rect(&r), run.digest());
				run.print(t, "fit_rect", rest);
			}
			run.clear();
			let r = Surface::draw_wrapped_at(&mut run.cx, at, Some(text), 7, 9, 80);
			let rest = format!(" {r} {}", run.digest());
			run.print(t, "wrapped_at", rest);
		}
		run.clear();
		let nul = |t: &[u8]| {
			let mut v = t.to_vec();
			v.push(0);
			v
		};
		let (t0, t1, t2) = (nul(TEXTS[0]), nul(TEXTS[1]), nul(TEXTS[2]));
		let at = run.at;
		let a = Surface::begin_text_flow(&mut run.cx, at, Some(&t0), 2, 2, 120);
		let b = Surface::append_text_flow(&mut run.cx, at, Some(&t1));
		let c = Surface::append_text_flow(&mut run.cx, at, Some(&t2));
		let d = Surface::end_text_flow(&mut run.cx, at);
		let line = format!(
			"m{markup} flow: {a} {b} {c} {d}{} {}",
			run.links(),
			run.digest()
		);
		run.out.push(line);
		let a = Surface::begin_text_measure(&mut run.cx, at, Some(&t0), 120);
		let b = Surface::append_text_measure(&mut run.cx, at, Some(&t1));
		let c = Surface::append_text_measure(&mut run.cx, at, Some(&t2));
		let d = Surface::end_text_measure(&mut run.cx, at);
		run.out.push(format!("m{markup} measure: {a} {b} {c} {d}"));
	}

	std::fs::remove_dir_all(&folder).unwrap();
	let expected: Vec<&str> = include_str!("text_layout_tests.txt").lines().collect();
	let mut wrong = Vec::new();
	for (k, (got, want)) in run.out.iter().zip(&expected).enumerate() {
		if got != want {
			wrong.push(format!("line {}:\n  got  {got}\n  want {want}", k + 1));
		}
	}
	assert!(wrong.is_empty(), "{}", wrong.join("\n"));
	assert_eq!(run.out.len(), expected.len(), "the operations' count");
}
