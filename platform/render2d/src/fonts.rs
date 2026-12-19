use std::collections::HashMap;
use std::path::PathBuf;
use std::sync::Arc;

use civ3_core::log::{Level, log};
use civ3_io::{cp1252, vfs};
use skrifa::instance::{LocationRef, Size};
use skrifa::outline::{DrawSettings, Engine, HintingInstance, HintingOptions, OutlinePen, Target};
use skrifa::raw::TableProvider;
use skrifa::raw::tables::gasp::GaspRangeBehavior;
use skrifa::string::StringId;
use skrifa::{FontRef, MetadataProvider};
use zeno::{Command, Mask, PathBuilder, Transform};

use crate::Handles;
use crate::Rect;
use crate::monochrome;
use crate::surfaces::Surface;
use crate::text::Metrics;

const FALLBACK: &[u8] = b"C:\\Civ3\\Conquests\\LSANS.TTF";

pub struct Fonts {
	pub handles: Handles<Font>,
	files: HashMap<PathBuf, Arc<Face>>,
	families: HashMap<String, Arc<Face>>,
	fallback: Option<Arc<Face>>,
	system: Option<u32>,
}

impl Fonts {
	pub fn new() -> Self {
		Self {
			handles: Handles::new(0x04020000),
			files: HashMap::new(),
			families: HashMap::new(),
			fallback: None,
			system: None,
		}
	}

	pub fn load_file(&mut self, file: &[u8]) -> bool {
		let Some(path) = vfs::resolve(file) else {
			return false;
		};
		let face = if let Some(face) = self.files.get(&path) {
			Arc::clone(face)
		} else {
			let Some(face) = std::fs::read(&path).ok().and_then(Face::new) else {
				return false;
			};
			let face = Arc::new(face);
			self.files.insert(path.clone(), Arc::clone(&face));
			face
		};
		log(
			Level::Debug,
			format_args!("font family '{}' -> {}", face.name, path.display()),
		);
		self.register(face);
		true
	}

	fn register(&mut self, face: Arc<Face>) {
		if self.fallback.is_none() {
			self.fallback = Some(Arc::clone(&face));
		}
		self.families.insert(face.name.to_lowercase(), face);
	}

	pub fn create(
		&mut self,
		family: &[u8],
		height: i32,
		bold: bool,
		italic: bool,
		underline: bool,
	) -> u32 {
		self.handles.insert(Font {
			family: cp1252::to_utf8(family),
			ppem: if height == 0 { 12 } else { height.max(1) },
			bold,
			italic,
			underline,
			instance: None,
		})
	}

	pub fn system(&mut self) -> u32 {
		if let Some(handle) = self.system {
			return handle;
		}
		let handle = self.create(b"System", 16, false, false, false);
		self.system = Some(handle);
		handle
	}

	pub fn measured(&mut self, mut handle: u32) -> Option<&mut Instance> {
		if !self.handles.entries.contains_key(&handle) {
			handle = self.system();
		}
		self.instance(handle)
	}

	pub fn instance(&mut self, handle: u32) -> Option<&mut Instance> {
		if self.handles.entries.get(&handle)?.instance.is_none() {
			if self.fallback.is_none() {
				self.load_file(FALLBACK);
			}
			let font = self.handles.entries.get_mut(&handle).unwrap();
			let face = self
				.families
				.get(&font.family.to_lowercase())
				.or(self.fallback.as_ref());
			let Some(face) = face else {
				log(
					Level::Error,
					format_args!("cannot load a font for '{}'", font.family),
				);
				return None;
			};
			font.instance = Some(Box::new(Instance::new(Arc::clone(face), font)));
		}
		self.handles
			.entries
			.get_mut(&handle)?
			.instance
			.as_deref_mut()
	}
}

struct Face {
	name: String,
	bytes: Vec<u8>,
}

impl Face {
	fn new(bytes: Vec<u8>) -> Option<Self> {
		let font = Self::first(&bytes)?;
		// LSANS.TTF is registered under its legacy Windows family name.
		let name = font
			.localized_strings(StringId::FAMILY_NAME)
			.english_or_first()?
			.to_string();
		if name.is_empty() || font.head().ok()?.units_per_em() == 0 {
			return None;
		}
		Some(Self { name, bytes })
	}

