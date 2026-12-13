//! The credits' screen.

use civ3_base::{F32, FixedString};
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::CreditsEntry`, 0xb0 bytes: an entry of the credits, two lines
/// and a picture, a list of the heap. Its destructor (0x004f7650) is its
/// sprite's.
#[derive(Clone, Debug, Default)]
pub struct CreditsEntry {
	/// 0x00
	pub first_line: FixedString<0x40>,
	/// 0x40
	pub second_line: FixedString<0x40>,
	/// 0x80
	pub sprite: Sprite,
	/// 0xac
	pub next: Option<Box<CreditsEntry>>,
}

/// `civ3::Credits` (vtable credits_vtable, 0x0066ba10; its surface's
/// credits_part_vtable, 0x0066b9fc), 0x23f8 bytes. Its constructor
/// (`screens::screen_statics`) is its members' and sets its lines; its
/// destructor (0x004f8b20) resets its form, then its members' destructors
/// run, the last first.
#[derive(Clone, Debug)]
pub struct Credits {
	pub form: GraphicWindow,
	/// 0x0574, background and "$bink"/"$mss" logos, sprites of the heap
	pub sprites: [Option<SpriteRef>; 4],
	/// 0x0584, timeGetTime of last tick
	pub ticked: u32,
	/// 0x0588, timeGetTime of last fade step
	pub step_time: u32,
	/// 0x058c, 0..4
	pub stage: i32,
	/// 0x0590, fade alpha
	pub alpha: F32,
	/// 0x0594
	pub done: u8,
	pub pad0a: [u8; 0x598 - 0x595],
	/// 0x0598
	pub entries: Option<Box<CreditsEntry>>,
	/// 0x059c
	pub exit_button: Embedded<FlatButton>,
	/// 0x0c70, scroll offset in pixels (initial 0x54)
	pub scrolled: i32,
	/// 0x0c74, number of lines in stack
	pub count: i32,
	/// 0x0c78, heap-allocated credit lines
	pub stack: Box<[Option<Vec<u8>>; 0x200]>,
	pub pad1: [u8; 0x1488 - 0x1478],
	/// 0x1488
	pub line_height: i32,
	/// 0x148c
	pub max_line_width: i32,
	/// 0x1490, timeGetTime when current stage began
	pub started: u32,
	/// 0x1494
	pub entry_shown: i32,
	/// 0x1498, scroll background
	pub scroll_background: Held<Sprite>,
	/// 0x14c4
	pub unused_form: Embedded<GraphicWindow>,
	/// 0x1a38
	pub scroll_font: Option<FontRef>,
	/// 0x1a3c
	pub unused_surface: Held<Buffer>,
	/// 0x1cf4
	pub unused_button: Embedded<FlatButton>,
	/// 0x23c8
	pub timer: EngineTimer,
}

impl Credits {
	pub const SIZE: u32 = 0x23f8;
}

impl WindowClass for Credits {
	const CLASS: ClassId = ClassId::Credits;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let exit_button = windows.make::<FlatButton>(es);
		let unused_form = windows.make::<GraphicWindow>(es);
		let unused_button = windows.make::<FlatButton>(es);
		Self {
			form: GraphicWindow::zeroed(windows, es),
			sprites: [None; 4],
			ticked: 0,
			step_time: 0,
			stage: 0,
			alpha: F32::new(0.0),
			done: 0,
			pad0a: [0; 0x598 - 0x595],
			entries: None,
			exit_button,
			scrolled: 0,
			count: 0,
			stack: Box::new(std::array::from_fn(|_| None)),
			pad1: [0; 0x1488 - 0x1478],
			line_height: 0,
			max_line_width: 0,
			started: 0,
			entry_shown: 0,
			scroll_background: Held(es.sprites.insert(Sprite::default())),
			unused_form,
			scroll_font: None,
			unused_surface: Held(es.surfaces.insert(Buffer::default())),
			unused_button,
			timer: EngineTimer::default(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([
			self.exit_button.id,
			self.unused_form.id,
			self.unused_button.id,
		]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.sprites.remove(self.scroll_background.0);
		es.surfaces.remove(self.unused_surface.0);
	}
}
