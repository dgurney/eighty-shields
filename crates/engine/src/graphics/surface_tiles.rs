//! A surface's area tiled with another surface or a sprite, with the
//! original's clipping and phase.

use civ3_jgl::graphsy::Graphsy;

use crate::flc::Sprite;
use crate::graphics::drawing::{as_holder, jgl_and_global};
use crate::pcx::{Clip, JglSurface, Surface, SurfaceOwner};
use crate::state::EngineState;

/// What the tiler draws with: a surface copied, or masked by its key, or
/// a sprite drawn, which the original passes in the source's argument.
enum Pattern<'a> {
	Copied(Option<&'a Surface>),
	Masked(Option<&'a Surface>, u32),
	Sprite(Option<&'a mut Sprite>),
}

/// What the tiler reaches the engine's state through: the state, or the
/// game's context, which a sprite's draws take (a deferred file's makes a
/// surface).
enum Reach<'a> {
	State(&'a mut EngineState),
	Owner(&'a mut dyn SurfaceOwner),
}

impl Reach<'_> {
	fn es(&mut self) -> &mut EngineState {
		match self {
			Reach::State(es) => es,
			Reach::Owner(owner) => owner.es(),
		}
	}
}

/// The tiler the three share.
fn tile(
	dest: &mut Surface,
	mut reach: Reach<'_>,
	mut pattern: Pattern<'_>,
	ox: i32,
	oy: i32,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
) -> u32 {
	let Some(graphics) = dest.jgl_surface else {
		return 7;
	};
	let es = reach.es();
	if let Pattern::Sprite(..) = pattern
		&& es.jgl.is_some()
	{
		Graphsy::set_sprite_scale(&mut es.jgl_state, 1, 1, 1);
	}
	let mut old = Clip::default();
	es.jgl_state.surfaces[graphics].get_clip(&mut old);
	let right = x + width;
	let bottom = y + height;
	let area = Clip {
		left: x,
		top: y,
		right,
		bottom,
	}
	.intersect(old);
	if area.empty() {
		return 0;
	}
	dest.set_clip(es, Some(&area));
	let (sw, sh) = match &pattern {
		Pattern::Sprite(sprite) => {
			let sprite = sprite.as_deref().expect("a tiling sprite is given");
			(sprite.width, sprite.height)
		}
		Pattern::Copied(source) | Pattern::Masked(source, _) => {
			let source = source.expect("a tiling surface is given");
			match source.jgl_surface {
				Some(s) => {
					let s = &es.jgl_state.surfaces[s];
					(s.get_width() as i32, s.get_height() as i32)
				}
				None => (0, 0),
			}
		}
	};
	// A zero-size pattern leaves the narrowed clip installed in the
	// original.
	if sw == 0 || sh == 0 {
		return 0;
	}
	let mut columns = width / sw;
	let mut rows = height / sh;
	if columns * sw < width {
		columns += 1;
	}
	if rows * sh < height {
		rows += 1;
	}
	let first_x = x - ox % sw;
	let mut cy = y - oy % sh;
	if columns * sw + first_x < right {
		columns += 1;
	}
	if rows * sh + cy < bottom {
		rows += 1;
	}
	for _ in 0..rows {
		let mut cx = first_x;
		for _ in 0..columns {
			match &mut pattern {
				Pattern::Sprite(sprite) => {
					let sprite = sprite.as_deref_mut().expect("a tiling sprite is given");
					let Reach::Owner(owner) = &mut reach else {
						unreachable!("a sprite's tiling is given the game's context")
					};
					sprite.draw(&mut **owner, Some(&*dest), cx as u32, cy as u32, None);
				}
				Pattern::Masked(source, key) => {
					let source = source.expect("a tiling surface is given");
					let from = source
						.jgl_surface
						.expect("a tiling surface has its jgl surface");
					let (jgl, mut global) = jgl_and_global(reach.es());
					JglSurface::copy_masked_area(
						jgl,
						from,
						graphics,
						0,
						0,
						cx as u32,
						cy as u32,
						sw as u32,
						sh as u32,
						*key,
						as_holder(&mut global),
					);
				}
				Pattern::Copied(source) => {
					let source = source.expect("a tiling surface is given");
					source.copy_area(
						reach.es(),
						Some(&*dest),
						0,
						0,
						cx as u32,
						cy as u32,
						sw as u32,
						sh as u32,
					);
				}
			}
			cx += sw;
		}
		cy += sh;
	}
	dest.set_clip(reach.es(), Some(&old));
	0
}

impl Surface {
	/// Its area at (x, y), `width` by `height`, tiled with `source` from
	/// (origin_x, origin_y), but where `source` has `key`.
	pub fn tile_masked(
		&mut self,
		es: &mut EngineState,
		source: Option<&Surface>,
		origin_x: u32,
		origin_y: u32,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		key: u32,
	) -> u32 {
		tile(
			self,
			Reach::State(es),
			Pattern::Masked(source, key),
			origin_x as i32,
			origin_y as i32,
			x as i32,
			y as i32,
			width as i32,
			height as i32,
		)
	}

	pub fn tile(
		&mut self,
		es: &mut EngineState,
		source: Option<&Surface>,
		origin_x: u32,
		origin_y: u32,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
	) -> u32 {
		tile(
			self,
			Reach::State(es),
			Pattern::Copied(source),
			origin_x as i32,
			origin_y as i32,
			x as i32,
			y as i32,
			width as i32,
			height as i32,
		)
	}

	/// As `tile`, of a sprite, at the sprites' scale of 1, whose deferred
	/// file the draws may read through `owner`.
	pub fn tile_sprite(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		source: Option<&mut Sprite>,
		origin_x: u32,
		origin_y: u32,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
	) -> u32 {
		tile(
			self,
			Reach::Owner(owner),
			Pattern::Sprite(source),
			origin_x as i32,
			origin_y as i32,
			x as i32,
			y as i32,
			width as i32,
			height as i32,
		)
	}
}
