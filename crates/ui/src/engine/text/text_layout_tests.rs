//! Tests `Buffer` text measurement, wrapping, markup (styles, escapes, links,
//! drop-downs), alignment/fitting, and incremental text flow using the
//! embedded Ahem (13px/11px/10px) and Tinos (16px bold) test fonts.

use std::path::PathBuf;
use std::sync::atomic::{AtomicUsize, Ordering};

use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::state::{InterfaceState, UiCx};
use civ3_base::text::cstr;
use civ3_engine::drawing::{Font, FontRef};
use civ3_engine::pcx::{Buffer, BufferRef, with_surface_pixels};
use civ3_engine::regions::UiRect;
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use civ3_jgl::graphsy::JglSystem;

const WIDTH: u32 = 200;
const HEIGHT: u32 = 120;

struct TempDir(PathBuf);

impl TempDir {
	fn new(label: &str) -> Self {
		static NEXT: AtomicUsize = AtomicUsize::new(0);
		let id = NEXT.fetch_add(1, Ordering::Relaxed);
		let path =
			std::env::temp_dir().join(format!("civ3-ui-text-{label}-{}-{id}", std::process::id()));
		let _ = std::fs::remove_dir_all(&path);
		std::fs::create_dir_all(&path).unwrap();
		Self(path)
	}
}

impl Drop for TempDir {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.0);
	}
}

struct Fixture {
	_dir: TempDir,
	_files: std::sync::MutexGuard<'static, ()>,
	es: Box<EngineState>,
	gs: Box<GameState>,
	ui: Box<InterfaceState>,
	surface: BufferRef,
	fonts: [FontRef; 4],
}

impl Fixture {
	fn new(label: &str) -> Self {
		let dir = TempDir::new(label);
		std::fs::write(dir.0.join("ahem.ttf"), font_test_data::AHEM).unwrap();
		std::fs::write(dir.0.join("tinos.ttf"), font_test_data::TINOS_SUBSET).unwrap();
		let files = crate::testing::files(dir.0.clone(), civ3_io::vfs::INSTALL, None);

		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		JglSystem::init_font_system(&mut es.jgl_state);

		let fonts: [_; 4] = std::array::from_fn(|_| es.fonts.insert(Font::default()));
		for (k, (file, face, size, style)) in [
			(&b"ahem.ttf"[..], &b"Ahem"[..], 13, 0),
			(b"tinos.ttf", b"Tinos", 16, 1),
			(b"ahem.ttf", b"Ahem", 11, 0),
			(b"ahem.ttf", b"Ahem", 10, 0),
		]
		.into_iter()
		.enumerate()
		{
			assert_eq!(
				Font::init_from_file(&mut es, fonts[k], file, face, size, style),
				0
			);
		}
		es.default_font = Some(fonts[0]);

		let surface = {
			let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
			let made = Buffer::new(&mut cx);
			cx.es.surfaces.insert(made)
		};

		let mut fixture = Self {
			_dir: dir,
			_files: files,
			es,
			gs,
			ui,
			surface,
			fonts,
		};
		fixture.reset(0);
		fixture
	}

	fn at(&self) -> SurfaceAt {
		SurfaceAt::Engine(self.surface)
	}

