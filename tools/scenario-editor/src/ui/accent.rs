use super::{App, LINE, OVER, rgb};
use futures_lite::StreamExt;
use mundy::{Interest, Preferences, Srgba};

const BLUE: u32 = 0x8ab9ed;

struct Accent(u32);
impl gpui::Global for Accent {}

pub(crate) fn accent(cx: &App) -> u32 {
	cx.global::<Accent>().0
}

pub(crate) fn watch_accent(cx: &mut App) {
	cx.set_global(Accent(BLUE));
	cx.spawn(async |cx| {
		let mut preferences = Preferences::stream(Interest::AccentColor);
		while let Some(prefs) = preferences.next().await {
			let color = readable(prefs.accent_color.0);
			cx.update(|cx| {
				if color != accent(cx) {
					cx.set_global(Accent(color));
					cx.refresh_windows();
				}
			});
		}
	})
	.detach();
}

fn luminance(color: u32) -> f32 {
	let linear = |c: f32| {
		if c <= 0.04045 {
			c / 12.92
		} else {
			((c + 0.055) / 1.055).powf(2.4)
		}
	};
	let c = rgb(color);
	0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b)
}

// Scenario colors can fall between the luminances where either of our
// usual text colors would be legible. Pick the higher-contrast extreme.
pub fn ink(color: u32) -> u32 {
	let l = luminance(color) + 0.05;
	if l / 0.05 >= 1.05 / l { 0 } else { 0xffffff }
}

fn readable(preference: Option<Srgba>) -> u32 {
	let Some(color) = preference else { return BLUE };
	// The desktop portal uses out-of-range components to signal an unset preference.
	if !color.to_f64_array().iter().all(|v| (0.0..=1.0).contains(v)) || color.alpha == 0. {
		return BLUE;
	}
	let [r, g, b, _] = color.to_u8_array();
	let original = u32::from_be_bytes([0, r, g, b]);
	// Small labels need 4.5:1 contrast even when hovered or pressed.
	let minimum = 4.5 * (luminance(OVER).max(luminance(LINE)) + 0.05) - 0.05;
	let mut result = original;
	for step in 1..=20 {
		if luminance(result) >= minimum {
			break;
		}
		result = u32::from(rgb(original).blend(rgb(0xffffff).alpha(step as f32 / 20.))) >> 8;
	}
	result
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::ui::{ACTIVE, BAR, BG, BUTTON, DISABLED, INPUT, MUTED, OUTLINE, SELECTION, TEXT};

	fn contrast(a: u32, b: u32) -> f32 {
		let a = luminance(a) + 0.05;
		let b = luminance(b) + 0.05;
		a.max(b) / a.min(b)
	}

	#[test]
	fn text_and_control_edges_are_legible() {
		for bg in [BG, BAR, INPUT, BUTTON, OVER, LINE, ACTIVE] {
			assert!(contrast(TEXT, bg) >= 4.5);
			assert!(contrast(MUTED, bg) >= 4.5);
			assert!(contrast(OUTLINE, bg) >= 3.);
		}
		assert!(contrast(TEXT, SELECTION) >= 4.5);
		assert!(contrast(DISABLED, BG) >= 4.5);
	}

	#[test]
	fn city_population_and_primary_buttons_stay_readable() {
		for r in (0..=255).step_by(15) {
			for g in (0..=255).step_by(15) {
				for b in (0..=255).step_by(15) {
					let color = u32::from_be_bytes([0, r, g, b]);
					assert!(contrast(ink(color), color) >= 4.5);
					let accent = readable(Some(Srgba::from_u8_array([r, g, b, 255])));
					assert!(contrast(accent, OVER) >= 4.5);
					let pressed = u32::from(rgb(accent).blend(rgb(BAR).alpha(0.15))) >> 8;
					assert!(contrast(pressed, BAR) >= 4.5);
				}
			}
		}
	}

	#[test]
	fn missing_or_unset_uses_blue() {
		assert_eq!(readable(None), BLUE);
		assert_eq!(
			readable(Some(Srgba::from_f64_array([-1., -1., -1., 1.]))),
			BLUE
		);
	}

	#[test]
	fn preserves_readable_colors_and_lightens_dark_ones() {
		let color = |rgb| readable(Some(Srgba::from_u8_array(rgb)));
		assert_eq!(color([128, 218, 164, 255]), 0x80daa4);
		let purple = color([70, 0, 120, 255]);
		let [_, r, g, b] = purple.to_be_bytes();
		assert!(b > r && r > g);
		for foreground in [TEXT, BLUE, purple, color([0, 0, 0, 255])] {
			for background in [BG, BAR, OVER, LINE, ACTIVE] {
				assert!((luminance(foreground) + 0.05) / (luminance(background) + 0.05) >= 4.5);
			}
		}
	}
}