	fn first(bytes: &[u8]) -> Option<FontRef<'_>> {
		skrifa::raw::FileRef::new(bytes).ok()?.fonts().next()?.ok()
	}

	fn font_ref(&self) -> FontRef<'_> {
		Self::first(&self.bytes).expect("registered font")
	}
}

pub struct Font {
	family: String,
	ppem: i32,
	bold: bool,
	italic: bool,
	underline: bool,
	instance: Option<Box<Instance>>,
}

#[derive(Default)]
struct Glyph {
	advance: i32,
	left: i32,
	top: i32,
	width: i32,
	height: i32,
	coverage: Vec<u8>,
}

pub struct Instance {
	face: Arc<Face>,
	ppem: Size,
	pub metrics: Metrics,
	underline: Option<(i32, i32)>,
	antialias: bool,
	bold: bool,
	transform: Transform,
	hinter: Option<HintingInstance>,
	glyphs: [Option<Box<Glyph>>; 512],
}

impl Instance {
	fn new(face: Arc<Face>, font: &Font) -> Self {
		let data = face.font_ref();
		let upem = f64::from(data.head().unwrap().units_per_em());
		let scale = |units: i32| (f64::from(units) * f64::from(font.ppem) / upem).round() as i32;
		let hhea = data.hhea().ok();
		let (asc, desc) = data.os2().map_or_else(
			|_| {
				hhea.as_ref().map_or((0, 0), |h| {
					(
						i32::from(h.ascender().to_i16()),
						-i32::from(h.descender().to_i16()),
					)
				})
			},
			|os2| {
				(
					i32::from(os2.us_win_ascent()),
					i32::from(os2.us_win_descent()),
				)
			},
		);
		let ascent = scale(asc);
		let descent = scale(desc);
		let height = ascent + descent;
		let metrics = Metrics {
			height,
			ascent,
			descent,
			internal_leading: height - font.ppem,
			external_leading: hhea.map_or(0, |h| {
				scale(
					i32::from(h.line_gap().to_i16())
						- (asc + desc
							- (i32::from(h.ascender().to_i16())
								- i32::from(h.descender().to_i16()))),
				)
				.max(0)
			}),
		};
		let underline = font.underline.then(|| {
			data.post().map_or((0, 1), |p| {
				let thickness = i32::from(p.underline_thickness().to_i16());
				// The prior rasterizer exposes the top edge of the underline
				// from the post table's center position in units above baseline.
				let top = i32::from(p.underline_position().to_i16()) - thickness / 2;
				(-scale(top), scale(thickness).max(1))
			})
		});
		let antialias = data
			.gasp()
			.ok()
			.and_then(|table| {
				table
					.gasp_ranges()
					.iter()
					.find(|r| i32::from(r.range_max_ppem()) >= font.ppem)
					.map(|r| {
						r.range_gasp_behavior()
							.contains(GaspRangeBehavior::GASP_DOGRAY)
					})
			})
			.unwrap_or(true);
		let ppem = Size::new(font.ppem as f32);
		// The v35 interpreter grid-fitted both axes for gray and mono masks.
		// Skrifa's Mono target keeps that fitting for outlines and advances.
		let hinter = HintingInstance::new(
			&data.outline_glyphs(),
			ppem,
			LocationRef::default(),
			HintingOptions {
				engine: Engine::Interpreter,
				target: Target::Mono,
			},
		)
		.ok();
		// GDI synthesizes a ~12-degree oblique. Flip the font's y-up
		// outlines to the surface's y-down coordinates about the baseline.
		let shear = if font.italic {
			0x366a as f32 / 65536.
		} else {
			0.
		};
		Self {
			face,
			ppem,
			metrics,
			underline,
			antialias,
			bold: font.bold,
			transform: Transform::new(1., 0., shear, -1., 0., 0.),
			hinter,
			glyphs: std::array::from_fn(|_| None),
		}
	}

	fn glyph(&mut self, ch: u8, mono: bool) -> &Glyph {
		let mono = mono || !self.antialias;
		let index = usize::from(ch) + usize::from(mono) * 256;
		if self.glyphs[index].is_none() {
			self.glyphs[index] = Some(Box::new(self.rasterize(cp1252::to_unicode(ch), mono)));
		}
		self.glyphs[index].as_deref().unwrap()
	}

