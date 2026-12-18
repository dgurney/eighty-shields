//! The preferences screen (`crate::preferences_screen`): its check boxes
//! of the game's preference flags, its volume sliders and its animation
//! speed picker, made from the game's settings and written back to them
//! where the player accepts; and the remaster's button to its own
//! settings.

use crate::engine::auto_sound::event;
use civ3_base::F64;
use civ3_base::literals::source::STR_NONE;
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_engine::audio::{Sound, SoundDevice, SoundDevicePlace, SoundProxy};
use civ3_engine::drawing::FontRef;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::{load_music, play_civ_sound};
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;
use civ3_game::state::{labels, player};
use civ3_game::tutorial::Civ3Tutorial;

use crate::art_loader::{copy_from, draw_sprite, release_sprite};
use crate::check_box::CheckBoxState;
use crate::controls::FlatButton;
use crate::controls::list_box::list_part_set_fonts;
use crate::controls::list_part::list_part_set_bounds;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_hide, window_show};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::list_box::{ListBox, ListBoxBase};
use crate::picker::{ComboBox, ComboBoxRef};
use crate::popup::popup_reset::close_popups;
use crate::preferences_screen::{PreferencesComboBox, PreferencesWindow};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

mod source_literals {
	use super::Game;

	pub const STR_PREFERENCES_BACKGROUND: &[u8] = b"art\\interface\\x_pref background.pcx";
	// The tutorial checkbox has its own setter and no preferences bit.
	pub const TUTORIAL_MODE: u32 = 0xffff_fffe;
	// In checkbox order, matching the labels and the table at 0x0066e480.
	pub const PREFERENCE_FLAGS: [u32; 33] = [
		Game::AUTOSAVES,
		Game::CAPITAL_GOVERNOR,
		Game::WAIT_AT_TURN_END,
		Game::CIVILOPEDIA_BOOK_CURSOR,
		TUTORIAL_MODE,
		Game::SHOW_WONDER_INITIATION,
		Game::SHOW_CIVIL_DISORDER,
		Game::YIELDS_SHOWN,
		Game::CITY_POPULATION_SHADOW,
		Game::ASK_FOR_BUILD_ORDERS,
		Game::COLOR_BLIND_HELP,
		Game::DISABLE_POPULATION_LIMIT_WARNINGS,
		Game::ALWAYS_RENEGOTIATE_DEALS,
		Game::ADVANCED_UNIT_ACTION_BUTTONS,
		Game::FEWER_MULTIPLAYER_POPUPS,
		Game::NO_UNIT_CYCLE,
		Game::SHOW_MANUAL_MOVES,
		Game::SHOW_AUTOMATIC_MOVES,
		Game::SHOW_FRIENDLY_MOVES,
		Game::SHOW_ENEMY_MOVES,
		Game::SHOW_UNITS_OVER_CITIES,
		Game::SHOW_TEAM_COLOR_DISC,
		Game::ANIMATE_BATTLES,
		Game::ANIMATE_MANUAL_MOVES,
		Game::ANIMATE_AUTOMATIC_MOVES,
		Game::ANIMATE_FRIENDLY_MOVES,
		Game::ANIMATE_ENEMY_MOVES,
		Game::CANCEL_ORDERS_FOR_FRIENDLY,
		Game::CANCEL_ORDERS_FOR_ENEMY,
		Game::REPEAT_UNIT_PRODUCTION,
		Game::ALL_SOUNDS_ON,
		Game::MUSIC_ON,
		Game::SOUND_FX_ON,
	];
	pub const PREFERENCE_BOX_X: [i32; 33] = [
		103, 103, 103, 103, 103, 103, 400, 400, 400, 400, 400, 400, 658, 658, 658, 658, 103, 103,
		103, 103, 103, 103, 400, 400, 400, 400, 400, 658, 658, 658, 103, 103, 103,
	];
	pub const PREFERENCE_BOX_Y: [i32; 33] = [
		143, 165, 187, 209, 231, 253, 143, 165, 187, 209, 231, 253, 143, 165, 187, 253, 346, 368,
		390, 412, 434, 456, 346, 368, 390, 412, 434, 346, 368, 390, 555, 585, 615,
	];
}
use source_literals::*;

/// The Remaster Settings button's state: under the mouse, and pressed.
#[derive(Clone, Copy, Debug, Default)]
pub struct RemasterButtonState {
	pub hovered: bool,
	pub pressed: bool,
}

const WAVE: SoundDevicePlace = SoundDevicePlace::Wave;

fn prefs<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a PreferencesWindow {
	cx.ui.windows.part::<PreferencesWindow>(id)
}