	fn cx(&mut self) -> UiCx<'_> {
		UiCx::new(&mut self.gs, &mut self.es, &mut self.ui)
	}

	fn reset(&mut self, markup: u32) {
		let (at, fonts) = (self.at(), self.fonts);
		let mut cx = self.cx();
		cx.with_surface(at, |calls, s| {
			assert_eq!(s.init(calls, WIDTH, HEIGHT, 16, 0, 0), 0);
			for k in 0..4 {
				s.fonts[k] = Some(fonts[k]);
				// RGB555 colours (sign bit set) for a 16-bit surface.
				s.text_colors[k] =
					(0x8000_0000u32 | (0x1f << (5 * (k % 3))) | ((k as u32) << 3)) as i32;
				s.shadow_colors[k] = if k == 1 { 0x8000_1234u32 as i32 } else { -1 };
				s.shadow_dx[k] = 1;
				s.shadow_dy[k] = 1;
			}
			s.markup = markup;
		});
	}

	fn surface(&self) -> &Buffer {
		&self.es.surfaces[self.surface]
	}

	/// Non-zero pixel count and `(min_x, max_x, min_y, max_y)` bounds of drawn
	/// pixels on the 16-bit surface, or `None` if nothing was drawn.
	fn drawn_bounds(&mut self) -> (usize, Option<(u32, u32, u32, u32)>) {
		let graphics = self.surface().jgl_buffer.unwrap();
		let j = &mut self.es.jgl_state.surfaces[graphics];
		let at = j.get_data_8().unwrap().0 as usize;
		let pitch = j.pitch() as usize;
		let width = j.width() as usize;
		let height = j.height() as usize;
		j.release_data(1);
		with_surface_pixels(&mut self.es.jgl_state, graphics, |p| {
			let mut count = 0usize;
			let mut bounds: Option<(u32, u32, u32, u32)> = None;
			for y in 0..height {
				let row = &p[at + y * pitch * 2..at + y * pitch * 2 + width * 2];
				for (x, px) in row.as_chunks::<2>().0.iter().enumerate() {
					if px[0] != 0 || px[1] != 0 {
						count += 1;
						let (x, y) = (x as u32, y as u32);
						bounds = Some(match bounds {
							None => (x, x, y, y),
							Some((x0, x1, y0, y1)) => (x0.min(x), x1.max(x), y0.min(y), y1.max(y)),
						});
					}
				}
			}
			(count, bounds)
		})
		.unwrap()
	}
}

fn cbytes(s: &[u8]) -> Vec<u8> {
	let mut v = s.to_vec();
	v.push(0);
	v
}

#[test]
fn font_metrics_and_widths() {
	let mut fixture = Fixture::new("metrics");
	let metrics: Vec<_> = fixture
		.fonts
		.iter()
		.map(|&font| {
			let df = &fixture.es.fonts[font];
			(
				df.line_height,
				df.baseline_height,
				df.extra_height,
				df.descent,
			)
		})
		.collect();
	assert_eq!(
		metrics,
		vec![
			(13, 10, -1, 3),
			(18, 13, -1, 3),
			(11, 9, -1, 2),
			(10, 8, -1, 2)
		]
	);

	let at = fixture.at();
	let plain = cbytes(b"Plain text without marks");
	// Ahem 13px advances 13px per glyph: 24 * 13 = 312, 7 * 13 = 91.
	assert_eq!(Buffer::text_width(&mut fixture.cx(), at, Some(&plain)), 312);
	assert_eq!(Buffer::text_width_n(&mut fixture.cx(), at, &plain, 7), 91);
	assert_eq!(
		Buffer::text_width_n(&mut fixture.cx(), at, &plain, 1000),
		312
	);

	let empty = cbytes(b"");
	assert_eq!(Buffer::text_width(&mut fixture.cx(), at, Some(&empty)), 0);
	assert_eq!(Buffer::text_width_n(&mut fixture.cx(), at, &empty, 7), 0);
}

