use anyhow::{Context, Result};
use civ3_engine::{
	flc::{FlcChunk, FlcHeader},
	graphics::flc::{byte_run_pixels, color_entries},
	ini_file::IniReader,
};
use civ3_game::{scenario::Scenario, state::Cx};
use civ3_io::vfs;
use gpui::RenderImage;
use image::{Frame, Rgba, RgbaImage};
use std::{cell::RefCell, collections::HashMap, fs, rc::Rc, sync::Arc};

pub type Picture = Arc<RenderImage>;

#[derive(Clone, Copy, PartialEq, Eq, Default, Debug)]
pub enum MapColors {
	#[default]
	Full,
	Inverted,
	Grayscale,
	Red,
	Green,
	Blue,
	Yellow,
	Magenta,
	Cyan,
}

impl MapColors {
	pub fn next(self) -> Self {
		match self {
			Self::Full => Self::Inverted,
			Self::Inverted => Self::Grayscale,
			Self::Grayscale => Self::Red,
			Self::Red => Self::Green,
			Self::Green => Self::Blue,
			Self::Blue => Self::Yellow,
			Self::Yellow => Self::Magenta,
			Self::Magenta => Self::Cyan,
			Self::Cyan => Self::Full,
		}
	}

	fn bgr(self, [b, g, r]: [u8; 3]) -> [u8; 3] {
		if self == Self::Full {
			return [b, g, r];
		}
		if self == Self::Inverted {
			return [!b, !g, !r];
		}
		// The editor weights blue most heavily in its grayscale and
		// single-color views. Reproduce that mix in GPUI's BGR order.
		let v = ((u16::from(b) * 59 + u16::from(g) * 11 + u16::from(r) * 30) / 100) as u8;
		match self {
			Self::Grayscale => [v, v, v],
			Self::Red => [0, 0, v],
			Self::Green => [0, v, 0],
			Self::Blue => [v, 0, 0],
			Self::Yellow => [0, v, v],
			Self::Magenta => [v, 0, v],
			Self::Cyan => [v, v, 0],
			_ => unreachable!(),
		}
	}
	pub fn rgb(self, color: u32) -> u32 {
		let [b, g, r, _] = color.to_le_bytes();
		let [b, g, r] = self.bgr([b, g, r]);
		u32::from_le_bytes([b, g, r, 0])
	}
	pub fn apply(self, img: &mut RgbaImage) {
		if self != Self::Full {
			for pixel in img.pixels_mut() {
				let [b, g, r, a] = pixel.0;
				if a != 0 {
					let [b, g, r] = self.bgr([b, g, r]);
					pixel.0 = [b, g, r, a];
				}
			}
		}
	}
}

pub fn picture(data: RgbaImage) -> Picture {
	Arc::new(RenderImage::new([Frame::new(data)]))
}
pub fn file(cx: &mut Cx<'_>, name: &[u8]) -> Option<Vec<u8>> {
	let path = Scenario::resolve(cx, name, false);
	fs::read(vfs::resolve(path)?).ok()
}

// The GPUI atlas expects blue before red. Civ's last two PCX indices are transparent.
fn color(palette: &[u8], index: u8) -> Rgba<u8> {
	let k = index as usize * 3;
	if index >= 254 {
		Rgba([0; 4])
	} else {
		Rgba([palette[k + 2], palette[k + 1], palette[k], 255])
	}
}
fn pcx(cx: &mut Cx<'_>, path: &str) -> Result<RgbaImage> {
	let bytes = file(cx, path.as_bytes()).with_context(|| format!("Missing {path}"))?;
	decode(&bytes)
}
pub fn decode(bytes: &[u8]) -> Result<RgbaImage> {
	let mut reader = pcx::Reader::from_mem(bytes)?;
	let (w, h) = reader.dimensions();
	let mut px = vec![0; w as usize * h as usize];
	for row in px.chunks_exact_mut(w as usize) {
		reader.next_row_paletted(row)?;
	}
	let mut pal = [0; 768];
	reader.read_palette(&mut pal)?;
	Ok(RgbaImage::from_fn(w.into(), h.into(), |x, y| {
		color(&pal, px[(y * w as u32 + x) as usize])
	}))
}