fn prefs_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut PreferencesWindow {
	cx.ui.windows.part_mut::<PreferencesWindow>(id)
}

fn check_box(cx: &UiCx<'_>, id: WindowId, i: usize) -> WindowId {
	prefs(cx, id).boxes[i].id
}

fn checked(cx: &UiCx<'_>, id: WindowId, i: usize) -> bool {
	CheckBoxState::any_checked(cx, check_box(cx, id, i))
}

/// The picture's place on the screen: centred.
fn origin(cx: &UiCx<'_>, id: WindowId) -> (i32, i32) {
	let background = &cx.es.sprites[prefs(cx, id).background.0];
	(
		(cx.gs.scenario.screen_width - background.width) / 2,
		(cx.gs.scenario.screen_height - background.height) / 2,
	)
}

fn remaster_button_rect(cx: &UiCx<'_>, id: WindowId) -> UiRect {
	let (x, y) = origin(cx, id);
	UiRect {
		left: x + 56,
		top: y + 724,
		right: x + 56 + 176,
		bottom: y + 724 + 28,
	}
}

fn in_rect(rect: &UiRect, px: i32, py: i32) -> bool {
	px >= rect.left && px < rect.right && py >= rect.top && py < rect.bottom
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<FontRef>) {
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_font(es, font, None, None, None);
}

fn draw_remaster_button(cx: &mut UiCx<'_>, id: WindowId) {
	let rect = remaster_button_rect(cx, id);
	let button = cx.ui.remaster_button;
	let state = if button.pressed {
		2
	} else {
		usize::from(button.hovered)
	};
	if let Some(frame) = cx.ui.popup_button_art.state_fills[state] {
		Buffer::draw_sprite_frame(cx, SurfaceAt::Form(id), Some(&rect), Some(frame));
	}
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_text_color(0x8000_0000, 0xffff_ffff, 2, 2);
	let font = font_get(cx, 14, 0);
	set_font(cx, id, font);
	const LABEL: &[u8] = b"Remaster Settings";
	Buffer::draw_text_in(
		cx,
		SurfaceAt::Form(id),
		LABEL,
		rect.left as u32,
		rect.top as u32,
		(rect.right - rect.left) as u32,
		(rect.bottom - rect.top) as u32,
		17,
	);
}

/// The button drawn anew and its rectangle put on the screen.
fn show_remaster_button(cx: &mut UiCx<'_>, id: WindowId) {
	draw_remaster_button(cx, id);
	let mut rect = remaster_button_rect(cx, id);
	GraphicWindow::blit_rect(cx, id, Some(&mut rect));
}

fn set_check(cx: &mut UiCx<'_>, id: WindowId, i: usize, on: u32) {
	let b = check_box(cx, id, i);
	CheckBoxState::set_state_flags(cx, b, on);
}

fn refresh_check(cx: &mut UiCx<'_>, id: WindowId, i: usize) {
	let b = check_box(cx, id, i);
	dispatch::redraw(cx, b);
}

fn preference_volume(cx: &UiCx<'_>, id: WindowId, setting: i32) -> u32 {
	let value = f64::from(setting) * prefs(cx, id).main_fraction.get();
	ftol(value) as u32
}

/// A label's text by its offset in the labels' table, as the text buffer
/// checks it.
fn preference_label(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// A button made of its three sprites' first's size, its tooltip a label,
/// hidden until the screen is open.
#[allow(clippy::too_many_arguments)]
fn preference_button(
	cx: &mut UiCx<'_>,
	button: WindowId,
	sprites: [civ3_engine::flc::SpriteRef; 3],
	button_id: i32,
	x: i32,
	y: i32,
	parent: WindowId,
	label: u32,
) {
	let (w, h) = {
		let image = &cx.es.sprites[sprites[0]];
		(image.width, image.height)
	};
	FlatButton::create_button(cx, button, None, button_id, x, y, w, h, Some(parent), 0);
	cx.ui.windows.part_mut::<FlatButton>(button).images = sprites.map(Some);
	let tip = preference_label(cx, label);
	FlatButton::set_bubble_text(cx, button, tip.as_deref());
	cx.ui
		.windows
		.part_mut::<FlatButton>(button)
		.tooltip_delay_ms = 0;
	dispatch::hide(cx, button);
}

/// A volume's slider: 0x196 by 0x14 at (x, y), its track the slider's
/// sprite, from 0 to 127.
fn preference_slider(cx: &mut UiCx<'_>, slider: WindowId, id: WindowId, x: i32, y: i32, bar: u32) {
	ScrollBar::create(cx, slider, x, y, 0x196, 0x14, Some(id), bar as i32, 0);
	let track = cx.ui.slider_track_sprite;
	cx.ui.windows.part_mut::<ScrollBar>(slider).colors[1] = Some(track);
	ScrollBar::set_range(cx, slider, 0, 127);
}

fn preference_text(cx: &mut UiCx<'_>, id: WindowId, label: u32, x: i32, y: i32, center: bool) {
	let Some(text) = preference_label(cx, label) else {
		return;
	};
	let view = cstr::view(&text).len() as i32;
	if center {
		Buffer::draw_text_centered_at(cx, SurfaceAt::Form(id), &text, x as u32, y as u32, view);
	} else {
		Buffer::draw_text(cx, SurfaceAt::Form(id), &text, x as u32, y as u32, view);
	}
}

fn preference_font(cx: &mut UiCx<'_>, id: WindowId, size: i32) {
	let font = font_get(cx, size, 0);
	set_font(cx, id, font);
}

/// The animation speed's choices: the speed's label first, then the
/// others'.
fn add_speeds(cx: &mut UiCx<'_>, picker: ComboBoxRef, speed: u32) {
	let add = |cx: &mut UiCx<'_>, k: u32| {
		let text = preference_label(cx, 0xc4 + 4 * k);
		ComboBox::add_item(cx, picker, text.as_deref(), k as i32);
	};
	add(cx, speed);
	for k in 0..3 {
		if k != speed {
			add(cx, k);
		}
	}
}

