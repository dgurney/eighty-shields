use std::sync::{LazyLock, Mutex};

use civ3_core::log::{Level, fatal, log};

use crate::Handles;
use crate::fog::fog_indices;
use crate::fonts::Fonts;
use crate::lines::Pen;
use crate::present::{Screen, Waiting};
use crate::surfaces::{Surface, order};

#[allow(unsafe_code)]
#[cxx::bridge(namespace = "platform::render2d_bridge")]
pub mod ffi {
	#[derive(Clone, Copy, Default)]
	struct Rect {
		left: i32,
		top: i32,
		right: i32,
		bottom: i32,
	}

	struct Created {
		surface: u32,
		pixels: *mut u8,
	}

	#[derive(Clone, Copy, Default)]
	struct Color {
		red: u8,
		green: u8,
		blue: u8,
		indexed: bool,
		index: u16,
	}

	#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
	struct Metrics {
		height: i32,
		ascent: i32,
		descent: i32,
		internal_leading: i32,
		external_leading: i32,
	}

	struct Placement {
		area: Rect,
		frame: Rect,
		painting: Rect,
		painting_active: bool,
		source_x: i32,
		source_y: i32,
		visible: bool,
	}

	#[derive(Default)]
	struct Presentation {
		found: bool,
		damage: Rect,
		charged_area: u64,
	}

	extern "Rust" {
		fn create_surface(width: i32, height: i32, bpp: u32, colors: &[u32]) -> Created;
		fn destroy_surface(surface: u32);
		fn set_clip(surface: u32, clip: Rect);
		fn reset_clip(surface: u32);
		fn set_palette(surface: u32, colors: &[u32]);
		fn blit(destination: u32, to: Rect, source: u32, from: Rect);
		fn set_font(surface: u32, font: u32);
		fn set_text_color(surface: u32, color: Color);
		fn draw_text(surface: u32, x: i32, y: i32, text: &[u8]);

		fn present(
			source: u32,
			placement: Placement,
			screen: &mut [u32],
			width: usize,
			height: usize,
		) -> Presentation;
		fn convert_waiting(screen: &mut [u32], width: usize, height: usize);
		fn forget_waiting();
		fn charge_window_blit(area: u64, screen_area: u64, update_rate: u32) -> u64;

		fn load_font(file: &[u8]) -> bool;
		fn create_font(face: &[u8], height: i32, bold: bool, italic: bool, underline: bool) -> u32;
		fn destroy_font(font: u32);
		fn system_font() -> u32;
		fn metrics(font: u32) -> Metrics;
		fn measure(font: u32, text: &[u8]) -> i32;

		fn prepare_lines(surface: u32);
		fn open_pen(surface: u32) -> u32;
		fn close_pen(pen: u32);
		fn pen_color(pen: u32, red: f32, green: f32, blue: f32, alpha: f32);
		fn pen_width(pen: u32, width: f32);
		fn pen_dashed(pen: u32, dashed: bool);
		fn line(pen: u32, x1: i32, y1: i32, x2: i32, y2: i32);

		fn fog_indices() -> &'static [u8];
	}
}

use ffi::{Color, Created, Metrics, Placement, Presentation, Rect};

struct Renderer {
	surfaces: Handles<Surface>,
	fonts: Fonts,
	pens: Handles<Pen>,
	waiting: Waiting,
}

static RENDERER: LazyLock<Mutex<Renderer>> = LazyLock::new(|| {
	Mutex::new(Renderer {
		surfaces: Handles::new(0x04010000),
		fonts: Fonts::new(),
		pens: Handles::new(0x00010000),
		waiting: Waiting::default(),
	})
});

fn create_surface(width: i32, height: i32, bpp: u32, colors: &[u32]) -> Created {
	let Some(mut surface) = Surface::new(width, height, bpp, colors) else {
		return Created {
			surface: 0,
			pixels: std::ptr::null_mut(),
		};
	};
	let mut renderer = RENDERER.lock().unwrap();
	surface.font = renderer.fonts.system();
	let pixels = surface.pixels.as_ptr();
	let surface = renderer.surfaces.insert(surface);
	Created { surface, pixels }
}

fn destroy_surface(surface: u32) {
	RENDERER.lock().unwrap().surfaces.entries.remove(&surface);
}

fn set_clip(surface: u32, clip: Rect) {
	if let Some(surface) = RENDERER.lock().unwrap().surfaces.entries.get_mut(&surface) {
		surface.layout.clip = surface.layout.size.intersect(clip);
	}
}

fn reset_clip(surface: u32) {
	if let Some(surface) = RENDERER.lock().unwrap().surfaces.entries.get_mut(&surface) {
		surface.layout.clip = surface.layout.size;
	}
}

fn set_palette(surface: u32, colors: &[u32]) {
	if let Some(surface) = RENDERER.lock().unwrap().surfaces.entries.get_mut(&surface) {
		surface.set_palette(colors);
	}
}

fn blit(destination: u32, mut to: Rect, source: u32, mut from: Rect) {
	let mut renderer = RENDERER.lock().unwrap();
	let surfaces = &mut renderer.surfaces.entries;
	if destination == source {
		if let Some(surface) = surfaces.get_mut(&source) {
			order(&mut to, &mut from);
			surface.blit_self(to, from);
		}
	} else if let [Some(dst), Some(src)] = surfaces.get_disjoint_mut([&destination, &source]) {
		order(&mut to, &mut from);
		dst.blit(to, src, from);
	}
}

fn set_font(surface: u32, font: u32) {
	let mut renderer = RENDERER.lock().unwrap();
	if renderer.fonts.handles.entries.contains_key(&font)
		&& let Some(surface) = renderer.surfaces.entries.get_mut(&surface)
	{
		surface.font = font;
	}
}

