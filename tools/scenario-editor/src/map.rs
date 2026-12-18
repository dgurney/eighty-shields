mod labels;
use super::*;
use crate::art::{Picture, Sprite};
use gpui::{
	BorderStyle, CursorStyle, MouseButton, MouseDownEvent, MouseMoveEvent, PathBuilder, Pixels,
	Point, ScrollEvent, canvas, outline, point, rgba,
};

#[derive(Clone, Copy)]
pub struct Camera {
	pub colors: MapColors,
	pub x: f32,
	pub y: f32,
	pub zoom: f32,
	pub width: f32,
	pub height: f32,
	pub top: f32,
}
impl Default for Camera {
	fn default() -> Self {
		Self {
			colors: MapColors::Full,
			x: 0.,
			y: 0.,
			zoom: 1.,
			width: 0.,
			height: 0.,
			top: TOP,
		}
	}
}
impl Camera {
	pub fn fit_zoom(self, world: &World) -> f32 {
		((self.width - 12.) / (world.width as f32 * 64. + 64.))
			.min((self.height - 12.) / (world.height as f32 * 32. + 32.))
			.clamp(0.01, 2.)
	}
	pub fn visible(self, center: (f32, f32)) -> Option<(f32, f32)> {
		let (x, y) = self.screen(center);
		((0.0..self.width).contains(&x) && (0.0..self.height).contains(&y)).then_some((x, y))
	}
	pub fn reveal(&mut self, (x, y): (f32, f32)) {
		let w = (self.width * 0.5 - 82.).max(0.) / self.zoom;
		let h = (self.height * 0.5 - 64.).max(0.) / self.zoom;
		self.x = self.x.clamp(x - w, x + w);
		self.y = self.y.clamp(y - h, y + h);
	}
	pub fn constrain(&mut self, world: &World) {
		// The outer diamonds extend half a tile beyond the minimap.
		// Leave room for their captions at low zoom.
		let clamp = |c: f32, view: f32, count: i32, half: f32, margin: f32| {
			let extent = (count + 1) as f32 * half;
			if extent * self.zoom <= view {
				return extent / 2.;
			}
			let inset = ((view / 2. - margin) / self.zoom + half).min(view / (2. * self.zoom));
			c.clamp(inset, extent - inset)
		};
		self.x = clamp(self.x, self.width, world.width, 64., 82.);
		self.y = clamp(self.y, self.height, world.height, 32., 64.);
	}
	pub fn origin(self) -> (f32, f32) {
		(
			(self.width / 2. - self.x * self.zoom).round(),
			(self.height / 2. - self.y * self.zoom).round(),
		)
	}
	fn screen(self, p: (f32, f32)) -> (f32, f32) {
		let (x, y) = self.origin();
		(x + p.0 * self.zoom, y + p.1 * self.zoom)
	}
	pub fn zoom_at(&mut self, zoom: f32, x: f32, y: f32) {
		let factor = 1. / self.zoom - 1. / zoom;
		self.x += (x - self.width / 2.) * factor;
		self.y += (y - self.height / 2.) * factor;
		self.zoom = zoom;
	}
	pub(crate) fn hit(self, world: &World, p: Point<Pixels>) -> Option<usize> {
		let (ox, oy) = self.origin();
		let x = (f32::from(p.x) - ox) / self.zoom / 64. - 1.;
		let y = (f32::from(p.y) - self.top - oy) / self.zoom / 32. - 1.;
		let u = ((x + y) * 0.5).round() as i32;
		let v = ((x - y) * 0.5).round() as i32;
		world.index(u + v, u - v)
	}
}
fn rect(origin: Point<Pixels>, x: f32, y: f32, w: f32, h: f32) -> Bounds<Pixels> {
	Bounds::new(origin + point(px(x), px(y)), size(px(w), px(h)))
}
fn paint(window: &mut Window, b: Bounds<Pixels>, img: &Picture) {
	if let Err(e) = window.paint_image(b, b, Default::default(), img.clone(), 0, false) {
		eprintln!("{e}");
	}
}
fn paint_padded(window: &mut Window, bounds: Bounds<Pixels>, pic: Picture) {
	// Keep the one-pixel border available for filtering outside the visible bounds.
	let inset = bounds.size.width / (pic.size(0).width.0 - 2) as f32;
	let image = bounds.dilate(inset);
	if let Err(error) = window.paint_image(bounds, image, Default::default(), pic, 0, false) {
		eprintln!("{error}");
	}
}
fn sprite(
	window: &mut Window,
	origin: Point<Pixels>,
	x: f32,
	y: f32,
	zoom: f32,
	sprite: &Sprite,
	colors: MapColors,
) {
	let bounds = rect(
		origin,
		x + sprite.x as f32 * zoom,
		y + sprite.y as f32 * zoom,
		sprite.w as f32 * zoom,
		sprite.h as f32 * zoom,
	);
	paint_padded(window, bounds, sprite.map_picture(colors));
}
fn diamond(path: &mut PathBuilder, origin: Point<Pixels>, x: f32, y: f32, zoom: f32) {
	let (a, b) = (64. * zoom, 32. * zoom);
	path.move_to(origin + point(px(x - a), px(y)));
	for (u, v) in [(0., -b), (a, 0.), (0., b)] {
		path.line_to(origin + point(px(x + u), px(y + v)));
	}
	path.close();
}
// The diamonds share edges. Trace each continuous diagonal once, even
// when the whole map is on screen. The grid's vertices have odd x + y.
fn grid_lines(width: i32, height: i32, mut draw: impl FnMut(i32, i32, i32, i32)) {
	for sum in (1..=width + height + 1).step_by(2) {
		// No diamond reaches the bottom left or top right corner.
		let start = (sum - height - 1).max(0) + i32::from(sum == height + 1);
		let end = sum.min(width + 1) - i32::from(sum == width + 1);
		draw(start, sum - start, end, sum - end);
	}
	for diff in (1 - height..width).step_by(2) {
		let start = diff.max(0);
		let end = (height + 1 + diff).min(width + 1);
		draw(start, start - diff, end, end - diff);
	}
}
struct BrushPreview {
	area: Tiles,
	trace: Option<Stroke>,
	fog: Option<biq::Biq>,
}
impl BrushPreview {
	fn paint(
		&self,
		window: &mut Window,
		origin: Point<Pixels>,
		zoom: f32,
		visible: &[(usize, f32, f32)],
	) {
		let mut shade = |color, include: &dyn Fn(usize) -> bool| {
			for cells in visible.chunks(256) {
				let mut path = PathBuilder::fill();
				let mut painted = false;
				for &(i, x, y) in cells {
					if include(i) {
						diamond(&mut path, origin, x, y, zoom);
						painted = true;
					}
				}
				if painted && let Ok(p) = path.build() {
					window.paint_path(p, rgba(color));
				}
			}
		};
		if let Some(data) = &self.fog {
			shade(0x020710a9, &|i| {
				!paint::flag(
					data.row(b"TILE", i),
					layout::FEATURES,
					civ3_game::map::Tile::INITIALLY_REVEALED,
				)
			});
		}
		if !self.area.is_empty() {
			shade(0x78baff66, &|i| self.area.contains(&i));
		}
		if let Some(trace) = &self.trace {
			if !trace.tiles.is_empty() {
				shade(
					if trace.brush.erase {
						0xff725259
					} else {
						0x69e4ff59
					},
					&|i| trace.tiles.contains(&i),
				);
			}
			if let Some(hit) = trace.point
				&& let Some(&(_, x, y)) = visible.iter().find(|p| p.0 == hit.tile)
			{
				let (dx, dy) = hit.corner_offset();
				let x = x + dx as f32 * 64. * zoom;
				let y = y + dy as f32 * 32. * zoom;
				let color = if trace.brush.erase {
					0xff7252
				} else {
					0x69e4ff
				};
				window.paint_quad(
					gpui::fill(rect(origin, x - 6., y - 6., 12., 12.), rgb(0x141b22))
						.corner_radii(px(6.)),
				);
				window.paint_quad(
					gpui::fill(rect(origin, x - 4., y - 4., 8., 8.), rgb(color))
						.corner_radii(px(4.)),
				);
			}
			if !trace.edges.is_empty() {
				let mut path = PathBuilder::stroke(px(4.));
				for &(i, x, y) in visible {
					for side in [1, 3, 5, 7] {
						if trace.edges.contains(&Hit { tile: i, side }) {
							let (dx, dy) = civ3_game::map::map::neighbor_offset(side);
							path.move_to(origin + point(px(x + dx as f32 * 64. * zoom), px(y)));
							path.line_to(origin + point(px(x), px(y + dy as f32 * 32. * zoom)));
						}
					}
				}
				if let Ok(p) = path.build() {
					window.paint_path(
						p,
						rgba(if trace.brush.erase {
							0xff7252ff
						} else {
							0x69e4ffff
						}),
					);
				}
			}
		}
	}
}
fn borders(
	window: &mut Window,
	origin: Point<Pixels>,
	zoom: f32,
	world: &World,
	visible: &[(usize, f32, f32)],
	tint: MapColors,
) {
	use std::collections::BTreeMap;
	let mut colors = BTreeMap::new();
	let mut outline = PathBuilder::stroke(px(4.0));
	for &(i, x, y) in visible {
		let (mask, color) = world.territory.edges[i];
		if mask == 0 {
			continue;
		}
		let border = colors
			.entry(color)
			.or_insert_with(|| PathBuilder::stroke(px(2.2)));
		for side in [1, 3, 5, 7] {
			if mask & (1 << (side - 1)) == 0 {
				continue;
			}
			let (dx, dy) = civ3_game::map::map::neighbor_offset(side);
			let inset = (10. * zoom).min(1.6);
			// Adjacent sides meet inside the diamond. On straight runs, join
			// the next tile’s parallel edge at the shared corner instead.
			let end_x = if mask & (1 << ((side - 1) ^ 2)) != 0 {
				inset
			} else {
				0.
			};
			let end_y = if mask & (1 << (7 - side)) != 0 {
				inset
			} else {
				0.
			};
			let a = origin
				+ point(
					px(x + dx as f32 * (64. * zoom - 2. * end_x)),
					px(y - dy as f32 * (inset - end_x)),
				);
			let b = origin
				+ point(
					px(x - dx as f32 * (inset - end_y) * 2.),
					px(y + dy as f32 * (32. * zoom - end_y)),
				);
			outline.move_to(a);
			outline.line_to(b);
			border.move_to(a);
			border.line_to(b);
		}
	}
	if !colors.is_empty()
		&& let Ok(path) = outline.build()
	{
		window.paint_path(path, rgba(tint.rgb(0x19150f) << 8 | 0xbb));
	}
	for (color, path) in colors {
		if let Ok(path) = path.build() {
			window.paint_path(path, rgb(tint.rgb(color)));
		}
	}
}
fn map_canvas(
	world: World,
	cam: Camera,
	layers: u16,
	selection: Option<(usize, u32)>,
	hover: Option<usize>,
	visible: Vec<(usize, f32, f32)>,
	preview: BrushPreview,
) -> impl IntoElement {
	canvas(
		|_, _, _| (),
		move |bounds, _, w, _| {
			let origin = bounds.origin;
			let (ox, oy) = cam.origin();
			let zoom = cam.zoom;
			let side = SIDE as f32 * zoom;
			let range = |a: f32, len: f32| {
				((-a / side).floor() as i32).max(0)..((len - a) / side).ceil() as i32
			};
			for r in range(oy, cam.height) {
				for c in range(ox, cam.width) {
					if let Some(pic) = world.terrain.chunk((c, r), layers, zoom, cam.colors) {
						let x = (ox + c as f32 * side).round();
						let y = (oy + r as f32 * side).round();
						let right = (ox + (c + 1) as f32 * side).round();
						let bottom = (oy + (r + 1) as f32 * side).round();
						let b = rect(origin, x, y, right - x, bottom - y);
						paint_padded(w, b, pic);
					}
				}
			}
			if layers & GRID != 0 {
				let mut path = PathBuilder::stroke(px(0.75));
				let vertex = |x: i32, y: i32| {
					origin
						+ point(
							px(ox + x as f32 * 64. * zoom),
							px(oy + y as f32 * 32. * zoom),
						)
				};
				grid_lines(world.width, world.height, |x, y, u, v| {
					path.move_to(vertex(x, y));
					path.line_to(vertex(u, v));
				});
				if let Ok(path) = path.build() {
					let opacity = (zoom * 680.).min(102.) as u32;
					w.paint_path(path, rgba(cam.colors.rgb(0x121c28) << 8 | opacity));
				}
			}
			if layers & TERRITORY != 0 {
				borders(w, origin, zoom, &world, &visible, cam.colors);
			}
			for &(i, x, y) in &visible {
				let c = &world.cells[i];
				if layers & TOWNS != 0
					&& let Some(city) = world.city(c)
				{
					sprite(w, origin, x, y, zoom, &city.sprite, cam.colors);
				}
				if layers & UNITS != 0
					&& let Some(unit) = c.units.first()
					&& let Some(sprite_data) = &unit.sprite
				{
					sprite(
						w,
						origin,
						x + if c.city.is_some() && layers & TOWNS != 0 {
							19. * zoom
						} else {
							0.
						},
						y,
						zoom,
						sprite_data,
						cam.colors,
					);
				}
			}
			preview.paint(w, origin, zoom, &visible);
			let mut outline = |i, color, width| {
				let (x, y) = cam.screen(world.center(i));
				let mut path = PathBuilder::stroke(px(width));
				diamond(&mut path, origin, x, y, zoom);
				if let Ok(path) = path.build() {
					w.paint_path(path, rgba(color));
				}
			};
			if let Some(i) = hover {
				outline(i, 0x141b22de, 3.2);
				outline(i, 0xffffffef, 1.4);
			}
			if let Some((i, color)) = selection {
				outline(i, 0x141b22ef, 4.5);
				outline(i, color << 8 | 0xff, 2.4);
			}
		},
	)
	.absolute()
	.size_full()
}
fn start_label(label: Div, start: &world::Start, cx: &App) -> Div {
	match start.color {
		Some(color) => label.bg(rgb(color)).text_color(rgb(ink(color))),
		None => label.text_color(rgb(accent(cx))),
	}
}