impl PreferencesWindow {
	/// The effects' sound turned on (their mixer enabled where it was
	/// disabled, unpaused and set to their volume) or paused, their box
	/// checked as it is, and with `update_all` the box of all of the sound
	/// with it, under the wait cursor. 0.
	pub fn enable_effects(cx: &mut UiCx<'_>, id: WindowId, enabled: u32, update_all: bool) {
		if update_all {
			Window::set_cursor(cx, id, 0x7f02);
		}
		if enabled != 0 {
			cx.gs.game.preferences |= Game::SOUND_FX_ON;
			if SoundDevice::mixer_disabled(cx.es, WAVE, 1) {
				SoundDevice::mixer_enable(cx.es, WAVE, 1);
			}
			SoundDevice::mixer_unpause(cx.es, WAVE, 1);
			let volume = preference_volume(cx, id, cx.gs.new_game.sound_volume);
			SoundDevice::mixer_set_volume(cx.es, WAVE, 1, volume);
		} else {
			cx.gs.game.preferences &= !Game::SOUND_FX_ON;
			SoundDevice::mixer_pause(cx.es, WAVE, 1);
		}
		set_check(cx, id, PreferencesWindow::EFFECTS_BOX, enabled);
		prefs_mut(cx, id).effects = u8::from(enabled != 0);
		refresh_check(cx, id, PreferencesWindow::EFFECTS_BOX);
		if update_all {
			let all = enabled != 0 && checked(cx, id, PreferencesWindow::MUSIC_BOX);
			set_check(cx, id, PreferencesWindow::ALL_BOX, u32::from(all));
			prefs_mut(cx, id).all = u8::from(all);
			refresh_check(cx, id, PreferencesWindow::ALL_BOX);
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
		}
	}

	/// The music turned on (its mixer enabled and set to its volume, and
	/// the menu's music played on the main menu, else the map's, made where
	/// there is none) or its mixer disabled, its box checked as it is, and
	/// with `update_all` the box of all of the sound with it, under the
	/// wait cursor. 0.
	pub fn enable_music(cx: &mut UiCx<'_>, id: WindowId, enabled: u32, update_all: bool) {
		if update_all {
			Window::set_cursor(cx, id, 0x7f02);
		}
		if enabled != 0 {
			cx.gs.game.preferences |= Game::MUSIC_ON;
			SoundDevice::mixer_enable(cx.es, WAVE, 0);
			let volume = preference_volume(cx, id, cx.gs.new_game.music_volume);
			SoundDevice::mixer_set_volume(cx.es, WAVE, 0, volume);
			if cx.ui.main_menu_shown != 0 {
				let menu = cx.gs.menu_music;
				SoundProxy::wave_play(cx.es, menu);
			} else {
				if cx.gs.build_music.is_none() {
					let screen = cx.ui.screen_player() as u32;
					let era = player(cx.gs, screen).era as u32;
					load_music(&mut cx.rules(), screen, era, 1);
				}
				if let Some(music) = cx.gs.build_music {
					Sound::play(cx.es, music);
				}
			}
		} else {
			cx.gs.game.preferences &= !Game::MUSIC_ON;
			SoundDevice::mixer_disable(cx.es, WAVE, 0);
		}
		set_check(cx, id, PreferencesWindow::MUSIC_BOX, enabled);
		prefs_mut(cx, id).music = u8::from(enabled != 0);
		refresh_check(cx, id, PreferencesWindow::MUSIC_BOX);
		if update_all {
			let all = enabled != 0 && checked(cx, id, PreferencesWindow::EFFECTS_BOX);
			set_check(cx, id, PreferencesWindow::ALL_BOX, u32::from(all));
			prefs_mut(cx, id).all = u8::from(all);
			refresh_check(cx, id, PreferencesWindow::ALL_BOX);
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
		}
	}

