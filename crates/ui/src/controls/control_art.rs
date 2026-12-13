//! The controls', popups' and cursors' art, the animator's cursor's
//! animation, and the popups' background hook, which draws a window's
//! title.

use civ3_base::FixedString;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferRef};
use civ3_engine::regions::WindowId;
use civ3_engine::unit_art::UnitArt;
use civ3_game::engine::graphics::unit_art::UnitArtRules;

use crate::art_loader::Art;
use crate::controls::button_input::draw_sprite;
use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{reset_clip, surface_bounds};
use crate::state::{InterfaceState, UiCx};

const STR_AIR_AND_HARBOUR: &[u8] = b"art\\cities\\airAndHarb.pcx";
const STR_BARRACKS_ICON: &[u8] = b"art\\cities\\barracks.pcx";
const STR_BUTTONS_FINAL: &[u8] = b"art\\buttonsFINAL.pcx";
const STR_CURSOR_INI: &[u8] = b"Art\\Animations\\Cursor\\Cursor.ini";
const STR_CURSOR_PCX: &[u8] = b"Art\\CURSOR.PCX";
const STR_EXIT_BOX_BACKGROUND: &[u8] = b"art\\exitBox-background.pcx";
const STR_EXIT_BOX_STATES: &[u8] = b"art\\exitBox-backgroundStates.pcx";
const STR_EXIT_X: &[u8] = b"art\\city view\\city interface\\ExitX.pcx";
const STR_OLD_INTERFACE: &[u8] = b"Art\\oldinterface.pcx";
const STR_POPUP_BORDERS: &[u8] = b"Art\\popupborders.pcx";
const STR_PROGRESS_BAR: &[u8] = b"art\\ProgressBar.pcx";
const STR_PULLDOWN_ARROWS: &[u8] = b"Art\\pulldownArrows.pcx";
const STR_SCROLL: &[u8] = b"Art\\Scroll.PCX";

/// The count of the cursors.
pub const CURSORS: usize = 23;