impl Editor {
	fn end_middle_pan(&mut self, event: &MouseUpEvent, _: &mut Window, cx: &mut Context<Self>) {
		if self.end_pan(event.button).is_some() {
			cx.notify();
		}
	}

	fn end_pan(&mut self, button: MouseButton) -> Option<Point<Pixels>> {
		self.drag
			.take_if(|drag| drag.0 == button)
			.map(|(_, p, _)| p)
	}
}

fn tile_label(mode: Mode, i: usize, object: Option<Object>, cx: &mut Context<Editor>) -> Div {
	row()
		.when(mode == Mode::Select, |b| {
			b.cursor(CursorStyle::Arrow).on_mouse_move(cx.listener(
				move |editor, event: &MouseMoveEvent, _, cx| {
					if event.pressed_button.is_none() {
						cx.stop_propagation();
						if editor.hover != Some(i) {
							editor.hover = Some(i);
							cx.notify();
						}
					}
				},
			))
		})
		.on_mouse_up(
			MouseButton::Right,
			cx.listener(move |v, event: &MouseUpEvent, _, cx| {
				// A label can extend over a different tile.
				cx.stop_propagation();
				v.show_tile_menu(i, Selection::exact(object), Some(event.position), cx);
			}),
		)
		.on_mouse_up(
			MouseButton::Left,
			cx.listener(move |this, event: &MouseUpEvent, _, cx| {
				// A placement or move uses the highlighted diamond, even if a
				// neighboring stack's label extends over its center.
				if this.tools.mode == Mode::Select
					&& !event.modifiers.secondary(cx)
					&& let Some(p) = this.end_pan(MouseButton::Left)
					&& f32::from((p.x - event.position.x).abs() + (p.y - event.position.y).abs())
						< 5.
				{
					cx.stop_propagation();
					this.activate_tile(i, Selection::exact(object), event.click_count == 2, cx);
				}
				cx.notify();
			}),
		)
}
fn short_owner(text: &str) -> &str {
	text.split_once(" · ").map_or(text, |(person, _)| person)
}
impl Editor {
	fn brush_hit(&self, p: Point<Pixels>) -> Option<Hit> {
		let i = self.tile_at(p)?;
		let world = self.view.as_ref()?.world.as_ref()?;
		let (x, y) = self.camera.screen(world.center(i));
		Some(Hit::snap(
			i,
			(f32::from(p.x) - x) / self.camera.zoom,
			(f32::from(p.y) - self.camera.top - y) / self.camera.zoom,
		))
	}
	fn extend_stroke(&mut self, hit: Hit) {
		self.tools.hit = Some(hit);
		if self.tools.selecting {
			self.select_region(self.tools.anchor.unwrap(), hit.tile);
		} else if let Some(stroke) = &mut self.tools.stroke {
			let grid = layout::Grid::from(self.view.as_ref().unwrap().document.data());
			stroke.add(grid, hit);
			self.hover = Some(hit.tile);
		}
	}
	fn tile_at(&self, position: Point<Pixels>) -> Option<usize> {
		self.camera
			.hit(self.view.as_ref()?.world.as_ref()?, position)
	}

