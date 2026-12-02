use sdl3_sys::{keycode::*, scancode::*};

const OEM: &[(u32, SDL_Keycode, SDL_Scancode)] = &[
	(0xBA, SDLK_SEMICOLON, SDL_SCANCODE_SEMICOLON),
	(0xBB, SDLK_EQUALS, SDL_SCANCODE_EQUALS),
	(0xBC, SDLK_COMMA, SDL_SCANCODE_COMMA),
	(0xBD, SDLK_MINUS, SDL_SCANCODE_MINUS),
	(0xBE, SDLK_PERIOD, SDL_SCANCODE_PERIOD),
	(0xBF, SDLK_SLASH, SDL_SCANCODE_SLASH),
	(0xC0, SDLK_GRAVE, SDL_SCANCODE_GRAVE),
	(0xDB, SDLK_LEFTBRACKET, SDL_SCANCODE_LEFTBRACKET),
	(0xDC, SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH),
	(0xDD, SDLK_RIGHTBRACKET, SDL_SCANCODE_RIGHTBRACKET),
	(0xDE, SDLK_APOSTROPHE, SDL_SCANCODE_APOSTROPHE),
	(0xDC, SDLK_UNKNOWN, SDL_SCANCODE_NONUSHASH),
	(0xE2, SDLK_UNKNOWN, SDL_SCANCODE_NONUSBACKSLASH),
];

pub fn vk_from_sdl(sc: SDL_Scancode, key: SDL_Keycode, modifiers: SDL_Keymod) -> u32 {
	let numlock = modifiers & SDL_KMOD_NUM != SDL_Keymod(0);
	let numpad = |digit, navigation| if numlock { digit } else { navigation };
	let vk = match sc {
		SDL_SCANCODE_KP_0 => numpad(0x60, 0x2D),
		SDL_SCANCODE_KP_1 => numpad(0x61, 0x23),
		SDL_SCANCODE_KP_2 => numpad(0x62, 0x28),
		SDL_SCANCODE_KP_3 => numpad(0x63, 0x22),
		SDL_SCANCODE_KP_4 => numpad(0x64, 0x25),
		SDL_SCANCODE_KP_5 => numpad(0x65, 0x0C),
		SDL_SCANCODE_KP_6 => numpad(0x66, 0x27),
		SDL_SCANCODE_KP_7 => numpad(0x67, 0x24),
		SDL_SCANCODE_KP_8 => numpad(0x68, 0x26),
		SDL_SCANCODE_KP_9 => numpad(0x69, 0x21),
		SDL_SCANCODE_KP_PERIOD => numpad(0x6E, 0x2E),
		SDL_SCANCODE_KP_MULTIPLY => 0x6A,
		SDL_SCANCODE_KP_PLUS => 0x6B,
		SDL_SCANCODE_KP_MINUS => 0x6D,
		SDL_SCANCODE_KP_DIVIDE => 0x6F,
		SDL_SCANCODE_KP_ENTER => 0x0D,
		SDL_SCANCODE_NUMLOCKCLEAR => 0x90,
		SDL_SCANCODE_LSHIFT => 0xA0,
		SDL_SCANCODE_RSHIFT => 0xA1,
		SDL_SCANCODE_LCTRL => 0xA2,
		SDL_SCANCODE_RCTRL => 0xA3,
		SDL_SCANCODE_LALT => 0xA4,
		SDL_SCANCODE_RALT => 0xA5,
		SDL_SCANCODE_LGUI => 0x5B,
		SDL_SCANCODE_RGUI => 0x5C,
		SDL_SCANCODE_APPLICATION => 0x5D,
		_ => 0,
	};
	if vk != 0 {
		return vk;
	}
	match key {
		SDLK_BACKSPACE => 0x08,
		SDLK_TAB => 0x09,
		SDLK_RETURN => 0x0D,
		SDLK_PAUSE => 0x13,
		SDLK_CAPSLOCK => 0x14,
		SDLK_ESCAPE => 0x1B,
		SDLK_SPACE => 0x20,
		SDLK_PAGEUP => 0x21,
		SDLK_PAGEDOWN => 0x22,
		SDLK_END => 0x23,
		SDLK_HOME => 0x24,
		SDLK_LEFT => 0x25,
		SDLK_UP => 0x26,
		SDLK_RIGHT => 0x27,
		SDLK_DOWN => 0x28,
		SDLK_PRINTSCREEN => 0x2C,
		SDLK_INSERT => 0x2D,
		SDLK_DELETE => 0x2E,
		SDLK_SCROLLLOCK => 0x91,
		_ if (97..=122).contains(&key.0) => key.0 - 32,
		_ if (48..=57).contains(&key.0) => key.0,
		_ if (SDLK_F1.0..=SDLK_F12.0).contains(&key.0) => 0x70 + key.0 - SDLK_F1.0,
		_ => {
			if let Some(&(vk, _, _)) = OEM
				.iter()
				.find(|&&(_, us, _)| us != SDLK_UNKNOWN && us == key)
			{
				return vk;
			}
			// A non-US character still gets a virtual key from its physical position.
			match sc.0 {
				n if (SDL_SCANCODE_A.0..=SDL_SCANCODE_Z.0).contains(&n) => {
					65 + (n - SDL_SCANCODE_A.0) as u32
				}
				n if (SDL_SCANCODE_1.0..=SDL_SCANCODE_9.0).contains(&n) => {
					49 + (n - SDL_SCANCODE_1.0) as u32
				}
				n if n == SDL_SCANCODE_0.0 => 48,
				_ => OEM
					.iter()
					.find(|&&(_, _, pos)| pos == sc)
					.map_or(0, |&(vk, _, _)| vk),
			}
		}
	}
}