/// A changed picture read, its cuts taken and the surface let go.
fn load(
	cx: &mut UiCx<'_>,
	art: &mut Art,
	name: &[u8],
	loaded: fn(&mut InterfaceState) -> &mut FixedString<0x104>,
	cuts: impl FnOnce(&mut UiCx<'_>, &mut Art),
) {
	let path = Art::resolve(cx, name);
	if !Art::changed(&path, loaded(cx.ui)) {
		return;
	}
	art.read(cx, &path);
	cuts(cx, art);
	art.release(cx);
}

fn cut(cx: &mut UiCx<'_>, art: &mut Art, sprite: SpriteRef, x: i32, y: i32, w: i32, h: i32) {
	art.cut(cx, sprite, x, y, w, h, 1);
}

/// The centre of the frame copied into a surface of its own.
fn centre(cx: &mut UiCx<'_>, art: &mut Art, into: BufferRef, x: i32, y: i32, w: i32, h: i32) {
	cx.engine(|calls, _| {
		calls.with_surface(into, |calls, s| {
			s.init(calls, w as u32, h as u32, 0, 1, 0);
		});
	});
	let target = std::mem::take(&mut cx.es.surfaces[into]);
	art.surface().copy_area(
		cx.es,
		Some(&target),
		x as u32,
		y as u32,
		0,
		0,
		w as u32,
		h as u32,
	);
	cx.es.surfaces[into] = target;
}

/// The eight pieces of a frame, by where they go, as the frames' tables
/// of control_styles have them.
mod piece {
	pub const TOP_LEFT: usize = 0;
	pub const TOP_RIGHT: usize = 1;
	pub const BOTTOM_LEFT: usize = 2;
	pub const BOTTOM_RIGHT: usize = 3;
	pub const TOP: usize = 4;
	pub const BOTTOM: usize = 5;
	pub const LEFT: usize = 6;
	pub const RIGHT: usize = 7;
	pub const PIECES: usize = 8;
}

/// (0x00549d10) The controls' frames' three styles, the popups' frame and
/// the progress bars' frame.
pub fn load_box_sprites(cx: &mut UiCx<'_>) {
	// The pictures' surface; the picture of a style's background is made
	// and ended for each style.
	let mut art = Art::new(cx);
	// The three styles of the controls' frames, side by side: each one's
	// eight pieces, its centre made its background surface (none where its
	// first pixel is 0xff, the transparent colour) with the pieces'
	// palette, and their table.
	let path = Art::resolve(cx, STR_OLD_INTERFACE);
	if Art::changed(&path, &mut cx.ui.loaded_old_interface) {
		art.read(cx, &path);
		let ui = &cx.ui;
		let sprites: [[SpriteRef; 3]; piece::PIECES] = [
			ui.control_border_top_lefts,
			ui.control_border_top_rights,
			ui.control_border_bottom_lefts,
			ui.control_border_bottom_rights,
			ui.control_border_tops,
			ui.control_border_bottoms,
			ui.control_border_lefts,
			ui.control_border_rights,
		];
		for k in 0..3usize {
			let x = 8 + 0x2f * k as i32;
			let p = |which: usize| sprites[which][k];
			cut(cx, &mut art, p(piece::TOP_LEFT), x - 7, 1, 6, 6);
			cut(cx, &mut art, p(piece::TOP_RIGHT), x + 0x21, 1, 6, 6);
			cut(cx, &mut art, p(piece::BOTTOM_LEFT), x - 7, 0x29, 6, 6);
			cut(cx, &mut art, p(piece::BOTTOM_RIGHT), x + 0x21, 0x29, 6, 6);
			cut(cx, &mut art, p(piece::TOP), x, 1, 0x20, 6);
			cut(cx, &mut art, p(piece::BOTTOM), x, 0x29, 0x20, 6);
			cut(cx, &mut art, p(piece::LEFT), x - 7, 8, 6, 0x20);
			cut(cx, &mut art, p(piece::RIGHT), x + 0x21, 8, 6, 0x20);
			let background = cx.ui.control_style_backgrounds[k];
			cx.engine(|calls, _| {
				calls.with_surface(background, |calls, s| {
					s.init(calls, 0x20, 0x20, 8, 1, 0);
				});
			});
			// The style's background's picture, a frame's.
			let picture = cx.es.sprites.insert(Sprite::new());
			cut(cx, &mut art, picture, x, 8, 0x20, 0x20);
			draw_sprite(cx, picture, SurfaceAt::Engine(background), 0, 0);
			let corner = cx.es.sprites[p(piece::TOP_LEFT)]
				.jgl_sprite
				.expect("a frame's corner cut from a picture");
			let palette = cx.es.jgl_state.sprites[corner].palette();
			let jgl = cx.es.surfaces[background]
				.jgl_buffer
				.expect("a background made");
			civ3_jgl::surface::JglBuffer::set_current_palette(&mut cx.es.jgl_state, jgl, palette);
			let table = cx.ui.control_styles[k];
			let frame = &mut cx.es.surface_frames[table];
			frame.corners = std::array::from_fn(|which| Some(p(which)));
			frame.horizontal = [Some(p(piece::TOP)), Some(p(piece::BOTTOM))];
			frame.vertical = [Some(p(piece::LEFT)), Some(p(piece::RIGHT))];
			let corner_pixel = {
				let mut surface = std::mem::take(&mut cx.es.surfaces[background]);
				let pixel = surface.get_pixel(cx.es, 0, 0);
				cx.es.surfaces[background] = surface;
				pixel
			};
			if corner_pixel == 0xff {
				cx.es.surface_frames[table].background = None;
				let mut surface = std::mem::take(&mut cx.es.surfaces[background]);
				surface.close(cx.es);
				cx.es.surfaces[background] = surface;
			} else {
				cx.es.surface_frames[table].background = Some(background);
			}
			cx.es.surface_frames[table].key = 0xfd;
			let mut sprite = cx.es.sprites.remove(picture).expect("the picture made");
			sprite.destruct(cx.es);
		}
		art.release(cx);
	}
	// The popups' frame, its centre a surface of its own that nothing
	// reads.
	load(
		cx,
		&mut art,
		STR_POPUP_BORDERS,
		|ui| &mut ui.loaded_popup_borders,
		|cx, art| {
			let ui = &cx.ui;
			let (tl, t, tr, l, r, bl, b, br, middle) = (
				ui.popup_border_top_left,
				ui.popup_border_top,
				ui.popup_border_top_right,
				ui.popup_border_left,
				ui.popup_border_right,
				ui.popup_border_bottom_left,
				ui.popup_border_bottom,
				ui.popup_border_bottom_right,
				ui.popup_border_centre_surface,
			);
			cut(cx, art, tl, 0xfb, 1, 0x3d, 0x2c);
			cut(cx, art, t, 0x139, 1, 0x3d, 0x2c);
			cut(cx, art, tr, 0x177, 1, 0x3d, 0x2c);
			cut(cx, art, l, 0xfb, 0x2e, 0x3d, 0x2c);
			cut(cx, art, r, 0x177, 0x2e, 0x3d, 0x2c);
			cut(cx, art, bl, 0xfb, 0x5b, 0x3d, 0x2c);
			cut(cx, art, b, 0x139, 0x5b, 0x3d, 0x2c);
			cut(cx, art, br, 0x177, 0x5b, 0x3d, 0x2c);
			centre(cx, art, middle, 0x139, 0x2e, 0x3d, 0x2c);
		},
	);
	// The progress bars' frame and its centre.
	load(
		cx,
		&mut art,
		STR_PROGRESS_BAR,
		|ui| &mut ui.loaded_progress_bar,
		|cx, art| {
			let ui = &cx.ui;
			let (tl, t, tr, l, r, bl, b, br, middle) = (
				ui.progress_border_top_left,
				ui.progress_border_top,
				ui.progress_border_top_right,
				ui.progress_border_left,
				ui.progress_border_right,
				ui.progress_border_bottom_left,
				ui.progress_border_bottom,
				ui.progress_border_bottom_right,
				ui.progress_frame_background,
			);
			cut(cx, art, tl, 1, 1, 6, 6);
			cut(cx, art, t, 8, 1, 6, 6);
			cut(cx, art, tr, 0xf, 1, 6, 6);
			cut(cx, art, l, 1, 8, 6, 6);
			cut(cx, art, r, 0xf, 8, 6, 6);
			cut(cx, art, bl, 1, 0xf, 6, 6);
			cut(cx, art, b, 8, 0xf, 6, 6);
			cut(cx, art, br, 0xf, 0xf, 6, 6);
			centre(cx, art, middle, 8, 8, 6, 6);
		},
	);
	art.end(cx);
}

/// (0x0054a550) The city screen's icons, the exit and round buttons, the
/// drop lists' arrows, the scroll bars and sliders, and the exit box.
pub fn load_icons(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	// The city screen's icons of an airport and a harbour, and of barracks.
	load(
		cx,
		&mut art,
		STR_AIR_AND_HARBOUR,
		|ui| &mut ui.loaded_air_and_harbour,
		|cx, art| {
			let (airport, harbour) = (cx.ui.airport_icon, cx.ui.harbour_icon);
			cut(cx, art, airport, 1, 1, 0x19, 0x11);
			cut(cx, art, harbour, 0x1b, 1, 0x19, 0x11);
		},
	);
	load(
		cx,
		&mut art,
		STR_BARRACKS_ICON,
		|ui| &mut ui.loaded_barracks_icon,
		|cx, art| {
			let barracks = cx.ui.barracks_icon;
			cut(cx, art, barracks, 1, 1, 0x19, 0x11);
		},
	);
	// The exit button's three states.
	load(
		cx,
		&mut art,
		STR_EXIT_X,
		|ui| &mut ui.loaded_exit_x,
		|cx, art| {
			let sprites = cx.ui.exit_x_sprites;
			for (k, x) in (1..0x70).step_by(0x25).enumerate() {
				cut(cx, art, sprites[k], x, 1, 0x24, 0x26);
			}
		},
	);
	// The drop lists' arrows, plain and pressed.
	load(
		cx,
		&mut art,
		STR_PULLDOWN_ARROWS,
		|ui| &mut ui.loaded_pulldown_arrows,
		|cx, art| {
			let arrows = cx.ui.menu_scroll_arrows;
			cut(cx, art, arrows[0], 1, 1, 0x14, 0x14);
			cut(cx, art, arrows[1], 1, 0x15, 0x14, 0x14);
		},
	);
	// The scroll bars' arrows, three states of each of four, of the large
	// and of the small bars, their thumbs and tracks, the sliders' track and
	// the lists' bar.
	load(
		cx,
		&mut art,
		STR_SCROLL,
		|ui| &mut ui.loaded_scroll,
		|cx, art| {
			let arrows = |cx: &mut UiCx<'_>,
			              art: &mut Art,
			              sprites: [SpriteRef; 12],
			              size: i32,
			              first: i32,
			              row_a: i32,
			              row_b: i32,
			              column_a: i32,
			              column_b: i32| {
				let step = size + 3;
				for (k, &sprite) in sprites[..6].iter().enumerate() {
					let row = if k < 3 { row_a } else { row_b };
					cut(
						cx,
						art,
						sprite,
						first + step * (k % 3) as i32,
						row,
						size,
						size,
					);
				}
				for (k, &sprite) in sprites[6..].iter().enumerate() {
					let column = if k < 3 { column_a } else { column_b };
					cut(
						cx,
						art,
						sprite,
						column,
						2 + step * (k % 3) as i32,
						size,
						size,
					);
				}
			};
			let ui = &cx.ui;
			let (large, thumb, track, slider, small, small_thumb, small_track, bar) = (
				ui.scroll_arrow_sprites,
				ui.scroll_thumb_sprite,
				ui.scroll_track_sprite,
				ui.slider_track_sprite,
				ui.small_scroll_arrow_sprites,
				ui.small_scroll_thumb_sprite,
				ui.small_scroll_track_sprite,
				ui.list_bar_sprite,
			);
			arrows(cx, art, large, 0x14, 2, 0x19, 2, 0x5e, 0x47);
			cut(cx, art, thumb, 0x2e, 0x8b, 0x14, 0x14);
			cut(cx, art, track, 9, 0x8b, 0x14, 0x14);
			cut(cx, art, slider, 9, 0x17c, 0x14, 0x14);
			arrows(cx, art, small, 10, 0x75, 0xf, 2, 0xa9, 0x9c);
			cut(cx, art, small_thumb, 0x33, 0xfe, 10, 10);
			cut(cx, art, small_track, 0xe, 0xf9, 10, 0x14);
			cut(cx, art, bar, 0x77, 0x181, 0x14, 10);
		},
	);
	// The round buttons: three sizes (20, 12 and 20 square) of three
	// states.
	load(
		cx,
		&mut art,
		STR_BUTTONS_FINAL,
		|ui| &mut ui.loaded_buttons_final,
		|cx, art| {
			let sprites = cx.ui.round_button_sprites;
			for row in 0..3usize {
				let size = if row == 1 { 0xc } else { 0x14 };
				let y = match row {
					0 => 1,
					1 => 0x16,
					_ => 0x24,
				};
				let mut x = 1;
				for k in 0..3usize {
					cut(cx, art, sprites[3 * row + k], x, y, size, size);
					x += size + 1;
				}
			}
		},
	);
	// The exit box's background, whole, and its three states.
	load(
		cx,
		&mut art,
		STR_EXIT_BOX_BACKGROUND,
		|ui| &mut ui.loaded_exit_box_background,
		|cx, art| {
			let h = art.height(cx);
			let w = art.width(cx);
			let sprite = cx.ui.exit_box_sprite;
			cut(cx, art, sprite, 0, 0, w, h);
		},
	);
	load(
		cx,
		&mut art,
		STR_EXIT_BOX_STATES,
		|ui| &mut ui.loaded_exit_box_states,
		|cx, art| {
			let sprites = cx.ui.advisor_close_sprites;
			for (k, &sprite) in sprites.iter().enumerate() {
				cut(cx, art, sprite, 0x48 * k as i32, 0, 0x47, 0x30);
			}
		},
	);
	art.end(cx);
}

/// (0x0054aec0) The cursors, side by side, each with its hot spot marked
/// (colour 0xfb) on the row above it and on the column left of it (the
/// last mark of each, else 0); then the units' ovals and the mark of a
/// tile worked by another city; then the animator's cursor's animation.
pub fn load_cursors(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	load(
		cx,
		&mut art,
		STR_CURSOR_PCX,
		|ui| &mut ui.loaded_cursor_pcx,
		|cx, art| {
			let marked = |cx: &mut UiCx<'_>, art: &mut Art, x: i32, y: i32| {
				art.surface().get_pixel(cx.es, x as u32, y as u32) == 0xfb
			};
			for k in 0..CURSORS {
				let x = 1 + 0x21 * k as i32;
				// Every pixel is read, the last mark kept.
				let hot_x = (0..0x20)
					.filter(|&j| marked(cx, art, x + j, 0))
					.last()
					.unwrap_or(0);
				let hot_y = (0..0x20)
					.filter(|&j| marked(cx, art, x - 1, j + 1))
					.last()
					.unwrap_or(0);
				let sprite = cx.ui.cursor_sprites[k];
				cut(cx, art, sprite, x, 1, 0x20, 0x20);
				cx.ui.cursor_hot_x[k] = hot_x;
				cx.ui.cursor_hot_y[k] = hot_y;
				if !civ3_core::clock::deterministic() {
					let image = cursor_pixels(&cx.es.jgl_state, &cx.es.sprites[sprite]);
					civ3_window::input::define_color_cursor(k, (hot_x, hot_y), image);
				}
			}
			let (zoomed_out, oval, elsewhere) = (
				cx.ui.unit_oval_zoomed_out_sprite,
				cx.ui.unit_oval_sprite,
				cx.ui.worked_elsewhere_sprite,
			);
			cut(cx, art, zoomed_out, 0x103, 0x5a, 0x80, 0x40);
			cut(cx, art, oval, 0x103, 0x9b, 0x80, 0x40);
			cut(cx, art, elsewhere, 1, 0xdc, 0x80, 0x40);
		},
	);
	animator_load_cursor(cx);
	art.end(cx);
}