pub struct Art<'a> {
	pub cx: Cx<'a>,
	sheets: HashMap<String, RgbaImage>,
	pub palettes: Vec<Vec<u8>>,
	units: HashMap<(i32, i32, i32), Sprite>,
	cities: HashMap<(i32, i32, i32), Sprite>,
}
#[derive(Clone)]
pub struct Sprite {
	pub img: Picture,
	map_cache: Rc<RefCell<Option<(MapColors, Picture)>>>,
	pub visible_top: i32,
	pub x: i32,
	pub y: i32,
	pub w: i32,
	pub h: i32,
}
impl Sprite {
	pub fn map_picture(&self, colors: MapColors) -> Picture {
		let mut cache = self.map_cache.borrow_mut();
		if let Some((mode, picture)) = cache.as_ref()
			&& *mode == colors
		{
			return picture.clone();
		}
		// At high zoom GPUI blends edge pixels with their neighbors in the atlas.
		// Surround the map image with transparent pixels for it to sample.
		let (w, h) = (self.w as u32, self.h as u32);
		let source =
			image::ImageBuffer::<Rgba<u8>, _>::from_raw(w, h, self.img.as_bytes(0).unwrap())
				.unwrap();
		let mut img = RgbaImage::new(w + 2, h + 2);
		image::imageops::replace(&mut img, &source, 1, 1);
		colors.apply(&mut img);
		let pic = picture(img);
		*cache = Some((colors, pic.clone()));
		pic
	}

	pub fn contains(&self, x: f32, y: f32) -> bool {
		let col = x.floor() as i32 - self.x;
		let row = y.floor() as i32 - self.y;
		(0..self.w).contains(&col)
			&& (0..self.h).contains(&row)
			&& self
				.img
				.as_bytes(0)
				.is_some_and(|p| p[4 * (row * self.w + col) as usize + 3] > 0)
	}
	pub fn new(img: RgbaImage, x: i32, y: i32) -> Self {
		let (w, h) = img.dimensions();
		// Unit frames often have transparent padding above the head.
		let first_row = img
			.rows()
			.position(|mut row| row.any(|p| p[3] != 0))
			.unwrap_or(0);
		Self {
			img: picture(img),
			map_cache: Default::default(),
			visible_top: y + first_row as i32,
			x,
			y,
			w: w as i32,
			h: h as i32,
		}
	}
}
impl<'a> Art<'a> {
	pub fn new(mut cx: Cx<'a>) -> Self {
		let palettes = (0..32)
			.map(|i| {
				let p = file(
					&mut cx,
					format!(r"Art\Units\Palettes\ntp{i:02}.pcx").as_bytes(),
				)
				.unwrap_or_default();
				p.get(p.len().saturating_sub(768)..).unwrap().to_vec()
			})
			.collect();
		Self {
			cx,
			sheets: HashMap::new(),
			palettes,
			units: HashMap::new(),
			cities: HashMap::new(),
		}
	}
	pub fn colors(&self) -> Vec<u32> {
		self.palettes
			.iter()
			.map(|palette| {
				palette
					.get(12..15)
					.map_or(0xbdb9ae, |c| u32::from_be_bytes([0, c[0], c[1], c[2]]))
			})
			.collect()
	}
	pub fn sheet(&mut self, path: &str) -> Result<&RgbaImage> {
		if !self.sheets.contains_key(path) {
			self.sheets.insert(path.into(), pcx(&mut self.cx, path)?);
		}
		Ok(&self.sheets[path])
	}
	pub fn terrain(&mut self, name: &str) -> Result<&RgbaImage> {
		self.sheet(&format!(r"Art\Terrain\{name}.pcx"))
	}
	pub fn city(&mut self, group: i32, era: i32, level: i32) -> Result<Sprite> {
		let key = (group, era, level);
		if let Some(s) = self.cities.get(&key) {
			return Ok(s.clone());
		}
		let culture = ["AMER", "EURO", "ROMAN", "MIDEAST", "ASIAN"]
			.get(group as usize)
			.unwrap_or(&"EURO");
		let (path, cols, column) = if level == 3 {
			(format!(r"Art\Cities\{culture}WALL.pcx"), 1, 0)
		} else {
			(format!(r"Art\Cities\r{culture}.pcx"), 3, level)
		};
		let sheet = self.sheet(&path)?;
		let (w, h) = (sheet.width() / cols, sheet.height() / 4);
		let image =
			image::imageops::crop_imm(sheet, w * column as u32, h * era as u32, w, h).to_image();
		let sprite = Sprite::new(image, -(w as i32) / 2, -(h as i32) / 2);
		self.cities.insert(key, sprite.clone());
		Ok(sprite)
	}
	pub fn unit(&mut self, kind: i32, era: i32, team: i32, icon: i32) -> Option<Sprite> {
		let key = (kind, era, team);
		if let Some(s) = self.units.get(&key) {
			return Some(s.clone());
		}
		let sprite = self.idle(kind, era, team).or_else(|| {
			let sheet = self.sheet(r"Art\Units\units_32.pcx").ok()?;
			let cols = sheet.width() / 33;
			let (x, y) = (1 + icon as u32 % cols * 33, 1 + icon as u32 / cols * 33);
			if y + 32 > sheet.height() {
				return None;
			}
			Some(Sprite::new(
				image::imageops::crop_imm(sheet, x, y, 32, 32).to_image(),
				-16,
				-20,
			))
		})?;
		self.units.insert(key, sprite.clone());
		Some(sprite)
	}
	pub fn unit_file(&mut self, ini: &mut IniReader, key: &[u8]) -> Vec<u8> {
		let mut value = [0; 512];
		ini.read_string(self.cx.es, key, &mut value, b"");
		civ3_base::text::until_nul(&value).to_vec()
	}