pub fn scancode_for_vk(vk: u32, lookup: impl FnOnce(SDL_Keycode) -> SDL_Scancode) -> SDL_Scancode {
	let (key, position) = match vk {
		65..=90 => (
			SDL_Keycode(vk + 32),
			SDL_Scancode(SDL_SCANCODE_A.0 + vk as i32 - 65),
		),
		49..=57 => (
			SDL_Keycode(vk),
			SDL_Scancode(SDL_SCANCODE_1.0 + vk as i32 - 49),
		),
		48 => (SDL_Keycode(vk), SDL_SCANCODE_0),
		_ => OEM
			.iter()
			.find(|&&(code, _, _)| code == vk)
			.map_or((SDLK_UNKNOWN, SDL_SCANCODE_UNKNOWN), |&(_, key, pos)| {
				(key, pos)
			}),
	};
	let native = if key == SDLK_UNKNOWN {
		SDL_SCANCODE_UNKNOWN
	} else {
		lookup(key)
	};
	if native == SDL_SCANCODE_UNKNOWN {
		position
	} else {
		native
	}
}

pub fn character_for(
	vk: u32,
	modifiers: SDL_Keymod,
	lookup: impl FnOnce(SDL_Keymod) -> SDL_Keycode,
) -> u32 {
	match vk {
		0x08 | 0x09 | 0x0D | 0x1B | 0x20 => return vk,
		0x60..=0x69 => return 48 + vk - 0x60,
		_ => {}
	}
	if modifiers & SDL_KMOD_CTRL != SDL_Keymod(0) && modifiers & SDL_KMOD_ALT == SDL_Keymod(0) {
		return if (65..=90).contains(&vk) { vk - 64 } else { 0 };
	}
	let key = lookup(modifiers & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS | SDL_KMOD_MODE));
	if key.0 < 0x20 || key == SDLK_DELETE || key.0 & SDLK_SCANCODE_MASK.0 != 0 {
		return 0;
	}
	let mut code = key.0;
	if modifiers & SDL_KMOD_CAPS != SDL_Keymod(0)
		&& (97..=122).contains(&code)
		&& modifiers & SDL_KMOD_SHIFT == SDL_Keymod(0)
	{
		code -= 32;
	}
	char::from_u32(code)
		.and_then(civ3_io::cp1252::from_unicode)
		.map_or(0, u32::from)
}

pub fn key_to_char(vk: u32) -> u32 {
	match vk {
		8 | 9 | 13 | 27 | 32 | 48..=57 | 65..=90 => vk,
		_ => OEM
			.iter()
			.find(|&&(code, _, _)| code == vk)
			.map_or(0, |&(_, key, _)| key.0),
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn vk_and_cp1252_translation_uses_physical_and_layout_keys() {
		assert_eq!(
			vk_from_sdl(SDL_SCANCODE_KP_1, SDLK_UNKNOWN, SDL_KMOD_NUM),
			0x61
		);
		assert_eq!(
			vk_from_sdl(SDL_SCANCODE_KP_1, SDLK_UNKNOWN, SDL_Keymod(0)),
			0x23
		);
		assert_eq!(
			vk_from_sdl(
				SDL_SCANCODE_SEMICOLON,
				SDL_Keycode('ö' as u32),
				SDL_Keymod(0)
			),
			0xBA
		);
		assert_eq!(
			scancode_for_vk(0xBA, |_| SDL_SCANCODE_UNKNOWN).0,
			SDL_SCANCODE_SEMICOLON.0
		);
		assert_eq!(
			character_for(0xBA, SDL_Keymod(0), |_| SDL_Keycode('ö' as u32)),
			0xF6
		);
		assert_eq!(
			character_for(0x45, SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_MODE, |m| {
				assert_eq!(m.0, SDL_KMOD_MODE.0);
				SDL_Keycode('€' as u32)
			}),
			0x80
		);
		assert_eq!(character_for(65, SDL_KMOD_CTRL, |_| unreachable!()), 1);
		assert_eq!(character_for(65, SDL_KMOD_CAPS, |_| SDLK_A), 65);
		assert_eq!(
			character_for(65, SDL_Keymod(0), |_| SDL_Keycode('λ' as u32)),
			0
		);
	}
}