	// Some versions of Lucida Sans predate the final additions to
	// Windows-1252. Keep the original in-game metrics on all other
	// handles. Touch labels can use the face's own caron and bars.
	pub fn complete_cp1252(&mut self) {
		let mono = !self.antialias;
		for (ch, base, mark) in [('Ž', 'Z', 'ˇ'), ('ž', 'z', 'ˇ'), ('€', 'C', '=')] {
			if self.face.font_ref().charmap().map(ch).is_some() {
				continue;
			}
			let mut letter = self.rasterize(base, mono);
			let accent = self.rasterize(mark, mono);
			if letter.width == 0 || accent.width == 0 {
				continue;
			}
			let bars = ch == '€';
			let width = if bars {
				letter.width * 3 / 4
			} else {
				accent.width
			};
			let x = if bars {
				0
			} else {
				letter.left + (letter.width - width) / 2
			};
			let y = if bars {
				letter.top + (letter.height - accent.height) / 2
			} else {
				letter.top - accent.height - 1
			};
			let area = Rect {
				left: letter.left.min(x),
				top: letter.top.min(y),
				right: (letter.left + letter.width).max(x + width),
				bottom: (letter.top + letter.height).max(y + accent.height),
			};
			let mut pixels = vec![0; (area.width() * area.height()) as usize];
			for (g, x, y, w) in [
				(&letter, letter.left, letter.top, letter.width),
				(&accent, x, y, width),
			] {
				for (i, row) in g.coverage.chunks_exact(g.width as usize).enumerate() {
					let at = ((y - area.top + i as i32) * area.width() + x - area.left) as usize;
					for (dst, &src) in pixels[at..].iter_mut().zip(row).take(w as usize) {
						*dst = (*dst).max(src);
					}
				}
			}
			letter.left = area.left;
			letter.top = area.top;
			letter.width = area.width();
			letter.height = area.height();
			letter.coverage = pixels;
			let index = usize::from(cp1252::from_unicode(ch).unwrap()) + usize::from(mono) * 256;
			self.glyphs[index] = Some(Box::new(letter));
		}
	}

	fn rasterize(&self, ch: char, mono: bool) -> Glyph {
		let font = self.face.font_ref();
		let id = font.charmap().map(ch).unwrap_or_default();
		let Some(outline) = font.outline_glyphs().get(id) else {
			return Glyph::default();
		};
		let mut pen = Path::default();
		let unhinted = DrawSettings::unhinted(self.ppem, LocationRef::default());
		let settings = self
			.hinter
			.as_ref()
			.map_or(unhinted, |h| DrawSettings::hinted(h, false));
		let Ok(metrics) = outline.draw(settings, &mut pen) else {
			return Glyph::default();
		};
		let advance = metrics.advance_width.or_else(|| {
			font.glyph_metrics(self.ppem, LocationRef::default())
				.advance_width(id)
		});
		let advance = (advance.unwrap_or_default() + 0.5).floor() as i32 + i32::from(self.bold);
		if pen.0.is_empty() {
			return Glyph {
				advance,
				..Glyph::default()
			};
		}
		let (mut coverage, place) = if mono {
			monochrome::rasterize(&pen.0, self.transform)
		} else {
			Mask::new(pen.0.as_slice())
				.transform(Some(self.transform))
				.render()
		};
		let mut width = place.width as usize;
		if self.bold && width != 0 {
			// Embolden by one pixel to the right, with no change in height.
			let mut bold = Vec::with_capacity((width + 1) * place.height as usize);
			for row in coverage.chunks_exact(width) {
				let mut left = 0;
				for &coverage in row {
					bold.push(left.max(coverage));
					left = coverage;
				}
				bold.push(left);
			}
			coverage = bold;
			width += 1;
		}
		Glyph {
			advance,
			left: place.left,
			top: place.top,
			width: width as i32,
			height: place.height as i32,
			coverage,
		}
	}

	pub fn coverage(&mut self, text: &[u8], mut draw: impl FnMut(i32, i32, i32, &[u8])) {
		let mut pen = 0;
		for &ch in text {
			let glyph = self.glyph(ch, false);
			if glyph.width > 0 {
				draw(pen + glyph.left, glyph.top, glyph.width, &glyph.coverage);
			}
			pen += glyph.advance;
		}
	}