#[test]
fn wrapping_line_breaks_and_long_words() {
	let mut fixture = Fixture::new("wrap");
	let at = fixture.at();

	let plain = cbytes(b"Plain text without marks");
	let mut lines = Vec::new();
	let mut count = 0;
	let height = Buffer::wrap(
		&mut fixture.cx(),
		at,
		Some(&plain),
		90,
		Some(&mut lines),
		Some(&mut count),
	);
	assert_eq!(height, 52);
	assert_eq!(count, 4);
	assert_eq!(&lines[..count as usize], &[0, 6, 11, 19]);

	let mut available = 100;
	let next = Buffer::wrap_text(
		&mut fixture.cx(),
		at,
		&plain,
		&mut available,
		cstr::len(&plain) as u32,
	);
	assert_eq!(next, Some(6));
	assert_eq!(available, 0);

	// `Buffer::wrap` breaks on spaces/width only; embedded `\n` does not force a line break.
	let newlines = cbytes(b"One\nTwo\nThree");
	let mut lines = Vec::new();
	let mut count = 0;
	let height = Buffer::wrap(
		&mut fixture.cx(),
		at,
		Some(&newlines),
		200,
		Some(&mut lines),
		Some(&mut count),
	);
	assert_eq!(height, 13);
	assert_eq!(count, 1);
	assert_eq!(&lines[..1], &[0]);

	// A word wider than the box stays unbroken and wraps at the following space.
	let long_word = cbytes(b"Averyveryverylongwordthatcannotwrapanywhereatall and more");
	let mut lines = Vec::new();
	let mut count = 0;
	let height = Buffer::wrap(
		&mut fixture.cx(),
		at,
		Some(&long_word),
		90,
		Some(&mut lines),
		Some(&mut count),
	);
	assert_eq!(height, 39);
	assert_eq!(count, 3);
	assert_eq!(&lines[..count as usize], &[0, 49, 53]);

	// Empty text produces a single line of one font height and no wrap break.
	let empty = cbytes(b"");
	let mut lines = Vec::new();
	let mut count = 0;
	assert_eq!(
		Buffer::wrap(
			&mut fixture.cx(),
			at,
			Some(&empty),
			90,
			Some(&mut lines),
			Some(&mut count)
		),
		13
	);
	assert_eq!(count, 1);
	assert_eq!(&lines[..1], &[0]);
	let mut available = 100;
	assert_eq!(
		Buffer::wrap_text(&mut fixture.cx(), at, &empty, &mut available, 0),
		None
	);
	assert_eq!(available, 100);
}

#[test]
fn markup_styles_escapes_links_and_dropdowns() {
	let mut fixture = Fixture::new("markup");
	let at = fixture.at();

	let rich = cbytes(
		b"The {bold} part and [the italic] part, $LINK<Rome=12> and $LINK<Athens=Greece> end.",
	);
	let raw_width = Buffer::text_width(&mut fixture.cx(), at, Some(&rich));
	assert_eq!(raw_width, 1079);

	// With markup off, links and formatting codes are literal text.
	Buffer::draw_text(&mut fixture.cx(), at, &rich, 2, 3, 1000);
	assert_eq!(fixture.surface().link_count, 0);
	assert_eq!(fixture.surface().link_spots.count, 0);

	// With markup on, style/link tags are hidden and links are recorded.
	fixture.reset(1);
	let styled_width = Buffer::text_width(&mut fixture.cx(), at, Some(&rich));
	assert_eq!(styled_width, 661);
	assert!(styled_width < raw_width);

	Buffer::draw_text(&mut fixture.cx(), at, &rich, 2, 3, 1000);
	assert_eq!(fixture.surface().link_count, 2);
	assert_eq!(fixture.surface().link_targets[0], 12);
	assert!(fixture.surface().link_names[0].is_none());
	assert_eq!(fixture.surface().link_targets[1], -1);
	assert_eq!(
		cstr::view(fixture.surface().link_names[1].as_ref().unwrap()),
		b"Greece"
	);
	assert_eq!(fixture.surface().link_spots.count, 2);

	// Wrapped links record hit spots across wrapped runs.
	fixture.reset(1);
	let mut box_rect = UiRect {
		left: 4,
		top: 4,
		right: 120,
		bottom: 100,
	};
	let mut lines = Vec::new();
	let mut count = 0;
	Buffer::draw_wrapped_text(
		&mut fixture.cx(),
		at,
		Some(&rich),
		&mut box_rect,
		Some(&mut lines),
		Some(&mut count),
	);
	assert_eq!(fixture.surface().link_count, 2);
	assert_eq!(fixture.surface().link_spots.count, 4);
	assert!(fixture.drawn_bounds().0 > 0);

	// Doubled markers ({{, [[, $$) collapse to single literal characters.
	let escaped = cbytes(b"{{Doubled}} [[brackets]] and $$ dollars, }} and ]] too");
	fixture.reset(0);
	let escaped_raw = Buffer::text_width(&mut fixture.cx(), at, Some(&escaped));
	fixture.reset(1);
	let escaped_markup = Buffer::text_width(&mut fixture.cx(), at, Some(&escaped));
	assert_eq!(escaped_markup, 611);
	assert!(escaped_markup < escaped_raw);

	// $DROPDOWN tags record dropdown entries only when markup is enabled.
	let dropdown = cbytes(b"Choose $DROPDOWN0Spears~ now, then {more} text after it");
	fixture.reset(0);
	Buffer::draw_text(&mut fixture.cx(), at, &dropdown, 2, 3, 1000);
	assert_eq!(fixture.surface().dropdown_count, 0);
	assert_eq!(fixture.surface().dropdown_spots.count, 0);

	fixture.reset(1);
	Buffer::draw_text(&mut fixture.cx(), at, &dropdown, 2, 3, 1000);
	assert_eq!(fixture.surface().dropdown_count, 2);
	assert_eq!(fixture.surface().dropdown_spots.count, 2);
	assert!(fixture.drawn_bounds().0 > 0);
}