	fn idle(&mut self, kind: i32, era: i32, team: i32) -> Option<Sprite> {
		let mut name = [0; 260];
		Scenario::type_art_path(&mut self.cx, kind, era, &mut name);
		let name = civ3_base::text::until_nul(&name);
		let dir = &name[..=name.iter().rposition(|&c| c == b'\\')?];
		let mut ini = IniReader::new(Scenario::resolve(&mut self.cx, name, false));
		ini.select_section(b"Animations");
		let flc = self.unit_file(&mut ini, b"DEFAULT");
		ini.destruct();
		if flc.is_empty() {
			return None;
		}
		let path = [dir, &flc].concat();
		let data = file(&mut self.cx, &path)?;
		let header = FlcHeader::read(&data);
		let (w, h) = (header.width as u32, header.height as u32);
		let mut bytes = vec![255; (w * h) as usize];
		let mut palette = [0; 768];
		let mut pos = header.oframe1;
		let frame = FlcChunk::read(&data, pos)?;
		pos += FlcChunk::FRAME_HEADER;
		let mut decoded = false;
		for _ in 0..frame.count {
			let chunk = FlcChunk::read(&data, pos)?;
			match chunk.r#type {
				FlcChunk::COLOR_256 | FlcChunk::COLOR_64 => color_entries(&data, pos, &mut palette),
				FlcChunk::BYTE_RUN => {
					byte_run_pixels(&data, pos, w, h, &mut bytes);
					decoded = true;
				}
				_ => {}
			}
			pos += chunk.size;
		}
		if !decoded {
			return None;
		}
		if let Some(colors) = self.palettes.get(team as usize).and_then(|p| p.get(..96)) {
			palette[..96].copy_from_slice(colors);
		}
		let img = RgbaImage::from_fn(w, h, |x, y| {
			let i = bytes[(y * w + x) as usize];
			if i >= 224 {
				Rgba([0; 4])
			} else {
				color(&palette, i)
			}
		});
		Some(Sprite::new(
			img,
			header.left as i32 - header.sprite_width as i32 / 2,
			header.top as i32 - header.sprite_height as i32 / 2,
		))
	}
}
