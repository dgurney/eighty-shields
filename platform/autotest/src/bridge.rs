use crate::screen::Screen;
use crate::script::Key;

#[cxx::bridge(namespace = "platform::autotest_bridge")]
pub(crate) mod ffi {
	struct ScreenView {
		width: u32,
		height: u32,
		pitch: usize,
		pixels: *const u32,
	}

	struct ValueDigest {
		registered: bool,
		hash: u64,
		elsewhere: u64,
	}

	enum Interval {
		Startup,
		Wait,
		Input,
	}

	// SAFETY: the display and input hooks run on the game thread. Native
	// calls consume borrowed arguments synchronously and never retain them.
	unsafe extern "C++" {
		include!("core/autotest_native.h");
		fn screen_view() -> ScreenView;
		fn digest_row(row: &[u32], seed: u64) -> u64;
		fn net_take();
		fn net_flush(timeout: u64, error: &mut Vec<u8>) -> bool;
		fn net_wait(players: u32, timeout: u64, error: &mut Vec<u8>) -> bool;
		fn net_leave();
		fn profile_stamp() -> u64;
		fn profile_interval(phase: Interval, start: u64);
		fn profile_begin_screen_hash(outer_children: &mut u64) -> u64;
		fn profile_end_screen_hash(start: u64, outer_children: u64);
		fn register_exit(profile: bool, control: bool);
		fn process_exit(code: u32);
		fn immediate_exit(code: i32);
		fn value_digest(path: &[u8], dump: bool) -> ValueDigest;

		#[cfg(target_os = "linux")]
		fn flush_native_streams();
		#[cfg(target_os = "linux")]
		fn guest_descriptors() -> Vec<i32>;
		#[cfg(target_os = "linux")]
		fn overlay_path() -> Vec<u8>;
		#[cfg(target_os = "linux")]
		fn move_overlay(from: &[u8], to: &[u8]);
		#[cfg(target_os = "linux")]
		fn instance_lock_descriptor() -> i32;
		#[cfg(target_os = "linux")]
		fn release_instance_lock();
		#[cfg(target_os = "linux")]
		type Slot;
		#[cfg(target_os = "linux")]
		fn acquire_slot() -> UniquePtr<Slot>;
		#[cfg(target_os = "linux")]
		fn descriptors(self: &Slot) -> &[i32];
	}

	extern "Rust" {
		fn init();
		fn load_script(text: &[u8], where_: &[u8]);
		fn discard_steps() -> bool;
		fn tick();
		fn next_due_us() -> u64;
		fn wait_begin(sites: [u32; 4]);
		fn wait_end();
		fn polled(sites: [u32; 4]);
		fn charged(us: u64);
		fn screen_digest() -> u64;
		fn state_report() -> String;
		fn save_screenshot(path: &[u8]) -> bool;
		fn close_control();
		#[cfg(target_os = "linux")]
		fn root_slot_free() -> i32;
	}
}

use crate::engine::{
	charged, close_control, discard_steps, init, load_script, next_due_us, polled, save_screenshot,
	screen_digest, state_report, tick, wait_begin, wait_end,
};
#[cfg(target_os = "linux")]
use crate::prefix::root_slot_free;

pub(crate) fn resolve_key(name: &[u8]) -> Option<Key> {
	civ3_window::automation::key_from_name(name).map(|(code, modifier)| Key { code, modifier })
}

pub(crate) fn with_screen<T>(read: impl FnOnce(Screen<'_>) -> T) -> T {
	let view = ffi::screen_view();
	let len = view.pitch * view.height as usize;
	let pixels = if len == 0 {
		&[]
	} else {
		// SAFETY: the display owns pitch * height initialized u32s. Reads
		// are confined to this game-thread call and do not enter the pump
		// or otherwise mutate the display buffer.
		unsafe { std::slice::from_raw_parts(view.pixels, len) }
	};
	read(Screen {
		width: view.width,
		height: view.height,
		pitch: view.pitch,
		pixels,
	})
}

pub(crate) fn exit(code: u32) -> ! {
	ffi::process_exit(code);
	unreachable!()
}

pub(crate) fn immediate_exit(code: i32) -> ! {
	ffi::immediate_exit(code);
	unreachable!()
}