#[test]
fn alignment_fit_and_drawing_positions() {
	let mut fixture = Fixture::new("align");
	let at = fixture.at();
	let short = cbytes(b"Hello");
	let long = cbytes(b"Plain text without marks");

	// Empty string draws nothing.
	let empty = cbytes(b"");
	Buffer::draw_text(&mut fixture.cx(), at, &empty, 2, 3, 1000);
	assert_eq!(fixture.drawn_bounds(), (0, None));

	// Bounded draw_text renders fewer pixels and stops further left than full draw.
	fixture.reset(0);
	Buffer::draw_text(&mut fixture.cx(), at, &long, 2, 3, 1000);
	let (full_pixels, full_bounds) = fixture.drawn_bounds();
	fixture.reset(0);
	Buffer::draw_text(&mut fixture.cx(), at, &long, 2, 3, 12);
	let (short_pixels, short_bounds) = fixture.drawn_bounds();
	assert!(short_pixels > 0 && short_pixels < full_pixels);
	assert!(short_bounds.unwrap().1 < full_bounds.unwrap().1);

	// Right-aligned text ends at or before x=190.
	fixture.reset(0);
	assert_eq!(
		Buffer::draw_text_right(&mut fixture.cx(), at, &short, 190, 30, 1000),
		190
	);
	let (count, bounds) = fixture.drawn_bounds();
	let (x0, x1, y0, _) = bounds.unwrap();
	assert!(count > 0 && x0 >= 120 && x1 <= 190 && y0 >= 30);

	// Centered text sits symmetrically around x=100.
	fixture.reset(0);
	Buffer::draw_text_centered_at(&mut fixture.cx(), at, &short, 100, 30, 1000);
	let (count, bounds) = fixture.drawn_bounds();
	let (x0, x1, _, _) = bounds.unwrap();
	assert!(count > 0 && x0 < 100 && x1 > 100);
	let center = (x0 + x1) / 2;
	assert!((96..=104).contains(&center));

	// Left/right in rect and explicit-font draw render inside the surface.
	fixture.reset(0);
	let mut rect = UiRect {
		left: 10,
		top: 10,
		right: 190,
		bottom: 50,
	};
	assert!(Buffer::draw_text_left_in_rect(&mut fixture.cx(), at, &short, &mut rect, 1000) > 10);
	assert_eq!(
		Buffer::draw_text_right_in_rect(&mut fixture.cx(), at, &short, &mut rect, 1000),
		190
	);
	let (count, bounds) = fixture.drawn_bounds();
	let (x0, x1, y0, y1) = bounds.unwrap();
	assert!(count > 0 && x0 >= 10 && x1 <= 190 && y0 >= 10 && y1 <= 50);

	// Fit/wrapped/explicit-font helpers all render visible pixels.
	let font3 = Some(fixture.fonts[3]);
	fixture.reset(0);
	Buffer::draw_text_at(&mut fixture.cx(), at, font3, &short, 4, 40, 1000);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	Buffer::draw_text_centered(&mut fixture.cx(), at, &short, 0, 10, 200, 1000);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	Buffer::draw_text_right_in_width(&mut fixture.cx(), at, &short, 0, 10, 150, 1000);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	Buffer::draw_text_fit(&mut fixture.cx(), at, Some(&long), 5, 5, 60);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	let mut fit_rect = UiRect {
		left: 2,
		top: 2,
		right: 70,
		bottom: 40,
	};
	let font2 = Some(fixture.fonts[2]);
	Buffer::draw_text_fit_rect_with_font(&mut fixture.cx(), at, font2, &long, &mut fit_rect);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	Buffer::draw_text_in_rect(&mut fixture.cx(), at, &short, &mut rect, 1000);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	let font1 = Some(fixture.fonts[1]);
	Buffer::draw_text_lines(&mut fixture.cx(), at, font1, &long, 3, 3, 110);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	Buffer::draw_wrapped_at(&mut fixture.cx(), at, Some(&long), 7, 9, 80);
	assert!(fixture.drawn_bounds().0 > 0);

	fixture.reset(0);
	Buffer::draw_wrapped_right(&mut fixture.cx(), at, Some(&long), 5, 5, 100);
	assert!(fixture.drawn_bounds().0 > 0);
}