// Restore the transparent margins that the sprite capture trimmed. The
// hotspot is relative to the original frame, including those margins.
fn cursor_pixels(jgl: &civ3_jgl::state::JglState, sprite: &Sprite) -> Box<[u32; 32 * 32]> {
	let mut image = Box::new([0; 32 * 32]);
	let Some(id) = sprite.jgl_sprite else {
		return image;
	};
	let cut = &jgl.sprites[id];
	let (Some(pixels), Some(palette)) = (cut.heap_pixels(), cut.palette) else {
		return image;
	};
	let table = jgl.palettes[palette].rgb555_table();
	for (y, row) in pixels.chunks_exact(cut.pitch as usize).enumerate() {
		let start = (y + sprite.origin_y as usize) * 32 + sprite.origin_x as usize;
		for (pixel, &index) in image[start..].iter_mut().zip(row) {
			// JGL skips the last two palette entries on normal draws.
			if index < 0xfe {
				*pixel = 0xff000000 | civ3_render2d::rgb555_to_rgb(table[usize::from(index)]);
			}
		}
	}
	image
}

#[test]
fn native_cursor_preserves_trimmed_margins_and_transparency() {
	use civ3_jgl::sprite::{JglSprite, SpritePixels};
	let mut jgl = civ3_jgl::state::JglState::default();
	let palette = jgl.palettes.insert(Default::default());
	jgl.palettes[palette].rgb555[1] = 0x7c00;
	let cut = jgl.sprites.insert(JglSprite {
		palette: Some(palette),
		pixels: Some(SpritePixels::Heap(vec![1, 0xff, 0xfe, 0])),
		pitch: 2,
		..Default::default()
	});
	let image = cursor_pixels(
		&jgl,
		&Sprite {
			jgl_sprite: Some(cut),
			origin_x: 3,
			origin_y: 1,
			..Default::default()
		},
	);
	assert_eq!(image[32 + 3], 0xffff0000);
	assert_eq!(image[64 + 4], 0xff000000);
	assert_eq!(image.iter().filter(|&&pixel| pixel != 0).count(), 2);
}

