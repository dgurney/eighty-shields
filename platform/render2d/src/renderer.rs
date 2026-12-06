use std::cell::Cell;
use std::sync::{LazyLock, Mutex, MutexGuard};

use civ3_core::log::fatal;

use crate::Handles;
use crate::fonts::Fonts;
use crate::lines::Pen;
use crate::present::Waiting;
use crate::surfaces::Surface;

pub(crate) struct Renderer {
	pub surfaces: Handles<Surface>,
	pub fonts: Fonts,
	pub pens: Handles<Pen>,
	pub waiting: Waiting,
}

static RENDERER: LazyLock<Mutex<Renderer>> = LazyLock::new(|| {
	Mutex::new(Renderer {
		surfaces: Handles::new(0x04010000),
		fonts: Fonts::new(),
		pens: Handles::new(0x00010000),
		waiting: Waiting::default(),
	})
});

thread_local! {
	// A surface's pixels are lent to a closure (surface::with_pixels).
	static LENDING: Cell<bool> = const { Cell::new(false) };
}

// The renderer, for one call. A call made from inside a closure that borrows
// a surface's pixels would wait on itself, so it ends the game instead.
pub(crate) fn renderer() -> MutexGuard<'static, Renderer> {
	if LENDING.get() {
		fatal(format_args!(
			"render2d: called while a surface's pixels are borrowed"
		));
	}
	RENDERER.lock().unwrap()
}

// The renderer while `lend` runs with what it borrows of it.
pub(crate) fn lending<T>(lend: impl FnOnce(&mut Renderer) -> T) -> T {
	let mut renderer = renderer();
	LENDING.set(true);
	struct Lent;
	impl Drop for Lent {
		fn drop(&mut self) {
			LENDING.set(false);
		}
	}
	let _lent = Lent;
	lend(&mut renderer)
}