#[test]
fn incremental_text_flow_matches_measure_and_records_links() {
	let mut fixture = Fixture::new("flow");
	let at = fixture.at();
	let t0 = cbytes(b"Plain text without marks");
	let t1 = cbytes(
		b"The {bold} part and [the italic] part, $LINK<Rome=12> and $LINK<Athens=Greece> end.",
	);
	let t2 = cbytes(
		b"A long line of words that will need to wrap across several lines in a narrow box, with more words to fill it out",
	);

	for markup in [0, 1] {
		fixture.reset(markup);
		let fa = Buffer::begin_text_flow(&mut fixture.cx(), at, Some(&t0), 2, 2, 120);
		let fb = Buffer::append_text_flow(&mut fixture.cx(), at, Some(&t1));
		let fc = Buffer::append_text_flow(&mut fixture.cx(), at, Some(&t2));
		let fd = Buffer::end_text_flow(&mut fixture.cx(), at);
		let (pixels, _) = fixture.drawn_bounds();
		assert!(pixels > 0);
		if markup == 0 {
			assert_eq!(fixture.surface().link_count, 0);
			assert_eq!(fixture.surface().link_spots.count, 0);
		} else {
			assert_eq!(fixture.surface().link_count, 2);
			assert_eq!(fixture.surface().link_spots.count, 4);
		}

		// Measure starts at y=0 while flow starts at y=2, so each flow y is
		// exactly 2 pixels greater than the matching measure height.
		let ma = Buffer::begin_text_measure(&mut fixture.cx(), at, Some(&t0), 120);
		let mb = Buffer::append_text_measure(&mut fixture.cx(), at, Some(&t1));
		let mc = Buffer::append_text_measure(&mut fixture.cx(), at, Some(&t2));
		let md = Buffer::end_text_measure(&mut fixture.cx(), at);
		assert_eq!((fa, fb, fc, fd), (ma + 2, mb + 2, mc + 2, md + 2));
		assert!(ma < mb && mb < mc && mc < md);
	}
}