/// `ConsoleRender::load_cursor`: the animator's marker (an animation of the
/// main screen's animator) loaded from the cursor's INI, with its sounds.
pub fn animator_load_cursor(cx: &mut UiCx<'_>) {
	crate::map::animator::with_marker(cx, |cx, marker| {
		UnitArt::load_animation(&mut cx.rules(), STR_CURSOR_INI, marker, 0, !0, 1, true);
	});
}

/// (0x0054b090) The popups' background, the forms' background hook that
/// the front end installs: the window's title in its title's colours and
/// font, from its title's indent, at the left, the right or the middle of
/// the surface as its flags ask.
pub fn popup_paint_background(cx: &mut UiCx<'_>, form: WindowId, text: &[u8], surface: SurfaceAt) {
	// The original passes the bounds along from its frame.
	let mut bounds = surface_bounds(cx, surface).unwrap_or_default();
	let window = cx.ui.windows.window(form);
	let (colors, font, indent, flags) = (
		window.title_colors,
		window.title_font,
		window.title_indent,
		window.flags,
	);
	cx.with_surface(surface, |calls, s| {
		s.set_text_color(
			colors[0] as u32,
			colors[1] as u32,
			colors[2] as u32,
			colors[3] as u32,
		);
		let es = civ3_engine::pcx::BufferOwner::es(calls);
		s.set_font(es, font, None, None, None);
		s.set_clip(es, Some(&bounds));
	});
	bounds.left += indent;
	let text = civ3_base::text::cstr::view(text);
	let length = text.len() as i32;
	if flags & 0x10000 != 0 {
		<Buffer as SurfaceTextAlignment>::draw_text_left_in_rect(
			cx,
			surface,
			text,
			&mut bounds,
			length,
		);
	} else if flags & 0x40000 != 0 {
		<Buffer as SurfaceTextAlignment>::draw_text_right_in_rect(
			cx,
			surface,
			text,
			&mut bounds,
			length,
		);
	} else {
		<Buffer as SurfaceTextFlow>::draw_text_in_rect(cx, surface, text, &mut bounds, length);
	}
	reset_clip(cx, surface);
}