fn set_text_color(surface: u32, color: Color) {
	if let Some(surface) = RENDERER.lock().unwrap().surfaces.entries.get_mut(&surface) {
		surface.color = color;
	}
}

fn draw_text(surface: u32, x: i32, y: i32, text: &[u8]) {
	let Renderer {
		surfaces, fonts, ..
	} = &mut *RENDERER.lock().unwrap();
	if let Some(surface) = surfaces.entries.get_mut(&surface)
		&& let Some(font) = fonts.instance(surface.font)
	{
		font.draw(surface, x, y, text);
	}
}

fn present(
	source: u32,
	placement: Placement,
	pixels: &mut [u32],
	width: usize,
	height: usize,
) -> Presentation {
	let Renderer {
		surfaces, waiting, ..
	} = &mut *RENDERER.lock().unwrap();
	let Some(surface) = surfaces.entries.get(&source) else {
		return Presentation::default();
	};
	waiting.present(
		surface,
		placement,
		Screen {
			pixels,
			width,
			height,
		},
	)
}

fn convert_waiting(pixels: &mut [u32], width: usize, height: usize) {
	RENDERER.lock().unwrap().waiting.convert(&mut Screen {
		pixels,
		width,
		height,
	});
}

fn forget_waiting() {
	RENDERER.lock().unwrap().waiting.forget();
}

fn charge_window_blit(area: u64, screen_area: u64, update_rate: u32) -> u64 {
	static DEADLINE: Mutex<u64> = Mutex::new(0);
	crate::present::charge_window_blit(
		&mut DEADLINE.lock().unwrap(),
		area,
		screen_area,
		update_rate,
	)
}

fn load_font(file: &[u8]) -> bool {
	RENDERER.lock().unwrap().fonts.load_file(file)
}

fn create_font(face: &[u8], height: i32, bold: bool, italic: bool, underline: bool) -> u32 {
	RENDERER
		.lock()
		.unwrap()
		.fonts
		.create(face, height, bold, italic, underline)
}

fn destroy_font(font: u32) {
	let fonts = &mut RENDERER.lock().unwrap().fonts;
	if font != fonts.system() {
		fonts.handles.entries.remove(&font);
	}
}

fn system_font() -> u32 {
	RENDERER.lock().unwrap().fonts.system()
}

fn metrics(font: u32) -> Metrics {
	RENDERER
		.lock()
		.unwrap()
		.fonts
		.measured(font)
		.map_or_else(Metrics::default, |f| f.metrics)
}

fn measure(font: u32, text: &[u8]) -> i32 {
	RENDERER
		.lock()
		.unwrap()
		.fonts
		.measured(font)
		.map_or(0, |f| f.measure(text))
}

fn prepare_lines(handle: u32) {
	let mut renderer = RENDERER.lock().unwrap();
	let Some(surface) = renderer
		.surfaces
		.entries
		.get_mut(&handle)
		.filter(|s| s.layout.palette.is_none())
	else {
		fatal(format_args!(
			"lines::prepare({handle:08x}): not a 16-bit surface"
		));
	};
	surface.lines_ready = true;
}

fn open_pen(handle: u32) -> u32 {
	let mut renderer = RENDERER.lock().unwrap();
	let Some(surface) = renderer.surfaces.entries.get(&handle) else {
		fatal(format_args!("lines::open({handle:08x}): no such surface"));
	};
	// jgl remakes the surface when it resizes one. Windows refused a GL
	// context on a DC without a pixel format, so those lines disappear.
	if !surface.lines_ready {
		log(
			Level::Warn,
			format_args!(
				"lines::open({handle:08x}): the surface was never prepared, so no lines on it"
			),
		);
		return 0;
	}
	let (width, height) = (surface.layout.size.right, surface.layout.size.bottom);
	let pen = renderer.pens.insert(Pen::new(handle, width, height));
	log(
		Level::Debug,
		format_args!("lines::open({handle:08x}) = {pen:08x}, {width}x{height}"),
	);
	pen
}

fn close_pen(pen: u32) {
	if pen != 0 && RENDERER.lock().unwrap().pens.entries.remove(&pen).is_none() {
		fatal(format_args!("lines::close({pen:08x}): no such pen"));
	}
}

fn edit_pen(pen: u32, call: &str, edit: impl FnOnce(&mut Pen)) {
	if pen != 0 {
		let mut renderer = RENDERER.lock().unwrap();
		let state = renderer
			.pens
			.entries
			.get_mut(&pen)
			.unwrap_or_else(|| fatal(format_args!("lines::{call}({pen:08x}): no such pen")));
		edit(state);
	}
}

fn pen_color(pen: u32, red: f32, green: f32, blue: f32, alpha: f32) {
	edit_pen(pen, "color", |state| {
		state.color = [red, green, blue, alpha]
	});
}

fn pen_width(pen: u32, width: f32) {
	edit_pen(pen, "width", |state| state.width = width);
}

fn pen_dashed(pen: u32, dashed: bool) {
	edit_pen(pen, "dashed", |state| state.dashed = dashed);
}

fn line(pen: u32, x1: i32, y1: i32, x2: i32, y2: i32) {
	if pen == 0 {
		return;
	}
	let Renderer { surfaces, pens, .. } = &mut *RENDERER.lock().unwrap();
	let state = pens
		.entries
		.get(&pen)
		.unwrap_or_else(|| fatal(format_args!("lines::line({pen:08x}): no such pen")));
	let surface = surfaces.entries.get_mut(&state.surface).unwrap_or_else(|| {
		fatal(format_args!(
			"lines::line({pen:08x}): the pen's surface is gone"
		))
	});
	state.draw(surface, [x1, y1], [x2, y2]);
}