	/// Its idle (slot 0x118): the network polled; while shown, the box of
	/// all of the sound followed by the music's and the effects', or their
	/// boxes' changes made. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::net::poll::poll(cx);
		if Window::shown(cx, id) == 0 {
			return 1;
		}
		let all = checked(cx, id, PreferencesWindow::ALL_BOX);
		if all != (prefs(cx, id).all != 0) {
			Window::set_cursor(cx, id, 0x7f02);
			if checked(cx, id, PreferencesWindow::MUSIC_BOX) != all {
				PreferencesWindow::enable_music(cx, id, u32::from(all), false);
			}
			if checked(cx, id, PreferencesWindow::EFFECTS_BOX) != all {
				PreferencesWindow::enable_effects(cx, id, u32::from(all), false);
			}
			let now = checked(cx, id, PreferencesWindow::ALL_BOX);
			prefs_mut(cx, id).all = u8::from(now);
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
			return 1;
		}
		let effects = checked(cx, id, PreferencesWindow::EFFECTS_BOX);
		if effects != (prefs(cx, id).effects != 0) {
			PreferencesWindow::enable_effects(cx, id, u32::from(effects), true);
		}
		let music = checked(cx, id, PreferencesWindow::MUSIC_BOX);
		if music != (prefs(cx, id).music != 0) {
			PreferencesWindow::enable_music(cx, id, u32::from(music), true);
		}
		1
	}

	/// Its close (slot 0xf8): where it was shown, its sound, and where the
	/// player accepted, its boxes' flags, the tutorial, the animation speed
	/// and the volumes kept and the setup written; else the speed and the
	/// volumes put back as they were, and the sound's and the music's
	/// state. Then what it made let go of, and the form reset: its result.
	pub fn close_prefs(cx: &mut UiCx<'_>, id: WindowId) {
		let shown = Window::shown(cx, id) != 0;
		window_hide(cx, id);
		if !shown {
			return;
		}
		let accepted = prefs(cx, id).accepted;
		play_civ_sound(&mut cx.rules(), u32::from(accepted == 0));
		if accepted != 0 {
			for (i, flag) in PREFERENCE_FLAGS.into_iter().enumerate() {
				if (flag as i32) > 0 && flag & flag.wrapping_sub(1) == 0 {
					let on = checked(cx, id, i);
					if on {
						cx.gs.game.preferences |= flag;
					} else {
						cx.gs.game.preferences &= !flag;
					}
					if is_multiplayer(cx.gs)
						&& flag == Game::REPEAT_UNIT_PRODUCTION
						&& cx.gs.mp_peer.running != 0
					{
						let screen = cx.ui.screen_player();
						crate::net::senders::send_build_last_unit(cx, screen, u8::from(on));
					}
				} else if flag == TUTORIAL_MODE {
					let on = checked(cx, id, i);
					Civ3Tutorial::set_active(&mut cx.rules(), on);
				}
			}
			let main_screen = cx.ui.console.id;
			let speed = prefs(cx, id).animation_speed;
			cx.ui
				.windows
				.part_mut::<crate::main_screen::Console>(main_screen)
				.scroll_speed = speed;
			let p = prefs_mut(cx, id);
			let main = ftol(p.main_volume.get());
			p.saved_main_volume = main;
			p.saved_effects_volume = ftol(p.sound_volume.get());
			p.saved_music_volume = ftol(p.music_volume.get());
			let (music, sound) = (ftol(p.music_volume.get()), ftol(p.sound_volume.get()));
			cx.gs.new_game.main_volume = main;
			cx.gs.new_game.music_volume = music;
			cx.gs.new_game.sound_volume = sound;
			civ3_game::prefs::write_setup(&mut cx.rules());
		} else {
			let main_screen = cx.ui.console.id;
			let speed = cx
				.ui
				.windows
				.part::<crate::main_screen::Console>(main_screen)
				.scroll_speed;
			prefs_mut(cx, id).animation_speed = speed;
			let main = f64::from(cx.gs.new_game.main_volume);
			prefs_mut(cx, id).main_volume = F64::new(main);
			let slider = prefs(cx, id).main_slider.id;
			ScrollBar::set_position(cx, slider, ftol(main));
			let effects = prefs(cx, id).saved_effects_volume;
			prefs_mut(cx, id).sound_volume = F64::new(f64::from(effects));
			let slider = prefs(cx, id).effects_slider.id;
			ScrollBar::set_position(cx, slider, effects);
			let effect_volume = f64::from(effects) * prefs(cx, id).main_fraction.get();
			SoundDevice::mixer_set_volume(cx.es, WAVE, 1, ftol(effect_volume) as u32);
			let music_setting = f64::from(cx.gs.new_game.music_volume);
			prefs_mut(cx, id).music_volume = F64::new(music_setting);
			let music = prefs(cx, id).saved_music_volume;
			let slider = prefs(cx, id).music_slider.id;
			ScrollBar::set_position(cx, slider, music);
			let music_volume = f64::from(music) * prefs(cx, id).main_fraction.get();
			SoundDevice::mixer_set_volume(cx.es, WAVE, 0, ftol(music_volume) as u32);
			let old_effects = prefs(cx, id).old_effects != 0;
			if old_effects != checked(cx, id, PreferencesWindow::EFFECTS_BOX) {
				if old_effects {
					SoundDevice::mixer_enable(cx.es, WAVE, 1);
				} else {
					SoundDevice::mixer_disable(cx.es, WAVE, 1);
				}
				PreferencesWindow::enable_effects(cx, id, u32::from(old_effects), true);
			}
			let old_music = prefs(cx, id).old_music != 0;
			if old_music != checked(cx, id, PreferencesWindow::MUSIC_BOX) {
				PreferencesWindow::enable_music(cx, id, u32::from(old_music), true);
			}
		}
		let background = prefs(cx, id).background.0;
		release_sprite(cx, background);
		for i in 0..33 {
			let b = check_box(cx, id, i);
			CheckBoxState::close(cx, b);
		}
		let (ok, cancel) = (prefs(cx, id).ok_button.id, prefs(cx, id).cancel_button.id);
		dispatch::reset(cx, ok);
		dispatch::reset(cx, cancel);
		cx.ui.remaster_button = RemasterButtonState::default();
		let p = prefs(cx, id);
		let (main, effects, music) = (p.main_slider.id, p.effects_slider.id, p.music_slider.id);
		ScrollBar::reset_bar(cx, main);
		ScrollBar::reset_bar(cx, effects);
		ScrollBar::reset_bar(cx, music);
		GraphicWindow::close(cx, id);
	}

	/// The preferences screen made from the game's flags and volumes and
	/// run until it closes (slot 0x110). Its locals: the surface its
	/// background is read into, and the window's rectangle.
	pub fn run_prefs(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		surface.init(cx, sw as u32, sh as u32, 0, 1, 0);
		let file = Scenario::resolve(&mut cx.rules(), STR_PREFERENCES_BACKGROUND, true).to_vec();
		surface.load_pcx(cx, &file, None, 0, 0x100, 1);
		let height = match surface.jgl_buffer {
			Some(jgl) => cx.es.jgl_state.surfaces[jgl].height(),
			None => 0,
		};
		let width = match surface.jgl_buffer {
			Some(jgl) => cx.es.jgl_state.surfaces[jgl].width(),
			None => 0,
		};
		let background = prefs(cx, id).background.0;
		copy_from(
			cx,
			background,
			&mut surface,
			0,
			0,
			width as i32,
			height as i32,
			1,
			1,
		);
		surface.close(cx.es);
		let flags = cx.gs.game.preferences;
		let p = prefs_mut(cx, id);
		p.all = u8::from(flags & Game::ALL_SOUNDS_ON == Game::ALL_SOUNDS_ON);
		p.old_effects = u8::from(flags & Game::SOUND_FX_ON != 0);
		p.effects = p.old_effects;
		p.old_music = u8::from(flags & Game::MUSIC_ON != 0);
		p.music = p.old_music;
		p.accepted = 0;
		let (x, y) = origin(cx, id);
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: cx.gs.scenario.screen_width,
			bottom: cx.gs.scenario.screen_height,
		};
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) == 0 {
			GraphicWindow::fill(cx, id, 0x8000_0000);
			let (image_w, image_h) = {
				let image = &cx.es.sprites[cx.ui.check_box_sprites[0]];
				(image.width, image.height)
			};
			for i in 0..33 {
				let b = check_box(cx, id, i);
				let bx = x + PREFERENCE_BOX_X[i];
				let by = y + PREFERENCE_BOX_Y[i];
				CheckBoxState::close(cx, b);
				list_part_set_bounds(cx, b, bx - 2, by - 3, image_w, image_h, 0);
				let bit = PREFERENCE_FLAGS[i];
				CheckBoxState::add_item(cx, b, Some(STR_NONE), bit as i32, 1);
				dispatch::attach_to(cx, b, Some(id), bx - 1, by - 3, 0x1000120);
				dispatch::show(cx, b, 0);
				let on = if bit == TUTORIAL_MODE {
					if is_multiplayer(cx.gs) {
						0
					} else {
						u32::from(cx.gs.tutorial.active)
					}
				} else if bit == Game::ALL_SOUNDS_ON {
					u32::from(cx.gs.game.preferences & Game::ALL_SOUNDS_ON == Game::ALL_SOUNDS_ON)
				} else {
					u32::from(bit & cx.gs.game.preferences != 0)
				};
				CheckBoxState::set_state_flags(cx, b, u32::from(on != 0));
				dispatch::redraw(cx, b);
				let sound = cx.gs.interface_sounds[13];
				cx.ui.windows.window_mut(b).event_hooks[event::LEFT_CLICK] = Some(sound);
			}
			let (ok, cancel) = (prefs(cx, id).ok_button.id, prefs(cx, id).cancel_button.id);
			let ok_sprites = cx.ui.ok_button_sprites;
			preference_button(cx, ok, ok_sprites, 0, x + 0x3c0, y + 0x2da, id, 0xb84);
			let close_sprites = cx.ui.close_button_sprites;
			preference_button(
				cx,
				cancel,
				close_sprites,
				-1,
				x + 0x3de,
				y + 0x2da,
				id,
				0x378,
			);
			cx.ui.remaster_button = RemasterButtonState::default();
			crate::controls::scroll_bar::scroll_bar_defaults_large(cx);
			let main_slider = prefs(cx, id).main_slider.id;
			preference_slider(cx, main_slider, id, x + 0x104, y + 0x228, 2);
			let main = f64::from(cx.gs.new_game.main_volume);
			prefs_mut(cx, id).main_volume = F64::new(main);
			ScrollBar::set_position(cx, main_slider, ftol(main));
			prefs_mut(cx, id).saved_main_volume = ftol(main);
			let maximum = cx.ui.windows.part::<ScrollBar>(main_slider).maximum;
			prefs_mut(cx, id).main_fraction =
				F64::new(f64::from(cx.gs.new_game.main_volume) / f64::from(maximum));
			dispatch::show(cx, main_slider, 0);
			let music_slider = prefs(cx, id).music_slider.id;
			preference_slider(cx, music_slider, id, x + 0x104, y + 0x246, 1);
			let music = f64::from(cx.gs.new_game.music_volume);
			prefs_mut(cx, id).music_volume = F64::new(music);
			ScrollBar::set_position(cx, music_slider, ftol(music));
			prefs_mut(cx, id).saved_music_volume = ftol(music);
			let fraction = prefs(cx, id).main_fraction.get();
			SoundDevice::mixer_set_volume(cx.es, WAVE, 0, ftol(music * fraction) as u32);
			dispatch::show(cx, music_slider, 0);
			let effects_slider = prefs(cx, id).effects_slider.id;
			preference_slider(cx, effects_slider, id, x + 0x104, y + 0x264, 0);
			let sound = f64::from(cx.gs.new_game.sound_volume);
			prefs_mut(cx, id).sound_volume = F64::new(sound);
			ScrollBar::set_position(cx, effects_slider, ftol(sound));
			prefs_mut(cx, id).saved_effects_volume = ftol(sound);
			let fraction = prefs(cx, id).main_fraction.get();
			SoundDevice::mixer_set_volume(cx.es, WAVE, 1, ftol(fraction * sound) as u32);
			dispatch::show(cx, effects_slider, 0);
			let main_screen = cx.ui.console.id;
			let speed = cx
				.ui
				.windows
				.part::<crate::main_screen::Console>(main_screen)
				.scroll_speed;
			prefs_mut(cx, id).animation_speed = speed;
			let picker = prefs(cx, id).speed_picker.picker;
			add_speeds(cx, picker, speed as u32);
			let own = PreferencesComboBox::of_mut(cx, picker);
			own.owner = Some(id);
			own.count = 3;
			own.x = x + 0x2cf;
			own.y = y + 0xe0;
			own.width = 0x96;
			own.height = 100;
			let (px, py) = (own.x, own.y);
			ComboBox::init(cx, picker, px, py, 0x96, 100, Some(id), 0);
			let (drop, field) = {
				let base = &cx.ui.windows.pickers[picker].picker;
				(base.list_box.id, base.top_bar.id)
			};
			let window_font = font_get(cx, 14, 0);
			list_part_set_fonts(cx, drop, window_font, None, None);
			let surface_font = font_get(cx, 14, 0);
			set_font(cx, field, surface_font);
			ComboBox::show(cx, picker);
			window_show(cx, id, 0);
			dispatch::show(cx, ok, 0);
			dispatch::show(cx, cancel, 0);
			close_popups(cx, false);
			dispatch::set_modal(cx, id, 0, None, None);
		}
		surface.destruct(cx);
	}

	/// A slider's move (slot 0xe4): the effects' (0) or the music's (1)
	/// volume, set in its mixer by the main volume's fraction; the main
	/// volume (2), its fraction and both mixers' volumes by it; the
	/// animation speed (3). The mixer's result, the main volume's low dword
	/// or the id, as the original leaves them.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, which: u32, scroll_position: i32) -> u32 {
		let position = f64::from(scroll_position);
		let volume = |a: f64, b: f64| ftol(a * b) as u32;
		match which {
			0 => {
				prefs_mut(cx, id).sound_volume = F64::new(position);
				let fraction = prefs(cx, id).main_fraction.get();
				SoundDevice::mixer_set_volume(cx.es, WAVE, 1, volume(position, fraction))
			}
			1 => {
				prefs_mut(cx, id).music_volume = F64::new(position);
				let fraction = prefs(cx, id).main_fraction.get();
				SoundDevice::mixer_set_volume(cx.es, WAVE, 0, volume(position, fraction))
			}
			2 => {
				let maximum = {
					let slider = prefs(cx, id).main_slider.id;
					f64::from(cx.ui.windows.part::<ScrollBar>(slider).maximum)
				};
				prefs_mut(cx, id).main_fraction = F64::new(position / maximum);
				let p = prefs(cx, id);
				let (fraction, sound, music) = (
					p.main_fraction.get(),
					p.sound_volume.get(),
					p.music_volume.get(),
				);
				SoundDevice::mixer_set_volume(cx.es, WAVE, 1, volume(fraction, sound));
				SoundDevice::mixer_set_volume(cx.es, WAVE, 0, volume(music, fraction));
				prefs_mut(cx, id).main_volume = F64::new(position);
				position.to_bits() as u32
			}
			3 => {
				prefs_mut(cx, id).animation_speed = scroll_position;
				which
			}
			_ => which,
		}
	}

	/// A button (slot 0xd4): OK (0) or Cancel (-1), the screen accepted or
	/// not and closed. 0.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, command: i32) {
		if command == 0 || command == -1 {
			prefs_mut(cx, id).accepted = u8::from(command == 0);
			dispatch::hide(cx, id);
		}
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c: the Remaster
	/// Settings button lit under the mouse, and put on the screen where
	/// that changed.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		let over = in_rect(&remaster_button_rect(cx, id), x as i32, y as i32);
		if over == cx.ui.remaster_button.hovered {
			return;
		}
		cx.ui.remaster_button.hovered = over;
		if !over {
			cx.ui.remaster_button.pressed = false;
		}
		show_remaster_button(cx, id);
	}

	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70: the button as it
	/// rests, where the mouse left it lit or pressed.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId) {
		let button = cx.ui.remaster_button;
		if !button.hovered && !button.pressed {
			return;
		}
		cx.ui.remaster_button = RemasterButtonState::default();
		show_remaster_button(cx, id);
	}

	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78: the
	/// button pressed under the mouse. 0.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if !in_rect(&remaster_button_rect(cx, id), x, y) {
			return;
		}
		cx.ui.remaster_button = RemasterButtonState {
			hovered: true,
			pressed: true,
		};
		show_remaster_button(cx, id);
	}

	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74: a press of
	/// the button let go of, over it, opens the remaster's settings. 0.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let was_pressed = cx.ui.remaster_button.pressed;
		cx.ui.remaster_button.pressed = false;
		let over = in_rect(&remaster_button_rect(cx, id), x, y);
		cx.ui.remaster_button.hovered = over;
		if was_pressed {
			show_remaster_button(cx, id);
			if over {
				cx.ui.remaster_button = RemasterButtonState::default();
				crate::screens::remaster_settings::remaster_settings_show(cx);
			}
		}
	}

	/// A key (slot 0x8c): Return accepts and Escape cancels, closing it.
	/// 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		if key == 13 || key == 27 {
			prefs_mut(cx, id).accepted = u8::from(key == 13);
			dispatch::hide(cx, id);
		}
		1
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		PreferencesWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same deleting destructor through
	/// the form's surface (slot 0xc).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		PreferencesWindow::delete_instance(cx, id, free);
	}

	/// Its paint (slot 0x58): the background, the headings, the animation
	/// speed's label, each box's text and box, the sliders, and the
	/// Remaster Settings button; the main slider's refresh's result.
	pub fn paint_prefs(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let (x, y) = origin(cx, id);
		let background = prefs(cx, id).background.0;
		draw_sprite(
			cx,
			background,
			SurfaceAt::Form(id),
			x as u32,
			y as u32,
			None,
		);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_text_color(0x8000_0000, 0xffff_ffff, 2, 2);
		preference_font(cx, id, 24);
		preference_text(cx, id, 0xb88, x + 0x200, y + 0x1e, true);
		preference_font(cx, id, 20);
		preference_text(cx, id, 0xb8c, x + 0x64, y + 0x73, false);
		preference_text(cx, id, 0xb90, x + 0x64, y + 0x13d, false);
		preference_text(cx, id, 0xb94, x + 0x64, y + 0x20d, false);
		preference_font(cx, id, 14);
		let field = {
			let picker = prefs(cx, id).speed_picker.picker;
			cx.ui.windows.pickers[picker].picker.top_bar.id
		};
		let width = surface_width(cx, SurfaceAt::Form(field));
		if let Some(text) = preference_label(cx, 0xafc) {
			let view = cstr::view(&text).len() as i32;
			Buffer::draw_text_centered(
				cx,
				SurfaceAt::Form(id),
				&text,
				(x + 0x2cf) as u32,
				(y + 0xd0) as u32,
				width,
				view,
			);
		}
		for i in 0..33 {
			preference_text(
				cx,
				id,
				0xb00 + i as u32 * 4,
				x + PREFERENCE_BOX_X[i] + 20,
				y + PREFERENCE_BOX_Y[i],
				false,
			);
			let b = check_box(cx, id, i);
			dispatch::redraw(cx, b);
		}
		let p = prefs(cx, id);
		let (effects, music, main) = (p.effects_slider.id, p.music_slider.id, p.main_slider.id);
		dispatch::redraw(cx, effects);
		dispatch::redraw(cx, music);
		draw_remaster_button(cx, id);
		dispatch::redraw(cx, main)
	}
}