	// Sprites overlap neighboring diamonds. Test the painted pixels from
	// front to back so a flag or head selects the same unit as its label.
	fn map_hit(&self, position: Point<Pixels>) -> Option<(usize, Option<Object>)> {
		let world = self.view.as_ref()?.world.as_ref()?;
		let cam = self.camera;
		let (ox, oy) = cam.origin();
		let u = (f32::from(position.x) - ox) / cam.zoom;
		let v = (f32::from(position.y) - cam.top - oy) / cam.zoom;
		let x = (u / 64.).floor() as i32 - 1;
		let y = (v / 32.).floor() as i32 - 1;
		for by in (y - 3..=y + 5).rev() {
			for bx in (x - 2..=x + 3).rev() {
				let Some(tile) = world.index(bx, by) else {
					continue;
				};
				let c = &world.cells[tile];
				let (a, b) = world.center(tile);
				let town = visible_layers(self.preferences.options.layers) & TOWNS != 0
					&& c.city.is_some();
				if visible_layers(self.preferences.options.layers) & UNITS != 0
					&& let Some(unit) = c.units.first()
					&& let Some(sprite) = &unit.sprite
					&& sprite.contains(u - a - if town { 19. } else { 0. }, v - b)
				{
					return Some((
						tile,
						Some(Object {
							tag: b"UNIT",
							id: unit.id,
						}),
					));
				}
				if town
					&& let Some(city) = world.city(c)
					&& city.sprite.contains(u - a, v - b)
				{
					return Some((
						tile,
						Some(Object {
							tag: b"CITY",
							id: city.id.0,
						}),
					));
				}
			}
		}
		let i = self.tile_at(position)?;
		let cell = &world.cells[i];
		let layers = visible_layers(self.preferences.options.layers);
		let start = cell.start_object().filter(|_| layers & SIGNS != 0);
		let structure = cell.structure.filter(|_| layers & WORKS != 0);
		Some((i, start.or(structure)))
	}
	pub fn show_tile_menu(
		&mut self,
		tile: usize,
		selection: Selection,
		pointer: Option<Point<Pixels>>,
		cx: &mut Context<Self>,
	) {
		self.select_tile(Some(tile), selection);
		let Some(world) = self.view.as_ref().and_then(|v| v.world.as_ref()) else {
			return;
		};
		let position = pointer
			.or_else(|| self.inspector_position(&world.cells[tile], self.selected_object()))
			.unwrap_or_else(|| {
				let center = world.center(tile);
				self.camera.reveal(center);
				let (x, y) = self.camera.screen(center);
				point(px(x), px(self.camera.top + y))
			});
		if !self.tools.region.contains(&tile) {
			self.tools.deselect();
		}
		if pointer.is_some() {
			self.tools.pane = Pane::Map;
		}
		self.show_menu(Menu::Context(position), pointer.is_none().then_some(0), cx);
	}