	pub fn measure(&mut self, text: &[u8]) -> i32 {
		text.iter().map(|&ch| self.glyph(ch, false).advance).sum()
	}

	pub fn draw(&mut self, surface: &mut Surface, x: i32, baseline: i32, text: &[u8]) {
		let color = surface.text_color();
		let mono = surface.layout.palette.is_some();
		let mut pen = x;
		for &ch in text {
			let glyph = self.glyph(ch, mono);
			let left = pen + glyph.left;
			let top = baseline + glyph.top;
			surface.draw_glyph(
				Rect {
					left,
					top,
					right: left + glyph.width,
					bottom: top + glyph.height,
				},
				&glyph.coverage,
				color,
			);
			pen += glyph.advance;
		}
		if let Some((offset, thickness)) = self.underline {
			let top = baseline + offset;
			surface.underline(
				Rect {
					left: x,
					top,
					right: pen,
					bottom: top + thickness,
				},
				color,
			);
		}
	}
}

#[derive(Default)]
struct Path(Vec<Command>);

impl OutlinePen for Path {
	fn move_to(&mut self, x: f32, y: f32) {
		self.0.move_to([x, y]);
	}
	fn line_to(&mut self, x: f32, y: f32) {
		self.0.line_to([x, y]);
	}
	fn quad_to(&mut self, cx: f32, cy: f32, x: f32, y: f32) {
		self.0.quad_to([cx, cy], [x, y]);
	}
	fn curve_to(&mut self, cx0: f32, cy0: f32, cx1: f32, cy1: f32, x: f32, y: f32) {
		self.0.curve_to([cx0, cy0], [cx1, cy1], [x, y]);
	}
	fn close(&mut self) {
		self.0.close();
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::surface::Color;

	fn baseline_section<'a>(baseline: &'a str, name: &str) -> &'a str {
		let header = format!("[{name}]\n");
		let (_, section) = baseline
			.split_once(&header)
			.unwrap_or_else(|| panic!("missing baseline section {name}"));
		section.split("\n[").next().unwrap().trim()
	}

	#[test]
	fn lucida_sans_matches_baseline_when_installed() {
		let Some(conquests) = std::env::var_os("CIV3_DIR")
			.map(|root| PathBuf::from(root).join("Conquests"))
			.filter(|path| path.is_dir())
		else {
			return;
		};
		let bytes = std::fs::read(conquests.join("LSANS.TTF")).unwrap();
		let mut fonts = Fonts::new();
		fonts.register(Arc::new(Face::new(bytes).unwrap()));
		let baseline = include_str!("fonts_lucida_sans_expected.txt").replace("\r\n", "\n");

		// Check every size, style, and CP1252 byte against FreeType v35's layout.
		for size in 6..=42 {
			for (style, name) in ["regular", "bold", "italic", "bold_italic"]
				.into_iter()
				.enumerate()
			{
				let handle =
					fonts.create(b"Lucida Sans", size, style & 1 != 0, style & 2 != 0, false);
				let font = fonts.instance(handle).unwrap();
				let section =
					baseline_section(&baseline, &format!("layout size={size} style={name}"));
				let mut lines = section.lines();
				let expected_metrics: Vec<i32> = lines
					.next()
					.and_then(|line| line.strip_prefix("metrics "))
					.unwrap()
					.split_whitespace()
					.map(|value| value.parse().unwrap())
					.collect();
				let m = font.metrics;
				let metrics = [
					m.ascent,
					m.descent,
					m.height,
					m.internal_leading,
					m.external_leading,
				];
				assert_eq!(
					metrics.as_slice(),
					expected_metrics.as_slice(),
					"metrics for size {size}, style {name}",
				);

				let mut expected_advances = [0; 256];
				let mut advance_count = 0;
				for line in lines {
					let (offset, values) = line.split_once(':').unwrap();
					let offset = usize::from_str_radix(offset, 16).unwrap();
					for (index, value) in values.split_whitespace().enumerate() {
						expected_advances[offset + index] = value.parse().unwrap();
						advance_count += 1;
					}
				}
				assert_eq!(
					advance_count, 256,
					"advance count for size {size}, style {name}"
				);
				for byte in 0..=u8::MAX {
					assert_eq!(
						font.measure(&[byte]),
						expected_advances[usize::from(byte)],
						"advance for byte {byte:02x}, size {size}, style {name}",
					);
				}
				fonts.handles.entries.remove(&handle);
			}
		}

		// Grayscale uses the Rust coverage baseline at both smoothing ranges.
		// The one-bit masks come from FreeType v35's monochrome raster on the
		// same font, including k's thin diagonal, n's arch, and O's curves.
		for (size, byte, mono, expected_geometry) in [
			(7, b'M', false, (0, -6, 7, 6)),
			(7, b'M', true, (0, -6, 7, 6)),
			(10, b'n', false, (1, -6, 4, 6)),
			(16, b'k', false, (2, -13, 8, 13)),
			(18, b'O', false, (1, -13, 12, 13)),
			(24, b'g', false, (1, -13, 12, 18)),
		] {
			let handle = fonts.create(b"Lucida Sans", size, false, false, false);
			let glyph = fonts.instance(handle).unwrap().glyph(byte, mono);
			assert_eq!(
				(glyph.left, glyph.top, glyph.width, glyph.height),
				expected_geometry,
				"geometry for byte {byte}, size {size}, mono {mono}",
			);
			let section = baseline_section(
				&baseline,
				&format!("mask size={size} byte={byte:02x} mono={mono}"),
			);
			let expected_coverage: Vec<u8> = section
				.split_whitespace()
				.map(|value| u8::from_str_radix(value, 16).unwrap())
				.collect();
			assert_eq!(
				glyph.coverage.as_slice(),
				expected_coverage.as_slice(),
				"coverage for byte {byte}, size {size}, mono {mono}",
			);
		}
	}

	#[test]
	fn windows_metrics_and_lazy_fallback() {
		let mut fonts = Fonts::new();
		let handle = fonts.create(b"Missing Family", 16, false, false, true);
		assert!(fonts.handles.entries[&handle].instance.is_none());
		// The Noto fixture's OS/2 WinAscent/Descent are 1069 and 293
		// units at 1000 UPEM. post stores -100 and 50; hhea has zero gap.
		let face =
			Arc::new(Face::new(font_test_data::NOTO_SERIF_DISPLAY_TRIMMED.to_vec()).unwrap());
		fonts.register(face);
		let instance = fonts.instance(handle).unwrap();
		assert_eq!(
			instance.metrics,
			Metrics {
				height: 22,
				ascent: 17,
				descent: 5,
				internal_leading: 6,
				external_leading: 0,
			}
		);
		assert_eq!(instance.underline, Some((2, 1)));
		assert!(instance.antialias);
		let metrics = instance.metrics;
		assert_eq!(fonts.measured(0).unwrap().metrics, metrics);
	}

	#[test]
	fn caches_monochrome_and_smooth_glyphs_and_uses_measured_advances() {
		let mut fonts = Fonts::new();
		let face = Arc::new(Face::new(font_test_data::CANTARELL_VF_TRIMMED.to_vec()).unwrap());
		fonts.register(face);
		let regular = fonts.create(b"Cantarell", 16, false, false, false);
		let bold = fonts.create(b"cantarell", 16, true, true, true);
		let chars = b"kk";
		let advance = fonts.instance(regular).unwrap().measure(chars);
		let instance = fonts.instance(bold).unwrap();
		assert_eq!(instance.measure(chars), advance + 2);
		let smooth = std::ptr::from_ref(instance.glyph(b'k', false));
		assert_eq!(std::ptr::from_ref(instance.glyph(b'k', false)), smooth);
		let glyph = instance.glyph(b'k', true);
		assert!(glyph.coverage.contains(&255));
		assert!(glyph.coverage.iter().all(|&a| a == 0 || a == 255));

		let mut surface = Surface::new(64, 32, 8, &[]).unwrap();
		surface.color = Color {
			indexed: true,
			index: 7,
			..Color::default()
		};
		instance.draw(&mut surface, 3, 20, chars);
		let (offset, _) = instance.underline.unwrap();
		let row = &surface.pixels[surface.layout.row(20 + offset)];
		assert_eq!(row[2], 0);
		assert!(
			row[3..(3 + advance + 2) as usize]
				.iter()
				.all(|&pixel| pixel == 7)
		);
		assert_eq!(row[(3 + advance + 2) as usize], 0);
	}
}