/// The animation speed picker's open (its slot 0): its choices made anew,
/// it made as high as three rows below its field, opened, its speed
/// chosen, and the click's sound: its result.
pub fn preferences_speed_open(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> u32 {
	let drop = cx.ui.windows.pickers[picker].picker.list_box.id;
	let list = cx.ui.windows.part_mut::<ListBoxBase>(drop);
	list.rows.clear_names(cx.es);
	list.selected = 0;
	let box_ = cx.ui.windows.part_mut::<ListBox>(drop);
	box_.top = 0;
	box_.lines = 0;
	let owner = PreferencesComboBox::of(cx, picker)
		.owner
		.expect("the speed picker knows its screen");
	let speed = |cx: &UiCx<'_>| prefs(cx, owner).animation_speed as u32;
	add_speeds(cx, picker, speed(cx));
	let field = cx.ui.windows.pickers[picker].picker.top_bar.id;
	let picture_height = |cx: &mut UiCx<'_>| surface_height(cx, SurfaceAt::Form(field)) as i32;
	let low = picture_height(cx) + 0x39;
	let high = picture_height(cx) + 0x156;
	let height = picture_height(cx) + if low < high { 0x39 } else { 0x156 };
	let (x, y, width) = {
		let own = PreferencesComboBox::of(cx, picker);
		(own.x, own.y, own.width)
	};
	ComboBox::init(cx, picker, x, y, width, height as u32, Some(owner), 0);
	let font = font_get(cx, 14, 0);
	list_part_set_fonts(cx, drop, font, None, None);
	let font = font_get(cx, 14, 0);
	set_font(cx, field, font);
	ComboBox::show_list_box(cx, picker);
	ComboBox::show(cx, picker);
	let chosen = speed(cx) as i32;
	ComboBox::set_selected_id(cx, picker, chosen);
	play_civ_sound(&mut cx.rules(), 0x27)
}

/// The animation speed picker's choice (its slot 8): the speed kept where
/// one is chosen and the screen redrawn, the choice's sound, and the
/// picker reset. 0.
pub fn preferences_speed_picked(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	let owner = PreferencesComboBox::of(cx, picker)
		.owner
		.expect("the speed picker knows its screen");
	let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
	if chosen != prefs(cx, owner).animation_speed && chosen != -1 {
		prefs_mut(cx, owner).animation_speed = chosen;
		dispatch::redraw(cx, owner);
	}
	play_civ_sound(&mut cx.rules(), 0x1b);
	ComboBox::show(cx, picker);
}