	pub fn map(
		&self,
		world: &World,
		doc: &Document,
		window: &Window,
		cx: &mut Context<Self>,
	) -> impl IntoElement {
		let cam = self.camera;
		let zoom = cam.zoom;
		let modifiers = window.modifiers();
		let pan = modifiers.secondary(cx);
		let layers = visible_layers(self.preferences.options.layers);
		let selected = self.selected;
		let mut preview = BrushPreview {
			area: self.tools.region.clone(),
			trace: None,
			fog: None,
		};
		if let Mode::Paint(mut brush) = self.tools.mode {
			if brush.kind == Kind::Fog {
				preview.fog = Some(doc.data().clone());
			}
			if let Some(trace) = &self.tools.stroke {
				preview.trace = Some(trace.clone());
			} else if !pan
				&& let Some(hit) = self.tools.hit
				&& Some(hit.tile) == self.hover
			{
				if modifiers.shift {
					brush.reverse();
				}
				let mut stroke = Stroke::new(brush);
				stroke.add(layout::Grid::from(doc.data()), hit);
				preview.trace = Some(stroke);
			}
		}
		let mut visible = Vec::new();
		let (ox, oy) = cam.origin();
		let rows = ((-oy / zoom / 32.) as i32 - 5).max(0)
			..(((cam.height - oy) / zoom / 32.) as i32 + 5).min(world.height);
		let cols = ((-ox / zoom / 64.) as i32 - 3).max(0)
			..(((cam.width - ox) / zoom / 64.) as i32 + 3).min(world.width);
		for y in rows {
			for x in cols.clone() {
				if let Some(i) = world.index(x, y) {
					let (a, b) = cam.screen(world.center(i));
					visible.push((i, a, b));
				}
			}
		}
		// At overview scales the span of a single name can cover several
		// cities. Keep dots below the labels and the selection on top.
		let mut markers = Vec::new();
		let mut labels = labels::Labels::default();
		for &(i, x, y) in &visible {
			let chosen = selected == Some(i);
			let cell = &world.cells[i];
			let detail = zoom >= 0.58 || selected == Some(i);
			let town = layers & TOWNS != 0 && cell.city.is_some();
			let units = layers & UNITS != 0 && !cell.units.is_empty();
			let visible_start = cell.start.as_ref().filter(|_| layers & SIGNS != 0);
			let start = visible_start.filter(|_| detail || zoom >= 0.25 && !town);
			if let Some(marker) = visible_start
				&& start.is_none()
			{
				let label =
					tile_label(self.tools.mode, i, Some(marker.object), cx).bg(rgba(0x12191df5));
				markers.push(
					start_label(label, marker, cx)
						.absolute()
						.left(px(x.round() - 6.))
						.top(px(y.round() - if town || units { 17. } else { 6. }))
						.size(px(12.))
						.justify_center()
						.rounded(px(3.))
						.text_size(px(13.))
						.line_height(px(12.))
						.font_weight(FontWeight::BOLD)
						.child("×"),
				);
			}
			let unit = units.then(|| Object {
				tag: b"UNIT",
				id: cell.units[0].id,
			});
			let owners = layers & OWNERS != 0 && detail;
			let caption = units && detail && (owners || layers & COUNTS != 0);
			let structure = cell.structure.filter(|_| owners && layers & WORKS != 0);
			let resource = layers & GOODS != 0 && cell.resource.is_some();
			if cell.missing_icon
				&& resource
				&& detail
				&& let Some(name) = &cell.resource
			{
				labels.add(
					labels::Kind::Resource,
					chosen,
					x,
					y - 8.,
					tile_label(self.tools.mode, i, None, cx)
						.px(px(4.))
						.rounded(px(3.))
						.bg(rgba(0x151b20df))
						.text_size(px(11.))
						.text_color(rgb(TEXT))
						.child(div().truncate().child(name.clone())),
				);
			}
			if layers & COORDINATES != 0 && detail {
				let (a, b) = world.coords(i);
				// Food, shields, and resource icons occupy the center of the diamond.
				// Keep the coordinates together in rows even on tiles without an icon.
				let above = if zoom >= 0.58 {
					16. + zoom * if resource { 16. } else { 11. }
				} else if start.is_some() || town || units || structure.is_some() {
					25.
				} else {
					7.
				};
				labels.add(
					labels::Kind::Coordinates,
					chosen,
					x,
					y - above,
					tile_label(self.tools.mode, i, None, cx)
						.text_size(px(10.))
						.line_height(px(14.))
						.rounded(px(3.))
						.bg(rgba(0x111921df))
						.px(px(3.))
						.child(format!("{a}, {b}")),
				);
			}
			let objects = start.is_some() || caption || structure.is_some();
			let mut city_top = y + 15. * zoom;
			if city_top + if objects { 41. } else { 20. } > cam.height - 3. && y < cam.height {
				city_top = y - 28. * zoom - if objects { 44. } else { 23. };
			}
			if objects {
				let first = if let Some(start) = start {
					Some(start.object)
				} else if caption {
					unit
				} else {
					structure
				};
				let mut label = tile_label(self.tools.mode, i, first, cx)
					.h(px(18.))
					.rounded(px(3.))
					.bg(rgba(0x12191df5))
					.text_size(px(11.))
					.line_height(px(16.))
					.whitespace_nowrap()
					.font_weight(FontWeight::SEMIBOLD)
					.when(start.is_none(), |b| b.pl(px(5.)))
					.when(caption || structure.is_some(), |b| b.pr(px(5.)))
					.gap(px(4.))
					.shadow_sm();
				if let Some(start) = start {
					let badge = tile_label(self.tools.mode, i, Some(start.object), cx);
					label = label.child(
						start_label(badge, start, cx)
							.h_full()
							.rounded(px(3.))
							.px(px(5.))
							.min_w_0()
							.child(div().truncate().child(if owners {
								format!("Start · {}", short_owner(&start.owner))
							} else {
								"Start".into()
							})),
					);
				}
				if caption {
					let count = cell.units.len();
					let mut text = if layers & COUNTS == 0 {
						String::new()
					} else if count == 1 {
						"1 unit".to_string()
					} else {
						format!("{count} units")
					};
					if owners {
						if !text.is_empty() {
							text.push_str(" · ");
						}
						text.push_str(short_owner(&cell.units[0].owner));
						if cell.units[1..]
							.iter()
							.any(|u| u.owner != cell.units[0].owner)
						{
							text.push_str(" + others");
						}
					}
					label = label.when(start.is_some(), |b| b.child("·")).child(
						tile_label(self.tools.mode, i, unit, cx)
							.min_w_0()
							.child(div().truncate().child(text)),
					);
				}
				if let Some(object) = structure {
					let catalog = self.view.as_ref().unwrap().catalog();
					let name = object.owner(doc.data()).label(&catalog);
					label = label
						.when(start.is_some() || caption, |b| b.child("·"))
						.child(
							tile_label(self.tools.mode, i, Some(object), cx)
								.min_w_0()
								.child(div().truncate().child(short_owner(&name).to_string())),
						);
				}
				let top = if town && (layers & NAMES != 0 || owners) {
					city_top + 23.
				} else if town || units {
					let mut offset = -28;
					if town && let Some(city) = world.city(cell) {
						offset = offset.min(city.sprite.visible_top);
					}
					if units && let Some(sprite) = &cell.units[0].sprite {
						offset = offset.min(sprite.visible_top);
					}
					y + offset as f32 * zoom - 20.
				} else if resource && zoom >= 0.58 {
					y + (16. * zoom).max(10.)
				} else {
					y - 9.
				};
				labels.add(labels::Kind::Objects, chosen, x, top, label);
			}
			if units && !detail && !town {
				markers.push(
					tile_label(self.tools.mode, i, unit, cx)
						.absolute()
						.left(px(x - 3.))
						.top(px(y - 3.))
						.child(dot(cell.units[0].color, 6.)),
				);
			}
			if layers & TOWNS != 0
				&& let Some(city) = world.city(cell)
			{
				let target = tile_label(
					self.tools.mode,
					i,
					Some(Object {
						tag: b"CITY",
						id: city.id.0,
					}),
					cx,
				);
				if layers & NAMES != 0 && (detail || city.capital && zoom >= 0.3) || owners {
					let label = target
						.h(px(20.))
						.rounded(px(4.))
						.bg(rgba(0x131a20f2))
						.shadow_md()
						.border_1()
						.border_color(if selected == Some(i) {
							rgb(accent(cx))
						} else {
							rgb(0x151b20)
						})
						.gap(px(5.))
						.pr(px(6.))
						.text_size(px(12.))
						.line_height(px(16.))
						.font_weight(FontWeight::SEMIBOLD)
						.whitespace_nowrap()
						.child(
							row()
								.h_full()
								.rounded_l(px(3.))
								.min_w(px(19.))
								.flex_none()
								.px(px(3.))
								.justify_center()
								.text_color(rgb(ink(city.color)))
								.bg(rgb(city.color))
								.child(city.size.to_string()),
						)
						.when(city.capital, |b| b.child(icon("star", 13., TEXT)))
						.when(layers & NAMES != 0, |b| {
							b.child(div().truncate().child(
								if doc.data().name(city.id).automatic() {
									"Auto".into()
								} else {
									doc.city_label(city.id)
								},
							))
						})
						.when(owners, |b| {
							b.when(layers & NAMES != 0, |c| c.child("·")).child(
								div()
									.min_w_0()
									.truncate()
									.child(short_owner(&city.owner).to_owned()),
							)
						});
					labels.add(labels::Kind::City, chosen, x, city_top, label);
				} else {
					markers.push(
						target
							.absolute()
							.left(px(x - 4.5))
							.top(px(y - 4.5))
							.child(dot(city.color, 9.)),
					);
				}
			}
		}
		div()
			.relative()
			.flex_1()
			.min_w_0()
			.h_full()
			.overflow_hidden()
			.bg(rgb(0x0d151c))
			.cursor(if self.drag.is_some() {
				CursorStyle::ClosedHand
			} else if pan || self.tools.mode == Mode::Select {
				CursorStyle::OpenHand
			} else {
				CursorStyle::Crosshair
			})
			.child(map_canvas(
				world.clone(),
				cam,
				layers,
				selected.map(|i| {
					let color = world.cells[i]
						.selected_start_color(self.selected_object())
						.filter(|_| layers & SIGNS != 0)
						.unwrap_or_else(|| accent(cx));
					(i, color)
				}),
				self.hover,
				visible,
				preview,
			))
			.children(markers)
			.child(labels)
			.on_mouse_up(
				MouseButton::Right,
				cx.listener(|v, event: &MouseUpEvent, _, cx| {
					if let Some((i, object)) = v.map_hit(event.position) {
						v.show_tile_menu(i, Selection::exact(object), Some(event.position), cx);
					}
				}),
			)
			.on_mouse_down(
				MouseButton::Middle,
				cx.listener(|this, event: &MouseDownEvent, _, cx| {
					this.tools.pane = Pane::Map;
					this.drag = Some((event.button, event.position, this.camera));
					cx.notify();
				}),
			)
			.on_mouse_up(MouseButton::Middle, cx.listener(Self::end_middle_pan))
			.on_mouse_up_out(MouseButton::Middle, cx.listener(Self::end_middle_pan))
			.on_mouse_down(
				MouseButton::Left,
				cx.listener(|this, event: &MouseDownEvent, _, cx| {
					this.tools.pane = Pane::Map;
					if let Some(hit) = this.brush_hit(event.position)
						&& !event.modifiers.secondary(cx)
					{
						if let Mode::Paint(mut brush) = this.tools.mode {
							this.tools.deselect();
							if event.modifiers.shift {
								brush.reverse();
							}
							this.tools.stroke = Some(Stroke::new(brush));
							this.extend_stroke(hit);
							cx.notify();
							return;
						}
						if this.tools.mode == Mode::Select && event.modifiers.shift {
							this.tools.selecting = true;
							this.tools.anchor = Some(hit.tile);
							this.extend_stroke(hit);
							cx.notify();
							return;
						}
					}
					this.drag = Some((event.button, event.position, this.camera));
					cx.notify();
				}),
			)
			.on_mouse_move(cx.listener(|this, event: &MouseMoveEvent, _, cx| {
				if (this.tools.selecting || this.tools.stroke.is_some())
					&& event.pressed_button == Some(MouseButton::Left)
				{
					if let Some(hit) = this.brush_hit(event.position) {
						this.extend_stroke(hit);
						cx.notify();
					}
				} else if let Some((button, p, c)) = this.drag
					&& event.pressed_button == Some(button)
				{
					this.camera.x = c.x - f32::from(event.position.x - p.x) / c.zoom;
					this.camera.y = c.y - f32::from(event.position.y - p.y) / c.zoom;
					this.hover = None;
					cx.notify();
				} else {
					let tile = if this.tools.mode == Mode::Select {
						this.map_hit(event.position).map(|p| p.0)
					} else {
						this.tile_at(event.position)
					};
					let hit = this.brush_hit(event.position);
					if tile != this.hover || hit != this.tools.hit {
						this.tools.hit = hit;
						this.hover = tile;
						cx.notify();
					}
				}
			}))
			.on_mouse_up(
				MouseButton::Left,
				cx.listener(|this, event: &MouseUpEvent, _, cx| {
					if this.tools.selecting || this.tools.stroke.is_some() {
						if let Some(hit) = this.brush_hit(event.position) {
							this.extend_stroke(hit);
						}
						this.tools.selecting = false;
						if let Some(stroke) = this.tools.stroke.take() {
							this.select_tile(this.tools.hit.map(|h| h.tile), Selection::Tile);
							this.paint_stroke(stroke);
						}
					} else if let Some(p) = this.end_pan(MouseButton::Left)
						&& !event.modifiers.secondary(cx)
						&& f32::from(
							(p.x - event.position.x).abs() + (p.y - event.position.y).abs(),
						) < 5.
					{
						let hit = if this.tools.mode == Mode::Select {
							this.map_hit(event.position)
						} else {
							this.tile_at(event.position).map(|i| (i, None))
						};
						if let Some((tile, object)) = hit {
							this.activate_tile(
								tile,
								Selection::exact(object),
								event.click_count == 2,
								cx,
							);
						} else {
							this.tools.deselect();
							this.select_tile(None, Selection::Automatic);
						}
					}
					cx.notify();
				}),
			)
			.on_mouse_up_out(
				MouseButton::Left,
				cx.listener(|this, _, _, cx| {
					this.end_pan(MouseButton::Left);
					this.tools.stroke = None;
					this.tools.selecting = false;
					cx.notify();
				}),
			)
			.on_mouse_exit(cx.listener(|this, _, _, cx| {
				this.hover = None;
				cx.notify();
			}))
			.on_scroll(cx.listener(|this, event: &ScrollEvent, _, cx| {
				let delta = f32::from(event.delta.pixel_delta(px(40.)).y);
				if delta != 0. {
					this.zoom(
						delta > 0.,
						Some((
							event.position.x.into(),
							f32::from(event.position.y) - this.camera.top,
						)),
					);
					cx.notify();
				}
			}))
	}
	pub fn minimap(&self, m: &World, cx: &mut Context<Self>) -> impl IntoElement {
		let cam = self.camera;
		let mw = m.width as f32 * 64.;
		let mh = m.height as f32 * 32.;
		let max_height = ((cam.height - 355.) * 0.52).clamp(74., 166.);
		let scale = ((PANEL - 32.) / mw).min(max_height / mh);
		let (width, height) = ((mw * scale).round(), (mh * scale).round());
		let mini = m.terrain.mini.clone();
		let mode = self.view.as_ref().unwrap().overview;
		let overlay = m.territory.overlay(m, mode);
		let focused = self.tools.pane == Pane::Mini;
		let show_cities = !matches!(mode, Overview::Owner(_));
		let world = m.clone();
		let bounds = self.mini.clone();
		row().w_full().justify_center().py(px(12.)).child(
			div()
				.relative()
				.w(px(width))
				.h(px(height))
				.cursor(CursorStyle::Crosshair)
				.bg(rgb(0x324a54))
				.on_mouse_up(
					MouseButton::Right,
					cx.listener(|v, event: &MouseUpEvent, _, cx| {
						v.show_menu(Menu::Mini(event.position), None, cx);
					}),
				)
				.overflow_hidden()
				.child(
					canvas(
						|_, _, _| (),
						move |b, _, window, cx| {
							bounds.set(b);
							paint(window, b, &mini);
							if let Some(overlay) = &overlay {
								paint(window, b, overlay);
							}
							for &(tile, id) in world.city_tiles.iter().filter(|_| show_cities) {
								let (x, y) = world.center(tile);
								let x = ((x - 32.) * scale).round();
								let y = ((y - 16.) * scale).round();
								let color = world.cities[id.0].color;
								window.paint_quad(gpui::fill(
									rect(b.origin, x - 1.5, y - 1.5, 3., 3.),
									rgb(0x14171a),
								));
								window.paint_quad(gpui::fill(
									rect(b.origin, x - 1., y - 1., 2., 2.),
									rgb(color),
								));
							}
							if show_cities {
								for &tile in &world.territory.starts {
									let (x, y) = world.center(tile);
									let x = ((x - 32.) * scale).round();
									let y = ((y - 16.) * scale).round();
									let color =
										world.cells[tile].start.as_ref().and_then(|s| s.color);
									let stroke = color.map_or(0x12171e, ink);
									for (width, color) in
										[(3., color.unwrap_or(TEXT)), (1., stroke)]
									{
										let mut mark = PathBuilder::stroke(px(width));
										for sign in [-1., 1.] {
											mark.move_to(
												b.origin + point(px(x - 2.), px(y - 2. * sign)),
											);
											mark.line_to(
												b.origin + point(px(x + 2.), px(y + 2. * sign)),
											);
										}
										if let Ok(path) = mark.build() {
											window.paint_path(path, rgb(color));
										}
									}
								}
							} else {
								for tile in world.territory.highlights(mode) {
									let (x, y) = world.center(tile);
									let x = ((x - 32.) * scale).round();
									let y = ((y - 16.) * scale).round();
									window.paint_quad(gpui::fill(
										rect(b.origin, x - 1.5, y - 1.5, 3., 3.),
										rgb(TEXT),
									));
								}
							}
							if focused {
								window.paint_quad(outline(
									b,
									rgb(accent(cx)),
									BorderStyle::default(),
								));
							}
							let w = (cam.width / cam.zoom * scale).min(width);
							let h = (cam.height / cam.zoom * scale).min(height);
							let x = ((cam.x - 32.) * scale - w / 2.).clamp(0., width - w);
							let y = ((cam.y - 16.) * scale - h / 2.).clamp(0., height - h);
							window.paint_quad(outline(
								rect(b.origin, x - 1., y - 1., w + 2., h + 2.),
								rgb(0x14191c),
								BorderStyle::default(),
							));
							window.paint_quad(outline(
								rect(b.origin, x, y, w, h),
								rgb(TEXT),
								BorderStyle::default(),
							));
						},
					)
					.size_full(),
				)
				.on_mouse_down(
					MouseButton::Left,
					cx.listener(move |this, event: &MouseDownEvent, _, cx| {
						this.tools.pane = Pane::Mini;
						let p = event.position - this.mini.get().origin;
						this.camera.x = 32. + f32::from(p.x) / scale;
						this.camera.y = 16. + f32::from(p.y) / scale;
						cx.notify();
					}),
				)
				.on_scroll(cx.listener(|this, event: &ScrollEvent, _, cx| {
					let delta = event.delta.pixel_delta(px(40.));
					let (x, y) = (f32::from(delta.x), f32::from(delta.y));
					if event.modifiers.shift {
						this.camera.x -= y / this.camera.zoom;
					} else {
						this.camera.x -= x / this.camera.zoom;
						this.camera.y -= y / this.camera.zoom;
					}
					cx.notify();
				}))
				.on_mouse_move(cx.listener(move |this, event: &MouseMoveEvent, _, cx| {
					if this.tools.pane == Pane::Mini
						&& event.pressed_button == Some(MouseButton::Left)
					{
						let p = event.position - this.mini.get().origin;
						this.camera.x = 32. + f32::from(p.x) / scale;
						this.camera.y = 16. + f32::from(p.y) / scale;
						cx.notify();
					}
				})),
		)
	}
}

#[test]
fn overview_grid_draws_each_tile_edge_once() {
	use std::collections::BTreeSet;
	for (w, h) in [(2, 2), (6, 12), (16, 8), (362, 362)] {
		let mut edges = BTreeSet::new();
		for y in 0..h {
			for x in (y % 2..w).step_by(2) {
				edges.insert((x, y + 1, x + 1, y));
				edges.insert((x, y + 1, x + 1, y + 2));
				edges.insert((x + 1, y, x + 2, y + 1));
				edges.insert((x + 1, y + 2, x + 2, y + 1));
			}
		}
		grid_lines(w, h, |x, y, u, v| {
			let dy = (v - y).signum();
			assert_eq!(u - x, (v - y).abs());
			for a in x..u {
				let b = y + dy * (a - x);
				assert!(edges.remove(&(a, b, a + 1, b + dy)));
			}
		});
		assert!(edges.is_empty());
	}
}
