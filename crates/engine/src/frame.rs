//! The corners, tiled edges and backing surface of an engine frame.

use civ3_base::{Fields, Handle};

use crate::flc::SpriteRef;
use crate::pcx::BufferRef;

#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct SurfaceFrame {
	#[hash(skip)]
	pub corners: [Option<SpriteRef>; 4],
	#[hash(skip)]
	pub horizontal: [Option<SpriteRef>; 2],
	#[hash(skip)]
	pub vertical: [Option<SpriteRef>; 2],
	#[hash(skip)]
	pub background: Option<BufferRef>,
	pub key: u32,
}
pub type SurfaceFrameRef = Handle<SurfaceFrame>;
