//! Device idiom and long-press feedback, both read on the main thread.

pub fn is_phone() -> bool {
	os::is_phone()
}

pub fn long_press() {
	os::long_press();
}

#[cfg(target_os = "ios")]
#[allow(unsafe_code)]
mod os {
	use std::ffi::{CStr, c_void};
	use std::sync::OnceLock;

	type Object = *mut c_void;
	type Selector = *mut c_void;

	// UIKit has the generator's class, which the runtime finds by name.
	#[link(name = "UIKit", kind = "framework")]
	unsafe extern "C" {}

	#[link(name = "objc")]
	unsafe extern "C" {
		fn objc_getClass(name: *const std::ffi::c_char) -> Object;
		fn sel_registerName(name: *const std::ffi::c_char) -> Selector;
		fn objc_msgSend();
	}

	// UIKit's generator, made once and kept for the process.
	struct Generator(Object);

	// SAFETY: UIKit is used on the main thread only, where the touch events
	// that tap are handled.
	unsafe impl Send for Generator {}
	unsafe impl Sync for Generator {}

	fn selector(name: &CStr) -> Selector {
		// SAFETY: the runtime registers or finds the NUL-terminated name.
		unsafe { sel_registerName(name.as_ptr()) }
	}

	pub(super) fn is_phone() -> bool {
		// SAFETY: [UIDevice currentDevice] returns an object, whose
		// userInterfaceIdiom is an NSInteger. UIUserInterfaceIdiomPhone is 0.
		unsafe {
			let send = objc_msgSend as unsafe extern "C" fn();
			let current: unsafe extern "C" fn(Object, Selector) -> Object =
				std::mem::transmute(send);
			let idiom: unsafe extern "C" fn(Object, Selector) -> isize = std::mem::transmute(send);
			let device = current(
				objc_getClass(c"UIDevice".as_ptr()),
				selector(c"currentDevice"),
			);
			idiom(device, selector(c"userInterfaceIdiom")) == 0
		}
	}

	pub(super) fn long_press() {
		static GENERATOR: OnceLock<Generator> = OnceLock::new();
		// objc_msgSend is called through the type of each message, as the
		// runtime requires on ARM64.
		let send = objc_msgSend as unsafe extern "C" fn();
		let generator = GENERATOR.get_or_init(|| {
			// SAFETY: [[UIImpactFeedbackGenerator alloc]
			// initWithStyle:UIImpactFeedbackStyleMedium], each message with
			// its own signature.
			unsafe {
				let alloc: unsafe extern "C" fn(Object, Selector) -> Object =
					std::mem::transmute(send);
				let init: unsafe extern "C" fn(Object, Selector, isize) -> Object =
					std::mem::transmute(send);
				let class = objc_getClass(c"UIImpactFeedbackGenerator".as_ptr());
				Generator(init(
					alloc(class, selector(c"alloc")),
					selector(c"initWithStyle:"),
					1,
				))
			}
		});
		// SAFETY: [generator impactOccurred] on the generator made above.
		unsafe {
			let impact: unsafe extern "C" fn(Object, Selector) = std::mem::transmute(send);
			impact(generator.0, selector(c"impactOccurred"));
		}
	}
}

#[cfg(not(target_os = "ios"))]
mod os {
	pub(super) fn is_phone() -> bool {
		false
	}
	pub(super) fn long_press() {}
}
